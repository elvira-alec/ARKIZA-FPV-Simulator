#pragma once
#include <string>
#include <vector>
namespace fpv {
struct OsdData {
  float volts, amps, mah, throttle, roll, pitch, alt, speed, rtt, loss, lq, lapMs, bestMs, flightMs;
  int cells, armed, armSwitch, waiting, edge, crashed, mode, lap, gate, gates;
  // Zero means default everywhere below, so older callers need not care.
  float propLoss[4], armLoss[4], hullLoss, fovY, warnCell, stick[4];  // losses 0..1; stick roll, pitch, throttle, yaw
  float noiseT, textSize, area;                                       // text size 0.7 and area 1 when zero
  int fate, upsideDown, imperial, showSticks, hide, noise;
  int style, pointer, horizon, color;                  // style: 0 classic, 1 minimal, 2 racing, 3 everything
  float cpAge, cpSpeed, cpDelta, cpMs, cpTop, lastMs;  // checkpoint line, shown while 0 < cpAge < 2.5 s
  float live;                                          // ms against the lap to beat, right now
  int hasLive;
  int cpLap, cpHasDelta, cpRecord, cpGate;  // hide: OsdHide bits; noise: 0 when damaged, 1 never, 2 always
};
enum OsdHide { kHideHorizon = 1, kHideLaps = 2, kHideLink = 4, kHideDamage = 8, kHideAll = 32 };
// Text blocks grow away from their edge or corner, so they can never run into each other.
enum OsdPlace { kTopLeft, kTopRight, kTopMid, kLowLeft, kLowRight, kLowMid, kMiddle };
struct OsdCell {
  OsdPlace at;
  int line;  // 0 is nearest to the edge
  std::string text;
  bool warn = false, good = false;
  float size = 1;
};
template <class S>
void osdDamage(OsdData& o, const S& s) {  // S: QuadState
  for (int i = 0; i < 4; i++) {
    o.propLoss[i] = float(1 - s.prop[i]);
    o.armLoss[i] = float(1 - s.arm[i]);
  }
  o.hullLoss = float(1 - s.hull);
  o.fate = s.fate;
  o.upsideDown = s.onGround && s.vel.x * s.vel.x + s.vel.y * s.vel.y + s.vel.z * s.vel.z < 0.3 &&
                 1 - 2 * (s.q.x * s.q.x + s.q.y * s.q.y) < -0.2;
}
std::vector<OsdCell> layoutOsd(const OsdData&);
}  // namespace fpv
