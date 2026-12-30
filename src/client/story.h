// Contracts: small stories in stages, flown alone. data/contracts.json says what happens where, this file knows the rules.
// The things belong to the story only: they glow and are drawn by the client, nothing can be hit and the map stays as it is.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "../../third_party/json.hpp"
#include "world.h"
namespace fpv {
using json = nlohmann::json;
struct Stage {
  enum Type { Find, Order, Scan, Carry, Escape, Chase, Land, kTypes } type = Find;
  std::string text, hint, item;  // hint: shown when it takes long; item: what is carried
  std::vector<V3> at, to, from;  // to: where things are brought, from: free spots to look from (Scan)
  std::vector<int> seq;          // Order: which one comes first
  bool any = false;              // Order: no sequence, just all of them
  bool memory = false;           // Order: the sequence is shown once instead of told
  bool fragile = false;          // Carry: a hard hit sends it back
  double r = 1.6, secs = 0, hold = 2, below = 0, speed = 9, load = 0;
  // r: near enough; secs: time for the stage once it has begun, 0 = as long as it takes; hold: Scan, Chase, Land;
  // below: highest allowed height above the ground; speed: of the light that is chased; load: share of the quad's weight
  std::string course;  // Chase: along this course of the map
};
struct Contract {
  std::string id, name, why, end;  // why: the story in one line, end: its last line
  std::vector<std::string> maps;   // the first one it was made for, then others where all of it fits as well
  std::vector<Stage> stages;
};
struct Tale {  // the whole file
  std::vector<Contract> contracts;
  std::map<std::string, std::vector<V3>> hidden;  // map -> golden propellers
  void load(const json&);                         // heights above the ground; leaves out what is damaged
  const Contract* find(const std::string& id) const;
};
V3 onGround(const World&, V3 p);  // from a height above the ground to the real one
struct Mark {                     // something to draw
  enum Look { Orb, Crate, Pad, Stone, Lens, Light, Ring } look;
  V3 p;
  Color3 c;
  float strength = 1;  // 0 to 1
  bool seen = false;   // its light shows through walls
  std::string name;
};
struct StoryIn {
  V3 pos, vel, eye, look;   // look: where the camera points, length one
  double dt = 0, jolt = 0;  // jolt: sudden change of speed since the last step, m/s
  bool down = false;        // stands on something
};
struct Cue {
  enum What { Beep, Good, Bad, Load, Unload, Stage, Done } what;
  float strength = 1;
  std::string text;
};
class Story {
 public:
  std::vector<Cue> cues;  // since the caller emptied it
  void start(const Contract&, const World&, int stage);
  void stop() { on_ = false; }
  bool on() const { return on_; }
  const Contract& contract() const { return c_; }
  const Stage& stage() const { return c_.stages[k_]; }
  int at() const { return k_; }
  void step(const StoryIn&, const World&);
  void restart();                                            // the quad was put back or broke: this stage from its beginning
  void setLine(std::vector<V3> l) { line_ = std::move(l); }  // Chase: the way of the light
  bool needsLine() const { return on_ && stage().type == Stage::Chase && line_.size() < 2; }
  bool carrying() const { return on_ && has_ >= 0; }
  double age() const { return age_; }  // seconds in this stage
  int bars() const { return bars_; }   // Find: 0 to 5
  std::string state() const;           // a few letters: how far, what is on board, how long
  std::vector<Mark> marks() const;
  // Where a reset leads: the floor below the place where the last stage ended. False: to the platform of the map.
  bool spot(const World&, V3& p, double& yaw) const;
  static bool spot(const World&, const Contract&, int stage, V3& p, double& yaw);

 private:
  Contract c_;  // with real heights
  bool on_ = false;
  int k_ = 0, next_ = 0, has_ = -1, bars_ = 0, inside_ = -1;
  double age_ = 0, clock_ = 0, beep_ = 0, high_ = 0, way_ = 0, held_ = 0, show_ = 0;
  bool runs_ = false;  // the clock
  V3 light_;
  std::vector<double> seen_;
  std::vector<char> done_;
  std::vector<V3> line_;
  void begin(int stage);
  void fail(const std::string& why);
  void finish();
  bool sees(const World&, V3 from, V3 to) const;
};
}  // namespace fpv
