#include "update.h"
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <thread>
#include "config.h"
#include "net.h"
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif
#ifndef FPV_VERSION
#define FPV_VERSION "0.0.0"
#endif
namespace fs = std::filesystem;
namespace fpv {
const char* const kVersion = FPV_VERSION;
static const char kReleases[] = "https://github.com/elvira-alec/ARKIZA-FPV-Simulator/releases";
static const char kSetup[] = "ARKIZA-Flight-Sim-Setup.exe";
static std::string releases() {  // tests use a server of their own
  const char* e = getenv("FPVSIM_RELEASES");
  return e && *e ? e : kReleases;
}
static bool parts(const std::string& v, int (&n)[3]) {
  int used = 0;
  if (v.empty() || v.size() > 14 || v.find_first_not_of("0123456789.") != std::string::npos) return false;
  return sscanf(v.c_str(), "%4d.%4d.%4d%n", &n[0], &n[1], &n[2], &used) == 3 && used == (int)v.size();
}
bool validVersion(const std::string& v) {
  int n[3];
  return parts(v, n);
}
bool newerVersion(const std::string& a, const std::string& than) {
  int x[3], y[3];
  if (!parts(a, x) || !parts(than, y)) return false;
  for (int i = 0; i < 3; i++)
    if (x[i] != y[i]) return x[i] > y[i];
  return false;
}
UpdateInfo parseUpdate(const std::string& text) {
  json j = json::parse(text);
  UpdateInfo u;
  u.version = j.at("version");
  const json& f = j.at("files").at(kSetup);
  u.sha256 = f.at("sha256");
  u.size = f.at("size");
  if (!validVersion(u.version) || u.sha256.size() != 64 || u.sha256.find_first_not_of("0123456789abcdef") != std::string::npos ||
      u.size < 1 || u.size > 500 << 20)
    throw std::runtime_error("The update information is damaged.");
  for (auto& n : j.value("notes", std::vector<std::string>{})) {
    if (u.notes.size() == 12) break;
    std::string t;
    for (unsigned char c : n.substr(0, 90))
      if (c >= 32 && c < 127) t += (char)c;  // the game's font has only these
    u.notes.push_back(t);
  }
  return u;
}
using Sink = std::function<bool(const char*, size_t)>;
#ifdef _WIN32
static void fetch(const std::string& url, const Sink& sink) {
  struct H {
    HINTERNET h;
    ~H() {
      if (h) WinHttpCloseHandle(h);
    }
  };
  std::wstring w(url.begin(), url.end());
  wchar_t host[256], path[1024];
  URL_COMPONENTS c{};
  c.dwStructSize = sizeof c;
  c.lpszHostName = host, c.dwHostNameLength = 256;
  c.lpszUrlPath = path, c.dwUrlPathLength = 1024;
  auto bad = [] { throw std::runtime_error("The update server cannot be reached."); };
  if (!WinHttpCrackUrl(w.c_str(), 0, 0, &c)) bad();
  H s{WinHttpOpen(L"ARKIZA-Flight-Sim", 4 /* AUTOMATIC_PROXY, Windows 8.1 */, nullptr, nullptr, 0)};
  if (!s.h) s.h = WinHttpOpen(L"ARKIZA-Flight-Sim", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
  if (!s.h) bad();
  WinHttpSetTimeouts(s.h, 8000, 8000, 15000, 15000);
  H n{WinHttpConnect(s.h, host, c.nPort, 0)};
  if (!n.h) bad();
  H r{WinHttpOpenRequest(n.h, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                         c.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)};
  if (!r.h || !WinHttpSendRequest(r.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
      !WinHttpReceiveResponse(r.h, nullptr))
    bad();
  DWORD code = 0, len = sizeof code;
  WinHttpQueryHeaders(r.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &len, nullptr);
  if (code != 200) throw std::runtime_error("The update server answered with error " + std::to_string(code) + ".");
  std::vector<char> b(32768);
  for (DWORD got = 0;;) {
    if (!WinHttpReadData(r.h, b.data(), (DWORD)b.size(), &got)) throw std::runtime_error("The download was interrupted.");
    if (!got) return;
    if (!sink(b.data(), got)) throw std::runtime_error("The download was stopped.");
  }
}
#else
static void fetch(const std::string& url, const Sink& sink) {
  if (url.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:/._-") != std::string::npos)
    throw std::runtime_error("The update address is not valid.");
  FILE* p = popen(("curl -fsSL --connect-timeout 8 --max-time 600 '" + url + "' 2>/dev/null").c_str(), "r");
  if (!p) throw std::runtime_error("The update server cannot be reached.");
  std::vector<char> b(32768);
  bool ok = true;
  for (size_t n; ok && (n = fread(b.data(), 1, b.size(), p)) > 0;) ok = sink(b.data(), n);
  if (pclose(p) || !ok) throw std::runtime_error("The update server cannot be reached.");
}
#endif
Updater::Updater() : s_(std::make_shared<Shared>()) {}
UpdateInfo Updater::info() const {
  std::lock_guard<std::mutex> l(s_->m);
  return s_->info;
}
std::string Updater::error() const {
  std::lock_guard<std::mutex> l(s_->m);
  return s_->error;
}
template <class S, class F>
static void background(std::shared_ptr<S> s, F f) {
  std::thread([s, f] {
    try {
      f(*s);
    } catch (std::exception& e) {
      std::lock_guard<std::mutex> l(s->m);
      // Text from the JSON reader would not help anybody.
      s->error = dynamic_cast<json::exception*>(&e) ? "The update information is damaged." : e.what();
      s->state = Updater::Failed;
    }
  }).detach();
}
void Updater::check() {
  if (state() == Checking || state() == Loading) return;
  s_->state = Checking;
  background(s_, [](Shared& s) {
    std::string t;
    fetch(releases() + "/latest/download/update.json", [&](const char* p, size_t n) {
      t.append(p, n);
      return t.size() < 100000;
    });
    UpdateInfo u = parseUpdate(t);
    const bool found = newerVersion(u.version, kVersion);
    std::lock_guard<std::mutex> l(s.m);
    s.info = u;
    s.state = found ? Found : Current;
  });
}
void Updater::download() {
  if (state() != Found && state() != Failed) return;
  if (!validVersion(info().version)) return check();
  s_->progress = 0;
  s_->state = Loading;
  background(s_, [u = info()](Shared& s) {
    std::string d;
    d.reserve((size_t)u.size);
    fetch(releases() + "/download/v" + u.version + "/" + kSetup, [&](const char* p, size_t n) {
      d.append(p, n);
      s.progress = float(d.size()) / float(u.size);
      return (int64_t)d.size() <= u.size;
    });
    Bytes h = sha256(d.data(), d.size());
    if ((int64_t)d.size() != u.size || hex(h) != u.sha256)
      throw std::runtime_error("The downloaded file is damaged. Nothing was changed.");
    fs::path f = fs::temp_directory_path() / ("ARKIZA-Flight-Sim-" + u.version + "-Setup.exe");
    std::ofstream o(f, std::ios::binary | std::ios::trunc);
    o.write(d.data(), (std::streamsize)d.size());
    o.close();
    if (!o) throw std::runtime_error("The update could not be saved. Is the disk full?");
    std::lock_guard<std::mutex> l(s.m);
    s.file = f;
    s.progress = 1;
    s.state = Ready;
  });
}
#ifdef _WIN32
static fs::path programDir() {
  wchar_t p[1024];
  DWORD n = GetModuleFileNameW(nullptr, p, 1024);
  return fs::path(std::wstring(p, n)).parent_path();
}
bool Updater::canInstall() {
  fs::path d = programDir(), t = d / "update.tmp";
  std::error_code e;
  if (!fs::exists(d / "uninstall.exe", e)) return false;
  bool ok = std::ofstream(t).good();
  fs::remove(t, e);
  return ok;
}
bool Updater::install(std::string& why) {
  std::wstring file;
  {
    std::lock_guard<std::mutex> l(s_->m);
    file = s_->file.wstring();
  }
  // /D has to be the last one and must not have quotes, as the installer system wants it.
  std::wstring cmd = L"\"" + file + L"\" /S /UPDATE /D=" + programDir().wstring();
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(file.c_str(), cmd.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
    why = "Windows did not start the installer (error " + std::to_string(GetLastError()) + ").";
    return false;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}
#else
bool Updater::canInstall() { return false; }
bool Updater::install(std::string& why) {
  why = "Please get the new version from the download page.";
  return false;
}
#endif
std::string Updater::page() { return std::string(kReleases) + "/latest"; }
}  // namespace fpv
