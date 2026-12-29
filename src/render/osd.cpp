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
  float cell = o.volts / (o.cells > 0 ? o.cells : 1);
  c.push_back({1, 1, "LQ " + f("%.0f", o.lq), o.lq < 70});
  if (o.rtt >= 0) {
    c.push_back({1, 2, "RTT " + f("%.0fMS", o.rtt), o.rtt > 120});
    c.push_back({1, 3, "LOSS " + f("%.0f%%", o.loss), o.loss > 5});
  }
  c.push_back({22, 1, "T " + mmss(o.flightMs, false), false});
  if (o.gates) {
    c.push_back({19, 2, "LAP " + f("%.0f", o.lap + 1.0) + " G" + f("%.0f", o.gate + 1.0) + "/" + f("%.0f", o.gates), false});
    if (o.lapMs >= 0) c.push_back({19, 3, mmss(o.lapMs, true), false});
    if (o.bestMs > 0) c.push_back({19, 4, "B " + mmss(o.bestMs, true), false});
  }
  c.push_back({1, 13, f("%.2fV", cell), cell < 3.5f});
  c.push_back({1, 14, f("%.1fV", o.volts), cell < 3.5f});
  c.push_back({10, 14, f("%.1fA", o.amps), false});
  c.push_back({10, 13, f("%.0fMAH", o.mah), false});
  c.push_back({19, 14, f("THR %.0f%%", o.throttle * 100), false});
  c.push_back({19, 13, f("%.0fKM/H", o.speed * 3.6), false});
  c.push_back({19, 12, f("%.1fM", o.alt), false});
  c.push_back({13, 15, o.mode == 1 ? "ANGL" : o.mode == 2 ? "HOR" : "ACRO", false});
  if (o.crashed)
    c.push_back({9, 11, "CRASHED - RESET", true});
  else if (!o.armed && o.armSwitch)
    c.push_back({6, 11, "THROTTLE DOWN, RE-ARM", true});  // Betaflight refuses to arm with throttle up
  else if (!o.armed)
    c.push_back({11, 11, "DISARMED", true});
  else if (cell < 3.3f)
    c.push_back({10, 11, "LAND NOW", true});
  else if (cell < 3.5f)
    c.push_back({10, 11, "LOW BATTERY", true});
  if (o.edge && !o.crashed) c.push_back({9, 9, "TURN BACK: EDGE", true});
  return c;
}
}  // namespace fpv
