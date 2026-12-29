#pragma once
#include <string>
#include <vector>
namespace fpv {
struct OsdData {
  float volts, amps, mah, throttle, roll, pitch, alt, speed, rtt, loss, lq, lapMs, bestMs, flightMs;
  int cells, armed, armSwitch, edge, crashed, mode, lap, gate, gates;
};
// 30x16 character grid, like a Betaflight analogue OSD.
struct OsdCell {
  int col, row;
  std::string text;
  bool warn;
};
std::vector<OsdCell> layoutOsd(const OsdData&);
}  // namespace fpv
