// Medals, missions, colourways and what is saved of them. Then every contract: each place lies in free air, a line leads
// there from the place before, and a point that follows these lines finishes the whole story by its own rules.
#include <cmath>
#include <cstdio>
#include <fstream>
#include <mutex>
#include <thread>
#include "missions.h"
#include "physics.h"
#include "route.h"
#include "story.h"
#include "trial.h"
using namespace fpv;
static int checks = 0, fails = 0;
static std::mutex mu;
static void check(bool ok, const std::string& what) {
  std::lock_guard<std::mutex> l(mu);
  checks++;
  if (!ok) fails++, printf("FAIL %s\n", what.c_str());
}
#define CHECK(x) check(x, "line " + std::to_string(__LINE__) + ": " #x)
static json someMedals() {
  json j = {{"version", 1}, {"tracks", json::object()}};
  int rank = 0;
  for (const char* m : {"race", "park", "bando"})
    for (const char* t : {"round", "keep", "ruin", "cross"}) {
      const double b = 60 + 4 * rank;
      j["tracks"][std::string(m) + "/" + t] = {
          {"rank", rank + 1},
          {"stars", 1 + rank / 3},
          {"score", 0.1},
          {"why", "x"},
          {"times", {{"air75", {b * 1.4, b * 1.2, b, b * .85}}, {"freestyle5", {b, b * .85, b * .7, b * .6}}}}};
      rank++;
    }
  return j;
}
static bool has(const std::vector<News>& v, int what) {
  for (auto& n : v)
    if (n.what == what) return true;
  return false;
}
static void rules() {
  Courses c;
  c.load(someMedals());
  CHECK(c.all.size() == 12 && c.on("race").size() == 4 && c.on("race")[0] == "round");
  CHECK(c.time("race/round", "freestyle5", kGold) == 42000 && c.time("race/round", "nobody", kGold) == 0);
  CHECK(c.medal("race/round", "freestyle5", 60000) == kBronze && c.medal("race/round", "freestyle5", 60001) == kNoMedal);
  CHECK(c.medal("race/round", "freestyle5", 1) == kAce && c.medal("race/round", "freestyle5", 0) == kNoMedal);
  CHECK(c.time("race/round-r", "freestyle5", kGold) == 44100);  // borrowed from the other way round
  CHECK(std::fabs(c.score("race/round", "freestyle5", 51000) - 2) < 1e-3 && c.score("race/round", "freestyle5", 99000) == 0);
  {  // damaged times are left out, the rest stays
    json j = someMedals();
    j["tracks"]["race/round"]["times"]["air75"] = {5, 6, 7, 8};
    j["tracks"]["race/keep"] = 7;
    j["tracks"]["nonsense"] = {{"rank", 1}};
    j["tracks"]["race/ruin"]["times"]["air75"] = {"a", 1, 2, 3};
    Courses d;
    d.load(j), d.load(json::array()), d.load("x");
    CHECK(d.all.size() == 11 && d.time("race/round", "air75", 1) == 0 && d.time("race/round", "freestyle5", 1) == 60000);
  }
  Progress p;
  Progress::Records r{{"race/round/freestyle5", 50000}};
  auto n = p.sync(c, r);  // a lap from before
  CHECK(p.medals["race/round/freestyle5"] == kSilver && p.xp == 100 && has(n, News::Medal) && p.sync(c, r).empty());
  r.clear();
  CHECK(p.sync(c, r).empty() && p.count(kSilver) == 1);  // clearing the records takes no medal away
  // The board: three missions of three kinds, one of each weight.
  Progress q;
  q.fill(c, {}, "freestyle5");
  CHECK(q.board.size() == 3 && q.board[0].tier == 0 && q.board[2].tier == 2);
  // Nothing counts in god mode or slow motion.
  auto fly = [&](Progress& w, const std::string& m, const std::string& t, const std::string& d, float ms, bool clean, bool fair) {
    LapEvent e;
    e.map = m, e.track = t, e.drone = d, e.ms = ms, e.clean = clean, e.fair = fair;
    return w.lap(c, {}, e);
  };
  Mission beat;
  beat.kind = Mission::Beat, beat.map = "race", beat.track = "round", beat.drone = "freestyle5", beat.ms = 55000;
  q.board[0] = beat;
  CHECK(fly(q, "race", "round", "freestyle5", 40000, true, false).empty() && q.xp == 0 && q.finished == 0 && q.medals.empty());
  CHECK(!has(fly(q, "race", "round", "air75", 40000, true, true), News::Mission) && q.finished == 0);  // another drone
  CHECK(!has(fly(q, "race", "round", "freestyle5", 55010, true, true), News::Mission));
  auto won = fly(q, "race", "round", "freestyle5", 54990, true, true);
  CHECK(has(won, News::Mission) && has(won, News::Unlock) && q.finished == 1 && q.swaps == 2 && q.board.size() == 3);
  CHECK(q.owns(ways()[0]) && !q.owns(ways()[1]) && q.paintOpen(ways()[0].paint[0]) && !q.paintOpen(32));
  for (int k = 0; k < kFreePaints; k++) CHECK(Progress().paintOpen(k));  // what was free stays free
  // Laps in a row, clean laps, a tour, a chain.
  Mission row = beat;
  row.kind = Mission::Row, row.need = 3, row.tier = 1;
  auto set = [&](const Mission& m) {
    for (auto& b : q.board)
      if (b.tier == m.tier) b = m;
  };
  auto now = [&](int tier) -> Mission& {
    for (auto& b : q.board)
      if (b.tier == tier) return b;
    return q.board[0];
  };
  set(row);
  fly(q, "race", "round", "freestyle5", 54000, true, true), fly(q, "race", "round", "freestyle5", 54000, true, true);
  CHECK(now(1).have == 2);
  fly(q, "race", "round", "freestyle5", 56000, true, true);
  CHECK(now(1).have == 0);
  fly(q, "race", "round", "freestyle5", 54000, true, true), q.broke(false);
  CHECK(now(1).have == 0);
  for (int i = 0; i < 2; i++) fly(q, "race", "round", "freestyle5", 54000, true, true);
  CHECK(now(1).have == 2 && has(fly(q, "race", "round", "freestyle5", 54000, true, true), News::Mission));
  Mission clean;
  clean.kind = Mission::Clean, clean.map = "park", clean.track = "keep", clean.tier = 0;
  set(clean);
  CHECK(!has(fly(q, "park", "keep", "air75", 90000, false, true), News::Mission));
  CHECK(has(fly(q, "park", "keep", "air75", 90000, true, true), News::Mission));
  Mission chain;
  chain.kind = Mission::Chain, chain.map = "bando", chain.list = {"round", "keep", "ruin"}, chain.need = 3, chain.tier = 2;
  set(chain);
  fly(q, "bando", "keep", "air75", 99000, false, true), q.broke(false), fly(q, "bando", "keep", "air75", 99000, false, true);
  CHECK(now(2).have == 1);
  q.broke(true);
  CHECK(now(2).have == 0);
  fly(q, "bando", "keep", "air75", 99000, false, true), fly(q, "bando", "round", "air75", 99000, false, true);
  CHECK(has(fly(q, "bando", "ruin", "air75", 99000, false, true), News::Mission));
  // Swapping costs one, and there is a new one for every finished mission.
  Progress s;
  s.fill(c, {}, "air75");
  CHECK(s.swaps == 1 && s.swap(0, c, {}, "air75") && s.swaps == 0 && !s.swap(0, c, {}, "air75") && s.board.size() == 3);
  // Every mission can be done, whoever flies: known course, sensible time, never worse than the pilot's own record.
  for (float level : {0.f, 1.f, 2.5f, 3.9f}) {
    Progress::Records mine;
    if (level > 0)
      for (auto& [k, i] : c.all)
        for (auto& [d, t] : i.times) mine[k + "/" + d] = t[std::min(3, (int)level)] + 500;
    Progress g;
    int kinds[Mission::kKinds] = {};
    for (int i = 0; i < 300; i++) {
      g.board.clear(), g.fill(c, mine, "freestyle5");
      for (auto& m : g.board) {
        kinds[m.kind]++;
        bool ok = m.need > 0 && m.have == 0;
        if (m.list.empty())
          ok = ok && c.all.count(m.map + "/" + m.track);
        else
          for (auto& t : m.list) ok = ok && c.all.count(m.map + "/" + t);
        if (m.kind == Mission::Beat || m.kind == Mission::Row) {
          const std::string k = m.map + "/" + m.track;
          ok = ok && m.ms >= c.time(k, m.drone, kAce) * 0.93f && m.ms <= c.time(k, m.drone, kBronze) * 1.6f;
          if (mine.count(k + "/" + m.drone)) ok = ok && m.ms <= mine[k + "/" + m.drone] * 1.05f + 100;
        }
        if (m.kind == Mission::Better) ok = ok && m.ms < mine[m.map + "/" + m.track + "/" + m.drone];
        CHECK(ok);
      }
      CHECK(g.board[0].kind != g.board[1].kind || level > 3);
    }
    printf("missions for a pilot of level %.1f:", level);
    for (int k : kinds) printf(" %d", k);
    puts("");
    CHECK(kinds[Mission::Beat] > 50 && kinds[Mission::Clean] > 20 && kinds[Mission::Tour] > 20 && kinds[Mission::Chain] > 20);
  }
  Progress none;  // no list of courses: nothing breaks
  none.fill(Courses(), {}, "air75");
  CHECK(none.board.empty() && !none.swap(0, Courses(), {}, "air75"));
  // Contracts and finds.
  Progress t;
  t.hidden = {{"race", 2}, {"park", 1}}, t.contracts = 1;
  for (int i = 0; i < 2; i++) CHECK(!has(t.stageDone("night", "Night Shift", 3), News::Contract));
  CHECK(t.stage["night"] == 2 && !t.paintOpen(31));
  auto end = t.stageDone("night", "Night Shift", 3);
  CHECK(has(end, News::Contract) && has(end, News::Unlock) && t.closed.count("night") && !t.stage.count("night") &&
        t.paintOpen(31));
  const int before = t.xp;
  for (int i = 0; i < 3; i++) t.stageDone("night", "Night Shift", 3);
  CHECK(t.xp == before);  // again for fun
  CHECK(has(t.find("race", 0), News::Find) && t.find("race", 0).empty() && !t.owns(ways()[14]));
  CHECK(has(t.find("race", 1), News::Unlock) && t.owns(ways()[14]) && !t.owns(ways()[15]));
  t.find("park", 0);
  CHECK(t.owns(ways()[15]));
  // Every colourway can be reached, has its own name, and uses paints that exist.
  std::set<std::string> ids;
  for (auto& w : ways()) {
    ids.insert(w.id), ids.insert(w.name);
    for (int k : w.paint) CHECK(k > 0 && k < kPaints);
  }
  CHECK(ids.size() == 2 * ways().size() && ways().size() == 16 && kPaints <= 64);
  CHECK(Progress::levelOf(0) == 1 && Progress::levelOf(299) == 1 && Progress::levelOf(300) == 2 && Progress::levelOf(700) == 3);
  // --- saving
  t.fill(c, {}, "air75"), t.title = "Night Watchman", t.trail = 31;
  json j = json::parse(t.save().dump());
  Progress u;
  u.load(j);
  CHECK(u.save() == t.save() && u.xp == t.xp && u.board.size() == 3 && u.closed == t.closed && u.found == t.found);
  j["from_a_newer_version"] = {1, 2};
  Progress v;
  v.load(j);
  CHECK(v.save()["from_a_newer_version"] == json({1, 2}));
  const json whole = j;
  for (auto& [k, e] : whole.items())  // any single value damaged: all the others stay
    for (const json& bad : {json(nullptr), json("x"), json(-5), json(1e300), json::array({1, "a", nullptr}), json{{"a", "b"}},
                            json::array({json{{"kind", 99}}, 3})}) {
      json d = j;
      d[k] = bad;
      Progress w;
      w.load(d);
      if (k != "xp") CHECK(w.xp == t.xp);
      if (k != "medals") CHECK(w.medals == t.medals);
      if (k != "contracts_done") CHECK(w.closed == t.closed);
      CHECK(w.xp >= 0 && w.trail >= 0 && w.trail < kPaints && w.level() < 100);
      w.fill(c, {}, "air75");
      CHECK(w.board.size() == 3);
    }
  for (const json& bad : {json(nullptr), json("x"), json(3), json::array()}) {
    Progress w;
    w.load(bad);
    CHECK(w.xp == 0 && w.level() == 1);
  }
  // --- a lap that was partly flown in god mode is no fair lap, and no record
  Trial tr;
  Gate a, b;
  a.c = {0, 0, 2}, b.c = {10, 0, 2}, a.w = a.h = b.w = b.h = 4;
  tr.set({a, b}, {});
  auto leg = [&](double x0, double x1, int64_t at, bool fair) { tr.step({x0, 0, 2}, {x1, 0, 2}, 5, at, fair); };
  leg(-1, 1, 1000, true), leg(1, 5, 2000, false), leg(9, 11, 3000, true), leg(-1, 1, 5000, true);
  CHECK(tr.pass.lap && !tr.pass.fair && !tr.pass.record && tr.best.ms == 0);
  leg(9, 11, 7000, true), leg(-1, 1, 9000, true);
  CHECK(tr.pass.lap && tr.pass.fair && tr.pass.record && tr.best.ms == 4000);
}
struct Walker {  // a point that follows lines through the air
  const World& w;
  Story& s;
  V3 at, vel;
  std::string name;
  double way = 0, secs = 0;
  bool ok = true, done = false;
  int stages = 0;
  void feed(V3 to, V3 look, double dt, bool down = false) {
    StoryIn in;
    in.pos = to, in.vel = (to - at) * (1 / dt), in.eye = to, in.look = look, in.dt = dt, in.down = down;
    secs += dt, at = to;
    s.step(in, w);
    for (auto& c : s.cues) {
      if (c.what == Cue::Bad) ok = false, check(false, name + ": " + c.text);
      if (c.what == Cue::Stage || c.what == Cue::Done) stages++;
      done |= c.what == Cue::Done;
    }
    s.cues.clear();
  }
  bool go(V3 to, double speed) {
    std::vector<V3> best;
    const V3 d = to - at;
    if (len(d) < 0.3) return true;
    std::vector<V3> ends{norm(d), norm(V3{d.x, d.y, 0.01}), {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (auto& e : ends) {
      auto l = planLeg(w, at, {}, to, e, 0.7, 0.4, 0.4);
      if (l.empty()) continue;
      best = l;
      break;
    }
    char b[200];
    snprintf(b, sizeof b, "%s: no way from %.1f %.1f %.1f to %.1f %.1f %.1f", name.c_str(), at.x, at.y, at.z, to.x, to.y, to.z);
    check(!best.empty(), b);
    if (best.empty()) return ok = false;
    const int was = stages;
    for (size_t i = 1; i < best.size(); i++) {
      const double l = len(best[i] - best[i - 1]);
      way += l;
      const V3 a = best[i - 1];
      const double left = len(best.back() - best[i]), v = left < 3 ? std::min(speed, 2.5) : speed;
      const int n = std::max(1, (int)std::ceil(l / v / 0.02));
      for (int k = 1; k <= n && ok && stages == was; k++) feed(a + (best[i] - a) * (double(k) / n), {1, 0, 0}, l / v / n);
    }
    return ok;
  }
};
static Database drones;
static void contract(const Contract& c, const std::string& map, const World& w) {
  Story s;
  s.start(c, w, 0);
  auto free_ = [&](V3 p, double r, const std::string& what) {
    V3 n;
    double d;
    char b[200];
    snprintf(b, sizeof b, "%s on %s: %s at %.1f %.1f (%.1f high) has no room", c.id.c_str(), map.c_str(), what.c_str(), p.x, p.y,
             p.z - w.ground(p.x, p.y));
    check(!w.contact(p, r, n, d) && p.z > w.waterZ + r && std::max(std::fabs(p.x), std::fabs(p.y)) < w.size * 0.95, b);
  };
  Walker k{w, s, w.spawn + V3{0, 0, 1.3}, {}, c.id + " on " + map};
  const double steady = 0.02;
  for (size_t i = 0; i < c.stages.size(); i++) {
    const std::string where = "stage " + std::to_string(i + 1);
    if (s.at() != (int)i || !s.on()) {
      check(false, k.name + ": " + where + " did not begin");
      return;
    }
    k.name = c.id + " on " + map + ", " + where;
    V3 sp;
    double yaw;
    const bool own = s.spot(w, sp, yaw);
    if (own) free_(sp + V3{0, 0, 0.35}, 0.25, where + ": the place after a reset");
    for (const char* id : {"freestyle5", "air75"}) {  // and there the quad really stands
      if (!own) break;
      const QuadParams p = buildQuad(drones, drones.quads.at(id));
      Craft q;
      resetQuad(q.s, p, w);
      q.s.pos = sp + V3{0, 0, 0.03 + p.com.z}, q.s.q = Quat::axis({0, 0, 1}, yaw);
      SimOptions o;
      for (uint32_t t = 1; t < 1500; t++) q.step(p, w, {}, t / 4, o, t);
      check(!q.s.crashed && q.s.q.rot({0, 0, 1}).z > 0.93 && len(q.s.pos - sp) < 0.4,
            k.name + ": a " + id + " does not stand where a reset puts it");
    }
    const Stage st = s.stage();  // with real heights
    const double way0 = k.way, t0 = k.secs;
    if (st.type != Stage::Scan)
      for (auto& p : st.at) free_(p, 0.45, where);
    for (auto& p : st.to) free_(p, 0.45, where);
    for (auto& p : st.from) free_(p, 0.45, where);
    const double fast = st.secs > 0 ? 11 : 8;
    double clock = 0;
    switch (st.type) {
      case Stage::Find:
        CHECK(!st.hint.empty());
        k.go(st.at[0], fast);
        break;
      case Stage::Order:
        for (int q : st.seq) k.go(st.at[q], fast);
        break;
      case Stage::Scan:
        for (size_t q = 0; q < st.at.size() && k.ok; q++) {
          k.go(st.from[q], fast);
          for (int n = 0; n < (st.hold + 0.5) / steady && s.on() && s.at() == (int)i; n++)
            k.feed(k.at, norm(st.at[q] - k.at), steady);
        }
        break;
      case Stage::Carry:
        for (size_t q = 0; q < st.at.size() && k.ok; q++) {
          k.go(st.at[q], fast);
          check(s.on() && s.at() == (int)i ? s.carrying() : false, k.name + ": nothing was picked up");
          k.go(st.to[st.to.size() > 1 ? q : 0], fast);
          for (int n = 0; n < 20 && s.carrying(); n++) k.feed(k.at, {1, 0, 0}, steady);
        }
        break;
      case Stage::Escape: {
        k.go(st.at[0], fast);
        const double a = k.way;
        for (size_t q = 1; q < st.at.size(); q++) k.go(st.at[q], fast);
        clock = (k.way - a) / st.secs;
        check(clock < 9.5, k.name + ": needs " + std::to_string(clock) + " m/s on average");
        break;
      }
      case Stage::Chase: {
        const Track* t = nullptr;
        for (auto& e : w.tracks)
          if (e.id == st.course) t = &e;
        check(t, k.name + ": there is no course " + st.course);
        if (!t) return;
        std::vector<V3> line;
        const int n = (int)t->gates.size();
        for (int q = 0; q < n; q++) {
          auto l = planLeg(w, t->gates[q], t->gates[(q + 1) % n], 0.9);
          line.insert(line.end(), l.begin(), l.end());
        }
        CHECK(s.needsLine());
        s.setLine(line);
        k.go(line[0], fast);
        for (int q = 0; q < 6000 && s.on() && s.at() == (int)i; q++) {
          auto m = s.marks();
          k.feed(m.empty() ? k.at : k.at + (m[0].p - k.at) * 0.1, {1, 0, 0}, steady);
        }
        break;
      }
      default: {
        k.go(st.at[0], fast);
        V3 n;
        Color3 col;
        double d;
        const bool hit = w.raycast(k.at, {0, 0, -1}, 6, d, n, col);
        check(hit && n.z > 0.94, k.name + ": the place to land is not level");
        const V3 floor = k.at - V3{0, 0, d - 0.05};
        for (int q = 0; q < 400 && s.on() && s.at() == (int)i; q++) k.feed(floor, {1, 0, 0}, steady, true);
      }
    }
    if (!k.ok) return;
    if (st.below > 0) CHECK(st.below > 3);
    printf("%-8s %-6s %zu/%zu  %4.0f m %3.0f s%s%s\n", c.id.c_str(), map.c_str(), i + 1, c.stages.size(), k.way - way0,
           k.secs - t0, clock > 0 ? (", clock asks for " + std::to_string((int)std::lround(clock * 3.6)) + " km/h").c_str() : "",
           own ? "" : ", a reset leads to the platform of the map");
  }
  check(k.done && !s.on(), c.id + " on " + map + " does not end");
}
int main(int argc, char** argv) {
  const std::string data = argc > 1 ? argv[1] : "data", only = argc > 2 ? argv[2] : "";
  rules();
  drones.load(data);
  {  // the real times: a beginner gets something a beginner can do
    std::ifstream g(data + "/medals.json");
    Courses real;
    real.load(json::parse(g));
    CHECK(real.all.size() > 50);
    for (auto& [k, c] : real.all) CHECK(c.stars > 0 && c.times.size() == 5);
    Progress p;
    for (int i = 0; i < 300; i++) {
      p.board.clear(), p.fill(real, {}, "light3");
      for (auto& m : p.board)
        if (m.kind == Mission::Beat && m.tier == 0) CHECK(m.ms >= real.time(m.map + "/" + m.track, m.drone, kBronze));
    }
  }
  Tale tale;
  std::ifstream f(data + "/contracts.json");
  const json j = json::parse(f);
  tale.load(j);
  CHECK(tale.contracts.size() == j["contracts"].size() && tale.contracts.size() >= 6 && tale.hidden.size() == j["hidden"].size());
  {  // damaged entries are left out, nothing throws
    json d = j;
    d["contracts"][0]["stages"][0].erase("at");
    d["contracts"][1]["stages"][1]["type"] = "dance";
    d["contracts"][2] = 5;
    d["hidden"]["bando"] = {{1, "x"}};
    Tale t;
    fputs("three messages about damaged contracts and one about a hidden place are expected here:\n", stderr);
    t.load(d);
    CHECK(t.contracts.size() == tale.contracts.size() - 3 && !t.hidden.count("bando"));
  }
  std::set<std::string> all;
  for (auto& c : tale.contracts) {
    CHECK(c.stages.size() >= 4 && !c.why.empty() && !c.end.empty());
    all.insert(c.id);
  }
  for (auto& w : ways()) CHECK(w.need != Way::Contract || all.count(w.what));
  for (auto& t : titles()) CHECK(t.need != Way::Contract || all.count(t.what));
  std::vector<std::thread> pool;
  for (auto& [map, spots] : tale.hidden) {
    if (!only.empty() && only != map) continue;
    pool.emplace_back([&tale, &data, map = map, spots = spots] {
      const World w = World::load(data + "/maps/" + map + ".json");
      Story none;
      for (size_t i = 0; i < spots.size(); i++) {
        const V3 p = fpv::onGround(w, spots[i]);
        V3 n;
        double d;
        check(!w.contact(p, 0.4, n, d), "golden propeller " + std::to_string(i) + " on " + map + " has no room");
        bool way = false;
        for (V3 e : {V3{1, 0, 0}, V3{-1, 0, 0}, V3{0, 1, 0}, V3{0, -1, 0}, V3{0, 0, -1}, V3{0, 0, 1}})
          way = way || !planLeg(w, w.spawn + V3{0, 0, 1.3}, {}, p, e, 0.6, 0.4, 0.35).empty();
        check(way, "golden propeller " + std::to_string(i) + " on " + map + " cannot be reached");
      }
      for (auto& c : tale.contracts)
        for (auto& m : c.maps)
          if (m == map) contract(c, map, w);
    });
    if (pool.size() == 3) {
      for (auto& t : pool) t.join();
      pool.clear();
    }
  }
  for (auto& t : pool) t.join();
  printf("%d checks, %d failures\n", checks, fails);
  return fails != 0;
}
