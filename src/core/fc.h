#pragma once
#include <memory>
#include <string>
#include <vector>
#include "math3.h"
#include "tune.h"
namespace fpv {
// Stick positions after bindings: roll/pitch/yaw -1..1 (right, nose-down, right), throttle 0..1.
struct RcInput {
  float roll = 0, pitch = 0, yaw = 0, throttle = 0;
  uint8_t arm = 0, mode = 0;
};  // mode: 0 acro, 1 angle, 2 horizon
// A Betaflight rate profile. Numbers are the CLI values divided by 100, whatever the type means by them.
enum RatesType { kRatesBetaflight, kRatesRaceflight, kRatesKiss, kRatesActual, kRatesQuick, kRatesTypes };
extern const char* const kRatesTypeName[kRatesTypes];  // as in the CLI
struct Rates {
  int type = kRatesBetaflight;
  float rcRate[3] = {1.0f, 1.0f, 1.0f}, super[3] = {0.70f, 0.70f, 0.70f}, expo[3] = {0, 0, 0}, limit[3] = {1998, 1998, 1998};
  float thrMid = 0.5f, thrExpo = 0;
  float thrStart = 0, thrEnd = 1;  // output at the lowest and highest stick, done before the flight controller
  // Not part of a Betaflight rate profile, but pilots set them together: angle_limit, angle_p_gain,
  // horizon_limit_degrees, horizon_level_strength (CLI values) and the motor idle.
  float angleLimit = 60, angleGain = 50, horizonLimit = 135, horizonGain = 75, idle = 0.055f;
};
Rates betaflightDefaultRates();                           // what a freshly flashed 4.5 uses: ACTUAL 70 / 670
void ratesLimits(int type, float& rcRate, float& super);  // highest values Betaflight accepts
float throttleCurve(const Rates&, float throttle);
float throttleOut(const Rates&, float stick);                                  // with start and end, as the pilot sees it
float throttleStick(const Rates&, float stick);                                // what the flight controller must get for that
bool ratesFromCli(const std::string& text, Rates&, std::string& nameOrError);  // reads diff, dump or single set lines
std::string ratesToCliText(const Rates&, const std::string& name);             // to paste into the CLI
float betaflightRate(const Rates&, int axis, float stick);                     // deg/s

void trueTilt(Quat, float ang[2]);
struct FcIn {
  V3 gyro, gyroDot, acc;
  V3 pull;  // already in gyro: how fast broken parts tip the quad, rad/s, roll right and nose down positive
  Quat att;
  RcInput rc;
  uint32_t rcSeq = 0;
};
// Betaflight arms only with the throttle down, and once it has refused it wants to see the switch off again. The moment
// in which both are right can get lost on the way to the server, so nobody relies on it: until the motors are armed the
// throttle counts as down, and after a refusal the switch goes off for a moment.
struct ArmHelp {
  int wait = 0;  // ms
  void apply(RcInput& r, bool armed) {
    if (!r.arm || armed) return void(wait = 0);
    r.throttle = 0;
    if (++wait % 300 > 260) r.arm = false;
  }
};
struct FcOut {
  float motor[4] = {};
  bool armed = false;
  uint32_t disableFlags = 0;
  float iterm[3] = {};
  float attErr[2] = {};  // estimated minus true roll and pitch, degrees
};

// Betaflight-compatible controller. Plain data so prediction can copy and rewind it.
struct BuiltinFc {
  Rates rates;
  Tune tune;
  float yawDir = 1;
  bool armed = false, sawDisarm = false, airmode = false, holdI = true;
  float pt[3][3] = {}, ffLp[3][3] = {}, thr[3] = {}, raw[3] = {}, prevRaw[3] = {}, ffSpeed[3] = {}, ffAcc[3] = {}, ff[3] = {},
        ffWas[3] = {}, prevCmd[3] = {}, prevDelta[3] = {};
  bool dup[3] = {};
  uint32_t seq = 0;
  float rcThr = 0;
  float g1[3] = {}, g2[3] = {}, d1[3] = {}, d2[3] = {}, prevD[3] = {}, dr[3][2] = {}, dl[3][2] = {}, relax[3] = {}, yawP = 0,
        I[3] = {}, ag[2] = {}, agPrev = 0, boost = 0, mixRange = 0, thrOut = 0, angF[2][3] = {}, angT[2] = {}, yawSp = 0,
        attErr[2] = {}, angFf[2][3] = {}, horS = 0;
  FcOut step(const FcIn&, double dt);
};
// Runs the real Betaflight firmware in lockstep. Linux only; construction throws elsewhere.
class SitlFc {
 public:
  SitlFc(const std::string& exe, const std::string& baseCli, const std::vector<std::string>& quadCli, const Rates&);
  ~SitlFc();
  SitlFc(const SitlFc&) = delete;
  void send(const FcIn&, uint32_t dtUs);
  FcOut recv();  // split so several processes can run in parallel
  FcOut step(const FcIn& in, uint32_t dtUs) {
    send(in, dtUs);
    return recv();
  }

 private:
  int fd_ = -1, pid_ = -1;
  Quat att_;
};
std::vector<std::string> ratesToCli(const Rates&);
std::vector<std::string> levelToCli(const Rates&);  // levelling and idle
}  // namespace fpv
