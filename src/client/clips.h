// The last two minutes of the flight, kept as positions and movements instead of pictures. A clip is drawn again when it
// is watched, with whatever graphics, camera and speed is wanted then. 64 bytes for each of at most 60 moments a second.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "../../third_party/json.hpp"
#include "physics.h"
#include "world.h"
namespace fpv {
using json = nlohmann::json;
struct ClipShot {  // one moment, the same in memory and in the file
  uint32_t t;      // 1/100 ms
  float pos[3];
  int16_t q[4];
  uint16_t rotor[4];                // rad/s
  uint16_t volts, amps, mah;        // mV, 1/100 A, mAh
  uint8_t prop[4], arm[4], hull;    // 255: whole
  uint8_t fate, flags, mode;
  int8_t stick[4];                  // roll, pitch, throttle, yaw
  uint8_t gate, gates, laps, others;  // others: how many other drones belong to this moment
  int32_t lapMs;                    // -1: no lap
  enum Flag : uint8_t { kCut = 1, kCrashed = 2, kArmed = 4, kGround = 8 };  // kCut: put back somewhere else
};
static_assert(sizeof(ClipShot) == 64);
struct ClipOther {
  float pos[3];
  int16_t q[4];
  uint16_t rotor;  // the mean of the four
  uint8_t flags, blades, pilot, spare[3];
};
static_assert(sizeof(ClipOther) == 28);
struct ClipPilot {
  std::string name, build;  // build: what the server said about the drone
  int colour = 0;
};
struct ClipView {  // what is put in for every picture
  QuadState s;
  float stick[4] = {};
  int mode = 0, gate = 0, gates = 0, laps = 0;
  double lapMs = -1;
  bool armed = false;
  struct Other {
    int pilot;
    V3 pos;
    Quat q;
    double rotor;
    uint8_t flags, blades;
  };
  std::vector<Other> others;
};
struct Clip {
  std::string map, quad;  // quad: its parts and colours as JSON
  double tilt = 25;
  int64_t when = 0;  // seconds since 1970
  std::vector<ClipPilot> pilots;
  std::vector<ClipShot> shots;
  std::vector<ClipOther> others;  // those of each moment one after the other
  double seconds() const { return shots.size() < 2 ? 0 : (shots.back().t - shots[0].t) * 1e-5; }
  void at(double sec, ClipView&) const;
  bool cutBetween(double a, double b) const;  // from a to b the drone was put back somewhere
  void save(const std::string& path) const;   // both throw when it does not work
  static Clip load(const std::string& path, bool headOnly = false);
  double length = 0;  // seconds as written in the head, for the list
  void index();       // after shots and others were filled

 private:
  std::vector<uint32_t> first_;  // where the others of a moment begin
  size_t find(uint32_t t) const;
};
class ClipRecorder {
 public:
  static constexpr int kHz = 60, kSeconds = 120, kMost = kHz * kSeconds, kOthers = 9;
  // Called for every picture. What does not fit to what is there already, another map or drone, starts afresh.
  void scene(const std::string& map, const std::string& quad, double tilt);
  bool due(double dt) {  // dt: time in the simulation. True when add() should follow.
    clock_ += dt;
    return dt > 0 && clock_ >= next_;
  }
  void add(const ClipView&, bool cut);
  int pilot(int id, const std::string& name, const std::string& build, int colour);  // the number for ClipView::Other
  double seconds() const;
  Clip last(double seconds, int64_t when) const;
  void clear();

 private:
  std::string map_, quad_;
  double tilt_ = 25, clock_ = 0, next_ = 0;
  std::vector<ClipShot> ring_;
  std::vector<ClipOther> others_;  // kOthers for each moment, only there after somebody else flew
  size_t head_ = 0, n_ = 0;
  std::vector<ClipPilot> pilots_;
  std::map<int, int> slot_;
};
// Cameras along the way, as if somebody had put them up next to it.
struct ClipCams {
  struct Cam {
    double from;
    V3 pos;
  };
  std::vector<Cam> cams;
  void place(const Clip&, const World&, double radius);
  V3 at(double sec) const;
};
}  // namespace fpv
