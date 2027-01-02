#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <chrono>
#include <fstream>
#include "photograph.h"
#include "../src/client/chimes.h"
#include "../src/client/trial.h"
#include "../src/render/bvh.h"
#include "../src/render/real.h"
#include "physics.h"
using namespace fpv;
static int fails = 0, checks = 0;
#define CHECK(c, ...)                                    \
  do {                                                   \
    checks++;                                            \
    if (!(c)) {                                          \
      fails++;                                           \
      printf("FAIL %s:%d %s  ", __FILE__, __LINE__, #c); \
      printf(__VA_ARGS__);                               \
      printf("\n");                                      \
    }                                                    \
  } while (0)
static bool has(const std::vector<std::string>& v, const char* s) {
  for (auto& x : v)
    if (x.find(s) != std::string::npos) return true;
  return false;
}
int main(int argc, char** argv) {
  std::string data = argc > 1 ? argv[1] : "data", sitl = argc > 2 ? argv[2] : "";
  Database db;
  db.load(data);
  // --- a quad that has landed with the motors off lies still, wherever it came down
  for (const char* m : {"race", "park", "town2"}) {
    const World w = World::load(data + "/maps/" + m + ".json");
    for (auto& [id, q] : db.quads)
      for (int n = 0; n < 6; n++) {
        const QuadParams p = buildQuad(db, q);
        Craft c;
        SimOptions o;
        o.rules.damage = 0;
        resetQuad(c.s, p, w);
        const double x = 40 * std::sin(n * 2.4 + 1), y = 40 * std::cos(n * 1.7);
        c.s.pos = w.spawn + V3{x, y, 0};
        c.s.pos.z = w.ground(c.s.pos.x, c.s.pos.y) + 0.6;
        if (w.inWater({c.s.pos.x, c.s.pos.y, c.s.pos.z - 0.6})) continue;
        c.s.q = Quat::axis({0, 0, 1}, n) * Quat::axis({1, 0, 0}, 0.2);
        uint64_t t = 0;
        for (; t < 12000; t++) c.step(p, w, {}, t / 4, o, t);
        const V3 at = c.s.pos, nose = c.s.q.rot({1, 0, 0}), up = c.s.q.rot({0, 0, 1});
        const bool slides = len(c.s.vel) > 0.02;  // on a roof or a cliff it may
        double turn = 0;
        for (; t < 15000 && !slides; t++) {
          c.step(p, w, {}, t / 4, o, t);
          turn = std::max({turn, len(c.s.q.rot({1, 0, 0}) - nose), len(c.s.q.rot({0, 0, 1}) - up)});
        }
        CHECK(slides || (turn < 0.004 && len(c.s.pos - at) < 0.02), "%s on %s, %d: turned %.4f, moved %.3f m", id.c_str(), m, n, turn,
              len(c.s.pos - at));
      }
  }
  // --- validator: presets pass, each rule fires on its own example
  for (auto& [id, q] : db.quads) CHECK(validate(db, q).empty(), "%s", id.c_str());
  for (auto& [id, q] : db.quads) {  // every part on offer must fit and fly, and each drone needs a real choice
    int fits[3] = {};
    auto all = [&](const auto& parts, Part part, int& n) {
      for (auto& [k, v] : parts) {
        QuadConfig t = q;
        if (!fitPart(db, t, part, k)) continue;
        n++;
        const QuadParams p = buildQuad(db, t);
        const double tw = 4 * thrustBench(p, 1, 3.8 * p.cells).thrustG / (p.mass * 1000);
        CHECK(tw > 2.5 && tw < 16, "%s with %s: thrust to weight %.1f", id.c_str(), k.c_str(), tw);
      }
    };
    all(db.motors, Part::Motor, fits[0]), all(db.props, Part::Prop, fits[1]), all(db.batteries, Part::Battery, fits[2]);
    printf("%s: %d motors, %d propellers, %d batteries fit\n", id.c_str(), fits[0], fits[1], fits[2]);
    for (int n : fits) CHECK(n >= (q.frame == "pavo20pro2" ? 2 : 3), "%s: %d", id.c_str(), n);  // small choice in shops too
  }
  {
    QuadConfig t = db.quads.at("air75");
    CHECK(!fitPart(db, t, Part::Motor, "speedx2_2207e_1960") && t.motor == db.quads.at("air75").motor, "%s", t.motor.c_str());
    CHECK(!fitPart(db, t, Part::Battery, "cnhl_1300_6s"), "%s", t.battery.c_str());
    t = db.quads.at("light3");
    CHECK(!fitPart(db, t, Part::Esc, "speedybee_f405v4_55a"), "%s", t.esc.c_str());
    CHECK(!fitPart(db, t, Part::Prop, "gf5136") && !fitPart(db, t, Part::Battery, "lava2_480_1s"), "%s", t.prop.c_str());
  }
  auto with = [&](const char* base, auto f) {
    QuadConfig q = db.quads.at(base);
    f(q);
    return validate(db, q);
  };
  CHECK(has(with("air75", [](auto& q) { q.battery = "cnhl_1300_6s"; }), "Battery too heavy"), "5-inch battery on a 75 mm frame");
  CHECK(has(with("air75", [](auto& q) { q.motor = "f60prov_1950"; }), "Motor too large"), "stator");
  CHECK(has(with("air75", [](auto& q) { q.prop = "t5147"; }), "Props too large"), "prop big");
  CHECK(has(with("freestyle5", [](auto& q) { q.prop = "gf1614"; }), "Props too small"), "prop small");
  CHECK(has(with("air75", [](auto& q) { q.battery = "tattu_450_3s"; }), "ESC rating"), "3S on a 1S board");
  CHECK(has(with("freestyle5", [](auto& q) { q.motor = "f1404_3800"; }), "motor rating"), "6S on 3-4S motor");
  CHECK(has(with("freestyle5", [](auto& q) { q.esc = "matrix_1s_ii"; }), "overload the ESC"), "esc amps");
  CHECK(has(with("freestyle5", [](auto& q) { q.prop = "gf3016"; }), "motor shaft"), "shaft");
  CHECK(has(with("freestyle5", [](auto& q) { q.motor = "nope"; }), "Unknown motor"), "unknown");
  bool threw = false;
  try {
    QuadConfig q = db.quads.at("air75");
    q.battery = "cnhl_1300_6s";
    buildQuad(db, q);
  } catch (std::exception&) { threw = true; }
  CHECK(threw, "buildQuad must refuse");
  // --- motor and prop model against the published F60 Pro V 1950KV + T5147 table
  QuadParams p5 = buildQuad(db, db.quads.at("freestyle5")), pa = buildQuad(db, db.quads.at("air75"));
  const double tab[5][5] = {{.2, 25.2, 2.6, 11979, 257.8},
                            {.4, 25.2, 8.6, 18222, 635.8},
                            {.6, 25.1, 17.6, 22540, 996.7},
                            {.8, 24.9, 30.5, 27582, 1559.5},
                            {1, 24.7, 49.3, 31401, 1990.4}};
  QuadConfig maker = db.quads.at("freestyle5");
  maker.motor = "f60prov_1950", maker.prop = "t5147";
  const QuadParams pm = buildQuad(db, maker);
  const double duty[5] = {.30, .49, .64, .835, 1};  // what the bench of the maker did with 20 to 100 % throttle
  for (auto& r : tab) {
    auto b = thrustBench(pm, duty[&r - tab], r[1]);
    printf("bench %3.0f%%: rpm %6.0f (table %6.0f)  thrust %5.0f g (%5.0f)  current %4.1f A (%4.1f)\n", r[0] * 100, b.rpm, r[3],
           b.thrustG, r[4], b.amps, r[2]);
    CHECK(std::fabs(b.rpm / r[3] - 1) < 0.06, "rpm");
    CHECK(std::fabs(b.thrustG / r[4] - 1) < 0.15, "thrust");
    CHECK(std::fabs(b.amps / r[2] - 1) < 0.15, "amps");
  }
  CHECK(std::fabs(pa.mass * 1000 - 33.9) < 0.1, "Air75 dry 21.3 + 12.6 g battery, got %.2f", pa.mass * 1000);
  CHECK(p5.inertia.m[0][0] > 0 && p5.inertia.m[2][2] > p5.inertia.m[0][0], "inertia order");
  // --- free fall and energy sanity
  World sky;
  sky.size = 1e6;
  SimOptions quiet;
  quiet.sensors = false;
  {
    QuadState s;
    resetQuad(s, p5, sky);
    s.pos = {0, 0, 1000};
    float m[4] = {};
    for (int i = 0; i < 100; i++) physicsStep(s, p5, sky, m, quiet, 1, i, 1e-3);
    CHECK(std::fabs(s.vel.z + kG * 0.1) < 0.02, "vz %.4f", s.vel.z);
  }
  // --- against exact solutions
  for (auto* pp : {&p5, &pa}) {
    const float off[4] = {};
    QuadParams vac = *pp;  // no air: no drag and no propellers
    vac.cda = {};
    auto thrown = [&](V3 w) {
      QuadState s;
      s.pos.z = 1000, s.w = w;
      for (double& x : s.prop) x = 0;
      return s;
    };
    QuadState s = thrown({14, 3, 10});  // tumbling without torque keeps energy and angular momentum
    const double e0 = dot(s.w, vac.inertia * s.w);
    const V3 l0 = vac.inertia * s.w;
    for (int i = 0; i < 10000; i++) physicsStep(s, vac, sky, off, quiet, 1, i, 1e-3);
    const double de = dot(s.w, vac.inertia * s.w) / e0 - 1, dl = len(s.q.rot(vac.inertia * s.w) - l0) / len(l0);
    printf("tumbling 10 s: energy %+.5f %%, angular momentum %.5f %%\n", de * 100, dl * 100);
    CHECK(std::fabs(de) < 1e-4 && dl < 1e-3, "tumble: energy %+.4f, momentum %.4f", de, dl);
    QuadParams top = vac;  // a body with equal roll and pitch inertia: its rates circle at (C - A) / A times the yaw rate
    const double A = vac.inertia.m[0][0], C = vac.inertia.m[2][2];
    top.inertia = M3{}, top.inertia.m[0][0] = top.inertia.m[1][1] = A, top.inertia.m[2][2] = C;
    top.inertiaInv = top.inertia.inverse();
    s = thrown({8, 0, 20});
    for (int i = 0; i < 1000; i++) physicsStep(s, top, sky, off, quiet, 1, i, 1e-3);
    const double turn = (C - A) / A * 20;
    CHECK(len(s.w - V3{8 * std::cos(turn), 8 * std::sin(turn), 20}) < 0.03, "spinning top: %.3f %.3f %.3f", s.w.x, s.w.y, s.w.z);
    s = thrown({});  // fall with drag: v = vt tanh(g t / vt)
    for (int i = 0; i < 5000; i++) physicsStep(s, *pp, sky, off, quiet, 1, i, 1e-3);
    const double vt = std::sqrt(2 * pp->mass * kG / (kRho * pp->cda.z));
    CHECK(std::fabs(-s.vel.z / (vt * std::tanh(kG * 5 / vt)) - 1) < 1e-3 &&
              std::fabs((1000 - s.pos.z) / (vt * vt / kG * std::log(std::cosh(kG * 5 / vt))) - 1) < 1e-3,
          "fall for 5 s: %.3f m/s, %.3f m", s.vel.z, 1000 - s.pos.z);
    // on the ground
    World floor;
    SimOptions firm = quiet;
    firm.rules.god = true;
    resetQuad(s, *pp, floor);
    for (int i = 0; i < 1500; i++) physicsStep(s, *pp, floor, off, firm, 1, i, 1e-3);
    V3 at = s.pos;
    for (int i = 0; i < 10000; i++) physicsStep(s, *pp, floor, off, firm, 1, i, 1e-3);
    CHECK(len(s.pos - at) < 2e-3, "a resting quad stays where it is, it moved %.1f mm in 10 s", len(s.pos - at) * 1e3);
    at = s.pos;
    s.vel.x = 3;
    for (int i = 0; i < 2000; i++) physicsStep(s, *pp, floor, off, firm, 1, i, 1e-3);
    const double way = 9 / (2 * floor.friction * kG);
    CHECK(std::fabs((s.pos.x - at.x) / way - 1) < 0.08, "slides %.3f m, exactly %.3f m", s.pos.x - at.x, way);
    s.pos.z += 1;
    double down = 0, back = 0;
    for (int i = 0; i < 700; i++) {
      physicsStep(s, *pp, floor, off, firm, 1, i, 1e-3);
      down = std::min(down, s.vel.z), back = std::max(back, s.vel.z);
    }
    // A little less than the restitution when one side lands a moment before the other, never more.
    CHECK(-back / down > 0.2 && -back / down < floor.restitution + 0.03, "bounces with %.2f of its speed", -back / down);
    std::srand(3);
    auto U = [](double a) { return a * (2.0 * std::rand() / RAND_MAX - 1); };
    double gain = 0;
    int moving = 0;
    for (int k = 0; k < 100; k++) {  // no throw may gain energy from the ground
      resetQuad(s, *pp, floor);
      s.pos.z = .4, s.vel = {U(12), U(12), -4 + U(4)}, s.w = {U(25), U(25), U(25)};
      s.q = Quat::axis(norm(V3{U(1), U(1), U(1)}), U(3));
      auto energy = [&] {
        return .5 * pp->mass * dot(s.vel, s.vel) + .5 * dot(s.w, pp->inertia * s.w) + pp->mass * kG * s.pos.z;
      };
      const double all = energy();
      double e = all, more = 0;
      for (int i = 0; i < 5000; i++) {
        physicsStep(s, *pp, floor, off, firm, 1, i, 1e-3);
        const double now = energy();
        more += std::max(0.0, now - e), e = now;
      }
      gain = std::max(gain, more / all);
      moving += len(s.vel) > .05;
    }
    CHECK(gain < 0.01 && moving == 0, "throws gain up to %.2f %% energy, %d never rest", gain * 100, moving);
  }
  {  // a pole of 4 cm stops nobody only by being between two steps
    World w;
    std::vector<V3> a{{4.98, -.02, 0}, {5.02, -.02, 0}, {5.02, .02, 0}, {4.98, .02, 0}}, b = a;
    for (auto& v : b) v.z = 60;
    std::vector<std::vector<V3>> f{a, b};
    for (int i = 0; i < 4; i++) f.push_back({a[i], a[(i + 1) % 4], b[(i + 1) % 4], b[i]});
    w.addSolid(f, {Color3{}});
    w.buildGrid();
    const float off[4] = {};
    int missed = 0;
    for (int k = 0; k < 100; k++) {
      QuadState s;
      resetQuad(s, p5, w);
      s.pos = {4.4 + k * .0004, (k % 21 - 10) * .008, 30}, s.vel = {45, 0, 0};
      s.q = Quat::axis({0, 1, 0}, .6);
      for (int i = 0; i < 30; i++) physicsStep(s, p5, w, off, quiet, 1, i, 1e-3);
      missed += len(s.vel - V3{45, 0, 0}) < 2;
    }
    CHECK(missed == 0, "%d of 100 flew through a pole at 45 m/s", missed);
  }
  // --- air left behind: felt when flown back into, gone after a while, the same when a stretch is flown again
  for (const char* id : {"freestyle5", "light3", "air75", "meteor75", "pavo20"}) {
    const QuadParams p = buildQuad(db, db.quads.at(id));
    World w;
    w.size = 1e9;
    Craft c;
    resetQuad(c.s, p, w);
    c.s.pos = {0, 0, 100};
    c.s.onGround = false;
    const float m[4] = {.3f, .3f, .3f, .3f};
    SimOptions o;
    uint64_t t = 0;
    auto held = [&](Craft& q, V3 at, V3 v, int ms, const float* u, uint64_t& k) {
      double felt = 0;
      for (int i = 0; i < ms; i++, k++) {
        q.s.pos = at + v * (i * 1e-3), q.s.vel = v, q.s.q = {}, q.s.w = {};
        physicsStep(q.s, p, w, u, o, 1, k, 1e-3, &q.wake);
        for (const V3& a : q.wake.air) felt = std::max(felt, len(a));
      }
      return felt;
    };
    CHECK(held(c, {0, 0, 100}, {}, 2000, m, t) == 0, "a hover feels only what the propeller model has");
    CHECK(held(c, {0, 0, 100}, {10, 0, 0}, 2000, m, t) < 0.3, "nothing in clean air ahead");
    const float off[4] = {};
    // The trail sinks, that of a big drone faster: come back at several heights and keep the one that meets it best.
    double soon = 0, low = 0;
    for (double h = .2; h < 3; h += .3) {
      Craft q = c;
      uint64_t k = t;
      if (const double f = held(q, {19, 0, 100 - h}, {-10, 0, 0}, 700, off, k); f > soon) soon = f, low = 100 - h;
    }
    uint64_t a = t, late = t;
    Craft x = c, z = c;
    const double again = held(x, {19, 0, low}, {-10, 0, 0}, 700, off, a);
    held(z, {500, 0, 100}, {}, 2500, off, late);
    printf("%s: %.1f m/s of its own air on the way back, %.2f after 2.5 s\n", id, soon, held(z, {19, 0, low}, {-10, 0, 0}, 700, off, late));
    CHECK(soon > 0.5 && soon < 12, "own air on the way back");
    CHECK(soon == again, "the same again");
    CHECK(held(z, {0, 0, 98}, {5, 0, 0}, 3000, off, late) == 0, "gone after a while");
    // Going back in time, as the client does with each packet of the server.
    Craft now = c, was = c;
    uint64_t k = t;
    held(now, {19, 0, low}, {-10, 0, 0}, 500, m, k);
    was.wake = now.wake;  // even with puffs from later in the list
    k = t;
    held(was, {19, 0, low}, {-10, 0, 0}, 500, m, k);
    CHECK(std::fabs(was.s.motorW[1] - now.s.motorW[1]) < 1e-9, "flown again after going back");
  }
  // --- ground effect adds thrust near the ground, wash removes it in a descent
  auto lift = [&](double z, double vz, double washS) {
    QuadState s;
    resetQuad(s, p5, sky);
    s.vbat = 24;
    double sum = 0;
    SimOptions o = quiet;
    o.washStrength = washS;
    float m[4] = {.2f, .2f, .2f, .2f};
    for (int i = 0; i < 400; i++) {
      s.pos = {0, 0, z};
      s.vel = {0, 0, vz};
      s.q = Quat{};
      s.w = {};
      physicsStep(s, p5, sky, m, o, 3, i, 1e-3);
      if (i >= 300) sum += ((s.vel.z - vz) / 1e-3 + kG);
    }
    return sum / 100;
  };
  double far = lift(50, 0, 1), near = lift(0.06, 0, 1), desc = lift(50, -5, 1), descNo = lift(50, -5, 0);
  printf("ground effect x%.3f, wash x%.3f\n", near / far, desc / descNo);
  CHECK(near > far * 1.05 && near < far * 1.3, "ground effect");
  CHECK(desc < descNo * 0.95, "wash");
  {  // --- sideways air gives more thrust at the same motor speed, straight up and down it changes nothing
    double prev = 0, still = 0;
    for (double side : {0.0, 0.5, 2.0, 5.0, 10.0, 15.0}) {
      QuadState s;
      resetQuad(s, p5, sky);
      const float m[4] = {.3f, .3f, .3f, .3f};
      for (int i = 0; i < 400; i++) {
        s.pos = {0, 0, 50}, s.vel = {side, 0, 0}, s.q = Quat{}, s.w = {};
        physicsStep(s, p5, sky, m, quiet, 3, i, 1e-3);
      }
      const double gain = s.acc.z / std::pow(s.motorW[0], 2) * 1e6;
      if (side == 0) still = gain;
      CHECK(gain >= prev, "lift grows with sideways speed, %.1f m/s", side);
      if (side == 0.5) CHECK(gain < still * 1.01, "hardly any at %.1f m/s", side);
      // Flight logs of a racing quad with other motors: about 1.12 at 6.5 m/s, 1.3 above 15 m/s.
      if (side == 10) CHECK(gain > still * 1.05 && gain < still * 1.3, "x%.3f at 10 m/s", gain / still);
      prev = gain;
    }
    for (double up : {-60.0, -20.0, -8.0, -1.0, 0.0, 8.0, 40.0})  // no nonsense at the edges, motors stopped or at full speed
      for (double side : {0.01, 1.0, 20.0, 60.0})
        for (float thr : {0.f, .055f, 1.f}) {
          QuadState s;
          resetQuad(s, p5, sky);
          const float m[4] = {thr, thr, thr, thr};
          for (int i = 0; i < 300; i++) {
            s.pos = {0, 0, 50}, s.vel = {side, 0, up}, s.q = Quat{}, s.w = {};
            physicsStep(s, p5, sky, m, quiet, 3, i, 1e-3);
          }
          CHECK(std::isfinite(s.acc.z) && std::isfinite(s.motorW[0]) && std::fabs(s.acc.z) <= 156, "%.0f %.0f %.2f", up, side,
                thr);
        }
  }
  // --- no floating: throttle cuts as in the logs of a 3.5-inch 4S quad with RPM, see docs/blackbox.md
  for (const char* id : {"freestyle5", "light3", "air75", "meteor75", "pavo20"}) {
    const QuadParams q = buildQuad(db, db.quads.at(id));
    const bool small = q.cells == 1;                        // no log of a 1S whoop was found: wider limits, from the model
    auto held = [&](QuadState& s, float u, V3 v, int ms) {  // props at this throttle in this air
      const float m[4] = {u, u, u, u};
      for (int i = 0; i < ms; i++)
        s.q = Quat{}, s.w = {}, s.vel = v, s.pos = {0, 0, 1000}, physicsStep(s, q, sky, m, quiet, 1, i, 1e-3);
      return s.acc.z / kG;
    };
    QuadState s;
    resetQuad(s, q, sky);
    held(s, .8f, {}, 400);
    const double full = s.motorW[0];
    held(s, .055f, {}, 50);
    const double w50 = s.motorW[0] / full;
    held(s, .055f, {}, 50);
    const double w100 = s.motorW[0] / full;
    CHECK(w50 < (small ? .75 : .52) && w100 < (small ? .55 : .37), "%s: motors keep %.2f after 50 ms, %.2f after 100 ms", id, w50,
          w100);
    const double idle = held(s, .055f, {}, 400), sink = held(s, .055f, {0, 0, -4}, 300);
    CHECK(idle < .15 && sink < .35, "%s: idle props carry %.2f g, %.2f g when sinking with 4 m/s", id, idle, sink);
    held(s, 0, {}, 400);
    held(s, .8f, {}, 50);
    CHECK(s.motorW[0] > (small ? .4 : .62) * full, "%s: %.2f of the speed 50 ms after a punch", id, s.motorW[0] / full);
    // the whole quad: hover, then stick to zero
    const float hover = (float)hoverThrottle(q);
    Craft c;
    resetQuad(c.s, q, sky);
    c.s.pos.z = 500;
    RcInput r;
    int k = 0;
    auto fly = [&](int ms) {
      for (const int end = k + ms; k < end; k++) c.step(q, sky, r, k / 4 + 1, quiet, k);
    };
    fly(50);
    r.arm = 1;
    fly(50);
    r.throttle = hover;
    fly(300);
    c.s.vel = {};
    fly(100);
    r.throttle = 0;
    fly(100);
    const double v0 = c.s.vel.z;
    fly(100);
    const double g = (v0 - c.s.vel.z) / .1 / kG;
    printf(
        "%s: hover at %.0f %%, motors keep %.2f / %.2f after 50 / 100 ms, falls with %.2f g, idle %.2f g, sinking 4 m/s %.2f g\n",
        id, hover * 100, w50, w100, g, idle, sink);
    CHECK(g > (small ? .78 : .85), "%s: falls with %.2f g after a throttle cut", id, g);
    CHECK(hover > .13 && hover < (q.frame.pusher ? .36 : .33), "%s: hovers at %.0f %%", id, hover * 100);
  }
  // --- battery sags under load and recovers
  {
    Craft c;
    resetQuad(c.s, p5, sky);
    c.s.pos.z = 500;
    RcInput r;
    for (int i = 0; i < 50; i++) c.step(p5, sky, r, i / 4 + 1, quiet, i);
    r.arm = 1;
    for (int i = 50; i < 100; i++) c.step(p5, sky, r, i / 4 + 1, quiet, i);
    double v0 = c.s.vbat;
    r.throttle = 1;
    r.mode = 1;
    for (int i = 100; i < 900; i++) c.step(p5, sky, r, i / 4 + 1, quiet, i);
    double v1 = c.s.vbat;
    r.throttle = 0;
    for (int i = 900; i < 4900; i++) c.step(p5, sky, r, i / 4 + 1, quiet, i);
    CHECK(v1 < v0 - 1.5, "sag %.2f->%.2f", v0, v1);
    CHECK(c.s.vbat > v1 + 1 && c.s.vbat < v0, "recovery %.2f", c.s.vbat);
    CHECK(c.s.usedAh > 0, "mAh");
  }
  // --- server and players calculate every map themselves, on different processors: all must get the same one. When a map
  // is changed on purpose, put the new number here.
  {
    const std::pair<const char*, double> maps[] = {{"bando", 19499031.0069}, {"open", 242071891.2631}, {"park", 17328996.5093},
                                                   {"race", 139873072.9597}, {"site", 29111725.9335},  {"town", 201277847.4846},
                                                   {"site2", 35544964.9488}, {"town2", 86833479.4813},
                                                   {"park2", 28122985.2411}, {"race2", 137413817.1212},
                                                   {"open2", 180138636.0865}, {"neon", 41248528.4470}};
    for (auto& [id, want] : maps) {
      World w = World::load(data + "/maps/" + id + ".json");
      double sum = 0;
      for (size_t i = 0; i < w.solids.size(); i++) {
        const V3 a = w.solids[i].lo, b = w.solids[i].hi;
        sum += (a.x + 2 * a.y + 3 * a.z + 5 * b.x + 7 * b.y + 11 * b.z) * double(i % 97 + 1);
      }
      CHECK(std::fabs(sum - want) < 1e-2, "shape of the map %s: %.4f instead of %.4f", id, sum, want);
      if (w.light.empty()) continue;
      uint32_t key = 0;
      std::ifstream(w.light + "/light.txt") >> key;
      CHECK(realLayout(w).key == key, "the baked light of %s fits its walls, otherwise run tools/bake.sh", id);
    }
  }
  // --- the game look of the photographic maps: all painted, and nothing has moved or is missing that a drone can hit
  for (const char* id : {"bando", "site2", "town2", "park2", "race2", "open2"}) {
    const World w = World::load(data + "/maps/" + id + ".json"), g = gameLook(w);
    size_t bad = 0, moved = 0, far_ = 0;
    for (auto& f : g.faces) bad += photographed(f.mat);
    CHECK(!bad && g.light.empty() && g.uid != w.uid && !w.light.empty(), "%s: %zu faces still want photographs", id, bad);
    std::vector<char> thing(w.solids.size(), 0);
    for (size_t i = 0; i < w.things.size(); i++)
      for (uint32_t k = w.things[i].s0; k < (i + 1 < w.things.size() ? w.things[i + 1].s0 : w.things[i].s0 + 1); k++) thing[k] = 1;
    for (size_t i = 0; i < w.solids.size(); i++) {
      const Solid &a = w.solids[i], &b = g.solids[i];
      if (!thing[i]) moved += len(a.lo - b.lo) + len(a.hi - b.hi) > 0 || a.nf != b.nf || a.hard != b.hard;
    }
    for (auto& t : w.things) {  // something stands where the bodies of the object are
      V3 n;
      double d;
      far_ += !g.contact(t.pos + t.q.rot({0, 0, t.size.z * t.scale * .47}), t.size.z * t.scale * .5, n, d);
    }
    CHECK(!moved && !far_ && g.terrain.h == w.terrain.h, "%s: %zu bodies differ, %zu objects are not drawn", id, moved, far_);
  }
  // --- every map without photographs is drawn whole: 1.0.20 left out all bodies whose material follows from their colour
  {
    CHECK(!photographed(255) && !photographed(0) && photographed(rConcrete) && photographed(rRubble) && !photographed(rEnd), "materials");
    for (const char* id : {"race", "park", "open", "site", "town"}) {
      World w = World::load(data + "/maps/" + id + ".json");
      size_t gone = 0;
      for (auto& f : w.faces) gone += photographed(f.mat);
      CHECK(!gone, "%s has %zu faces that only photographic maps can draw", id, gone);
    }
  }
  // --- rates: classic Betaflight values
  {
    Rates r;
    CHECK(std::fabs(betaflightRate(r, 0, 1) - 666.67) < 0.1, "1.0/0.70 is 667 deg/s");
    CHECK(std::fabs(betaflightRate(r, 0, .5f) - 153.85) < 0.1, "half stick");
    r.expo[0] = 0.5;
    CHECK(std::fabs(betaflightRate(r, 0, 1) - 666.67) < 0.1, "expo keeps the end point");
    CHECK(betaflightRate(r, 0, .5f) < 150, "expo softens centre");
  }
  // --- each stick turns the quad the right way (both spin directions)
  for (auto* p : {&p5, &pa})
    for (int ax = 0; ax < 3; ax++) {
      Craft c;
      resetQuad(c.s, *p, sky);
      c.s.pos.z = 500;
      RcInput r;
      uint64_t t = 0;
      auto run = [&](int n) {
        while (n--) {
          c.step(*p, sky, r, t / 4 + 1, quiet, t);
          t++;
        }
      };
      run(50);
      r.arm = 1;
      run(50);
      r.throttle = .3f;
      run(300);
      (ax == 0 ? r.roll : ax == 1 ? r.pitch : r.yaw) = 0.5f;
      run(300);
      double want = ax == 2 ? -153.8 : 153.8, got = c.s.w[ax] * 180 / kPi;
      CHECK(std::fabs(got - want) < 12, "%s axis %d got %.0f", p->config.name.c_str(), ax, got);
    }
  // --- same inputs give bit-identical results
  {
    auto fly = [&] {
      Craft c;
      SimOptions o;
      resetQuad(c.s, p5, sky);
      c.s.pos.z = 50;
      for (int i = 0; i < 5000; i++) {
        RcInput r;
        r.arm = i > 50;
        r.throttle = i > 100 ? .25f : 0;
        r.roll = .5f * std::sin(i * .003f);
        c.step(p5, sky, r, i / 4 + 1, o, i);
      }
      return c.s;
    };
    QuadState a = fly(), b = fly();
    CHECK(a.pos.x == b.pos.x && a.q.w == b.q.w && a.motorW[2] == b.motorW[2], "determinism");
  }
  // --- maps load, laps count in order, collisions stop and crash
  for (const char* m : {"race", "park", "open", "site", "town", "bando", "site2", "town2", "park2", "race2", "open2", "neon"}) {
    World w = World::load(data + "/maps/" + m + ".json");
    QuadState s;
    resetQuad(s, p5, w);
    V3 n;
    double d;
    CHECK(!w.contact(s.pos + V3{0, 0, .3}, .1, n, d), "%s spawn is clear", m);
    CHECK(w.solids.size() > 200 && w.verts.size() < 900000, "%s has %zu solids", m, w.solids.size());
  }
  for (const char* m : {"race", "park", "open", "site", "town", "bando", "site2", "town2", "park2", "race2", "open2", "neon"}) {  // laps on every track
    World w = World::load(data + "/maps/" + m + ".json");
    CHECK(w.tracks.size() >= 3, "%s has %zu tracks", m, w.tracks.size());
    for (auto& tr : w.tracks) {
      auto& gates = tr.gates;
      const int n = (int)gates.size();
      const char* name = tr.name.c_str();
      LapState l;
      int64_t t = 0;
      auto pass = [&](int i, bool rev = false) {
        const V3 f = gates[i].dir() * (rev ? -.05 : .05);
        updateLap(gates, l, gates[i].c - f, gates[i].c + f, t += 1000);
      };
      CHECK(n >= 3 && name[0], "%s %s has %d checkpoints", m, name, n);
      pass(2);
      CHECK(l.next == 0 && l.start < 0, "%s %s: order", m, name);
      pass(0, true);
      CHECK(l.next == 0, "%s %s: direction", m, name);
      for (int i = 0; i < n; i++) pass(i);
      CHECK(l.laps == 0 && l.next == 0, "%s %s: not yet", m, name);
      pass(0);
      CHECK(l.laps == 1 && l.last == n * 1000 && l.next == 1, "%s %s: lap %d %lld", m, name, l.laps, (long long)l.last);
      pass(1), pass(0);  // the start portal restarts the lap
      CHECK(l.laps == 1 && l.next == 1 && l.start == t, "%s %s: restart", m, name);
      for (int i = 1; i < n; i++) pass(i);
      pass(0);
      CHECK(l.laps == 2 && l.last == n * 1000, "%s %s: lap after a restart", m, name);
      for (auto& g : gates) {
        V3 nn;
        double d;
        CHECK(!w.contact(g.c, 0.4, nn, d), "%s %s: a checkpoint is blocked", m, name);
      }
    }
  }
  {  // openings: level, leaning, and flat ones flown from above
    Gate g;
    g.c = {3, 4, 10}, g.yaw = 0.7, g.w = 2, g.h = 1;
    for (double pitch : {0.0, 0.6, -kPi / 2, kPi / 2}) {
      g.pitch = pitch;
      const V3 f = g.dir(), a = g.side(), b = g.up();
      CHECK(std::fabs(len(f) - 1) < 1e-9 && std::fabs(dot(f, a)) < 1e-9 && std::fabs(dot(f, b)) < 1e-9 &&
                std::fabs(dot(a, b)) < 1e-9,
            "axes at pitch %.1f", pitch);
      auto at = [&](double x, double y, double back = -.3, double on = .3) {
        const V3 p = g.c + a * x + b * y;
        return passes(g, p + f * back, p + f * on);
      };
      CHECK(at(0, 0) && at(.95, .45) && at(-.95, -.45), "through at pitch %.1f", pitch);
      CHECK(!at(1.05, 0) && !at(-1.05, 0) && !at(0, .55) && !at(0, -.55), "beside at pitch %.1f", pitch);
      CHECK(!at(0, 0, .3, -.3) && !at(0, 0, -.3, -.1) && !at(0, 0, .1, .3), "backwards or short at pitch %.1f", pitch);
    }
    g.pitch = -kPi / 2;
    CHECK(g.dir().z < -.999 && passes(g, g.c + V3{0, 0, 1}, g.c - V3{0, 0, 1}), "down through the roof");
    CHECK(!passes(g, g.c - V3{0, 0, 1}, g.c + V3{0, 0, 1}), "not up through it");
  }
  for (uint32_t seed = 1; seed <= 8; seed++) {  // castle ruin: a quad 0.5 m wide can reach every room at flying height
    World w;
    PropDef d;
    d.type = "great_ruin";
    d.seed = seed;
    addProp(w, d);
    w.buildGrid();
    const double g = 0.4;
    const int nx = 250, ny = 200;
    std::vector<char> st(nx * ny, 0);
    V3 n;
    double dep;
    for (int j = 0; j < ny; j++)
      for (int i = 0; i < nx; i++) st[j * nx + i] = w.contact({(i - nx / 2) * g, (j - ny / 2) * g, 1.6}, 0.25, n, dep);
    std::vector<int> q{0};
    st[0] = 2;
    while (!q.empty()) {
      int k = q.back(), i = k % nx, j = k / nx;
      q.pop_back();
      for (auto [a, b] : {std::pair<int, int>{i + 1, j}, {i - 1, j}, {i, j + 1}, {i, j - 1}})
        if (a >= 0 && b >= 0 && a < nx && b < ny && !st[b * nx + a]) st[b * nx + a] = 2, q.push_back(b * nx + a);
    }
    int open = 0, lost = 0;
    for (char c : st) open += c == 2, lost += c == 0;
    CHECK(lost < open * 0.004, "castle ruin seed %u has closed rooms: %d of %d cells", seed, lost, open);
  }
  struct Way {
    const char* type;
    double half, z;
  };
  for (Way t : {Way{"ruin_house", 8, 1.5}, Way{"abbey", 15, 2}, Way{"bando", 14, 1.6}, Way{"bando", 14, 5.0},
                Way{"aqueduct", 4, 3}, Way{"frame_barn", 10, 2}, Way{"shipwreck", 7, 2.2}, Way{"pavilion", 6, 2},
                Way{"gap_wall", 4, 2}, Way{"lookout", 5, 2}, Way{"lookout", 5, 8}})
    for (uint32_t seed = 1; seed <= 12; seed++) {  // every open building has a way through, whatever its random details
      World w;
      PropDef d;
      d.type = t.type;
      d.seed = seed;
      if (d.type == "aqueduct") d.len = 5;
      addProp(w, d);
      w.buildGrid();
      V3 n;
      double dep, stop = 99;
      for (double x = -t.half; x <= t.half; x += 0.1)
        if (w.contact({x, 0, t.z}, 0.3, n, dep)) stop = std::min(stop, x);
      if (!(d.type == "aqueduct" && stop < 99))
        CHECK(stop == 99, "%s seed %u is blocked at x=%.1f z=%.1f", t.type, seed, stop, t.z);
    }
  auto wall = [&](double v) {
    World w;
    std::vector<V3> a{{4.5, -5, 0}, {5.5, -5, 0}, {5.5, 5, 0}, {4.5, 5, 0}}, b = a;
    for (auto& v : b) v.z = 10;
    std::vector<std::vector<V3>> f{a, b};
    for (int i = 0; i < 4; i++) f.push_back({a[i], a[(i + 1) % 4], b[(i + 1) % 4], b[i]});
    w.addSolid(f, {Color3{}});
    w.buildGrid();
    QuadState s;
    resetQuad(s, p5, w);
    s.pos = {3, 0, 5};
    s.vel = {v, 0, 0};
    float m[4] = {};
    double mx = 0;
    for (int i = 0; i < 1000; i++) {
      physicsStep(s, p5, w, m, quiet, 1, i, 1e-3);
      mx = std::max(mx, s.pos.x);
    }
    CHECK(mx < 4.5, "wall stopped it at %.2f", mx);
    CHECK(std::isfinite(s.pos.x) && len(s.vel) < v + 12, "stable");
    return !canFly(s, p5);
  };
  CHECK(wall(25), "fast hit crashes");
  CHECK(!wall(2.0), "gentle tap does not");
  {
    World w;
    QuadState s;
    resetQuad(s, p5, w);
    float m[4] = {};
    for (int i = 0; i < 5000; i++) physicsStep(s, p5, w, m, quiet, 1, i, 1e-3);
    CHECK(len(s.vel) < .05 && s.pos.z > 0 && s.pos.z < .1 && !s.crashed, "rests on the ground z=%.3f v=%.3f", s.pos.z,
          len(s.vel));
  }
  // --- built-in controller against real Betaflight
  std::array<QuadParams, 2> tuned;
  for (int k = 0; k < 2; k++) {
    QuadConfig q = db.quads.at("pavo20");
    q.tune = k;
    tuned[k] = buildQuad(db, q);
    CHECK(tuned[k].tune.kp[0] == (k ? 71 : 47) && tuned[k].tune.dMin[1] == (k ? 83 : 43) && tuned[k].tune.linear == (k ? 20 : 0), "tune %d", k);
  }
  if (!sitl.empty())
    for (auto* p : {&p5, &pa, &tuned[0], &tuned[1]}) {
      Rates rates;
      SitlFc bf(sitl, data + "/betaflight_base.cli", p->config.cli, rates);
      Craft a, b;
      resetQuad(a.s, *p, sky);
      a.s.pos.z = 300;
      b.s = a.s;
      double rms = 0;
      int n = 0;
      SimOptions o;
      for (int i = 0; i < 6000; i++) {
        RcInput r;
        r.arm = i > 50;
        if (i > 100) r.throttle = .3f + .1f * std::sin(i * .002f);
        if (i > 600) {
          int ph = (i / 500) % 6;
          r.roll = ph == 0 ? .6f : ph == 3 ? -.8f : 0;
          r.pitch = ph == 1 ? .6f : ph == 4 ? -.6f : 0;
          r.yaw = ph == 2 ? .5f : 0;
        }
        a.step(*p, sky, r, i / 4 + 1, o, i);
        b.step(*p, sky, r, i / 4 + 1, o, i, &bf);
        if (i > 600) {
          V3 d = (a.s.w - b.s.w) * (180 / kPi);
          rms += dot(d, d) / 3;
          n++;
        }
      }
      rms = std::sqrt(rms / n);
      printf("%s: built-in vs Betaflight SITL, body-rate difference %.1f deg/s rms over 5.4 s of stick steps\n",
             p->config.name.c_str(), rms);
      CHECK(b.out.armed, "SITL armed");
      CHECK(rms < 1, "rms %.1f", rms);
      // Both get the same sensors, the firmware flies: hard yaw, and waiting on the ground with a stick to the side.
      for (int kind : {0, 1}) {
        World floor;
        SitlFc fw(sitl, data + "/betaflight_base.cli", p->config.cli, rates);
        Craft c;
        resetQuad(c.s, *p, kind ? floor : sky);
        if (!kind) c.s.pos.z = 300;
        double worst = 0;
        for (int i = 0; i < 2500; i++) {
          RcInput r;
          r.arm = i > 50;
          if (i > 200) kind ? r.roll = .1f : r.throttle = .3f;
          if (!kind && i > 600) r.yaw = i / 300 % 2 ? 1.f : -1.f;
          const FcIn in = c.sense(*p, r, i / 4 + 1, o, i);
          const FcOut own = c.fc.step(in, 1e-3), real = fw.step(in, 1000);
          for (int k = 0; k < 3; k++) worst = std::max<double>(worst, std::fabs(own.iterm[k] - real.iterm[k]));
          c.apply(*p, kind ? floor : sky, real, o, i);
        }
        printf("%s %s: I-term differs by at most %.1f\n", p->config.name.c_str(), kind ? "on the ground" : "in hard yaw", worst);
        CHECK(worst < 20 && c.out.armed, "I-term differs by %.1f", worst);
      }
    }
  else
    printf("SITL comparison skipped: no betaflight_sitl path given\n");
  {  // filters that run out must reach zero: denormal numbers cost many times the time of all other physics
    Craft c;
    resetQuad(c.s, p5, sky);
    c.s.pos.z = 300;
    for (int i = 0; i < 3000; i++) {
      RcInput r;
      r.arm = i > 50, r.mode = i % 1000 < 500;
      r.throttle = i > 100 && i < 2000 ? .3f : 0, r.roll = r.pitch = i > 300 && i < 600 ? .4f : 0;
      c.step(p5, sky, r, i / 4 + 1, quiet, i);
    }
    int tiny = 0;
    auto look = [&](const float* f, int n) {
      for (int i = 0; i < n; i++) tiny += std::fpclassify(f[i]) == FP_SUBNORMAL;
    };
    const BuiltinFc& f = c.fc;
    for (int a = 0; a < 3; a++) look(f.pt[a], 3), look(f.ffLp[a], 3), look(f.dr[a], 2), look(f.dl[a], 2);
    look(f.angF[0], 3), look(f.angF[1], 3), look(f.angFf[0], 3), look(f.angFf[1], 3), look(f.ag, 2), look(f.thr, 3);
    look(f.relax, 3), look(&f.boost, 1), look(&f.yawP, 1);
    CHECK(tiny == 0, "%d denormal filter values", tiny);
  }
  {  // --- leaving the track ends the laps, racing beside the line or slowly does not
    std::vector<V3> line{{0, 0, 2}, {60, 0, 2}};
    auto after = [&](V3 p, double room, double usual, double secs) {
      LeaveWatch w;
      double t = 0;
      for (; t < secs; t += .01)
        if (w.step(p, line, room, usual, .01)) return t;
      return -1.0;
    };
    CHECK(after({30, 8, 2}, 15, 0, 15) < 0, "racing beside the line goes on");
    double far_ = after({30, 60, 2}, 15, 0, 15), mid = after({30, 20, 2}, 15, 0, 15);
    CHECK(far_ > 6.5 && far_ < 7.5, "far away ends the laps after 2 s and 5 s to come back");
    CHECK(mid > 8.5 && mid < 9.5, "a bit away ends them after 4 s and 5 s to come back");
    {
      LeaveWatch w;
      bool stop = false;
      int most = 0;
      for (int i = 0; i < 650; i++) stop |= w.step({30, 60, 2}, line, 15, 0, .01), most = std::max(most, w.count());
      CHECK(!stop && most == 5 && w.count() == 1, "the countdown runs from 5 to 1: %d %d", most, w.count());
      for (int i = 0; i < 100; i++) stop |= w.step({30, 2, 2}, line, 15, 0, .01);
      CHECK(!stop && !w.count(), "back in time: the lap goes on");
      for (int i = 0; i < 550; i++) stop |= w.step({30, 60, 2}, line, 15, 0, .01);
      CHECK(!stop, "and the next time there are 5 s again");
    }
    CHECK(after({30, 1, 2}, 15, 0, 60) > 19, "hanging around ends them after a while");
    CHECK(after({30, 1, 2}, 15, 20, 50) < 0, "a slow long part is no reason to stop");
    LeaveWatch w;
    bool stop = false;
    for (int i = 0; i < 3000; i++) stop |= w.step({30, i / 300 % 2 ? 22.0 : 2.0, 2}, line, 15, 30, .01);
    CHECK(!stop, "short wide turns are fine");
  }
  // --- time trial: the live difference follows the pilot, records keep the faster lap
  {  // a gate in an opening fills it, one in the air stays a rectangle, and what counted before counts still
    int fitted = 0, plain = 0, ahead = 0;
    for (const char* m : {"park", "open2", "race2", "town2"}) {
      const World w = World::load(data + "/maps/" + m + ".json");
      for (auto& t : w.tracks)
        for (size_t i = 0; i < t.gates.size(); i++) {
          const Gate& g = t.gates[i];
          (g.rim.empty() ? plain : fitted)++, ahead += g.deep != 0;
          CHECK(!g.lap || g.deep == 0, "%s %s: the clock starts at the gate", m, t.id.c_str());
          for (double x : {-.49, 0., .49})
            for (double y : {-.49, 0., .49}) {
              const V3 p = g.c + g.side() * (x * g.w) + g.up() * (y * g.h);
              CHECK(passes(g, p - g.dir() * .1, p + g.dir() * .1), "%s %s %zu", m, t.id.c_str(), i);
              CHECK(!passes(g, p + g.dir() * .1, p - g.dir() * .1), "%s %s %zu backwards", m, t.id.c_str(), i);
            }
          if (g.rim.empty()) continue;
          CHECK(g.rim.size() >= 4 && inRim(g, 0, 0), "%s %s %zu", m, t.id.c_str(), i);
          // Nobody gets by between the edge and the wall: halfway to a point just outside there is no room for a drone.
          for (auto& q : g.rim) CHECK(std::hypot(q[0], q[1]) < 17.5, "%s %s %zu", m, t.id.c_str(), i);
        }
    }
    CHECK(fitted > 100 && plain > 50 && ahead > 0, "%d fitted, %d plain, %d moved", fitted, plain, ahead);
    const World w = World::load(data + "/maps/open2.json");
    for (auto& t : w.tracks)
      if (t.id == "bando") {  // the drop into the bando: from wall to wall now
        const Gate& g = t.gates[6];
        const V3 p = g.c + g.side() * (g.w / 2 + .5);
        CHECK(passes(g, p - g.dir() * .2, p + g.dir() * .2), "beside the old rectangle");
      }
  }
  {  // no chime clicks, stays on or runs over
    for (int set = 0; set < kChimeSets; set++)
      for (int c = 0; c <= (int)Chime::Record; c++) {
        float most = 0, step = 0, was = 0, end = ChimeVoice::seconds(set, (Chime)c);
        for (int i = 0; i < end * 48000; i++) {
          const float y = ChimeVoice::play(set, (Chime)c, 3, i / 48000.f, 0);
          most = std::max(most, std::fabs(y)), step = std::max(step, std::fabs(y - was)), was = y;
        }
        CHECK(most > .2f && most < 3 && step < .75f && std::fabs(was) < .01f, "%s %d: %.2f %.2f %.3f", chimeName(set), c, most, step, was);
      }
  }
  {  // the ghost of a lap is where that lap was, also when a step of the online flight is a whole picture long
    for (int stride : {1, 16}) {
      Gate g;
      g.c = {0, 0, 2}, g.w = g.h = 4;
      Gate h = g;
      h.c = {0, 30, 2}, h.yaw = kPi;
      Trial t;
      t.set({g, h}, {});
      auto where = [](double ms) {
        const double a = ms / 6000 * 2 * kPi;
        return V3{15 * std::sin(a), 15 - 15 * std::cos(a), 2};
      };
      auto turned = [](double ms) { return Quat::axis({0, 0, 1}, ms / 6000 * 2 * kPi); };
      for (int k = -96; k < 6100; k += stride) t.step(where(k - stride), where(k), 15, 5000 + k, true, turned(k));
      CHECK(t.best.ms > 5980 && t.best.ms < 6020 && t.best.turn.size() / 4 == t.best.trace.size() / 3, "%.0f ms", t.best.ms);
      TrialLap old = t.best;
      old.turn.clear();
      double off = 0, bent = 0, guess = 0;
      for (int k = 50; k < 5950; k += 7) {
        V3 p;
        Quat q, r;
        CHECK(ghostAt(t.best, k, p, q) && ghostAt(old, k, p, r), "at %d", k);
        auto angle = [&](const Quat& a) {
          const Quat e = a * turned(k).conj();
          return 2 * std::acos(std::min(1.0, std::fabs(e.w))) * 180 / kPi;
        };
        off = std::max(off, len(p - where(k))), bent = std::max(bent, angle(q));
        const V3 nose = r.rot({1, 0, 0});
        const V3 way = norm(where(k + 1) - where(k));
        guess = std::max(guess, 1 - (nose.x * way.x + nose.y * way.y));
      }
      CHECK(off < 0.3 && bent < 3 && guess < 0.2, "stride %d: %.3f m %.1f deg %.3f", stride, off, bent, guess);
      V3 p;
      Quat q;
      CHECK(!ghostAt(t.best, -1, p, q) && !ghostAt(t.best, 7000, p, q) && !ghostAt(TrialLap{}, 0, p, q), "outside");
    }
  }
  {
    Trial t;
    std::vector<Gate> g(4);
    for (int i = 0; i < 4; i++) {
      double a = i * kPi / 2;
      g[i].c = {30 * std::cos(a), 30 * std::sin(a), 5};
      g[i].yaw = a + kPi / 2;
      g[i].w = g[i].h = 4;
    }
    t.set(g, {});
    int64_t tk = 1;
    double a = -.1;
    float mid = 0;
    bool had = false;
    auto lap = [&](double speed) {  // around the circle at this speed
      int laps = t.lap.laps;
      for (int i = 0; i < 100000 && t.lap.laps == laps; i++, tk++) {
        auto P = [&](double q) { return V3{30 * std::cos(q), 30 * std::sin(q), 5}; };
        double b = a + speed / 30 * 1e-3;
        t.step(P(a), P(b), speed, tk);
        a = b;
        if (std::fmod(a, 2 * kPi) > 3 && std::fmod(a, 2 * kPi) < 3.01) mid = t.live, had = t.hasLive;
      }
    };
    lap(20);
    CHECK(t.best.ms > 9300 && t.best.ms < 9500, "first lap %.0f ms", t.best.ms);
    CHECK(!had, "nothing to compare with on the first lap");
    lap(25);
    CHECK(had && std::fabs(mid + 3 * 30 / 20. * 1000 - 3 * 30 / 25. * 1000) < 60, "faster lap shows %.0f ms half way", mid);
    CHECK(t.pass.record && t.pass.delta < -1800, "new best");
    lap(22);
    CHECK(had && mid > 400 && !t.pass.record && t.pass.delta > 0, "slower lap shows %.0f ms", mid);
    CHECK(t.history.size() == 3 && std::fabs(t.best.top - 25) < .1, "history and top speed");
  }
  // --- rate profiles: text import/export and every curve against the firmware itself
  {
    Rates r = betaflightDefaultRates(), q;
    CHECK(std::fabs(betaflightRate(r, 0, 1) - 670) < .5 && std::fabs(betaflightRate(r, 0, .01f) / .01f - 70) < 8,
          "default rates");
    for (int t = 0; t < kRatesTypes; t++) {
      r.type = t;
      r.rcRate[1] = 1.23f, r.super[2] = .55f, r.expo[0] = .31f, r.limit[2] = 900, r.thrExpo = .2f;
      std::string info;
      CHECK(ratesFromCli(ratesToCliText(r, "x"), q, info), "import type %d: %s", t, info.c_str());
      bool same = q.type == r.type && q.thrExpo == r.thrExpo;
      for (int a = 0; a < 3; a++)
        same = same && std::fabs(q.rcRate[a] - r.rcRate[a]) < 1e-4 && std::fabs(q.super[a] - r.super[a]) < 1e-4 &&
               std::fabs(q.expo[a] - r.expo[a]) < 1e-4 && q.limit[a] == r.limit[a];
      CHECK(same, "round trip type %d", t);
    }
    std::string info;
    r = Rates{};  // the example of another simulator: 1.20 / 0.72 / 0.30 is 857.14 deg/s
    for (int a = 0; a < 3; a++) r.rcRate[a] = 1.2f, r.super[a] = .72f, r.expo[a] = .3f;
    CHECK(std::fabs(betaflightRate(r, 0, 1) - 857.14f) < .1f, "857.14 deg/s, got %.2f", betaflightRate(r, 0, 1));
    r.thrStart = .1f, r.thrEnd = .8f, r.thrMid = .3f, r.thrExpo = .4f;
    CHECK(ratesFromCli(ratesToCliText(r, "x"), q, info) && std::fabs(q.thrEnd - .8f) < 1e-4, "throttle limit goes along");
    CHECK(throttleStick(Rates{}, .37f) == .37f, "no change without start and end");
    for (float t : {0.f, .2f, .5f, .9f, 1.f}) {
      const float got = throttleCurve(r, throttleStick(r, t)), want = .1f + .7f * throttleCurve(r, t);
      CHECK(std::fabs(got - want) < 1e-3, "throttle %.1f gives %.3f, wanted %.3f", t, got, want);
    }
    CHECK(ratesFromCli(
              "rateprofile 0\r\nset roll_srate = 50\r\nrateprofile 1\r\nset rateprofile_name = RACE\r\nset roll_srate = 90\r\n"
              "rateprofile 1\r\n",
              q, info) &&
              std::fabs(q.super[0] - .9f) < 1e-4 && info == "race",
          "selected profile wins (%s)", info.c_str());
    CHECK(!ratesFromCli("hello", q, info) && !ratesFromCli("set roll_srate = 9000", q, info), "bad text refused");
  }
  if (!sitl.empty())  // levelling and idle against the firmware, with other values than its defaults
    for (int mode : {1, 2})
      for (int own : {0, 1}) {
        Rates r;
        if (own) r.angleLimit = 45, r.angleGain = 80, r.horizonLimit = 100, r.horizonGain = 50, r.idle = .04f;
        SitlFc bf(sitl, data + "/betaflight_base.cli", p5.config.cli, r);
        Craft a, b;
        a.fc.rates = r;
        resetQuad(a.s, p5, sky);
        a.s.pos.z = 300;
        b.s = a.s;
        double sum = 0, top = 0;
        int n = 0;
        for (int i = 0; i < 3300 /* longer, and the attitude estimate of the firmware drifts in the fall */; i++) {
          RcInput in;
          in.mode = (uint8_t)mode;
          in.arm = i > 50;
          if (i > 100) in.throttle = .15f;
          if (i > 600) in.roll = (i / 900) % 3 == 1 ? (mode == 1 ? 1.f : .2f) : 0;
          a.step(p5, sky, in, i / 4 + 1, {}, i);
          b.step(p5, sky, in, i / 4 + 1, {}, i, &bf);
          if (i == 200)
            CHECK(std::fabs(a.out.motor[0] - b.out.motor[0]) < .02, "idle: %.3f, Betaflight %.3f", a.out.motor[0],
                  b.out.motor[0]);
          float ta[2], tb[2];
          trueTilt(a.s.q, ta), trueTilt(b.s.q, tb);
          if (i > 600)
            sum += (ta[0] - tb[0]) * (ta[0] - tb[0]), n++, top = i % 900 == 899 ? std::max<double>(top, std::fabs(tb[0])) : top;
        }
        printf("%s mode%s: tilt differs by %.1f deg rms, Betaflight tilts up to %.0f deg\n", mode == 1 ? "angle" : "horizon",
               own ? " with own values" : "", std::sqrt(sum / n), top);
        CHECK(std::sqrt(sum / n) < 6, "levelling differs, mode %d own %d: %.1f", mode, own, std::sqrt(sum / n));
        if (mode == 1) CHECK(std::fabs(top - r.angleLimit) < 6, "angle limit %.0f, reached %.0f", r.angleLimit, top);
      }
  if (!sitl.empty()) {
    const float v[kRatesTypes][3] = {{1.1f, .7f, .2f}, {.4f, .8f, .5f}, {.9f, .7f, .3f}, {.12f, .7f, .4f}, {1.0f, .7f, .3f}};
    for (int t = 0; t < kRatesTypes; t++) {
      Rates r;
      r.type = t;
      for (int a = 0; a < 3; a++) r.rcRate[a] = v[t][0], r.super[a] = v[t][1], r.expo[a] = v[t][2];
      SitlFc bf(sitl, data + "/betaflight_base.cli", p5.config.cli, r);
      Craft c;
      resetQuad(c.s, p5, sky);
      c.s.pos.z = 300;
      SimOptions o;
      for (float stick : {.4f, .7f, 1.f}) {
        double sum = 0;
        static int i;
        for (int k = 0; k < 900; k++, i++) {
          RcInput in;
          in.arm = stick > .4f || k > 50;
          if (k > 200 || stick > .4f) in.throttle = .3f, in.roll = stick;
          c.step(p5, sky, in, i / 4 + 1, o, i, &bf);
          if (k >= 600) sum += c.s.w.x * 180 / kPi / 300;
        }
        float want = betaflightRate(r, 0, stick);
        CHECK(std::fabs(sum - want) < 8 + want * .02f, "%s stick %.1f: Betaflight turns %.0f deg/s, formula %.0f",
              kRatesTypeName[t], stick, sum, want);
        printf("%s %.1f: Betaflight %.0f, formula %.0f deg/s\n", kRatesTypeName[t], stick, sum, want);
      }
    }
  }
  {  // rays: the tree of boxes finds exactly what trying every triangle finds, with a fraction of the work
    std::vector<bvh::Tri> v;
    std::vector<uint32_t> near_, rest;
    uint32_t n = 0;
    auto r = [&] { return (float)hash01(++n, 1, 77); };
    for (int i = 0; i < 6000; i++) {
      bvh::Tri t{};
      const float c[3] = {r() * 200 - 100, r() * 200 - 100, r() * 30}, big = i % 50 ? 2 : 60;
      for (auto& p : t.p)
        for (int k = 0; k < 3; k++) p[k] = c[k] + (r() - .5f) * big;
      (i % 3 ? near_ : rest).push_back((uint32_t)v.size()), v.push_back(t);
    }
    for (int i = 0; i < 300; i++) near_.push_back((uint32_t)v.size()), v.push_back(v[0]);  // many in the same place
    std::atomic<bool> stop{false};
    const bvh::Tree t = bvh::build(v, near_, rest, stop);
    int visits = 0, wrong = 0, hits = 0;
    const int rays = 2000;
    for (int i = 0; i < rays; i++) {
      const float o[3] = {r() * 220 - 110, r() * 220 - 110, r() * 40 - 5}, d[3] = {i % 40 ? r() - .5f : 0, r() - .5f, i % 60 ? r() - .5f : 0};
      for (int k = 0; k < 2; k++) {
        float want = 1e9f;  // one triangle after the other
        for (uint32_t q : k ? rest : near_) {
          bvh::Tree one;
          one.tri = {v[q].p[0][0], v[q].p[0][1], v[q].p[0][2], 0};
          for (int e = 1; e < 3; e++)
            for (int a = 0; a < 4; a++) one.tri.push_back(a < 3 ? v[q].p[e][a] - v[q].p[0][a] : 0);
          for (int a = 0; a < 3; a++) one.lo[a] = 0, one.step[a] = 1;
          want = std::min(want, bvh::cast(one, int(0x80000000u), o, d, want));
        }
        const float got = bvh::cast(t, t.root[k], o, d, 1e9f, k ? nullptr : &visits);
        wrong += std::fabs(got - want) > 1e-4f * want, hits += want < 1e9f;
      }
    }
    CHECK(!wrong && hits > rays / 4 && visits < rays * 200 && t.depth <= bvh::kDeep, "%d wrong, %d hits, %d nodes, depth %d", wrong, hits, visits, t.depth);
    CHECK(t.tri.size() / 12 == v.size() && t.attr.size() / 8 == v.size(), "triangles");
    const bvh::Tree none = bvh::build({}, {}, {}, stop);
    CHECK(none.root[0] < 0 && none.root[1] < 0, "empty");
  }
  printf("%d checks, %d failures\n", checks, fails);
  return fails ? 1 : 0;
}
