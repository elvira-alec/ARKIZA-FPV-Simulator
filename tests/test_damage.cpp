// Damage model: how hard a quad must hit to break, and how it flies afterwards with the real Betaflight if available.
#include <cstdio>
#include <memory>
#include "physics.h"
#include "trial.h"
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
  // Mean of a few speeds: where in a millisecond the contact starts moves a single hit by 0.05.
  double left = 0;
  for (double v = 14.5; v < 15.6; v += 0.25) left += hit(whoop, v).crashed ? -9 : worst(hit(whoop, v)) / 5;
  // 0.60 with the propeller model before docs/blackbox.md: the quad now reaches the wall 0.1 m/s faster.
  CHECK(left > 0.58, "the Air75 survives a 15 m/s hit: %.2f", left);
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
  {  // thrown against walls in every attitude, throttle all the way down: the motors must stop
    const World town = World::load(data + "/maps/town.json");
    std::srand(5);
    auto U = [](double lo, double hi) { return lo + (hi - lo) * std::rand() / RAND_MAX; };
    int thrown = 0, over = 0, never = 0;
    double slowest = 0;
    while (thrown < 80) {
      const double x = U(-80, 80), y = U(-60, 60), yaw = U(-kPi, kPi);
      const V3 from{x, y, town.ground(x, y) + 1.5}, dir{std::cos(yaw), std::sin(yaw), 0};
      double d;
      V3 n;
      Color3 k;
      if (town.contact(from, 0.4, n, d) || !town.raycast(from, dir, 6, d, n, k) || std::fabs(n.z) > 0.1) continue;
      thrown++;
      const QuadParams& p = thrown % 2 ? big : whoop;
      Craft c;
      resetQuad(c.s, p, town);
      c.s.pos = from, c.s.vel = dir * 4;
      const V3 axis = norm(V3{U(-1, 1), U(-1, 1), U(-1, 1)});
      c.s.q = Quat::axis(axis, U(-kPi, kPi));
      SimOptions o;
      o.rules.god = true;
      RestWatch watch;
      int off = -1;
      for (int i = 0; i < 12000 && off < 0; i++) {
        RcInput r;
        r.arm = i > 20;
        c.step(p, town, r, i / 4 + 1, o, i);
        if (c.s.crashed) off = i, over++;
        if (i % 16 == 0 && i > 50 && watch.step(town, c.s.pos, c.s.q, 0, true, 0.016)) off = i;
      }
      if (off < 0) {
        never++;
        const V3 u = c.s.q.rot({0, 0, 1});
        printf("  still running: %s at %.1f %.1f %.1f, up %.2f %.2f %.2f, turning %.1f rad/s\n", thrown % 2 ? "5-inch" : "Air75",
               c.s.pos.x, c.s.pos.y, c.s.pos.z, u.x, u.y, u.z, len(c.s.w));
      }
      slowest = std::max(slowest, off / 1000.0);
      if (off > 5000)
        printf("  %.1f s: %s at %.1f %.1f %.1f\n", off / 1000.0, thrown % 2 ? "5-inch" : "Air75", c.s.pos.x, c.s.pos.y,
               c.s.pos.z);
    }
    printf("against walls: %d thrown, %d ended upside down, motors off after %.1f s at the latest\n", thrown, over, slowest);
    // In the air it must never fire: long falls, throws and rolls with the throttle down.
    int wrong = 0;
    for (int k = 0; k < 40; k++) {
      const QuadParams& p = k % 2 ? big : whoop;
      Craft c;
      resetQuad(c.s, p, sky);
      c.s.pos.z = 400, c.s.vel = V3{U(-20, 20), U(-20, 20), U(-5, 18)};
      SimOptions o;
      o.rules.god = true;
      RestWatch watch;
      const float roll = (float)U(-1, 1), pitch = (float)U(-1, 1);
      for (int i = 0; i < 6000; i++) {
        RcInput r;
        r.arm = i > 20;
        r.roll = k % 3 ? roll : 0, r.pitch = k % 3 ? pitch : 0;
        c.step(p, sky, r, i / 4 + 1, o, i);
        if (i % 16 == 0 && i > 50 && watch.step(sky, c.s.pos, c.s.q, 0, true, 0.016)) wrong++;
      }
    }
    CHECK(wrong == 0, "motors never stop in the air, %d times", wrong);
    CHECK(never == 0 && slowest < 5, "motors stop when stuck, %d kept running", never);
  }
  {  // put back on the platform while the motors run, as happens over a slow link: that is no flight and no landing
    const World town = World::load(data + "/maps/town.json");
    RestWatch watch;
    bool off = false;
    for (int i = 0; i < 60; i++) off |= watch.step(town, {30, 30, 40}, {}, 0.4f, true, 0.016);
    const V3 pad = town.spawn + V3{0, 0, 0.05};
    for (int i = 0; i < 600; i++) off |= watch.step(town, pad, {}, 0, true, 0.016);
    CHECK(!off, "a quad that waits on its platform keeps its motors");
  }
  {  // down the chimney of the factory with the throttle at zero, always a hand from the wall: that is flying
    const World site = World::load(data + "/maps/bando.json");
    V3 n;
    double d;
    int near = 0, off = 0;
    for (int k = 0; k < 24; k++) {
      const V3 out{std::cos(k * kPi / 12), std::sin(k * kPi / 12), 0};
      auto beside = [&](double z) {  // 0.15 m from the bricks
        V3 p{-36, 17, z};
        for (int i = 0; i < 200 && !site.contact(p, .15, n, d); i++) p += out * .02;
        return p;
      };
      RestWatch w;
      for (int i = 0; i < 60; i++) w.step(site, beside(26 - i * .01), {}, .4f, true, .016);
      double z = 25.4, v = 0;
      for (; z > 4; v = std::min(v + .15, 9.0), z -= v * .016) {
        near += site.contact(beside(z), .2, n, d);
        off += w.step(site, beside(z), {}, 0, true, .016);
      }
    }
    printf("chimney: %d steps close to the wall, motors stopped %d times\n", near, off);
    CHECK(near > 2000 && off == 0, "falling past a wall is not a landing, %d", off);
  }
  {  // laps go on after the server was started again, its clock begins anew
    FlownPath f;
    V3 a;
    CHECK(!f.step(900000, {0, 0, 1}, a), "nothing flown yet");
    CHECK(f.step(900010, {1, 0, 1}, a) && a.x == 0, "a piece of flight");
    CHECK(!f.step(899990, {0, 0, 1}, a), "a little back in time is not flown twice");
    CHECK(!f.step(1200, {0, 0, 1}, a), "another server");
    CHECK(f.step(1210, {1, 0, 1}, a) && a.x == 0, "and it counts there");
    CHECK(!f.step(1220, {40, 0, 1}, a), "a respawn is not flown");
  }
  {  // a whole lobby has room on every platform
    const World town = World::load(data + "/maps/town.json");
    const QuadParams p = buildQuad(db, db.quads.at("freestyle5"));
    for (int t = -1; t < (int)town.tracks.size(); t++) {
      std::vector<V3> at;
      const V3 mid = t < 0 ? town.spawn : town.tracks[t].start;
      for (int k = 0; k < 10; k++) {
        QuadState s;
        resetQuad(s, p, town, k, t);
        CHECK(std::fabs(s.pos.x - mid.x) < 1.3 && std::fabs(s.pos.y - mid.y) < 1.3 && s.pos.z > mid.z,
              "place %d is on platform %d", k, t);
        for (auto& o : at) CHECK(len(o - s.pos) > 0.4, "place %d of platform %d is free", k, t);
        at.push_back(s.pos);
      }
    }
  }
  {  // arming does not depend on the moment in which the throttle is still down
    ArmHelp h;
    RcInput r;
    int off = 0;
    for (int i = 0; i < 600; i++) {
      r = {}, r.arm = true, r.throttle = 0.7f;
      h.apply(r, false);
      CHECK(r.throttle == 0, "throttle down until armed");
      off += !r.arm;
    }
    CHECK(off > 50 && off < 100, "the switch goes off after a refusal, %d", off);
    r = {}, r.arm = true, r.throttle = 0.7f;
    h.apply(r, true);
    CHECK(r.arm && r.throttle > 0.6f, "armed: the pilot has the throttle");
  }
  {  // drones against drones
    World air;
    air.size = 1e6;
    const QuadParams big = buildQuad(db, db.quads.at("freestyle5")), small = buildQuad(db, db.quads.at("air75"));
    struct Meeting {
      Craft a, b;
      double closest = 1e9;
      bool hit = false;
    };
    // b flies towards a with this speed and offset, both without power.
    auto meet = [&](const QuadParams& pa, const QuadParams& pb, double speed, V3 off, const Rules& ru) {
      Meeting m;
      resetQuad(m.a.s, pa, air), resetQuad(m.b.s, pb, air);
      m.a.s.pos = {0, 0, 500}, m.b.s.pos = V3{-0.8, 0, 500} + off;
      m.b.s.vel = {speed, 0, 0};
      m.a.s.q = Quat::axis({0, 0, 1}, 0.3), m.b.s.q = Quat::axis({0, 0, 1}, 1.1);
      const int n = int(1600 / speed) + 50;
      for (int i = 0; i < n; i++) {
        const V3 p0 = m.a.s.vel * pa.mass + m.b.s.vel * pb.mass;
        if (collide(m.a.s, pa, m.b.s, pb, ru, 1e-3)) {
          m.hit = true;
          CHECK(len(m.a.s.vel * pa.mass + m.b.s.vel * pb.mass - p0) < 1e-9, "a collision keeps the momentum");
        }
        for (Craft* c : {&m.a, &m.b}) c->s.pos += c->s.vel * 1e-3, c->s.q = (c->s.q * Quat::rotvec(c->s.w * 1e-3)).normalized();
        m.closest = std::min(m.closest, len(m.a.s.pos - m.b.s.pos));
      }
      return m;
    };
    Rules real, soft, god;
    soft.damage = 0, god.god = true;
    for (double v : {0.5, 3.0, 12.0, 45.0}) {
      Meeting m = meet(big, big, v, {}, real);
      printf("head on at %.1f m/s: closest %.3f m, speeds after %.1f and %.1f, hull %.2f %.2f, least arm %.2f\n", v, m.closest,
             m.a.s.vel.x, m.b.s.vel.x, m.a.s.hull, m.b.s.hull,
             std::min({m.a.s.arm[0], m.a.s.arm[1], m.a.s.arm[2], m.a.s.arm[3]}));
      const bool wrecks = m.a.s.hull <= 0 && m.b.s.hull <= 0;  // these explode at once and may slip past each other here
      CHECK(m.hit && m.a.s.vel.x > 0.2 * v && (wrecks || m.a.s.vel.x >= m.b.s.vel.x - 0.05 * v),
            "hit at %.1f m/s pushes the other one away", v);
      const double e0 = v * v, e1 = dot(m.a.s.vel, m.a.s.vel) + dot(m.b.s.vel, m.b.s.vel);
      CHECK(e1 < e0 * 1.001, "a collision makes no energy, %.3f of it left", e1 / e0);
    }
    Meeting gentle = meet(big, big, 0.5, {}, real), hard = meet(big, big, 25, {}, real);
    CHECK(gentle.a.s.hull == 1 && gentle.a.s.arm[0] == 1 && gentle.a.s.prop[0] == 1, "a nudge breaks nothing");
    CHECK(hard.a.s.hull < 1 && hard.b.s.hull < 1, "a hard hit hurts both");
    for (const Rules& ru : {soft, god}) {
      Meeting m = meet(big, big, 25, {}, ru);
      CHECK(m.hit && m.a.s.hull == 1 && m.b.s.hull == 1 && m.a.s.prop[1] == 1, "without damage it is only a push");
    }
    Meeting uneven = meet(big, small, 8, {}, soft);
    CHECK(uneven.hit && len(uneven.a.s.vel) < 1.5 && uneven.b.s.vel.x < 6, "a whoop bounces off a 5-inch, %.1f and %.1f m/s",
          len(uneven.a.s.vel), uneven.b.s.vel.x);
    CHECK(!meet(big, big, 10, {0, 0, 0.12}, real).hit, "12 cm above is a miss");
    CHECK(!meet(big, big, 10, {0, 0.5, 0}, real).hit, "half a metre beside is a miss");
    Meeting wreck;
    resetQuad(wreck.a.s, big, air), resetQuad(wreck.b.s, big, air);
    wreck.b.s.fate = kExploded;
    CHECK(!collide(wreck.a.s, big, wreck.b.s, big, real, 1e-3), "a wreck is in nobody's way");
    CHECK(collide(gentle.a.s = wreck.a.s, big, gentle.b.s = wreck.a.s, big, real, 1e-3) && std::isfinite(gentle.a.s.pos.x) &&
              std::isfinite(gentle.a.s.w.x),
          "exactly in the same place");
  }
  // Damage pulls to its own side: more of it pulls more, an arm or duct as well as a propeller.
  for (const char* id : {"freestyle5", "light3", "air75", "meteor75", "pavo20"}) {
    const QuadParams p = buildQuad(db, db.quads.at(id));
    World air;
    air.size = 1e9;
    auto drift = [&](int corner, double prop, double arm) {  // degrees after 1 s of hover in acro, towards the corner
      Craft c;
      resetQuad(c.s, p, air);
      SimOptions o;
      RcInput r;
      uint64_t t = 0;
      auto fly = [&](int n) {
        for (int i = 0; i < n; i++, t++) c.step(p, air, r, uint32_t(t / 4 + 1), o, t);
      };
      fly(50), r.arm = 1, r.mode = 0, fly(100);
      c.s.pos = {0, 0, 500}, c.s.vel = {}, c.s.q = {}, c.s.w = {};
      c.s.prop[corner] = prop, c.s.arm[corner] = arm;
      r.throttle = id[0] == 'a' ? .33f : .22f;
      fly(1000);
      const V3 up = c.s.q.rot({0, 0, 1}), to = norm(V3{p.motorPos[corner].x, p.motorPos[corner].y, 0});
      return std::asin(clampv(dot(up, to), -1., 1.)) * 180 / kPi;
    };
    for (int k = 0; k < 4; k++) {
      const double chip = drift(k, .9, 1), blade = drift(k, .66, 1), half = drift(k, .5, 1), a1 = drift(k, 1, .8), a2 = drift(k, 1, .3);
      if (!k) printf("%s: chipped %.1f, a blade gone %.1f, half gone %.1f, arm bent %.2f, arm cracked %.1f deg/s\n", id, chip, blade, half, a1, a2);
      CHECK(chip > .3 && blade > chip * 2 && half > blade * 1.2 && half < 40, "%s corner %d: %.2f %.2f %.2f", id, k, chip, blade, half);
      CHECK(a1 > 2 && a2 > a1 * 2 && a2 < 40, "%s corner %d arm: %.2f %.2f", id, k, a1, a2);
    }
  }
  printf("%d checks, %d failures\n", checks, fails);
  return fails != 0;
}
