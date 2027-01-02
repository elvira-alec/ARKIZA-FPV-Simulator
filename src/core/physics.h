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
  // Damage, 1 = new, 0 = gone. A prop loses whole blades as its value falls.
  double prop[4] = {1, 1, 1, 1}, arm[4] = {1, 1, 1, 1}, hull = 1, phase[4] = {};
  uint16_t still = 0;  // ms on the ground without the motors and hardly moving
  uint8_t fate = 0;  // Fate; anything but kFine also sets crashed
};
enum Fate : uint8_t { kFine, kExploded, kInWater, kOutOfRange };
struct Rules {                   // chosen by the player offline, by server.json online
  double damage = 1;             // 0 = hits break nothing, 1 = realistic
  bool god = false;              // nothing breaks, water and the map edge hold the quad, battery stays full
  double drain = 1;              // battery drain multiplier, 0 = never empties
  double wear = 0;               // 0 = new pack, 1 = worn out: more resistance, less capacity
  bool cold = false;             // winter: more resistance
  bool sag = true;               // voltage drops under load
  double wind = 0, windDir = 0;  // m/s and degrees it blows towards
};
struct SimOptions {
  double gyroNoise = 0.006, accNoise = 0.3, gyroLpfHz = 258, washStrength = 1.0;
  bool sensors = true;
  Rules rules;
};
// Air that a quad has pushed down and flown away from: it keeps moving for a while, and flying back into it shakes the
// quad. One puff every kGap ticks. Where a puff is later follows from its age alone, and its place in the list from the
// tick, so going back and flying the same inputs again gives the same air (NetSession::reconcile).
struct Wake {
  static constexpr int kPuffs = 32, kGap = 80, kYoung = 200, kOld = (kPuffs - 2) * kGap;  // ticks of 1 ms
  struct Puff {
    float x, y, z, dx, dy, dz;  // where it left the quad, and the way it goes
    float speed = 0, radius = 0, across = 0;  // m/s, m, 0 = one jet in line, 1 = laid out sideways by the flight
    uint32_t tick = 0;
  } puff[kPuffs];
  V3 air[4];  // felt by each propeller now, world axes, m/s
  void leave(const QuadState&, const QuadParams&, const V3& wind, double thrust, uint32_t tick);
  void feel(const QuadState&, const QuadParams&, const V3& wind, uint32_t seed, uint32_t tick);
};
// track: starts on the platform of that track, if it has one, otherwise on the one of the map.
void resetQuad(QuadState&, const QuadParams&, const World&, int slot = 0, int track = -1);
FcIn sensorRead(QuadState&, const V3& prevW, const SimOptions&, uint32_t seed, uint64_t tick, double dt);
void physicsStep(QuadState&, const QuadParams&, const World&, const float motor[4], const SimOptions&, uint32_t seed,
                 uint64_t tick, double dt, Wake* wake = nullptr);
// Two quads that touch: both get the push and the damage. Does nothing for a wreck.
bool closeBy(const QuadState&, const QuadParams&, const QuadState&, const QuadParams&, double room);
bool collide(QuadState&, const QuadParams&, QuadState&, const QuadParams&, const Rules&, double dt);
int bladesLost(double prop, int blades);
double propGrip(double prop, int blades);       // share of thrust and drag left
double propImbalance(double prop, int blades);  // unbalanced blade weights, 0 = balanced
bool canFly(const QuadState&, const QuadParams&);
double escDuty(const QuadParams& p, double throttle);  // duty of a motor output of 0 to 1
double openCircuitCell(double soc, double vMax);
double openCircuitCell(double soc, const QuadParams& p);
// Static bench test: hold a throttle at fixed supply voltage. Used by tests and docs.
struct BenchPoint {
  double rpm, thrustG, amps;
};
BenchPoint thrustBench(const QuadParams&, double duty, double volts);

struct Craft {  // one quad with its built-in controller, as both server and client simulate it
  QuadState s;
  Wake wake;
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
double hoverThrottle(const QuadParams&);  // stick position that holds the quad in still air
}  // namespace fpv
