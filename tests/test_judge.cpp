// The referee of the server: whatever a pilot flies honestly has to pass, on every map and with every quad, and what no
// quad could have done must not.
#include <cstdio>
#include <filesystem>
#include <map>
#include <random>
#include <thread>
#include "config.h"
#include "judge.h"
using namespace fpv;
static std::atomic<int> n{0}, bad{0};
#define CHECK(x)                                                        \
  do {                                                                  \
    n++;                                                                \
    if (!(x)) bad++, printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); \
  } while (0)
static FlightSample sent(const FlightSample& s) {  // as the network rounds it
  FlightPacket a, b;
  a.samples = {s};
  if (!decode(encode(a), b)) return s;
  return b.samples[0];
}
struct Pilot {  // flies about, sometimes gently, sometimes flat out into whatever is there
  Craft c;
  uint8_t epoch = 1;
  std::mt19937 rng;
  RcInput r;
  uint32_t until = 0, born = 0, broken = 0;
  int style = 0;
  Pilot(const World& w, const QuadParams& p, unsigned seed) : rng(seed) { reset(w, p, 1000); }
  double u(double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); }
  void reset(const World& w, const QuadParams& p, uint32_t t) {
    c = Craft{};
    c.seed = 5;
    c.fc.sawDisarm = true;
    resetQuad(c.s, p, w, int(u(0, 9.9)), int(u(-1, (double)w.tracks.size() - 0.01)));
    epoch++, born = until = t, broken = 0;
    style = int(u(0, 3));
  }
  void step(const World& w, const QuadParams& p, const SimOptions& o, uint32_t t) {
    if (c.s.crashed && !broken) broken = t;
    if ((broken && t > broken + 1500) || t > born + 25000) reset(w, p, t);
    if (t >= until) {
      until = t + uint32_t(u(100, 900));
      r.mode = style == 0 ? 1 : 0;
      const double k = style == 2 ? 1 : 0.35;
      r.roll = (float)u(-k, k), r.pitch = (float)u(-k, k), r.yaw = (float)u(-k, k);
      r.throttle = (float)(style == 2 ? u(0, 1) : u(0.1, 0.6));
    }
    RcInput x = r;
    x.arm = t > born + 60;
    if (!c.out.armed || t < born + 100) x.throttle = 0;
    c.step(p, w, x, t / kBlock, o, t);
  }
};
int main(int argc, char** argv) {
  const std::string data = argc > 1 ? argv[1] : "data";
  const int secs = argc > 2 ? std::stoi(argv[2]) : 60;
  Database db;
  db.load(data);
  std::vector<std::string> maps, quads;
  for (auto& f : std::filesystem::directory_iterator(data + "/maps"))
    if (f.path().extension() == ".json") maps.push_back(f.path().string());
  for (auto& [k, q] : db.quads) quads.push_back(k);
  std::sort(maps.begin(), maps.end());
  std::map<std::string, std::pair<QuadParams, double>> all;
  for (auto& q : quads) {
    auto& a = all[q];
    a.first = buildQuad(db, db.quads.at(q)), a.second = topSpeed(a.first);
    CHECK(a.second > 12 && a.second < 120);
    printf("%s %.0f km/h  ", q.c_str(), a.second * 3.6);
  }
  puts("");
  std::atomic<size_t> next{0};
  std::atomic<long> flown{0}, unfit{0};
  std::mutex mu;
  auto work = [&] {
    for (size_t i; (i = next++) < maps.size();) {
      World w;
      try {
        w = World::load(maps[i]);
      } catch (std::exception&) { continue; }
      for (int k = 0; k < 4; k++) {
        const std::string& name = quads[(i * 4 + k) % quads.size()];
        const auto& [p, top] = all.at(name);
        SimOptions o;
        o.rules.wind = k == 3 ? 6 : 0, o.rules.god = k == 2;
        Judge j;
        j.fit(top);
        Pilot me(w, p, unsigned(i * 100 + k + secs));
        std::map<std::string, int> said;
        double worst = 0;
        for (uint32_t t = 1001; t < 1000 + uint32_t(secs) * 1000 / 4; t++) {
          me.step(w, p, o, t);
          if (t % kSampleTicks) continue;
          FlightSample s = sampleOf(me.c, p, t);
          s.epoch = me.epoch;
          s = sent(s);
          if (const char* e = j.look(w, p, o.rules, s, t + 50)) said[e]++, j.restart(), me.reset(w, p, t);
          worst = std::max(worst, j.share);
          flown++;
        }
        n++;
        std::lock_guard<std::mutex> l(mu);
        if (worst > 12 / 64.0) unfit++, printf("note %s %s: %.0f %% did not fit the motors\n", maps[i].c_str(), name.c_str(), worst * 100);
        for (auto& [e, c] : said) bad++, printf("FAIL %s %s: %s, %d times\n", maps[i].c_str(), name.c_str(), e.c_str(), c);
      }
    }
  };
  std::vector<std::thread> ts;
  for (unsigned i = 0; i < std::max(1u, std::thread::hardware_concurrency()); i++) ts.emplace_back(work);
  for (auto& t : ts) t.join();
  printf("%ld honest samples on %zu maps, %ld flights with doubtful motors\n", flown.load(), maps.size(), unfit.load());

  // Cheats, on top of an honest flight. ms: how long until it was noticed, -1 = never.
  const World w = World::load(data + "/maps/race.json");
  const auto& [p, top] = all.at("freestyle5");
  auto cheat = [&](const char* what, auto twist, double clockSpeed, bool lapOnly) {
    Judge j;
    j.fit(top);
    Craft c;
    c.fc.sawDisarm = true;
    resetQuad(c.s, p, w);
    std::string said;
    int at = -1;
    SimOptions o;
    for (uint32_t t = 1; t < 30000 && at < 0; t++) {
      RcInput r;
      r.arm = t > 60, r.mode = 1;
      r.throttle = c.out.armed && t > 200 ? (float)clampv(0.2 + 0.05 * (w.spawn.z + 25 - c.s.pos.z) - 0.06 * c.s.vel.z, 0.0, 0.6) : 0;
      r.roll = 0.4f * std::sin(t * 0.002f), r.pitch = 0.4f * std::cos(t * 0.0017f);
      c.step(p, w, r, t / kBlock, o, t);
      if (t % kSampleTicks) continue;
      FlightSample s = sampleOf(c, p, t);
      s.epoch = 1;
      if (t > 5000) twist(s, (t - 5000) * 1e-3);
      if (const char* e = j.look(w, p, o.rules, sent(s), t / clockSpeed)) said = e, at = (int)t - 5000;
    }
    const bool lap = j.lapCounts(6000, 29000);
    printf("cheat %-26s %s\n", what, at >= 0 ? (said + ", after " + std::to_string(at) + " ms").c_str() : lap ? "not noticed" : "lap does not count");
    CHECK(lapOnly ? at < 0 && !lap : at >= 0 || (std::string(what) == "none" && lap));
  };
  auto none = [](FlightSample&, double) {};
  cheat("none", none, 1, false);
  cheat("clock 10 % fast", none, 1.1, false);
  cheat("clock 10 % slow", none, 0.9, true);
  cheat("teleport 3 m", [](FlightSample& s, double) { s.pos.x += 3; }, 1, false);
  cheat("twice as fast", [](FlightSample& s, double t) { s.pos += s.vel * t, s.vel = s.vel * 2; }, 1, false);
  cheat("speeds up by itself", [](FlightSample& s, double t) { s.vel.x += 15 * t, s.pos.x += 7.5 * t * t; }, 1, false);
  cheat("glides without motors", [](FlightSample& s, double t) { s.vel = {8, 0, 0}, s.pos = {8 * t, 0, 60}, s.rpm[0] = s.rpm[1] = s.rpm[2] = s.rpm[3] = 0; }, 1, false);
  cheat("motors too fast", [](FlightSample& s, double) { s.rpm[0] = 20000; }, 1, false);
  {  // through every wall that stands on the map
    int walls = 0, seen = 0;
    for (auto& s : w.solids) {
      const V3 m = (s.lo + s.hi) * 0.5, z = s.hi - s.lo;
      const int thin = z.x < z.y ? 0 : 1;
      if (z[thin] > 0.5 || z[1 - thin] < 1 || z.z < 1 || m.z < w.ground(m.x, m.y) + 0.3) continue;
      V3 d;
      d[thin] = z[thin] / 2 + 0.1;
      V3 nn;
      double dep;
      if (w.contact(m - d, 0.03, nn, dep) || w.contact(m + d, 0.03, nn, dep) || !w.contact(m, 0.001, nn, dep)) continue;
      Judge j;
      FlightSample a;
      j.fit(1000);
      resetQuad(*std::make_unique<QuadState>(), p, w);
      QuadState q;
      resetQuad(q, p, w);
      a.pos = q.pos, a.tick = 16, a.epoch = 1;
      j.look(w, p, {}, a, 16);
      a.pos = m - d, a.tick = 32, a.vel = d * (2 / 0.016);
      j.hold(a);
      a.tick = 48;
      j.look(w, p, {}, a, 48);
      a.pos = m + d, a.tick = 64;
      const char* e = j.look(w, p, {}, a, 64);
      walls++, seen += e && std::string(e) == "flew through a wall";
    }
    printf("walls: %d of %d noticed\n", seen, walls);
    CHECK(walls > 0 && seen == walls);
  }
  printf("%d checks, %d failures\n", n.load(), bad.load());
  return bad ? 1 : 0;
}
