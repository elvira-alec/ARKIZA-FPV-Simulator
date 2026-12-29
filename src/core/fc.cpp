// Betaflight 4.5 rate/PID/mixer algorithm at default tune. Follows Betaflight's
// fc/rc.c, flight/pid.c and flight/mixer.c (GPL-3.0). Differences: docs/decisions.md.
#include "fc.h"
namespace fpv {
static float cf(float v, float a, float b) { return clampv(v, a, b); }
float betaflightRate(const Rates& r, int ax, float c) {
  float a = std::fabs(c);
  if (r.expo[ax] > 0) c = c * a * a * a * r.expo[ax] + c * (1 - r.expo[ax]);
  float rc = r.rcRate[ax];
  if (rc > 2) rc += 14.54f * (rc - 2);
  float v = 200 * rc * c;
  if (r.super[ax] > 0) v /= cf(1 - a * r.super[ax], 0.01f, 1.0f);
  return cf(v, -1998, 1998);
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

void trueTilt(Quat q, float ang[2]) {  // Betaflight convention: roll right and nose down are positive
  V3 u = q.inv({0, 0, 1});
  ang[0] = float(std::atan2(u.y, u.z) * 180 / kPi);
  ang[1] = float(std::atan2(-u.x, std::sqrt(u.y * u.y + u.z * u.z)) * 180 / kPi);
}

FcOut BuiltinFc::step(const FcIn& in, double dtD) {
  const int N = 4;
  const float dt = float(dtD / N), rx = 250, R2D = 180 / (float)kPi;
  static const float Kp[3] = {45, 47, 45}, Ki[3] = {80, 84, 80}, Kd[3] = {40, 46, 0}, Kf[3] = {120, 125, 120},
                     Dmin[3] = {30, 34, 0};
  FcOut o;
  bool wantArm = in.rc.arm && in.rc.throttle < 0.02f;
  if (!in.rc.arm) {
    armed = false;
    sawDisarm = true;
  } else if (!armed && wantArm && sawDisarm) {
    armed = true;
    for (float& i : I) i = 0;
  }
  float cmd[3] = {in.rc.roll, in.rc.pitch, -in.rc.yaw}, maxR[3];
  for (int a = 0; a < 3; a++) maxR[a] = betaflightRate(rates, a, 1);
  if (in.rcSeq != seq) {  // new RC frame: update setpoint and feedforward
    seq = in.rcSeq;
    rcThr = in.rc.throttle;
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
      speed = ffSpeed[a] + 0.75f * (speed - ffSpeed[a]);
      float acc = (speed - ffSpeed[a]) * rate * 0.01f;
      ffSpeed[a] = speed;
      acc = ffAcc[a] + 0.75f * (acc - ffAcc[a]);
      ffAcc[a] = acc * zero;
      float f = (speed + acc * 1.5f * jit * zero) * jit;
      if (a < 2 && f * raw[a] > 0) {
        float lim = (maxR[a] - std::fabs(raw[a])) * 90;
        f = lim > 0 ? cf(f, -lim, lim) : 0;
      }
      ff[a] = f;
    }
  }
  const float kSm = gain(93 * 1.961459f, dt), kThr = gain(93 * 1.961459f, dt);
  float ang[2];
  trueTilt(in.att, ang);
  for (int a = 0; a < 2; a++) {
    ang[a] += attErr[a];
    o.attErr[a] = attErr[a];
  }
  for (int k = 0; k < N; k++) {
    float t = k * dt, throttle = pt3(thr, rcThr, kThr);
    float curve = throttle * (1 - throttle) * 0.5f + throttle;
    float kg1 = gain(250 + 250 * curve, dt), kg2 = gain(500, dt), kd1 = gain(75 + 75 * curve, dt), kd2 = gain(150, dt);
    float inv = 1 - throttle, td = std::fabs(throttle - agPrev) / dt * inv * inv;
    if (throttle > agPrev) td *= inv * 0.5f;
    agPrev = throttle;
    float agD = pt2(ag, td, gain(5 * 1.553774f, dt)) * 80;
    float tpa = 1 - 0.65f / 0.65f * std::max(throttle - 0.35f, 0.0f);
    float dynCi = cf((1 - mixRange) * (1 / 0.15f), 0, 1), sum[3];
    for (int a = 0; a < 3; a++) {
      float g = float(in.gyro[a] + in.gyroDot[a] * t) * R2D;
      g = pt1(g2[a], pt1(g1[a], g, kg1), kg2);
      float dg = pt1(d2[a], pt1(d1[a], g, kd1), kd2), sp = pt3(pt[a], raw[a], kSm), f = pt3(ffLp[a], ff[a], kSm);
      if (a < 2 && in.rc.mode) {
        float target = 60 * sp / maxR[a], rate = (target - ang[a]) * 5 + pt3(angFf[a], 60 * f * 0.5f / maxR[a],
                                                                             gain(1000 / (2 * (float)kPi * 80) * 1.961459f, dt));
        // Yaw is commanded about the vertical, so part of it appears on the tilted roll and pitch axes.
        rate += yawSp * std::sin(angT[1 - a] * (float)kPi / 180) * (a == 0 ? -1 : 1);
        rate = pt3(angF[a], rate, gain(50 * 1.961459f, dt));
        angT[a] = target;
        if (in.rc.mode == 1) {
          sp = rate;
          f = 0;
        } else {
          float s = cf(1 - std::max(std::fabs(cmd[0]), std::fabs(cmd[1])), 0, 1) *
                    cf((135 - std::max(std::fabs(ang[0]), std::fabs(ang[1]))) / 135, 0, 1);
          sp = sp * (1 - s) + rate * s;
        }
      }
      if (a == 2 && in.rc.mode == 1) {
        yawSp = sp;
        sp *= std::cos(std::max(std::fabs(angT[0]), std::fabs(angT[1])) * (float)kPi / 180);
      }
      float err = sp - g, iErr = err, lp = pt1(relax[a], sp, gain(15, dt));
      if (a < 2) iErr *= std::max(0.0f, 1 - std::fabs(sp - lp) / (in.rc.mode == 1 ? 8.0f : 40.0f));
      float P = 0.032029f * Kp[a] * err;
      if (a == 2) P = pt1(yawP, P, gain(100, dt));
      I[a] = cf(I[a] + (0.244381f * Ki[a] + (a < 2 ? agD * 0.34f : 0)) * dynCi * dt * iErr, -400, 400);
      float D = 0;
      if (Kd[a] > 0) {
        float delta = -(dg - prevD[a]) / dt, pct = Dmin[a] / Kd[a];
        float gf = std::fabs(pt2(dr[a], delta, gain(85 * 1.553774f, dt))) * (0.00008f * 37 / 35),
              sf = std::fabs(f) * (0.00008f * 37 * 0.2f / 35);
        float m = std::min(pt2(dl[a], pct + (1 - pct) * std::max(gf, sf), gain(35 * 1.553774f, dt)), 1.0f);
        D = 0.000529f * Kd[a] * delta * m * tpa;
      }
      prevD[a] = dg;
      if (a < 2) P *= 1 + agD / std::max(std::fabs(sp) / 50, 1.0f) * 0.0034f;
      sum[a] = P + I[a] + D + 0.013754f * Kf[a] * 0.01f * f;
    }
    float hp = throttle - pt1(boost, throttle, gain(15, dt));
    throttle = cf(throttle + 0.5f * hp, 0, 1);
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
    for (int m = 0; m < 4; m++) o.motor[m] = armed ? cf(0.055f + 0.945f * (mix[m] * n + throttle), 0.055f, 1) : 0;
    if (!armed)
      for (float& i : I) i = 0;
  }
  o.armed = armed;
  for (int a = 0; a < 3; a++) o.iterm[a] = I[a];
  return o;
}
std::vector<std::string> ratesToCli(const Rates& r) {
  std::vector<std::string> v{"set rates_type = BETAFLIGHT"};
  const char* n[3] = {"roll", "pitch", "yaw"};
  for (int a = 0; a < 3; a++) {
    v.push_back(std::string("set ") + n[a] + "_rc_rate = " + std::to_string((int)std::lround(r.rcRate[a] * 100)));
    v.push_back(std::string("set ") + n[a] + "_srate = " + std::to_string((int)std::lround(r.super[a] * 100)));
    v.push_back(std::string("set ") + n[a] + "_expo = " + std::to_string((int)std::lround(r.expo[a] * 100)));
    v.push_back(std::string("set ") + n[a] + "_rate_limit = 1998");
  }
  return v;
}
}  // namespace fpv
