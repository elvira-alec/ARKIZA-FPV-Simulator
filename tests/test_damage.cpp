// Damage model: how hard a quad must hit to break, and how it flies afterwards with the real Betaflight if available.
#include <cstdio>
#include <memory>
#include "physics.h"
using namespace fpv;
static int checks = 0, fails = 0;
#define CHECK(c, ...)                            \
  do {                                           \
    checks++;                                    \
    if (!(c)) {                                  \
      fails++;                                   \
      printf("FAIL line %d %s  ", __LINE__, #c); \
      printf(__VA_ARGS__);                       \
      printf("\n");                              \
    }                                            \
  } while (0)
static World wallWorld() {
  World w;
  std::vector<V3> a{{4, -5, 0}, {5, -5, 0}, {5, 5, 0}, {4, 5, 0}}, b = a;
  for (auto& v : b) v.z = 60;
  std::vector<std::vector<V3>> f{a, b};
  for (int i = 0; i < 4; i++) f.push_back({a[i], a[(i + 1) % 4], b[(i + 1) % 4], b[i]});
  w.addSolid(f, {Color3{}});
  w.buildGrid();
  w.size = 1000;
  return w;
}
int main(int argc, char** argv) {
  Database db;
  std::string data = argc > 1 ? argv[1] : "data", sitl = argc > 2 ? argv[2] : "";
  db.load(data);
  World wall = wallWorld(), sky;
  sky.size = 1e6;
  std::map<std::string, QuadParams> P;
  for (auto& [k, q] : db.quads) P[k] = buildQuad(db, q);
  auto hit = [&](const QuadParams& p, double v, Rules ru = {}, float thr = 0.4f) {
    QuadState s;
    resetQuad(s, p, wall);
    s.pos = {2, 0, 30};
    s.vel = {v, 0, 0};
    SimOptions o;
    o.rules = ru;
    float m[4] = {thr, thr, thr, thr};
    for (double& w : s.motorW) w = thr * 0.7 * p.vCellMax * p.cells / p.ke;
    for (int i = 0; i < 700; i++) physicsStep(s, p, wall, m, o, 1, i, 1e-3);
    return s;
  };
  for (auto& [k, p] : P) {
    printf("%s: arm %.1f J, body %.0f J, full thrust %.2f N per motor\n", k.c_str(), p.armBreakJ, p.hullBreakJ, p.maxThrust);
    for (double v : {2., 5., 8., 12., 16., 20., 25., 30., 40.}) {
      auto s = hit(p, v);
      printf("  wall at %4.0f m/s: body %.2f  arms %.2f %.2f %.2f %.2f  props %.2f %.2f %.2f %.2f  fate %d\n", v, s.hull,
             s.arm[0], s.arm[1], s.arm[2], s.arm[3], s.prop[0], s.prop[1], s.prop[2], s.prop[3], s.fate);
    }
  }
  auto worst = [](const QuadState& s) { return std::min({s.arm[0], s.arm[1], s.arm[2], s.arm[3]}); };
  auto &big = P.at("freestyle5"), &whoop = P.at("air75");
  CHECK(worst(hit(big, 2)) > 0.9 && !hit(big, 2).crashed, "a tap does not break the 5-inch");
  CHECK(worst(hit(big, 14)) < worst(hit(whoop, 14)) - 0.2, "the 5-inch takes more damage than the Air75");
  CHECK(!hit(whoop, 15).crashed && worst(hit(whoop, 15)) > 0.6, "the Air75 survives a 15 m/s hit");
  CHECK(hit(big, 32).fate == kExploded, "the 5-inch explodes at 32 m/s");
  Rules god, off;
  god.god = true;
  off.damage = 0;
  for (auto& ru : {god, off}) {
    auto s = hit(big, 40, ru);
    CHECK(!s.crashed && worst(s) == 1 && s.prop[1] == 1 && s.hull == 1, "nothing breaks");
  }
  {  // water
    World sea;
    sea.waterZ = 10;
    sea.size = 100;
    for (bool g : {false, true}) {
      QuadState s;
      resetQuad(s, big, sea);
      s.pos = {0, 0, 14};
      SimOptions o;
      o.rules.god = g;
      float m[4] = {};
      for (int i = 0; i < 2500; i++) physicsStep(s, big, sea, m, o, 1, i, 1e-3);
      CHECK(g ? (!s.crashed && s.pos.z > 10) : (s.fate == kInWater && s.pos.z < 10), "water, god=%d z=%.2f fate=%d", g, s.pos.z,
            s.fate);
    }
  }
  {  // battery: full throttle until empty
    auto last = [&](Rules ru, double& t) {
      QuadState s;
      resetQuad(s, big, sky);
      SimOptions o;
      o.rules = ru;
      float m[4] = {.45f, .45f, .45f, .45f};
      double sag = 0;
      for (t = 0; t < 900; t += 1e-3) {
        s.pos = {0, 0, 100};
        s.vel = s.w = {};
        physicsStep(s, big, sky, m, o, 1, uint64_t(t * 1000), 1e-3);
        if (t > .999 && t < 1.0005) sag = openCircuitCell(1, big.vCellMax) * big.cells - s.vbat;
        if (s.vbat < 2.5 * big.cells) break;
      }
      return sag;
    };
    double t1, t2, t3, s1, s3;
    Rules a, b, c;
    b.drain = 3;
    c.wear = 1;
    c.cold = true;
    s1 = last(a, t1);
    last(b, t2);
    s3 = last(c, t3);
    printf(
        "battery at 45%% throttle: empty after %.0f s, triple drain %.0f s, worn and cold %.0f s; sag after 1 s %.2f V, worn and "
        "cold %.2f V\n",
        t1, t2, t3, s1, s3);
    CHECK(t1 > 60 && t1 < 600 && std::fabs(t1 / t2 - 3) < 0.4 && t3 < t1 && s3 > s1 * 2, "battery options");
  }
  // Flying with broken parts: hover in angle mode with a throttle loop, then a punch-out.
  auto fly = [&](const QuadParams& p, auto setup, const char* what, bool punch) {
    std::unique_ptr<SitlFc> bf;
    if (!sitl.empty()) bf = std::make_unique<SitlFc>(sitl, data + "/betaflight_base.cli", p.config.cli, Rates{});
    Craft c;
    resetQuad(c.s, p, sky);
    c.s.pos.z = 100;
    SimOptions o;
    double shake = 0, tilt = 0, tw = p.maxThrust * 4 / (p.mass * kG);
    int n = 0, snap = -1;
    for (int i = 0; i < 9000; i++) {
      if (i == 3000) setup(c.s);
      RcInput r;
      r.arm = i > 50;
      r.mode = 1;
      if (i > 100) r.throttle = (float)clampv(0.5 / std::sqrt(tw) + 0.05 * (100 - c.s.pos.z) - 0.08 * c.s.vel.z, 0.05, 0.8);
      if (punch && i > 6000) r.throttle = 1, r.mode = 0, r.roll = i > 6400 ? 1 : 0;
      c.step(p, sky, r, i / 4 + 1, o, i, bf.get());
      if (i > 3500 && i < 6000) {
        shake += dot(c.s.w, c.s.w);
        n++;
        tilt = std::max(tilt, std::acos(clampv(c.s.q.rot({0, 0, 1}).z, -1.0, 1.0)) * 180 / kPi);
      }
      for (double a : c.s.arm)
        if (a <= 0 && snap < 0) snap = i;
    }
    shake = std::sqrt(shake / n) * 180 / kPi;
    printf("%-34s shake %6.1f deg/s, worst tilt %5.1f deg, arm lost at %d ms\n", what, shake, tilt, snap);
    return std::array<double, 3>{shake, tilt, (double)snap};
  };
  auto a = fly(big, [](QuadState&) {}, "5-inch, new", true);
  auto b = fly(big, [](QuadState& s) { s.prop[0] = .8; }, "5-inch, chipped blade", false);
  auto c = fly(big, [](QuadState& s) { s.prop[0] = .66; }, "5-inch, one blade gone", false);
  auto d = fly(big, [](QuadState& s) { s.arm[1] = .3; }, "5-inch, cracked arm, then punch", true);
  auto e = fly(big, [](QuadState& s) { s.arm[1] = 0; }, "5-inch, arm gone", false);
  fly(whoop, [](QuadState& s) { s.prop[0] = .66; }, "Air75, one blade gone", false);
  CHECK(a[0] < 5 && a[2] < 0, "a new quad flies clean");
  CHECK(b[0] > a[0] * 2 && c[0] > b[0], "damage shakes");
  CHECK(c[1] < 45, "still controllable with one blade gone, tilt %.0f", c[1]);
  CHECK(d[2] > 6000 && d[1] < 20, "a cracked arm holds in hover and snaps in the hard manoeuvre");
  CHECK(e[0] > 200 && e[1] > 30, "an arm gone means losing control");
  printf("%d checks, %d failures\n", checks, fails);
  return fails != 0;
}
