// What a pilot has reached: medals, the three missions on the board, contracts, finds, and the colourways and titles they
// open. Only rules and numbers, no drawing. Everything stays on this computer, in the settings file.
#pragma once
#include <array>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "../../third_party/json.hpp"
#include "scene.h"
namespace fpv {
using json = nlohmann::json;
enum Medal { kNoMedal, kBronze, kSilver, kGold, kAce };
const char* medalName(int medal);
// data/medals.json: how hard every course is and what time earns which medal.
struct CourseInfo {
  std::string why;                                    // what makes it hard
  int rank = 999, stars = 0;                          // 1 is the easiest of all; 1 to 5 stars, 0 = not known
  std::map<std::string, std::array<float, 4>> times;  // drone -> ms for bronze, silver, gold, ace
};
class Courses {
 public:
  std::map<std::string, CourseInfo> all;  // "map/course"
  void load(const json&);                 // leaves out what makes no sense
  void know(const std::string& key) { all[key]; }
  const CourseInfo* find(const std::string& key) const;                           // a course flown backwards has its own entry
  float time(const std::string& key, const std::string& drone, int medal) const;  // ms, 0 when there is none
  int medal(const std::string& key, const std::string& drone, float ms) const;
  float score(const std::string& key, const std::string& drone, float ms) const;  // 0 to 4, like medals with fractions
  std::vector<std::string> on(const std::string& map) const;                      // its courses, the easiest first
};
struct Mission {
  enum Kind { Beat, Clean, Row, Fly, Better, Tour, Chain, kKinds };
  int kind = Fly, tier = 0, need = 1, have = 0;
  std::string map, track, drone;        // drone: empty = any
  float ms = 0;                         // Beat, Row and Better: the lap has to be faster
  std::vector<std::string> list, done;  // Tour and Chain: courses in any order
  int xp() const { return tier == 0 ? 100 : tier == 1 ? 200 : 350; }
};
struct LapEvent {
  std::string map, track, drone;  // drone: the stock one that a custom quad was built from
  float ms = 0;
  bool clean = false;  // nothing was touched
  bool fair = true;    // no god mode, no slow motion
};
struct News {
  enum What { Medal, Mission, Step, Level, Unlock, Find, Contract } what;
  std::string top, sub;
  int medal = 0;
};
// Colourways: a paint for each part of the quad, and a trail. Nothing that was ever free is among them.
struct Way {
  enum Need { Missions, Medals, Level, Contract, AllContracts, Treasure };
  const char *id, *name;
  std::array<int, 6> paint;
  int trail;
  Need need;
  int n, medal;
  const char* what;  // contract id
};
const std::vector<Way>& ways();
struct Title {
  const char* name;
  Way::Need need;
  int n, medal;
  const char* what;
};
const std::vector<Title>& titles();
class Progress {
 public:
  using Records = std::map<std::string, float>;  // "map/course/drone" -> ms
  int xp = 0, finished = 0, swaps = 1;
  uint32_t serial = 0;
  std::map<std::string, int> medals;           // like Records: the best medal ever, kept when the record is cleared
  std::vector<fpv::Mission> board;             // easy, medium, hard
  std::map<std::string, int> stage;            // contract -> stages finished
  std::set<std::string> closed;                // contracts finished once
  std::map<std::string, std::set<int>> found;  // map -> golden propellers
  std::map<std::string, int> hidden;           // map -> how many there are (from data/contracts.json)
  int contracts = 0;                           // how many there are
  std::string title;                           // empty: the newest one
  int trail = 0;                               // paint of the own trail, 0 = off
  int level() const { return levelOf(xp); }
  static int levelOf(int xp);
  static int xpFor(int level);  // needed to reach it
  int count(int medal) const;   // medals of at least this kind
  bool owns(Way::Need, int n, int medal, const char* what) const;
  bool owns(const Way& w) const { return owns(w.need, w.n, w.medal, w.what); }
  bool owns(const Title& t) const { return owns(t.need, t.n, t.medal, t.what); }
  bool paintOpen(int paint) const;  // free ones, and those of every colourway that is open
  std::string rank() const;         // the title in use
  // Records from before count at once.
  std::vector<News> sync(const Courses&, const Records&);
  std::vector<News> lap(const Courses&, const Records&, const LapEvent&);
  void broke(bool crash);                                               // the lap was not finished
  void fill(const Courses&, const Records&, const std::string& drone);  // three on the board
  bool swap(int i, const Courses&, const Records&, const std::string& drone);
  std::vector<News> stageDone(const std::string& contract, const std::string& name, int stages);
  std::vector<News> find(const std::string& map, int k);
  static float skill(const Courses&, const Records&);  // 0 to 4
  json save() const;
  void load(const json&);  // never throws; what is damaged starts anew, what is unknown is kept for a newer version

 private:
  json rest_ = json::object();
  fpv::Mission make(int tier, const Courses&, const Records&, const std::string& drone);
  std::vector<News> gain(int more, const std::function<void(std::vector<News>&)>&);
};
}  // namespace fpv
