// Finds, checks and starts new versions from the project's public releases.
#pragma once
#include <atomic>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
namespace fpv {
extern const char* const kVersion;
bool validVersion(const std::string&);  // three numbers with dots, nothing else
bool newerVersion(const std::string& a, const std::string& than);
struct UpdateInfo {
  std::string version, sha256;
  int64_t size = 0;
  std::vector<std::string> notes;
};
UpdateInfo parseUpdate(const std::string& json);  // throws on anything unexpected
class Updater {
 public:
  enum State { Idle, Checking, Current, Found, Loading, Ready, Failed };
  Updater();
  void check();     // both work in the background, watch state()
  void download();  // state Ready: the file arrived whole and its checksum is right
  State state() const { return (State)s_->state.load(); }
  float progress() const { return s_->progress; }
  UpdateInfo info() const;
  std::string error() const;
  static bool canInstall();        // false for the portable folder and on Linux: there the download page helps
  bool install(std::string& why);  // starts the installer; the program has to end now
  static std::string page();

 private:
  struct Shared {
    std::atomic<int> state{Idle};
    std::atomic<float> progress{0};
    std::atomic<bool> stop{false};
    std::mutex m;
    UpdateInfo info;
    std::string error;
    std::filesystem::path file;
  };
  std::shared_ptr<Shared> s_;  // threads may outlive the window for a moment
  void fail(const std::string&);
};
}  // namespace fpv
