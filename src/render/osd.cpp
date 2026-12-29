#include "osd.h"
#include <cmath>
#include <cstdio>
namespace fpv {
static std::string f(const char* k, double v) {
  char b[32];
  snprintf(b, sizeof b, k, v);
  return b;
}
static std::string mmss(float ms, bool frac) {
  char b[32];
  int t = (int)ms;
  if (frac)
    snprintf(b, sizeof b, "%d:%02d.%02d", t / 60000, t / 1000 % 60, t / 10 % 100);
  else
    snprintf(b, sizeof b, "%02d:%02d", t / 60000, t / 1000 % 60);
  return b;
}
std::vector<OsdCell> layoutOsd(const OsdData& o) {
  std::vector<OsdCell> c;
  if (o.hide & kHideAll) return c;
  const float cell = o.volts / (o.cells > 0 ? o.cells : 1), warn = o.warnCell > 0 ? o.warnCell : 3.5f;
  int used[7] = {};
  auto put = [&](OsdPlace at, const std::string& t, bool w = false, bool good = false) {
    c.push_back({at, used[at]++, t, w, good});
  };
  const int st = o.style;  // 0 classic, 1 minimal, 2 racing, 3 everything
  const char* su = o.imperial ? "%.0fMPH" : "%.0fKM/H";
  const float sf = o.imperial ? 2.23694f : 3.6f;
  // Corners, from the edge inwards.
  if (!(o.hide & kHideLink)) {
    if (st == 3 || (st == 0 && o.lq < 99.5f) || o.lq < 70) put(kTopLeft, "LQ " + f("%.0f", o.lq), o.lq < 70);
    if (o.rtt >= 0 && (st == 0 || st == 3 || o.rtt > 120)) put(kTopLeft, "RTT " + f("%.0fMS", o.rtt), o.rtt > 120);
    if (o.rtt >= 0 && (st == 3 || o.loss > 1)) put(kTopLeft, "LOSS " + f("%.0f%%", o.loss), o.loss > 5);
  }
  put(kTopRight, mmss(o.flightMs, false));
  if (o.gates && !(o.hide & kHideLaps) && st != 1) {
    put(kTopRight, "LAP " + f("%.0f", o.lap + 1.0) + " " + f("%.0f", o.gate + 1.0) + "/" + f("%.0f", o.gates));
    if (o.lastMs > 0 && st >= 2) put(kTopRight, "LAST " + mmss(o.lastMs, true));
    if (o.bestMs > 0) put(kTopRight, "BEST " + mmss(o.bestMs, true));
  }
  if (st != 1) put(kLowLeft, f("%.0fMAH", o.mah));
  if (st == 0 || st == 3) put(kLowLeft, f("%.1fA", o.amps));
  if (st == 0 || st == 3) put(kLowLeft, f("%.1fV", o.volts), cell < warn);
  put(kLowLeft, f("%.2fV", cell), cell < warn);
  if (st == 0 || st == 3) put(kLowRight, f("THR %.0f%%", o.throttle * 100));
  if (st != 1) put(kLowRight, f(su, o.speed * sf));
  if (st == 0 || st == 3) put(kLowRight, f(o.imperial ? "%.0fFT" : "%.0fM", o.alt * (o.imperial ? 3.28084 : 1)));
  if (st == 0 || st == 3) put(kLowMid, o.mode == 1 ? "ANGL" : o.mode == 2 ? "HOR" : "ACRO");
  // Lap timer: green while faster than the lap to beat, red while slower.
  if (o.gates && o.lapMs >= 0 && !(o.hide & kHideLaps)) {
    std::string t = mmss(o.lapMs, true);
    if (o.hasLive) t += f("  %+.1f", o.live / 1000);
    c.push_back({kTopMid, 0, t, o.hasLive && o.live > 0, o.hasLive && o.live <= 0, 1.6f});
    used[kTopMid] = 2;
  }
  // Checkpoint: speed, and time against the best lap.
  if (o.cpAge > 0 && o.cpAge < 2.5f && !(o.hide & kHideLaps)) {
    auto delta = [&] { return f("%+.2f", o.cpDelta / 1000); };
    if (o.cpLap) {
      put(kTopMid, "LAP " + mmss(o.cpMs, true) + (o.cpHasDelta ? " " + delta() : ""), false, o.cpRecord);
      put(kTopMid, (o.cpRecord ? "NEW BEST  TOP " : "TOP ") + f(su, o.cpTop * sf), false, o.cpRecord);
    } else {
      put(kTopMid, (o.cpGate ? "CP " + f("%.0f", o.cpGate) + "  " : "START  ") + f(su, o.cpSpeed * sf));
      if (o.cpHasDelta) put(kTopMid, delta(), o.cpDelta > 0, o.cpDelta <= 0);
    }
  }
  // One message at a time, the most important first. Damage itself is a picture, not a message.
  int off = 0;
  for (int i = 0; i < 4; i++) off += o.armLoss[i] >= 1;
  std::string m;
  if (o.fate == 1)
    m = "DESTROYED - RESET";
  else if (o.fate == 2)
    m = "LOST IN WATER - RESET";
  else if (o.fate == 3)
    m = "OUT OF RANGE - RESET";
  else if (o.crashed || off)
    m = "CRASHED - RESET";
  else if (o.upsideDown)
    m = "UPSIDE DOWN - RESET";
  else if (o.edge)
    m = "TURN BACK";
  else if (!o.armed && o.armSwitch)
    m = "THROTTLE DOWN, RE-ARM";  // Betaflight refuses to arm with throttle up
  else if (!o.armed && !o.waiting)
    m = "DISARMED";
  else if (cell < warn - 0.2f)
    m = "LAND NOW";
  else if (cell < warn)
    m = "LOW BATTERY";
  if (!m.empty()) put(kMiddle, m, true);
  return c;
}
}  // namespace fpv
