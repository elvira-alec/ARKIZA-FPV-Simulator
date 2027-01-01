#include "crash.h"
#include <algorithm>
#include <atomic>
#include <csignal>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <vector>
#include "update.h"
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#endif
namespace fpv {
// Plain memory: after a crash nothing may be allocated any more.
static char gFile[1024], gDoing[256] = "starting";
static std::mutex gMu;
static FILE* gLog = nullptr;
static long gWritten = 0;
static std::vector<std::string> gHide;
static const auto gStart = std::chrono::steady_clock::now();
static std::string beside(const char* name) { return (std::filesystem::path(gFile).parent_path() / name).string(); }
static bool gBefore = false;
static FILE* open() {
  FILE* f = gFile[0] ? std::fopen(gFile, "w") : nullptr;
  if (f) std::fprintf(f, "ARKIZA %s, time %lld\ndoing: %s\n", kVersion, (long long)std::time(nullptr), gDoing);
  return f;
}
void crashDoing(const std::string& s) {
  std::snprintf(gDoing, sizeof gDoing, "%s", s.c_str());
  logLine(s);
}
void logHide(const std::string& s) {
  std::lock_guard<std::mutex> l(gMu);
  if (s.size() > 2 && std::find(gHide.begin(), gHide.end(), s) == gHide.end()) gHide.push_back(s);
}
void logLine(const std::string& what) {
  std::lock_guard<std::mutex> l(gMu);
  if (!gLog || gWritten > 2000000) return;
  std::string s = what;
  for (auto& h : gHide)
    for (size_t at; (at = s.find(h)) != std::string::npos;) s.replace(at, h.size(), "***");
  const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - gStart).count();
  gWritten += std::fprintf(gLog, "%9.2f  %s\n", t, s.c_str());
  std::fflush(gLog);
}
#ifdef _WIN32
static std::string windowsSays();
#endif
std::string makeReport() {
  const std::string to = beside("ARKIZA-report.txt");
  std::ofstream o(to, std::ios::binary);
  o << "ARKIZA report, version " << kVersion << "\n";
  for (const char* f : {"last-crash.txt", "crash.txt", "log.txt", "log-before.txt"}) {
    std::ifstream i(beside(f), std::ios::binary);
    if (!i) continue;
    std::stringstream s;
    s << i.rdbuf();
    std::string t = s.str();
    if (t.size() > 300000) t = t.substr(0, 20000) + "\n...\n" + t.substr(t.size() - 280000);
    o << "\n===== " << f << " =====\n" << t;
  }
#ifdef _WIN32
  o << "\n===== Windows =====\n" << windowsSays();
#endif
  o.close();
  return o ? to : "";
}
void crashNote(const std::string& why) {
  if (FILE* f = open()) std::fprintf(f, "error: %s\n", why.c_str()), std::fclose(f);
}
void logEnd() { logLine("closed"); }
int memoryMB() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS_EX m{};
  m.cb = sizeof m;
  if (K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&m, sizeof m)) return int(std::max({m.PrivateUsage, m.PagefileUsage, m.WorkingSetSize}) >> 20);
#else
  std::ifstream f("/proc/self/statm");
  long all = 0, here = 0;
  if (f >> all >> here) return int(here / 256);
#endif
  return 0;
}
bool crashedBefore() { return gBefore; }
static std::atomic<int64_t> gBeat{0};
static int64_t ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - gStart).count() + 1; }
void crashBeat() { gBeat.store(ms(), std::memory_order_relaxed); }
static void ended() {
  std::string why = "ended without a reason";
  if (auto e = std::current_exception()) try {
      std::rethrow_exception(e);
    } catch (std::exception& x) { why = x.what(); } catch (...) {
    }
  crashNote("terminate: " + why);
  std::_Exit(3);
}
static void aborted(int) {  // a check inside a library failed
  crashNote("aborted");
  std::_Exit(3);
}
#ifdef _WIN32
static std::string placeOf(uintptr_t a) {  // only the name of the module, folders can hold the name of a person
  HMODULE m = nullptr;
  char who[MAX_PATH] = "?";
  if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)a, &m)) return "?";
  GetModuleFileNameA(m, who, sizeof who);
  const char* tail = std::strrchr(who, '\\');
  char s[MAX_PATH + 40];
  std::snprintf(s, sizeof s, "%s+%llx", tail ? tail + 1 : who, (unsigned long long)(a - (uintptr_t)m));
  return s;
}
static HANDLE gMain = nullptr;
static std::string whereMain() {
  uintptr_t at[24];
  int n = 0;
#ifdef _WIN64
  if (SuspendThread(gMain) == (DWORD)-1) return "";
  CONTEXT c{};
  c.ContextFlags = CONTEXT_FULL;
  if (GetThreadContext(gMain, &c))  // nothing here may allocate or print: the thread may hold the lock for it
    while (n < 24 && c.Rip) {
      at[n++] = c.Rip;
      DWORD64 base = 0, frame = 0;
      void* data = nullptr;
      const auto* fn = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
      if (!fn) {
        if (n > 1) break;
        c.Rip = *(DWORD64*)c.Rsp, c.Rsp += 8;
        continue;
      }
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, const_cast<PRUNTIME_FUNCTION>(fn), &c, &data, &frame, nullptr);
    }
  ResumeThread(gMain);
#endif
  std::string s;
  for (int i = 0; i < n; i++) s += " " + placeOf(at[i]);
  return s;
}
// What Windows itself wrote down: a program that is stopped from outside, or by a broken heap, never gets to say anything.
static std::string windowsSays() {
  using H = HANDLE;
  const HMODULE m = LoadLibraryA("wevtapi.dll");
  if (!m) return "";
  auto get = [&](const char* n) { return reinterpret_cast<void*>(GetProcAddress(m, n)); };
  const auto query = reinterpret_cast<H(WINAPI*)(H, LPCWSTR, LPCWSTR, DWORD)>(get("EvtQuery"));
  const auto next = reinterpret_cast<BOOL(WINAPI*)(H, DWORD, H*, DWORD, DWORD, PDWORD)>(get("EvtNext"));
  const auto render = reinterpret_cast<BOOL(WINAPI*)(H, H, DWORD, DWORD, void*, PDWORD, PDWORD)>(get("EvtRender"));
  const auto close = reinterpret_cast<BOOL(WINAPI*)(H)>(get("EvtClose"));
  if (!query || !next || !render || !close) return "";
  std::string all;
  const std::pair<const wchar_t*, const wchar_t*> ask[] = {
      {L"Application", L"*[System[(EventID=1000 or EventID=1002) and TimeCreated[timediff(@SystemTime) <= 604800000]]]"},
      {L"System", L"*[System[Provider[@Name='nvlddmkm' or @Name='Display' or @Name='amdkmdag' or @Name='amdwddmg' or @Name='igfx' or "
                  L"@Name='Microsoft-Windows-Resource-Exhaustion-Detector'] and TimeCreated[timediff(@SystemTime) <= 604800000]]]"}};
  for (auto& [log, what] : ask) {
    const H q = query(nullptr, log, what, 0x1 | 0x200);  // by name, the newest first
    if (!q) continue;
    int kept = 0;
    H e;
    DWORD n = 0;
    for (int k = 0; k < 200 && kept < 8 && next(q, 1, &e, 1000, 0, &n) && n; k++) {
      std::vector<wchar_t> w(32768);
      DWORD used = 0, count = 0;
      if (render(nullptr, e, 1, DWORD(w.size() * 2 - 2), w.data(), &used, &count)) {
        std::string x;
        for (size_t i = 0; i < w.size() && w[i]; i++) x += w[i] < 127 ? char(w[i]) : '?';
        if (std::wcscmp(log, L"System") == 0 || x.find("ARKIZA") != std::string::npos) {
          kept++;
          auto part = [&](const char* a, const char* b) {
            const size_t i = x.find(a);
            if (i == std::string::npos) return std::string();
            const size_t j = i + std::strlen(a);
            return x.substr(j, x.find(b, j) - j);
          };
          all += part("SystemTime='", "'") + " " + part("Provider Name='", "'") + ":";
          for (size_t i = 0; (i = x.find("<Data", i)) != std::string::npos;) {
            const size_t a = x.find('>', i), b = x.find('<', a);
            if (a == std::string::npos || b == std::string::npos) break;
            std::string d = x.substr(a + 1, b - a - 1);
            if (const size_t t = d.rfind('\\'); t != std::string::npos) d = d.substr(t + 1);  // no folders
            if (!d.empty()) all += " | " + d.substr(0, 80);
            i = b;
          }
          all += "\n";
        }
      }
      close(e);
    }
    close(q);
  }
  return all;
}
static LONG WINAPI fell(EXCEPTION_POINTERS* e) {
  if (FILE* f = open()) {
    const auto base = (uintptr_t)GetModuleHandleW(nullptr);
    std::fprintf(f, "code: %08lx\n", (unsigned long)e->ExceptionRecord->ExceptionCode);
    if (e->ExceptionRecord->NumberParameters > 1)
      std::fprintf(f, "touched: %llx\n", (unsigned long long)e->ExceptionRecord->ExceptionInformation[1]);
#ifdef _WIN64
    CONTEXT c = *e->ContextRecord;
    for (int k = 0; k < 24 && c.Rip; k++) {
      DWORD64 at = 0;
      const auto* fn = RtlLookupFunctionEntry(c.Rip, &at, nullptr);
      char who[MAX_PATH] = "?";
      if (at) GetModuleFileNameA((HMODULE)at, who, sizeof who);
      const char* tail = std::strrchr(who, '\\');  // only the name of the module, folders can hold the name of a person
      std::fprintf(f, "at: %s+%llx%s\n", tail ? tail + 1 : who, (unsigned long long)(c.Rip - at), at == base ? " *" : "");
      std::fflush(f);
      if (!fn) {
        if (!c.Rsp) break;
        c.Rip = *(DWORD64*)c.Rsp, c.Rsp += 8;
        continue;
      }
      void* data;
      DWORD64 frame;
      RtlVirtualUnwind(UNW_FLAG_NHANDLER, at, c.Rip, const_cast<PRUNTIME_FUNCTION>(fn), &c, &data, &frame, nullptr);
    }
#endif
    std::fclose(f);
  }
  return EXCEPTION_CONTINUE_SEARCH;
}
#endif
void crashWatch(const std::string& file) {
  std::snprintf(gFile, sizeof gFile, "%s", file.c_str());
  std::error_code ec;
  gBefore = std::filesystem::exists(file, ec);
  if (gBefore) {  // kept for the pilot to send, and announced once
    std::filesystem::remove(beside("last-crash.txt"), ec);
    std::filesystem::rename(file, beside("last-crash.txt"), ec);
  }
  std::filesystem::create_directories(std::filesystem::path(file).parent_path(), ec);
  std::filesystem::remove(beside("log-before.txt"), ec);
  std::filesystem::rename(beside("log.txt"), beside("log-before.txt"), ec);
  bool cut = false;  // the run before never came to its end, and nobody could write a note
  {
    std::ifstream i(beside("log-before.txt"));
    std::string line, last;
    while (std::getline(i, line)) {
      if (last.empty()) cut = line.find("ARKIZA " + std::string(kVersion) + ",") != std::string::npos;
      if (!line.empty()) last = line;
    }
    if (last.size() > 6 && last.compare(last.size() - 6, 6, "closed") == 0) cut = false;
  }
  gLog = std::fopen(beside("log.txt").c_str(), "w");
  char when[40] = "";
  const std::time_t now = std::time(nullptr);
  std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S UTC", std::gmtime(&now));
#ifdef _WIN32
  const char* os = "Windows";
#else
  const char* os = "Linux";
#endif
  logLine("ARKIZA " + std::string(kVersion) + ", " + os + ", " + std::to_string(std::thread::hardware_concurrency()) + " cores, " + when);
  if (gBefore) logLine("the run before ended with a crash note");
  if (cut && !gBefore) gBefore = true, logLine("the run before was cut off without a note");
  std::set_terminate(ended);
  std::signal(SIGABRT, aborted);
#ifdef _WIN32
  ULONG room = 32768;  // so that a full stack can still be reported
  SetThreadStackGuarantee(&room);
  DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &gMain, 0, FALSE, DUPLICATE_SAME_ACCESS);
  std::thread([] {
    int64_t told = 0;
    for (int n = 0; n < 20;) {
      Sleep(1000);
      const int64_t b = gBeat;
      if (!b || b == told || ms() - b < 5000) continue;
      told = b, n++;
      logLine("no picture for 5 s, at:" + whereMain());
    }
  }).detach();
  SetUnhandledExceptionFilter(fell);
#endif
}
}  // namespace fpv
