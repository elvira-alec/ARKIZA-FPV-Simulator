// The recorder behind the clips: what is played back must be where the drone really was, also in between, over a reset, with
// other pilots, after the ring is full and after a trip through a file. Damaged files are refused.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include "clips.h"
using namespace fpv;
static int checks = 0, fails = 0;
static void check(bool ok, const std::string& what) {
  checks++;
  if (!ok) fails++, printf("FAIL %s\n", what.c_str());
}
#define CHECK(x) check(x, "line " + std::to_string(__LINE__) + ": " #x)
static V3 way(double t) { return {12 * std::cos(t), 12 * std::sin(t), 4 + std::sin(2 * t)}; }
static Quat turn(double t) { return (Quat::axis({0, 0, 1}, t + kPi / 2) * Quat::axis({1, 0, 0}, 5 * t)).normalized(); }
static double angle(Quat a, Quat b) {
  const Quat d = a.conj() * b;
  return 2 * std::atan2(std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), std::fabs(d.w));
}
static ClipView view(double t) {
  ClipView v;
  v.s.pos = way(t), v.s.q = turn(t);
  for (double& w : v.s.motorW) w = 2000 + 500 * std::sin(t);
  v.s.vbat = 24 - t * .01, v.armed = true, v.lapMs = std::fmod(t, 5) * 1000, v.gates = 6;
  v.stick[1] = (float)std::sin(t);
  return v;
}
int main(int argc, char** argv) {
  const std::string data = argc > 1 ? argv[1] : "data";
  const auto dir = std::filesystem::temp_directory_path() / "arkiza_test_clips";
  std::filesystem::create_directories(dir);
  const std::string file = (dir / "a.clip").string();
  for (double fps : {30., 61., 144., 1000.}) {
    ClipRecorder r;
    r.scene("park", "{}", 30);
    double t = 0, first = -1;
    for (; t < 40; t += 1 / fps)
      if (r.due(1 / fps)) {
        if (first < 0) first = t;
        r.add(view(t), false);
      }
    CHECK(std::fabs(r.seconds() - 40) < .1);
    const Clip c = r.last(15, 1000);
    CHECK(c.seconds() > 14.9 && c.seconds() < 15.001);
    CHECK(c.shots.size() <= 15 * 60 + 2 && c.shots.size() > 15 * std::min(fps, 60.) * .7);
    c.save(file);
    const Clip d = Clip::load(file), head = Clip::load(file, true);
    CHECK(d.map == "park" && d.quad == "{}" && d.tilt == 30 && d.when == 1000 && d.shots.size() == c.shots.size());
    CHECK(head.shots.empty() && std::fabs(head.length - 15) < .1 && head.map == "park");
    CHECK(std::filesystem::file_size(file) < 62000);
    // the real time of the end of the clip is the last moment that was taken
    double off = 1e9, end = 0;
    ClipView v;
    d.at(d.seconds(), v);
    for (double u = 39; u < 40; u += 1e-4)
      if (len(way(u) - v.s.pos) < off) off = len(way(u) - v.s.pos), end = u;
    double worst = 0, tilt = 0, jerk = 0;
    V3 a, b;
    for (int i = 0; i < 6000; i++) {
      const double u = i * d.seconds() / 6000;
      d.at(u, v);
      const double real = end - d.seconds() + u;
      worst = std::max(worst, len(v.s.pos - way(real))), tilt = std::max(tilt, angle(v.s.q, turn(real)));
      if (i > 1) jerk = std::max(jerk, len(v.s.pos - b * 2 + a));
      a = b, b = v.s.pos;
      CHECK(std::fabs(v.s.motorW[0] - 2000 - 500 * std::sin(real)) < 3);
    }
    check(worst < .006, "place off by " + std::to_string(worst) + " at " + std::to_string(fps));
    check(tilt < .02, "attitude off by " + std::to_string(tilt) + " at " + std::to_string(fps));
    check(jerk < .001, "the way has a kink of " + std::to_string(jerk) + " at " + std::to_string(fps));
    CHECK(len(v.s.vel) > 11 && len(v.s.vel) < 13);
  }
  {  // full ring, reset, another drone
    ClipRecorder r;
    r.scene("park", "a", 30);
    CHECK(r.seconds() == 0 && r.last(10, 0).shots.empty());
    for (int i = 0; i < 60 * 300; i++)
      if (r.due(1 / 60.)) {
        ClipView v = view(i / 60.);
        if (i >= 60 * 295) v.s.pos = v.s.pos + V3{100, 0, 0};  // put back somewhere else five seconds before the end
        r.add(v, false);
      }
    CHECK(std::fabs(r.seconds() - 120) < .1);
    const Clip c = r.last(500, 0);
    CHECK(std::fabs(c.seconds() - 120) < .1);
    int cuts = 0;
    for (auto& s : c.shots) cuts += s.flags & ClipShot::kCut;
    CHECK(cuts == 1 && c.cutBetween(110, 119) && !c.cutBetween(10, 110) && !c.cutBetween(116, 119));
    ClipView v;
    for (double t = 113; t < 117; t += .0007) {  // never anywhere in between
      c.at(t, v);
      CHECK(v.s.pos.x < 13 || v.s.pos.x > 87);
      CHECK(len(v.s.vel) < 14);
    }
    r.scene("park", "a", 40);
    CHECK(r.seconds() > 100);
    r.scene("park", "b", 40);
    CHECK(r.seconds() == 0);
  }
  {  // others: one flies all the time, one comes later and leaves again, one changes the drone
    ClipRecorder r;
    r.scene("park", "a", 30);
    for (int i = 0; i < 60 * 20; i++) {
      const double t = i / 60.;
      if (!r.due(1 / 60.)) continue;
      ClipView v = view(t);
      v.others.push_back({r.pilot(7, "Kim", t < 12 ? "x" : "y", 2), way(t + 1), turn(t + 1), 1500, 0, 0});
      if (t > 8 && t < 14) v.others.push_back({r.pilot(300, "Lee", "z", 3), way(t + 2), turn(t + 2), 1500, 1, 3});
      r.add(v, false);
    }
    const Clip made = r.last(16, 0);
    made.save(file);
    const Clip c = Clip::load(file);
    CHECK(c.pilots.size() == 3 && c.pilots[1].name == "Lee" && c.pilots[2].build == "y");
    size_t least = 9, most = 0;
    for (double t = 0; t < c.seconds(); t += .004) {
      ClipView v;
      c.at(t, v);
      least = std::min(least, v.others.size()), most = std::max(most, v.others.size());
      CHECK(!v.others.empty() && std::fabs(len(v.others[0].pos - v.s.pos) - len(way(1) - way(0))) < 2.5);
      if (v.others.size() > 1) CHECK(v.others[1].blades == 3 && v.others[1].flags == 1 && v.others[1].pilot == 1);
    }
    CHECK(least == 1 && most == 2);
    // damaged files
    std::ifstream f(file, std::ios::binary);
    const std::string all((std::istreambuf_iterator<char>(f)), {});
    f.close();
    auto refused = [&](const std::string& s) {
      std::ofstream(file, std::ios::binary) << s;
      try {
        const Clip k = Clip::load(file);
        ClipView v;
        for (double t = 0; t < k.seconds() && t < 200; t += .1) k.at(t, v);
      } catch (std::exception&) { return true; }
      return false;
    };
    CHECK(!refused(all));
    for (size_t cut : {size_t(0), size_t(5), size_t(19), all.size() / 2, all.size() - 1}) CHECK(refused(all.substr(0, cut)));
    CHECK(refused(all + "x"));
    std::string s = all;
    s[8] = 127, s[11] = 127;
    CHECK(refused(s));
    uint32_t k = 12345;
    for (int i = 0; i < 400; i++) {  // must never crash, whatever comes out
      s = all;
      for (int n = 0; n < 6; n++) k = k * 1664525 + 1013904223, s[(k >> 8) % (i & 1 ? 600 : s.size())] = (char)(k >> 3);
      refused(s), checks++;
    }
  }
  for (const char* m : {"park", "bando"}) {  // cameras: free, and they see the drone most of the time
    const World w = World::load(data + "/maps/" + m + ".json");
    ClipRecorder r;
    r.scene(m, "a", 30);
    for (int i = 0; i < 60 * 30; i++)
      if (r.due(1 / 60.)) {
        ClipView v = view(i / 60. * .7);
        v.s.pos = v.s.pos + w.spawn;
        r.add(v, false);
      }
    const Clip c = r.last(30, 0);
    ClipCams cams;
    cams.place(c, w, .2);
    CHECK(!cams.cams.empty() && cams.cams.size() < 40 && cams.cams[0].from == 0);
    printf("%s: %zu cameras in 30 s\n", m, cams.cams.size());
    for (auto& k : cams.cams) CHECK(k.pos.z > w.ground(k.pos.x, k.pos.y));
  }
  std::filesystem::remove_all(dir);
  printf("%d checks, %d failures\n", checks, fails);
  return fails > 0;
}
