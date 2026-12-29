#pragma once
#include "components.h"
#include "fc.h"
#include "world.h"
namespace fpv {
struct QuadState {  // plain data: copied, rewound and sent over the network
  V3 pos, vel;
  Quat q;
  V3 w;                                 // world position/velocity, attitude, body rates (rad/s)
  double motorW[4] = {}, wash[4] = {};  // rotor speed rad/s, prop-wash intensity 0..1
  double usedAh = 0, vPol = 0, vbat = 0, amps = 0;
  V3 gyroLp, acc{0, 0, kG};
  bool crashed = false, onGround = true;
};
struct SimOptions {
  double gyroNoise = 0.006, accNoise = 0.3, gyroLpfHz = 258, washStrength = 1.0;
  bool sensors = true;
  V3 wind;
};
void resetQuad(QuadState&, const QuadParams&, const World&, int slot = 0);
FcIn sensorRead(QuadState&, const V3& prevW, const SimOptions&, uint32_t seed, uint64_t tick, double dt);
void physicsStep(QuadState&, const QuadParams&, const World&, const float motor[4], const SimOptions&, uint32_t seed,
                 uint64_t tick, double dt);
double escDuty(double throttle);  // nonlinear ESC throttle map fitted to a published thrust table
double openCircuitCell(double soc, double vMax);
// Static bench test: hold a throttle at fixed supply voltage. Used by tests and docs.
struct BenchPoint {
  double rpm, thrustG, amps;
};
BenchPoint thrustBench(const QuadParams&, double duty, double volts);

struct Craft {  // one quad with its built-in controller, as both server and client simulate it
  QuadState s;
  BuiltinFc fc;
  FcOut out;
  uint32_t seed = 1;
  V3 prevW;
  // sense() then apply() is one tick; split so several SITL processes can run in parallel.
  FcIn sense(const QuadParams&, const RcInput&, uint32_t rcSeq, const SimOptions&, uint64_t tick);
  void apply(const QuadParams&, const World&, const FcOut&, const SimOptions&, uint64_t tick);
  void step(const QuadParams&, const World&, const RcInput&, uint32_t rcSeq, const SimOptions&, uint64_t tick,
            SitlFc* sitl = nullptr);
};
}  // namespace fpv
