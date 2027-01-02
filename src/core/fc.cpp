// Betaflight 4.5 rate/PID/mixer algorithm at default tune. Follows Betaflight's
// fc/rc.c, flight/pid.c and flight/mixer.c (GPL-3.0). Differences: docs/decisions.md.
#include "fc.h"
#include <map>
#include <sstream>
namespace fpv {
static float cf(float v, float a, float b) { return clampv(v, a, b); }
const char* const kRatesTypeName[kRatesTypes] = {"BETAFLIGHT", "RACEFLIGHT", "KISS", "ACTUAL", "QUICK"};
float betaflightRate(const Rates& r, int ax, float c) {  // fc/rc.c, one branch per rates_type
  const float a = std::fabs(c), e = r.expo[ax], s = r.super[ax];
  float rc = r.rcRate[ax], v = 0;
  auto div = [&](float x) { return 1 / cf(1 - x, 0.01f, 1.0f); };
  switch (r.type) {
    case kRatesRaceflight:
      c = (1 + e * (c * c - 1)) * c;
      v = 1000 * rc * c * (1 + a * s);
      break;
    case kRatesKiss:
      v = 2000 * div(a * s) * (c * c * c * e + c * (1 - e)) * rc / 10;
      break;
    case kRatesActual: {
      float centre = rc * 1000;
      v = c * centre + std::max(0.0f, s * 1000 - centre) * a * (c * c * c * c * c * e + c * (1 - e));
      break;
    }
    case kRatesQuick: {
      float base = rc * 200, top = std::max(s * 1000, base), f = 1 - base / top;
      v = c * base * div((a * a * a * e + a * (1 - e)) * f);
      break;
    }
    default:
      if (e > 0) c = c * a * a * a * e + c * (1 - e);
      if (rc > 2) rc += 14.54f * (rc - 2);
      v = 200 * rc * c;
      if (s > 0) v *= div(a * s);
  }
  return cf(v, -r.limit[ax], r.limit[ax]);
}
Rates betaflightDefaultRates() {
  Rates r;
  r.type = kRatesActual;
  for (int i = 0; i < 3; i++) r.rcRate[i] = 0.07f, r.super[i] = 0.67f, r.expo[i] = 0;
  return r;
}
void ratesLimits(int t, float& rc, float& s) {  // controlrate_profile.c
  rc = t == kRatesRaceflight || t == kRatesActual ? 2.0f : 2.55f;
  s = t == kRatesRaceflight ? 2.55f : t == kRatesKiss ? 0.99f : t == kRatesBetaflight ? 1.0f : 2.0f;
}
float throttleCurve(const Rates& r, float t) {
  if (r.thrExpo <= 0) return t;
  float x = t - r.thrMid, y = x > 0 ? 1 - r.thrMid : x < 0 ? r.thrMid : 1;
  return cf(r.thrMid + x * (1 - r.thrExpo + r.thrExpo * x * x / (y * y)), 0, 1);
}
float throttleOut(const Rates& r, float t) { return r.thrStart + (r.thrEnd - r.thrStart) * throttleCurve(r, t); }
float throttleStick(const Rates& r, float t) {
  if (r.thrStart <= 0 && r.thrEnd >= 1) return t;
  const float want = throttleOut(r, t);
  float lo = 0, hi = 1;
  for (int i = 0; i < 20; i++) {
    const float m = (lo + hi) / 2;
    (throttleCurve(r, m) < want ? lo : hi) = m;
  }
  return want <= 0 ? 0 : hi;
}
static float gain(float hz, float dt) {
  float w = 2 * (float)kPi * hz * dt;
  return w / (w + 1);
}
static float pt1(float& s, float x, float k) { return s += k * (x - s); }
static float pt2(float* s, float x, float k) {
  s[1] += k * (x - s[1]);
  return s[0] += k * (s[1] - s[0]);
}
static float pt3(float* s, float x, float k) {
  s[1] += k * (x - s[1]);
  s[2] += k * (s[1] - s[2]);
  return s[0] += k * (s[2] - s[0]);
}
// Filters that run out towards zero end in denormal numbers, which many processors handle ten times slower.
template <size_t N>
static void settle(float (&s)[N]) {
  for (float& x : s) x = std::fabs(x) < 1e-15f ? 0 : x;
}

void trueTilt(Quat q, float ang[2]) {  // Betaflight convention: roll right and nose down are positive
  V3 u = q.inv({0, 0, 1});
  ang[0] = float(std::atan2(u.y, u.z) * 180 / kPi);
  ang[1] = float(std::atan2(-u.x, std::sqrt(u.y * u.y + u.z * u.z)) * 180 / kPi);
}

FcOut BuiltinFc::step(const FcIn& in, double dtD) {
  const int N = 4;
  const float dt = float(dtD / N), rx = 250, R2D = 180 / (float)kPi;
  const float *Kp = tune.kp, *Kd = tune.kd, *Kf = tune.kf, *Dmin = tune.dMin;
  const float Ki[3] = {tune.ki[0], tune.ki[1], tune.ki[2] * 2.5f};  // as pid_init.c does with yaw
  FcOut o;
  bool wantArm = in.rc.arm && in.rc.throttle < 0.02f;
  if (!in.rc.arm) {
    armed = false;
    sawDisarm = true;
  } else if (!armed && wantArm && sawDisarm) {
    armed = true;
    for (float& i : I) i = 0;
  }
  if (!armed) airmode = false;
  float cmd[3], maxR[3];
  for (int a = 0; a < 3; a++)  // a radio sends about a thousand steps
    cmd[a] = std::round(500 * cf(a == 0 ? in.rc.roll : a == 1 ? in.rc.pitch : -in.rc.yaw, -1, 1)) / 500;
  for (int a = 0; a < 3; a++) maxR[a] = betaflightRate(rates, a, 1);
  if (in.rcSeq != seq) {  // new RC frame: update setpoint and feedforward
    seq = in.rcSeq;
    // min_check is 1005: the throttle starts there. Below it, and until the throttle has once been at a quarter since arming,
    // Betaflight keeps the I-term at zero, so that nothing winds up on the ground.
    const int us = (int)std::lround(1000 * cf(in.rc.throttle, 0, 1));
    rcThr = throttleCurve(rates, float(std::max(us - 5, 0) * 1000 / 995) / 1000);
    airmode = armed && (airmode || (us - 5) * 100 / 995 >= 25);
    holdI = !armed || (!airmode && us < 5);
    for (int a = 0; a < 3; a++) {
      raw[a] = betaflightRate(rates, a, cmd[a]);
      float delta = std::fabs(cmd[a] - prevCmd[a]) * 500, speed = raw[a] - prevRaw[a], zero = 1, jit = 1, rate = rx;
      prevCmd[a] = cmd[a];
      prevRaw[a] = raw[a];
      if (delta < 7) {
        jit = std::max(1 - (delta + prevDelta[a]) / 14.0f, 0.0f);
        jit = 1 - jit * jit;
      }
      prevDelta[a] = delta;
      if (delta > 0) {
        if (dup[a]) {
          rate = rx / 2;
          zero = 0;
        }
        speed *= rate;
        dup[a] = false;
      } else {
        if (!dup[a]) {
          speed = ffSpeed[a];
          if (std::fabs(raw[a]) < 0.95f * maxR[a]) speed += ffAcc[a];
        } else {
          speed = 0;
          ffSpeed[a] = 0;
        }
        zero = 0;
        dup[a] = true;
      }
      const float soft = 1 - tune.ffSmooth / 100;
      speed = ffSpeed[a] + soft * (speed - ffSpeed[a]);
      float acc = (speed - ffSpeed[a]) * rate * 0.01f;
      ffSpeed[a] = speed;
      acc = ffAcc[a] + soft * (acc - ffAcc[a]);
      ffAcc[a] = acc * zero;
      float f = speed + acc * 1.5f * jit * zero;
      const float was = ffWas[a];
      ffWas[a] = f;
      if (tune.ffAverage) f = (f + was) / 2;
      f *= jit;
      if (a < 2 && f * raw[a] > 0) {
        float lim = (maxR[a] - std::fabs(raw[a])) * 90;
        f = lim > 0 ? cf(f, -lim, lim) : 0;
      }
      ff[a] = f;
    }
  }
  const float kSm = gain(93 * 1.961459f, dt), kg2 = gain(tune.gyro2, dt), kd2 = gain(tune.dterm2, dt), kAg = gain(5 * 1.553774f, dt),
              kDr = gain(85 * 1.553774f, dt), kDl = gain(35 * 1.553774f, dt), kBoost = gain(15, dt), kRelax = gain(tune.relax, dt), kYaw = gain(100, dt),
              kAngF = gain(50 * 1.961459f, dt), kAngFf = gain(1000 / (2 * (float)kPi * 80) * 1.961459f, dt), fs = 1 / dt;
  float ang[2] = {};
  if (in.rc.mode) trueTilt(in.att, ang);
  for (int a = 0; a < 2; a++) {
    ang[a] += attErr[a];
    o.attErr[a] = attErr[a];
  }
  float level = 0;
  if (in.rc.mode == 2) {  // calcHorizonLevelStrength, sticks limit 75 %, 500 ms to come back
    const float stick = std::max(std::fabs(cmd[0]), std::fabs(cmd[1])), tilt = std::max(std::fabs(ang[0]), std::fabs(ang[1]));
    level = std::max((rates.horizonLimit - tilt) / rates.horizonLimit, 0.0f) * std::max((0.75f - stick) / 0.75f, 0.0f) *
            std::min(rates.horizonGain / 100, 1.0f);
    level = std::min(level, pt1(horS, level, gain(1 / (2 * (float)kPi * 0.5f), (float)dtD)));
  }
  for (int k = 0; k < N; k++) {
    float t = k * dt, throttle = pt3(thr, rcThr, kSm);
    float curve = throttle * (1 - throttle) * 0.5f + throttle;
    float kg1 = tune.gyro1[0] > 0 ? gain(tune.gyro1[0] + (tune.gyro1[1] - tune.gyro1[0]) * curve, dt) : 1,
          kd1 = gain(tune.dterm1[0] + (tune.dterm1[1] - tune.dterm1[0]) * curve, dt);
    float inv = 1 - throttle, td = std::fabs(throttle - agPrev) * fs * inv * inv;
    if (throttle > agPrev) td *= inv * 0.5f;
    agPrev = throttle;
    float agD = pt2(ag, td, kAg) * 80;
    float tpa = 1 - tune.tpaSlope * std::max(throttle - tune.tpaFrom, 0.0f);
    float dynCi = cf((1 - mixRange) * (1 / 0.15f), 0, 1), sum[3];
    for (int a = 0; a < 3; a++) {
      float g = float(in.gyro[a] + in.gyroDot[a] * t) * R2D;
      g = pt1(g2[a], pt1(g1[a], g, kg1), kg2);
      float dg = pt1(d2[a], pt1(d1[a], g, kd1), kd2), sp = pt3(pt[a], raw[a], kSm), f = pt3(ffLp[a], ff[a], kSm);
      if (a < 2 && in.rc.mode) {
        float target = rates.angleLimit * sp / maxR[a],
              rate = (target - ang[a]) * rates.angleGain / 10 + pt3(angFf[a], rates.angleLimit * f * 0.5f / maxR[a], kAngFf);
        // Yaw is commanded about the vertical, so part of it appears on the tilted roll and pitch axes.
        rate += yawSp * std::sin(angT[1 - a] * (float)kPi / 180) * (a == 0 ? -1 : 1);
        rate = pt3(angF[a], rate, kAngF);
        angT[a] = target;
        if (in.rc.mode == 1) {
          sp = rate;
          f = 0;
        } else {
          sp = sp * (1 - level) + rate * level;
        }
      }
      if (a == 2 && in.rc.mode) {
        yawSp = sp;
        sp *= std::cos(std::max(std::fabs(angT[0]), std::fabs(angT[1])) * (in.rc.mode == 2 ? level : 1) * (float)kPi / 180);
      }
      float err = sp - g, iErr = err, lp = pt1(relax[a], sp, kRelax);
      if (a < 2) iErr *= std::max(0.0f, 1 - std::fabs(sp - lp) / (in.rc.mode == 1 ? 8.0f : 40.0f));
      float P = 0.032029f * Kp[a] * err;
      if (a == 2) P = pt1(yawP, P, kYaw);
      I[a] = cf(I[a] + (0.244381f * Ki[a] + (a < 2 ? agD * 0.34f : 0)) * dynCi * dt * iErr, -400, 400);
      float D = 0;
      if (Kd[a] > 0) {
        float delta = -(dg - prevD[a]) * fs, pct = Dmin[a] / Kd[a];
        float gf = std::fabs(pt2(dr[a], delta, kDr)) * (0.00008f * 37 / 35), sf = std::fabs(f) * (0.00008f * 37 * 0.2f / 35);
        float m = std::min(pt2(dl[a], pct + (1 - pct) * std::max(gf, sf), kDl), 1.0f);
        D = 0.000529f * Kd[a] * delta * m * tpa;
      }
      prevD[a] = dg;
      if (a < 2) P *= 1 + agD / std::max(std::fabs(sp) / 50, 1.0f) * 0.0034f;
      sum[a] = P + I[a] + D + 0.013754f * Kf[a] * 0.01f * f;
    }
    float hp = throttle - pt1(boost, throttle, kBoost);
    throttle = cf(throttle + 0.5f * hp, 0, 1);
    // thrust linearisation: more for the motors that turn slowly, and less throttle so that the sum stays
    const float lin = tune.linear / 100;
    throttle /= 1 + (lin - 0.5f * lin * lin) * (1 - throttle) * (1 - throttle);
    float r = cf(sum[0], -500, 500) / 1000, p = cf(sum[1], -500, 500) / 1000, y = yawDir * cf(sum[2], -400, 400) / 1000;
    float mix[4] = {-r + p + y, -r - p - y, r + p - y, r - p + y}, mn = 0, mx = 0;
    for (float m : mix) {
      mn = std::min(mn, m);
      mx = std::max(mx, m);
    }
    mixRange = mx - mn;
    float n = mixRange > 1 ? 1 / mixRange : 1;
    throttle = cf(throttle, -mn * n, 1 - mx * n);
    thrOut = throttle;
    for (int m = 0; m < 4; m++) {
      float out = mix[m] * n + throttle;
      out *= 1 + lin * (1 - out) * (1 - out);
      o.motor[m] = armed ? cf(rates.idle + (1 - rates.idle) * out, rates.idle, 1) : 0;
    }
    if (holdI || !armed)
      for (float& i : I) i = 0;
  }
  for (int a = 0; a < 3; a++) settle(pt[a]), settle(ffLp[a]), settle(dr[a]);
  for (int a = 0; a < 2; a++) settle(angF[a]), settle(angFf[a]);
  for (auto f : {&thr, &g1, &g2, &d1, &d2, &relax}) settle(*f);
  settle(ag);
  if (std::fabs(yawP) < 1e-15f) yawP = 0;
  if (std::fabs(boost) < 1e-15f) boost = 0;
  if (horS < 1e-15f) horS = 0;
  o.armed = armed;
  for (int a = 0; a < 3; a++) o.iterm[a] = I[a];
  return o;
}
void Tune::read(const std::vector<std::string>& cli) {
  float tpaRate = 65;
  const char* axis[3] = {"roll", "pitch", "yaw"};
  for (auto& l : cli) {
    char k[64];
    float v;
    if (std::sscanf(l.c_str(), "set %63s = %f", k, &v) != 2) continue;
    const std::string n = k;
    for (int a = 0; a < 3; a++) {
      const std::string x = std::string("_") + axis[a];
      if (n == "p" + x) kp[a] = v;
      if (n == "i" + x) ki[a] = v;
      if (n == "d" + x) kd[a] = v;
      if (n == "f" + x) kf[a] = v;
      if (n == "d_min" + x) dMin[a] = v;
    }
    if (n == "gyro_lpf1_dyn_min_hz") gyro1[0] = v;
    if (n == "gyro_lpf1_dyn_max_hz") gyro1[1] = v;
    if (n == "gyro_lpf2_static_hz") gyro2 = v;
    if (n == "dterm_lpf1_dyn_min_hz") dterm1[0] = v;
    if (n == "dterm_lpf1_dyn_max_hz") dterm1[1] = v;
    if (n == "dterm_lpf2_static_hz") dterm2 = v;
    if (n == "iterm_relax_cutoff") relax = v;
    if (n == "feedforward_smooth_factor") ffSmooth = v;
    if (n == "feedforward_averaging") ffAverage = v >= 2;  // 2_POINT
    if (n == "thrust_linear") linear = v;
    if (n == "tpa_rate") tpaRate = v;
    if (n == "tpa_breakpoint") tpaFrom = (v - 1000) / 1000;
  }
  tpaSlope = tpaRate / 100 / (1 - tpaFrom);
  for (int a = 0; a < 3; a++) dMin[a] = dMin[a] > 0 ? std::min(dMin[a], kd[a]) : kd[a];
}
static int pc(float v) { return (int)std::lround(v * 100); }
std::vector<std::string> ratesToCli(const Rates& r) {
  std::vector<std::string> v;
  auto set = [&](const std::string& k, const std::string& x) { v.push_back("set " + k + " = " + x); };
  set("rates_type", kRatesTypeName[r.type]);
  set("quickrates_rc_expo", "OFF");
  set("thr_mid", std::to_string(pc(r.thrMid)));
  set("thr_expo", std::to_string(pc(r.thrExpo)));
  const std::string n[3] = {"roll", "pitch", "yaw"};
  for (int a = 0; a < 3; a++) {
    set(n[a] + "_rc_rate", std::to_string(pc(r.rcRate[a])));
    set(n[a] + "_expo", std::to_string(pc(r.expo[a])));
    set(n[a] + "_srate", std::to_string(pc(r.super[a])));
    set(n[a] + "_rate_limit", std::to_string((int)r.limit[a]));
  }
  return v;
}
std::vector<std::string> levelToCli(const Rates& r) {
  auto set = [](const char* k, float x) { return std::string("set ") + k + " = " + std::to_string((int)std::lround(x)); };
  return {set("angle_limit", r.angleLimit), set("angle_p_gain", r.angleGain), set("horizon_limit_degrees", r.horizonLimit),
          set("horizon_level_strength", r.horizonGain), set("min_throttle", 1000 + 1000 * r.idle)};
}
std::string ratesToCliText(const Rates& r, const std::string& name) {
  std::string t =
      "# rates \"" + name +
      "\" from ARKIZA Flight Sim, for Betaflight 4.3 and later\n# select the rate profile first (rateprofile 0), then paste\n";
  for (auto& l : ratesToCli(r)) t += l + "\n";
  t += r.thrEnd < 1 ? "set throttle_limit_type = SCALE\nset throttle_limit_percent = " + std::to_string(pc(r.thrEnd)) + "\n"
                    : "set throttle_limit_type = OFF\n";
  return t + "save\n";
}
bool ratesFromCli(const std::string& text, Rates& out, std::string& info) {
  struct P {
    Rates r = betaflightDefaultRates();  // a diff leaves out everything that is at its default
    int n = 0;
    float end = 1;
    bool scale = false;
    std::string name;
  };
  std::map<int, P> all;
  int cur = -1, sel = -1;
  std::istringstream in(text);
  std::string line;
  auto low = [](std::string s) {
    for (auto& c : s) c = (char)std::tolower((unsigned char)c);
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
  };
  while (std::getline(in, line)) {
    std::string l = low(line);
    if (l.rfind("rateprofile ", 0) == 0) {
      sel = cur = std::atoi(l.c_str() + 12);
      continue;
    }
    if (l.rfind("set ", 0) != 0) continue;
    size_t q = l.find('=');
    if (q == std::string::npos) continue;
    std::string k = low(l.substr(4, q - 4)), v = low(l.substr(q + 1));
    P& p = all[cur];
    if (k == "rateprofile_name") {
      p.name = v == "-" ? "" : v;
      continue;
    }
    if (k == "rates_type") {
      int t = -1;
      for (int i = 0; i < kRatesTypes; i++)
        if (v == low(kRatesTypeName[i])) t = i;
      if (t < 0) return info = "Unknown rates type: " + v.substr(0, 20), false;
      p.r.type = t;
      p.n++;
      continue;
    }
    if (k == "throttle_limit_type") p.scale = v == "scale";
    char* end = nullptr;
    double x = std::strtod(v.c_str(), &end);
    if (end == v.c_str()) continue;
    auto put = [&](float& o, double y) { o = (float)y, p.n++; };
    if (k == "thr_mid") put(p.r.thrMid, x / 100);
    if (k == "thr_expo") put(p.r.thrExpo, x / 100);
    if (k == "throttle_limit_percent") p.end = clampv((float)x / 100, 0.25f, 1.f);
    const char* n[3] = {"roll", "pitch", "yaw"};
    for (int a = 0; a < 3; a++) {
      std::string b = n[a];
      if (k == b + "_rc_rate") put(p.r.rcRate[a], x / 100);
      if (k == b + "_expo") put(p.r.expo[a], x / 100);
      if (k == b + "_srate") put(p.r.super[a], x / 100);
      if (k == b + "_rate_limit") put(p.r.limit[a], x);
    }
  }
  const P* best = all.count(sel) && all[sel].n ? &all[sel] : nullptr;  // the profile the dump leaves selected
  for (auto& [i, p] : all)
    if (!best && p.n) best = &p;
  if (!best) return info = "No Betaflight rate settings found.", false;
  float rc, s;
  ratesLimits(best->r.type, rc, s);
  for (int a = 0; a < 3; a++)
    if (best->r.rcRate[a] < 0.01f || best->r.rcRate[a] > rc || best->r.super[a] < 0 || best->r.super[a] > s ||
        best->r.expo[a] < 0 || best->r.expo[a] > 1 || best->r.limit[a] < 200 || best->r.limit[a] > 1998)
      return info = "A rate value is outside the range Betaflight allows.", false;
  if (best->r.thrMid < 0 || best->r.thrMid > 1 || best->r.thrExpo < 0 || best->r.thrExpo > 1)
    return info = "A throttle value is outside the range Betaflight allows.", false;
  out = best->r;
  if (best->scale) out.thrEnd = best->end;
  info = best->name;
  return true;
}
}  // namespace fpv
