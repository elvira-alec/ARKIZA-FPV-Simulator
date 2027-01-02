// Prints flight numbers that can also be measured in another simulator or on a real quad.
#include <cstdio>
#include <memory>
#include "physics.h"
using namespace fpv;
int main(int argc, char** argv) {
  std::string data = argc > 1 ? argv[1] : "data", sitl = argc > 2 ? argv[2] : "";
  Database db;
  db.load(data);
  World w;
  w.size = 1e9;
  for (auto& [id, cfg] : db.quads) {
    QuadParams p = buildQuad(db, cfg);
    SimOptions o;
    Rates rates;
    if (id == "pavo20") rates = betaflightDefaultRates(), rates.thrMid = 0.34f, rates.thrExpo = 0.40f, rates.idle = 0.095f;  // as sold
    std::unique_ptr<SitlFc> fc;
    printf("\n== %s (%s)\n", cfg.name.c_str(), sitl.empty() ? "built-in controller" : "Betaflight SITL");
    auto fresh = [&](double z) {
      Craft c;
      c.fc.rates = rates;
      resetQuad(c.s, p, w);
      c.s.pos = {0, 0, z};
      if (!sitl.empty()) {
        fc.reset();
        fc = std::make_unique<SitlFc>(sitl, data + "/betaflight_base.cli", p.config.cli, rates);
      }
      return c;
    };
    uint64_t t = 0;
    auto run = [&](Craft& c, RcInput r, int ms) {
      for (int i = 0; i < ms; i++, t++) c.step(p, w, r, uint32_t(t / 4 + 1), o, t, fc.get());
    };
    auto arm = [&](Craft& c) {
      RcInput r;
      run(c, r, 50);
      r.arm = 1;
      run(c, r, 50);
    };
    printf("mass %.1f g, inertia xx/yy/zz %.3g %.3g %.3g kg m2, motor time constant %.1f ms\n", p.mass * 1e3, p.inertia.m[0][0],
           p.inertia.m[1][1], p.inertia.m[2][2], p.motorTimeConstant() * 1e3);
    double V = openCircuitCell(1, p) * p.cells * 0.93;
    auto b = thrustBench(p, 1, V);
    printf("full-throttle bench at %.1f V: %.0f g/motor, %.0f rpm, %.1f A, thrust/weight %.1f\n", V, b.thrustG, b.rpm, b.amps,
           4 * b.thrustG / (p.mass * 1e3));
    {
      Craft c = fresh(100);
      arm(c);
      double thr = 0.3;
      c.s.vel = {};
      for (int i = 0; i < 20000; i++) {
        RcInput r;
        r.arm = 1;
        r.mode = 1;
        r.throttle = thr = clampv(thr + 0.0004 * clampv(-c.s.vel.z, -1.0, 1.0), 0.0, 1.0);
        r.throttle = clampv(thr - 0.12 * c.s.vel.z, 0.0, 1.0);
        run(c, r, 1);
      }
      printf("hover throttle %.1f %%, %.1f A (%.1f min), attitude tilt %.2f deg\n", thr * 100, c.s.amps, p.capacityAh / c.s.amps * 60,
             std::acos(clampv(c.s.q.rot({0, 0, 1}).z, -1.0, 1.0)) * 180 / kPi);
    }
    {
      Craft c = fresh(100);
      arm(c);
      RcInput r;
      r.arm = 1;
      r.mode = 1;
      r.throttle = 1;
      c.s.vel = {};
      double z = c.s.pos.z;
      run(c, r, 1000);
      printf("punch-out: +%.1f m and %.1f m/s after 1 s\n", c.s.pos.z - z, c.s.vel.z);
    }
    {
      Craft c = fresh(3000);
      arm(c);
      RcInput r;
      r.arm = 1;
      r.mode = 1;
      r.throttle = 0;
      run(c, r, 12000);
      printf("level fall at zero throttle, 12 s: %.1f m/s\n", -c.s.vel.z);
    }
    {
      Craft c = fresh(3000);
      arm(c);
      double best = 0, tilt = 60, at = 0;  // the steepest tilt that still holds the height
      for (int i = 0; i < 14000; i++) {
        double pr, rr, y;
        toEuler(c.s.q, rr, pr, y);
        RcInput r;
        r.arm = 1;
        r.throttle = 1;
        tilt = clampv(tilt + 0.004 * clampv(c.s.vel.z, -3.0, 3.0), 30.0, 89.0);
        r.pitch = clampv((clampv(tilt + 3 * c.s.vel.z, 20.0, 90.0) + pr) * 0.03, -0.5, 0.5);
        run(c, r, 1);
        const double v = std::hypot(c.s.vel.x, c.s.vel.y);
        if (i > 3000 && std::fabs(c.s.vel.z) < 0.7 && v > best) best = v, at = -pr;
      }
      printf("top speed in level flight: %.0f km/h at %.0f deg tilt, battery %.1f V\n", best * 3.6, at, c.s.vbat);
    }
    {
      Craft c = fresh(1000);
      arm(c);
      RcInput r;
      r.arm = 1;
      r.throttle = 0.35;
      run(c, r, 500);
      r.roll = 1;
      double tgt = betaflightRate(rates, 0, 1), peak = 0;
      int t50 = 0, t90 = 0;
      for (int i = 1; i <= 400; i++) {
        run(c, r, 1);
        double g = c.s.w.x * 180 / kPi;
        peak = std::max(peak, g);
        if (!t50 && g > tgt * .5) t50 = i;
        if (!t90 && g > tgt * .9) t90 = i;
      }
      printf("roll step to %.0f deg/s: 50%% in %d ms, 90%% in %d ms, peak %.0f deg/s\n", tgt, t50, t90, peak);
    }
  }
}
