#include "crash.h"
#include <algorithm>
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
  o.close();
  return o ? to : "";
}
void crashNote(const std::string& why) {
  if (FILE* f = open()) std::fprintf(f, "error: %s\n", why.c_str()), std::fclose(f);
}
bool crashedBefore() { return gBefore; }
static void ended() {
  std::string why = "ended without a reason";
  if (auto e = std::current_exception()) try {
      std::rethrow_exception(e);
    } catch (std::exception& x) { why = x.what(); } catch (...) {
    }
  crashNote("terminate: " + why);
  std::_Exit(3);
}
#ifdef _WIN32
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
  std::set_terminate(ended);
#ifdef _WIN32
  SetUnhandledExceptionFilter(fell);
#endif
}
}  // namespace fpv
