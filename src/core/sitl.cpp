#include "fc.h"
#include <stdexcept>
#ifdef __linux__
#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>
#include "../../third_party/betaflight_sitl/lockstep_protocol.h"
namespace fpv {
SitlFc::SitlFc(const std::string& exe, const std::string& baseCli, const std::vector<std::string>& quadCli, const Rates& rates) {
  if (access(exe.c_str(), X_OK))
    throw std::runtime_error("Betaflight SITL not found at " + exe + " (build it with tools/build_sitl.sh)");
  char path[] = "/tmp/fpvsim_cli_XXXXXX";
  int cfd = mkstemp(path);
  if (cfd < 0) throw std::runtime_error("cannot create SITL config");
  std::ifstream base(baseCli);
  std::string text((std::istreambuf_iterator<char>(base)), {}), tail;
  for (auto& l : quadCli) tail += l + "\n";
  for (auto& l : ratesToCli(rates)) tail += l + "\n";
  for (auto& l : levelToCli(rates)) tail += l + "\n";
  text += "\n" + tail;
  bool wrote = write(cfd, text.data(), text.size()) == (ssize_t)text.size();
  close(cfd);
  int sv[2];
  if (!wrote || socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv)) {
    unlink(path);
    throw std::runtime_error("cannot start SITL");
  }
  std::string fdArg = std::to_string(sv[1]);
  pid_ = fork();
  if (pid_ == 0) {
    fcntl(sv[1], F_SETFD, 0);
    int nul = open("/dev/null", O_WRONLY);
    dup2(nul, 1);
    if (!getenv("FPV_SITL_LOG")) dup2(nul, 2);
    execl(exe.c_str(), exe.c_str(), fdArg.c_str(), path, (char*)nullptr);
    _exit(127);
  }
  close(sv[1]);
  fd_ = sv[0];
  FcIn idle;
  idle.acc = {0, 0, kG};
  try {
    for (int i = 0; i < 2500; i++) {
      idle.rcSeq = i / 4 + 1;
      step(idle, 1000);
    }
  }  // gyro calibration, arming checks
  catch (...) {
    unlink(path);
    close(fd_);
    kill(pid_, SIGKILL);
    waitpid(pid_, nullptr, 0);
    throw;
  }
  unlink(path);
}
SitlFc::~SitlFc() {
  if (fd_ >= 0) close(fd_);
  if (pid_ > 0) {
    kill(pid_, SIGTERM);
    waitpid(pid_, nullptr, 0);
  }
}
void SitlFc::send(const FcIn& in, uint32_t dtUs) {
  att_ = in.att;
  bfl_request_t r{};
  r.magic = BFL_MAGIC;
  r.dt_us = dtUs;
  r.rc_seq = in.rcSeq + 1000;
  // Levelling by itself Betaflight works out its attitude from the gyro, and with the pull of broken parts in there it
  // would believe to be level while it falls over. There the pull becomes the lean it ends in, as with the built-in one.
  const V3 pull = in.rc.mode ? in.pull : V3{};
  for (int i = 0; i < 3; i++) {
    r.gyro[i] = (float)(in.gyro[i] + pull[i]);
    r.gyro_dot[i] = (float)in.gyroDot[i];
    r.acc[i] = (float)in.acc[i];
  }
  auto us = [](float v) { return (uint16_t)std::lround(1500 + 500 * clampv(v, -1.f, 1.f)); };
  auto lean = [](double w) { return float(w * 180 / kPi * 0.2 / 60); };  // degrees after 1 / angle gain, of a 60 degree stick
  for (auto& c : r.rc) c = 1500;
  r.rc[0] = us(in.rc.roll + lean(pull.x));
  r.rc[1] = us(in.rc.pitch + lean(pull.y));
  r.rc[2] = us(in.rc.throttle * 2 - 1);
  r.rc[3] = us(in.rc.yaw);
  r.rc[4] = in.rc.arm ? 2000 : 1000;
  r.rc[5] = in.rc.mode == 1 ? 2000 : in.rc.mode == 2 ? 1500 : 1000;  // one switch with three positions, see betaflight_base.cli
  if (::send(fd_, &r, sizeof r, MSG_NOSIGNAL) != (ssize_t)sizeof r) throw std::runtime_error("Betaflight SITL exited");
}
FcOut SitlFc::recv() {
  bfl_reply_t r;
  size_t n = 0;
  while (n < sizeof r) {
    pollfd p{fd_, POLLIN, 0};
    if (poll(&p, 1, 3000) <= 0) throw std::runtime_error("Betaflight SITL not responding");
    ssize_t k = read(fd_, (char*)&r + n, sizeof r - n);
    if (k < 0 && errno == EINTR) continue;
    if (k <= 0) throw std::runtime_error("Betaflight SITL exited");
    n += k;
  }
  FcOut o;
  for (int i = 0; i < 4; i++) o.motor[i] = r.motor[i];
  for (int i = 0; i < 3; i++) o.iterm[i] = r.iterm[i];
  float tilt[2];
  trueTilt(att_, tilt);
  for (int i = 0; i < 2; i++) {
    float e = r.attitude[i] - tilt[i];
    o.attErr[i] = e > 180 ? e - 360 : e < -180 ? e + 360 : e;
  }
  o.armed = r.armed;
  o.disableFlags = r.arming_disable_flags;
  return o;
}
}  // namespace fpv
#else
namespace fpv {
SitlFc::SitlFc(const std::string&, const std::string&, const std::vector<std::string>&, const Rates&) {
  throw std::runtime_error("Betaflight SITL runs on Linux only; use the built-in controller");
}
SitlFc::~SitlFc() {}
void SitlFc::send(const FcIn&, uint32_t) {}
FcOut SitlFc::recv() { return {}; }
}  // namespace fpv
#endif
