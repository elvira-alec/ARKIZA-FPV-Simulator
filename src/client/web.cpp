// What the browser version puts in place of the network, the updater, Betaflight SITL and the enhanced renderer.
#include <emscripten.h>
#include <stdexcept>
#include "hd.h"
#include "session.h"
#include "update.h"
#ifndef FPV_VERSION
#define FPV_VERSION "0.0.0"
#endif
namespace fpv {
static const char kNot[] = "The browser version flies offline only. Install the game for online play.";
void netInit() {}
bool writePrivateFile(const std::string& path, const std::string& s) {  // settings live in the browser's storage
  if (FILE* f = fopen(path.c_str(), "wb")) fwrite(s.data(), 1, s.size(), f), fclose(f);
  EM_ASM(
      {
        try {
          localStorage.setItem("arkiza-settings", UTF8ToString($0));
        } catch (e) {}
      },
      s.c_str());
  return true;
}
std::string hex(const Bytes&) { return ""; }
Bytes sha256(const void*, size_t) { return {}; }
uint64_t nowUs() { return (uint64_t)(emscripten_get_now() * 1000); }
struct TlsStream::Impl {};
TlsStream::~TlsStream() {}
NetSession::NetSession(const Database& d, std::string s) : db_(d), dataDir_(std::move(s)) {}
NetSession::~NetSession() = default;
void NetSession::connect(const std::string&, int, const std::string&, const std::string&, std::string&) {
  throw std::runtime_error(kNot);
}
ProbeResult NetSession::probe() { return {}; }
void NetSession::join(const std::string&, const json&, const World*) {}
void NetSession::sendControl(const json&) {}
void NetSession::update(const RcInput&, bool, int) {}
V3 NetSession::viewPos() const { return {}; }
Quat NetSession::viewQuat() const { return {}; }
std::vector<RemoteQuad> NetSession::remotes() { return {}; }

const char* const kVersion = FPV_VERSION;
bool validVersion(const std::string&) { return false; }
bool newerVersion(const std::string&, const std::string&) { return false; }
Updater::Updater() : s_(std::make_shared<Shared>()) {}
void Updater::check() { s_->state = Current; }
void Updater::download() {}
UpdateInfo Updater::info() const { return {}; }
std::string Updater::error() const { return ""; }
bool Updater::canInstall() { return false; }
bool Updater::install(std::string&) { return false; }
std::string Updater::page() { return "https://github.com/elvira-alec/ARKIZA-FPV-Simulator/releases/latest"; }

const char* hdStart() { return "install the game for the better levels."; }
void hdSet(const HdOptions&, bool) {}
bool hdOn() { return false; }
std::string hdGpu() { return ""; }
const char* hdInfo() { return ""; }
bool hdPainting() { return false; }
void hdLoading(unsigned, int, int) {}
bool hdLoaded() { return true; }
const char* hdTraceProblem() { return nullptr; }
bool hdTraced() { return false; }
void hdDrones(const std::vector<HdDrone>&) {}
void drawSprites(const std::vector<Sprite>&, const Camera&) {}
void drawAmbient(const World&, const Camera&, V3, double, double, double) {}
}  // namespace fpv
