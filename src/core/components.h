#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>
#include "math3.h"
#include "tune.h"
namespace fpv {
struct Motor {
  std::string id, name;
  double kv, statorD, statorH, mass, rDc, rEff, i0, iMax;
  int cellsMin, cellsMax;
  double shaft;
  double jRotor = 0;  // kg m2 with propeller, where a log gave it; 0 = from the masses
  double ripple = 0;  // A lost in motor and ESC at part throttle, times duty x (1 - duty), where a load curve shows it
};
struct Prop {
  std::string id, name;
  double diameter, pitch;
  int blades;
  double mass, ct0, cp0, j0, shaft;
};
struct Battery {
  std::string id, name;
  int cells;
  double mah, c, mass, rCell, vMax;
  V3 dims;
};
struct Esc {
  std::string id, name;
  double ampPerMotor;
  int cellsMin, cellsMax;
  double mass;
  V3 dims;
};
struct Frame {
  std::string id, name;
  double wheelbase, mass, armThick, armWidth;
  V3 body;
  double maxProp, maxStatorD, maxStatorH, maxBattery, minProp;
  double armAngle;
  bool ducted, propsOut;
  V3 batteryPos;
  double cdaX, cdaY, cdaZ;
  double inertiaFactor = 1;  // inertia of the quad against the sum of its parts, where logs show a difference
  bool pusher = false;  // motors hang under the plate, propellers below them
  double ductMass = 0;   // of the rings alone; 0 = 70 % of the frame
  double installed = 0;  // thrust left in flight compared with the test stand; 0 = usual for its kind
  V3 camera;             // lens on the frame; 0 = from the size of the body
  double maxEsc = 1;         // longest side of the flight controller and ESC that has room on it
};
struct Extra {
  std::string name;
  double mass;
  V3 pos, dims;
};
struct QuadConfig {
  std::string preset, name, motor, prop, battery, esc, frame;
  std::vector<Extra> extras;
  double cameraTilt;
  std::vector<std::string> cli;
  struct Tuning {
    std::string name;
    std::vector<std::string> cli;  // on top of the settings above
  };
  std::vector<Tuning> tunes;  // the first one is how it is sold
  int tune = 0;
  double kv = 0;  // motor rewound to this KV; 0 = as sold
  // Colours the pilot chose: frame, canopy or details, motors, propellers, camera, antenna. An index into kPaint, 0 = as
  // sold. Looks only.
  std::array<int, 6> paint{};
  double boardAmps = 0.4;  // flight controller, receiver, camera and video
  double payload = 0;  // extra weight on top at the front (action camera), kg
};

struct Database {
  std::map<std::string, Motor> motors;
  std::map<std::string, Prop> props;
  std::map<std::string, Battery> batteries;
  std::map<std::string, Esc> escs;
  std::map<std::string, Frame> frames;
  std::map<std::string, QuadConfig> quads;
  void load(const std::string& dataDir);  // throws std::runtime_error with the file and entry at fault
};
// Empty result means the combination is allowed. Each message says what is wrong and the limit.
std::vector<std::string> validate(const Database&, const QuadConfig&);

struct QuadParams {
  double mass = 0;
  M3 inertia, inertiaInv;
  V3 com;
  std::array<V3, 4> motorPos;  // relative to the centre of mass; Betaflight order RR, FR, RL, FL
  std::array<double, 4> spin;  // +1 = counter-clockwise seen from above
  double ke, rEff, i0, iMax, jRotor, escAmp;
  double dutyExtra = 0, shaftShare = 1;  // more duty than asked for; share of the no-load current that brakes the shaft
  double rBench;                         // hot motor on a long bench run; rEff is what it has in flight
  double ct0, cp0, j0, propD;
  double inflow = 0.1, bladeGain = 1.7, inducedShare = 0.7;  // see rotorAir()
  double installed = 1;                                      // installed: thrust on the quad compared with the test bench
  int blades;
  int cells;
  double capacityAh, rBatt, vCellMax;
  V3 cda;
  double radius;
  // Strength for the damage model (estimates, see docs/decisions.md): impact energy in joules that breaks a new part.
  double armBreakJ = 1, hullBreakJ = 1, armLossMass = 0, maxThrust = 1;
  Frame frame;
  Battery battery;
  Motor motor;
  Prop prop;
  QuadConfig config;
  Tune tune;
  double motorTimeConstant() const { return jRotor * rEff / (ke * ke); }
};
// Puts part `id` on the quad. Where it clashes with another part (a 4S battery with a 6S motor), motor, propeller or battery
// change with it, as few as possible. False, and nothing changed, when no build with this part fits the drone.
enum class Part { Frame, Motor, Prop, Battery, Esc };
bool fitPart(const Database&, QuadConfig&, Part, const std::string& id);
QuadParams buildQuad(const Database&, const QuadConfig&);  // throws if validate() reports anything
}  // namespace fpv
