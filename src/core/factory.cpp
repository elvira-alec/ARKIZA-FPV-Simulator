// The abandoned factory: crane hall, office block with a lift shaft, boiler house and a hollow chimney. Everything has its
// real size in metres. Its surfaces carry photographs and baked light, see render/real.h.
#include "scenery_build.h"
namespace fpv {
namespace {
struct Skin {
  uint8_t mat;
  C c;
};
const Skin sConcrete{rConcrete, {126, 121, 113}}, sFloor{rFloor, {104, 98, 89}}, sPlaster{rPlaster, {168, 162, 147}},
    sOffice{rOffice, {172, 170, 154}}, sBrick{rBrick, {114, 84, 71}}, sRust{rRust, {92, 60, 43}}, sSheet{rSheet, {118, 104, 90}},
    sWood{rWood, {104, 88, 70}}, sTiles{rTiles, {164, 167, 158}}, sRoof{rRoof, {80, 78, 73}}, sRubble{rRubble, {118, 110, 99}},
    sGreen{rSheet, {74, 98, 84}}, sBlue{rSheet, {66, 88, 112}}, sOchre{rSheet, {146, 104, 58}};
struct Cut {
  double a, b, z0, z1;
};  // an opening: from a to b along the wall, z0 to z1
struct Factory {
  Build& b;
  explicit Factory(Build& x) : b(x) {}
  template <class F>
  void skin(size_t f0, F f) {
    for (size_t i = f0; i < b.w.faces.size(); i++) {
      const Skin s = f(b.w.faces[i].n);
      b.w.faces[i].mat = s.mat, b.w.faces[i].c = s.c;
    }
  }
  static Skin shade(Skin s, double k) {
    auto m = [&](int v) { return (uint8_t)clampv(v * k, 0.0, 255.0); };
    return {s.mat, {m(s.c.r), m(s.c.g), m(s.c.b)}};
  }
  // Axis-aligned block with its own skin on the sides, on top and below.
  void block(V3 lo, V3 hi, Skin side, Skin top, Skin low) {
    if (hi.x - lo.x < .02 || hi.y - lo.y < .02 || hi.z - lo.z < .02) return;
    const size_t f = b.w.faces.size();
    b.box((lo + hi) * .5, hi - lo, side.c);
    skin(f, [&](V3 n) { return n.z > .5 ? top : n.z < -.5 ? low : side; });
  }
  void block(V3 lo, V3 hi, Skin s) { block(lo, hi, s, s, s); }
  void turned(V3 c, V3 size, Skin s, Quat q, double taper = 1) {
    const size_t f = b.w.faces.size();
    b.box(c, size, s.c, q, taper);
    skin(f, [&](V3) { return s; });
  }
  void rod(V3 a, V3 e, double r, Skin s, int n = 4, bool hard = true) {
    const size_t f = b.w.faces.size();
    const V3 z = norm(e - a), ax = cross({0, 0, 1}, z);
    b.cone(a, r, r, len(e - a), n, s.c, s.c, len(ax) > 1e-6 ? Quat::axis(ax, std::atan2(len(ax), z.z)) : Quat{}, hard);
    skin(f, [&](V3) { return s; });
  }
  // Wall along x (alongX) or y with its middle line at c. low: skin of the side that looks towards smaller coordinates.
  void wall(bool alongX, double c, double from, double to, double z0, double z1, double th, Skin low, Skin high,
            std::vector<Cut> cuts, Skin rim = sConcrete) {
    std::vector<double> zs{z0, z1};
    for (auto& q : cuts)
      for (double z : {q.z0, q.z1})
        if (z > z0 + .02 && z < z1 - .02) zs.push_back(z);
    std::sort(zs.begin(), zs.end());
    std::vector<std::pair<double, double>> last;
    double start = z0;
    auto emit = [&](double za, double zb) {
      if (zb - za < .02) return;
      for (auto& [a, e] : last) {
        const V3 lo = alongX ? V3{a, c - th / 2, za} : V3{c - th / 2, a, za},
                 hi = alongX ? V3{e, c + th / 2, zb} : V3{c + th / 2, e, zb};
        const size_t f = b.w.faces.size();
        b.box((lo + hi) * .5, hi - lo, low.c);
        skin(f, [&](V3 n) {
          const double s = alongX ? n.y : n.x;
          return s < -.5 ? low : s > .5 ? high : rim;
        });
      }
    };
    for (size_t i = 0; i + 1 < zs.size(); i++) {
      const double m = (zs[i] + zs[i + 1]) / 2;
      if (zs[i + 1] - zs[i] < .02) continue;
      std::vector<std::pair<double, double>> gap, solid;
      for (auto& q : cuts)
        if (q.z0 < m && q.z1 > m) gap.push_back({q.a, q.b});
      std::sort(gap.begin(), gap.end());
      double x = from;
      for (auto& [a, e] : gap) {
        if (a > x + .02) solid.push_back({x, a});
        x = std::max(x, e);
      }
      if (to > x + .02) solid.push_back({x, to});
      if (solid != last) emit(start, zs[i]), start = zs[i], last = solid;
    }
    emit(start, z1);
  }
  // Floor slab with rectangular holes.
  void slab(double x0, double x1, double y0, double y1, double z0, double z1, std::vector<std::array<double, 4>> holes, Skin top,
            Skin low, Skin side = sConcrete) {
    std::vector<double> xs{x0, x1};
    for (auto& h : holes)
      for (int k : {0, 1})
        if (h[k] > x0 && h[k] < x1) xs.push_back(h[k]);
    std::sort(xs.begin(), xs.end());
    for (size_t i = 0; i + 1 < xs.size(); i++) {
      if (xs[i + 1] - xs[i] < .02) continue;
      const double m = (xs[i] + xs[i + 1]) / 2;
      std::vector<std::pair<double, double>> gap;
      for (auto& h : holes)
        if (h[0] < m && h[1] > m) gap.push_back({h[2], h[3]});
      std::sort(gap.begin(), gap.end());
      double y = y0;
      for (auto& [a, e] : gap) {
        if (a > y) block({xs[i], y, z0}, {xs[i + 1], a, z1}, side, top, low);
        y = std::max(y, e);
      }
      if (y1 > y) block({xs[i], y, z0}, {xs[i + 1], y1, z1}, side, top, low);
    }
  }
  // Bent reinforcement along a broken edge.
  void rebar(V3 a, V3 e, V3 out, int n) {
    for (int i = 0; i < n; i++) {
      const V3 p = a + (e - a) * ((i + b.rnd(.2, .8)) / n), sag{0, 0, b.rnd(-.12, .05)}, m = p + out * b.rnd(.15, .4) + sag;
      rod(p, m, .012, sRust, 4, false);
      const V3 bend{b.rnd(-.1, .1), b.rnd(-.1, .1), b.rnd(-.3, .1)};
      rod(m, m + out * b.rnd(.05, .25) + bend, .012, sRust, 4, false);
    }
  }
  void rubble(double x, double y, double z, double r, int n, double big = .45) {
    for (int i = 0; i < n; i++) {
      const double a = b.rnd(0, 6.28), d = r * std::sqrt(b.rnd()), s = big * (.25 + .75 * b.rnd() * (1 - d / r * .6)),
                   up = (1 - d / r) * r * .22 * b.rnd();
      const double taper = b.rnd(.6, 1), yaw = b.rnd(0, 6), lean = b.rnd(0, .9);
      const V3 ax{b.rnd(-1, 1), b.rnd(-1, 1), .3};
      const Skin& k = b.rnd() < .25 ? sBrick : sRubble;
      turned({x + d * std::cos(a), y + d * std::sin(a), z + up + s * .1},
             {s * b.rnd(.8, 1.6), s * b.rnd(.6, 1.1), s * b.rnd(.25, .7)}, k, Quat::axis(ax, lean) * Quat::axis({0, 0, 1}, yaw),
             taper);
    }
  }
  // Steel window bars, some of them missing.
  void bars(bool alongX, double c, double a, double e, double z0, double z1, int nx, int nz, double keep) {
    auto P = [&](double t, double z) { return alongX ? V3{t, c, z} : V3{c, t, z}; };
    const double r = .025;
    auto bar = [&](V3 p, V3 q) {
      const V3 lo{std::min(p.x, q.x) - r, std::min(p.y, q.y) - r, std::min(p.z, q.z) - r},
          hi{std::max(p.x, q.x) + r, std::max(p.y, q.y) + r, std::max(p.z, q.z) + r};
      block(lo, hi, sRust);
    };
    for (int i = 1; i < nx; i++) {
      const double t = a + (e - a) * i / nx, k = b.rnd();
      if (k < keep)
        bar(P(t, z0), P(t, z1));
      else if (k < keep + .15)
        bar(P(t, z0 + (z1 - z0) * b.rnd(.5, .8)), P(t, z1));
    }
    for (int i = 1; i < nz; i++) {
      const double z = z0 + (z1 - z0) * i / nz;
      if (b.rnd() < keep) bar(P(a, z), P(e, z));
    }
  }
  void rail(V3 a, V3 e, double h = 1.0) {
    const double L = len(e - a);
    const int n = std::max(1, (int)std::lround(L / 1.8));
    for (int i = 0; i <= n; i++) rod(a + (e - a) * (double(i) / n), a + (e - a) * (double(i) / n) + V3{0, 0, h}, .022, sRust);
    for (double z : {h, h * .5}) rod(a + V3{0, 0, z}, e + V3{0, 0, z}, .02, sRust);
  }
  void flight(double x0, double x1, double y0, double y1, double z0, double z1, bool up) {  // stairs along y
    const int n = std::max(2, (int)std::lround((z1 - z0) / .183));
    const double dy = (y1 - y0) / n, dz = (z1 - z0) / n;
    for (int i = 0; i < n; i++) {
      const double z = up ? z0 + dz * (i + 1) : z1 - dz * i;
      block({x0, y0 + dy * i, z - .30}, {x1, y0 + dy * (i + 1), z}, sConcrete, sFloor, sPlaster);
    }
  }
  void hall();
  void office();
  void boilers();
  void chimney(double x, double y);
  void yard();
};
void Factory::hall() {
  const double X = 30, Y = 12, G = .15, T = 10.1;
  block({-X - .3, -Y - .3, -.5}, {X, Y + .3, G}, sConcrete, sFloor, sConcrete);
  // Columns, crane rails and roof beams.
  for (int i = 0; i <= 10; i++) {
    const double x = clampv(-X + 6. * i, -X + .3, X - .3);
    for (int s : {-1, 1}) {
      block({x - .25, s > 0 ? Y - .75 : -Y + .17, G}, {x + .25, s > 0 ? Y - .17 : -Y + .75, 9.4}, sConcrete);
      block({x - .22, s > 0 ? Y - 1.35 : -Y + .75, 6.7}, {x + .22, s > 0 ? Y - .75 : -Y + 1.35, 7.1}, sConcrete);
    }
    if (i == 7) {  // one gave way
      block({x - .25, -.25, G}, {x + .25, .25, 1.7}, sConcrete);
      for (int k = 0; k < 5; k++) rod({x - .16 + .08 * k, .1, 1.6}, {x - .2 + .1 * k, .12 + .05 * k, 2.1 + .1 * k}, .013, sRust);
      turned({x + 2.6, 1.0, G + .32}, {4.4, .5, .5}, sConcrete, Quat::axis({0, 0, 1}, .38) * Quat::axis({0, 1, 0}, .06));
    } else if (i && i < 10)
      block({x - .25, -.25, G}, {x + .25, .25, 9.4}, sConcrete);
    if (i == 7) {
      block({x - .18, -Y + .17, 9.4}, {x + .18, -6.2, T}, sConcrete);
      block({x - .18, 5.4, 9.4}, {x + .18, Y - .17, T}, sConcrete);
      rebar({x, -6.2, 9.6}, {x, -6.2, 10}, {0, 1, 0}, 4), rebar({x, 5.4, 9.6}, {x, 5.4, 10}, {0, -1, 0}, 4);
    } else
      block({x - .18, -Y + .17, 9.4}, {x + .18, Y - .17, T}, sConcrete);
  }
  for (int s : {-1, 1}) {
    const double y = s * (Y - 1.08);
    block({-X + .2, y - .09, 7.1}, {X - .2, y + .09, 7.55}, sRust);
    block({-X + .2, y - .03, 7.55}, {X - .2, y + .03, 7.68}, sRust);
  }
  for (double x : {-13.2, -11.4}) block({x - .17, -Y + 1.0, 7.7}, {x + .17, Y - 1.0, 8.35}, sOchre);  // the crane
  block({-13.5, 3.2, 8.35}, {-11.1, 4.9, 8.95}, sOchre);
  block({-12.75, 3.7, 7.5}, {-11.85, 4.5, 8.35}, sRust);
  for (double d : {-.12, .12}) rod({-12.3 + d, 4.1, 3.75}, {-12.3 + d, 4.1, 7.5}, .012, sRust);
  block({-12.5, 3.95, 3.3}, {-12.1, 4.25, 3.8}, sOchre);
  // Roof: precast panels, some of them on the floor by now.
  auto gone = [&](int i, int j) {
    if (i == 6 || i == 7) return j >= 2 && j <= 5;
    if (i == 5) return j == 3 || j == 4;
    if (i == 1) return j == 5 || j == 6;
    return (i == 3 && j == 1) || (i == 9 && j == 6) || (i == 0 && j == 2) || (i == 8 && j == 1);
  };
  for (int i = 0; i < 10; i++)
    for (int j = 0; j < 8; j++) {
      if (gone(i, j)) continue;
      int e = j;
      while (e + 1 < 8 && !gone(i, e + 1)) e++;
      const double x = -X + 6. * i;
      block({x, -Y + 3. * j, T}, {x + 6, -Y + 3. * (e + 1), T + .16}, sConcrete, sRoof, sPlaster);
      if (j) rebar({x + .3, -Y + 3. * j, T + .08}, {x + 5.7, -Y + 3. * j, T + .08}, {0, -1, 0}, 5);
      if (e < 7) rebar({x + .3, -Y + 3. * (e + 1), T + .08}, {x + 5.7, -Y + 3. * (e + 1), T + .08}, {0, 1, 0}, 5);
      j = e;
    }
  turned({9.6, -2.4, 1.55}, {5.6, 2.9, .16}, sConcrete, Quat::axis({0, 0, 1}, .3) * Quat::axis({0, 1, 0}, .52));
  turned({15.2, 3.6, G + .3}, {5.2, 2.8, .16}, sConcrete, Quat::axis({0, 0, 1}, -.5) * Quat::axis({1, 0, 0}, .12));
  turned({13.4, -3.8, G + .16}, {3.1, 2.7, .16}, sConcrete, Quat::axis({0, 0, 1}, 1.1) * Quat::axis({1, 0, 0}, .05));
  rubble(11.5, -1.2, G, 4.6, 70, .7), rubble(16, 2.4, G, 3, 26, .5), rubble(-21, 4.6, G, 2, 18, .4);
  // Long walls: a band of tall windows below, another one above the crane.
  for (int s : {-1, 1}) {
    std::vector<Cut> c;
    for (int i = 0; i < 10; i++) {
      const double x = -X + 6. * i;
      const bool annex = s > 0 && i < 3, shut = (s < 0 && (i == 5 || i == 8)) || (s > 0 && i == 8);
      if (annex) {
        if (i == 1) c.push_back({x + 1.2, x + 4.8, G, 3.6});
      } else if ((s < 0 && (i == 2 || i == 7)) || (s > 0 && i == 5))
        c.push_back({x + .5, x + 5.5, G, 4.4});
      else if (!shut) {
        c.push_back({x + .5, x + 5.5, 1.25, 4.4});
        if (hash01(i, s + 5, 3) < .62) bars(true, s * Y, x + .5, x + 5.5, 1.25, 4.4, 5, 4, s < 0 && i == 4 ? .2 : .78);
      }
      c.push_back({x + .5, x + 5.5, annex ? 6.0 : 5.3, 9.0});
      if (hash01(i, s + 5, 4) < .55) bars(true, s * Y, x + .5, x + 5.5, annex ? 6.0 : 5.3, 9.0, 5, 4, .72);
    }
    if (s < 0)
      wall(true, -Y, -X - .17, X - .1, -.4, T + .55, .34, sBrick, sPlaster, c);
    else
      wall(true, Y, -X - .17, X - .1, -.4, T + .55, .34, sPlaster, sBrick, c);
  }
  // West end with the large gate.
  wall(false, -X, -Y, Y, -.4, T + .55, .34, sBrick, sPlaster,
       {{-3, 3, G, 5.6}, {-10, -5, 1.4, 4.4}, {5, 10, 1.4, 4.4}, {-10, -5, 5.6, 9}, {-3.2, 3.2, 6.6, 9}, {5, 10, 5.6, 9}});
  bars(false, -X, -10, -5, 5.6, 9, 5, 4, .8), bars(false, -X, 5, 10, 1.4, 4.4, 5, 4, .7);
  turned({-X - .55, 4.7, 2.75}, {.09, 3.2, 5.2}, sGreen, Quat::axis({0, 0, 1}, .10));  // one leaf still hangs, the other fell
  turned({-X - 3.6, -3.4, .24}, {5.2, 3.2, .09}, sGreen, Quat::axis({0, 0, 1}, .5) * Quat::axis({0, 1, 0}, .03));
  // Gallery along the north side.
  const double Z = 4.7;
  slab(-X + .17, 0, 6, Y - .17, Z, Z + .22, {{-18, -14.6, 7.2, 10.4}, {-6.5, -4.6, 6, 8}}, sFloor, sPlaster);
  for (int i = 0; i <= 5; i++) {
    const double x = -29.4 + 5.85 * i;
    block({x - .15, 6.02, G}, {x + .15, 6.32, Z}, sConcrete);
    block({x - .12, 6.32, Z - .35}, {x + .12, Y - .75, Z}, sConcrete);
  }
  rebar({-17.8, 7.2, Z + .1}, {-14.8, 7.2, Z + .1}, {0, 1, 0}, 7),
      rebar({-17.8, 10.4, Z + .1}, {-14.8, 10.4, Z + .1}, {0, -1, 0}, 7);
  rail({-29.6, 6.06, Z + .22}, {-20.5, 6.06, Z + .22}), rail({-17.6, 6.06, Z + .22}, {-8, 6.06, Z + .22});
  {  // its stairs run along x
    const int n = 26;
    for (int i = 0; i < n; i++) {
      const double z = Z + .22 - (Z + .07) / n * i, x = .29 * i;
      block({x, 10.2, z - .28}, {x + .29, 11.5, z}, sConcrete, sFloor, sPlaster);
    }
  }
  // What the machines left behind.
  for (int i = 0; i < 4; i++) block({-26. + 6.3 * i, -7.6, G}, {-23.4 + 6.3 * i, -5.4, .75}, sConcrete);
  block({-19.2, -7.2, .75}, {-17.7, -5.8, 2.3}, sGreen), block({-18.9, -6.9, 2.3}, {-18.3, -6.1, 2.9}, sRust);
  rod({-29.6, -11.4, 5.0}, {29.6, -11.4, 5.0}, .11, sRust, 6), rod({-29.6, -11.4, 4.72}, {11, -11.4, 4.72}, .07, sRust, 6);
  rod({11, -11.4, 4.72}, {12.6, -11.1, 2.2}, .07, sRust, 6);
  rod({21, -9, 9.4}, {21.3, -8.7, 5.2}, .015, sRust, 4), rod({3, 5, 9.4}, {2.6, 5.1, 6.4}, .015, sRust, 4);
}
void Factory::office() {
  const double x0 = 30, x1 = 48, Y = 12, F = 3.3, G = .15, c0 = 37.5, c1 = 40.6, t = .3;
  block({x0, -Y - .3, -.5}, {x1 + .3, Y + .3, G}, sConcrete, sFloor, sConcrete);
  auto z = [&](int k) { return G + F * k; };
  for (int k = 1; k <= 4; k++) {
    const Skin top = k == 4 ? sRoof : sFloor;
    std::vector<std::array<double, 4>> h{{c0 + .08, c1 - .08, 9.15, 11.85}};  // the lift
    if (k < 4) h.push_back({43.2, 47.85, -11.85, -6.1});                      // stairs
    if (k >= 2) h.push_back({31.9, 35.6, 1.2, 4.9});                          // three floors broken through
    if (k == 4) h.push_back({43.6, x1 + .2, 6.6, Y + .2});                    // the corner that came down
    if (k == 3) h.push_back({45.6, x1 + .2, 8.4, Y + .2});
    slab(x0 + .17, x1, -Y, Y, z(k) - .22, z(k), h, top, sPlaster);
    if (k >= 2) {
      rebar({32, 1.2, z(k) - .1}, {35.5, 1.2, z(k) - .1}, {0, 1, 0}, 8),
          rebar({32, 4.9, z(k) - .1}, {35.5, 4.9, z(k) - .1}, {0, -1, 0}, 8);
      rebar({31.9, 1.3, z(k) - .1}, {31.9, 4.8, z(k) - .1}, {1, 0, 0}, 6);
    }
  }
  rebar({43.6, 6.8, z(4) - .1}, {43.6, 11.8, z(4) - .1}, {1, 0, 0}, 12),
      rebar({43.8, 6.6, z(4) - .1}, {47.8, 6.6, z(4) - .1}, {0, 1, 0}, 9);
  rubble(33.8, 3, G, 2.3, 60, .6), rubble(46.2, 10.2, z(2), 1.7, 26, .4), rubble(50.4, 11, 0, 3.2, 60, .8);
  turned({33.5, 2.6, 1.0}, {2.8, 2.6, .22}, sConcrete, Quat::axis({0, 0, 1}, .5) * Quat::axis({0, 1, 0}, .55));
  turned({50.2, 9.4, .7}, {3.4, 2.6, .22}, sConcrete, Quat::axis({0, 0, 1}, .9) * Quat::axis({1, 0, 0}, .35));
  // Outer walls.
  for (int s : {-1, 1}) {
    std::vector<Cut> c;
    for (int k = 0; k < 4; k++) {
      const bool open = s > 0 && k == 3;
      c.push_back({32.6, 35.4, z(k) + .9, z(k) + 2.5});
      if (s < 0) c.push_back({c0 + .5, c1 - .5, k ? z(k) + .9 : G, z(k) + 2.5});
      if (open)
        c.push_back({43.6, x1 + .3, z(k) - .1, 20});
      else if (s < 0)
        c.push_back({44.4, 46.8, z(k) + 1.9, z(k) + 3.1});  // half-landings
      else
        c.push_back({42.6, 45.8, z(k) + (k ? .9 : 0), z(k) + 2.5});
      if (s > 0 && k < 3) c.push_back({c0 + .7, c1 - .7, z(k) + .9, z(k) + 2.5});
    }
    if (s < 0)
      wall(true, -Y, x0 - .1, x1, -.4, z(4) + .6, t, sBrick, sOffice, c);
    else
      wall(true, Y, x0 - .1, x1, -.4, z(4) + .6, t, sOffice, sBrick, c);
  }
  {
    std::vector<Cut> c;
    for (int k = 0; k < 4; k++)
      for (int j = 0; j < 4; j++) {
        const double y = -Y + 6. * j;
        if (j == 0) continue;
        if (k == 3 && j == 3)
          c.push_back({6.6, Y + .3, z(3) - .1, 20});
        else if (k == 0 && j == 2)
          c.push_back({y + .9, y + 5.1, G, z(0) + 2.6});
        else if ((k == 1 && j == 2) || (k == 2 && j == 1))
          c.push_back({y + .7, y + 5.3, z(k) + .35, z(k) + 2.6});  // no frame left, a wide gap
        else
          c.push_back({y + .7, y + 2.5, z(k) + .9, z(k) + 2.5}), c.push_back({y + 3.5, y + 5.3, z(k) + .9, z(k) + 2.5});
      }
    wall(false, x1, -Y - .15, Y + .15, -.4, z(4) + .6, t, sOffice, sBrick, c);
    for (int k = 0; k < 4; k++) {
      if (k != 2) bars(false, x1, -5.3, -3.5, z(k) + .9, z(k) + 2.5, 2, 2, .8);
      if (k != 3) bars(false, x1, 9.5, 11.3, z(k) + .9, z(k) + 2.5, 2, 2, .7);
    }
  }
  // The wall between hall and offices.
  wall(false, x0, -Y + .15, Y - .15, -.4, z(4) + .6, .34, sPlaster, sOffice,
       {{-1.7, 1.7, G, 3.0},
        {-9.6, -6.6, z(1) + .5, z(1) + 2.6},
        {7.0, 9.4, z(1) + .9, z(1) + 2.5},
        {1.9, 4.2, z(2) + .5, z(2) + 2.4},
        {-9.6, -7.2, z(3) + .9, z(3) + 2.5},
        {1.6, 4.4, z(3) + .9, z(3) + 2.5}});
  // Rooms on both sides of the corridor; the doors are gone.
  for (int k = 0; k < 4; k++) {
    const double a = z(k), e = z(k + 1) - .22;
    std::vector<Cut> w, o;
    for (int j = 0; j < 4; j++) {
      const double y = -Y + 6. * j;
      if (!(k == 0 && j == 1)) w.push_back({y + 2.3, y + 3.4, a, a + 2.1});
      if ((k + j) % 3 == 1) w.push_back({y + 3.9, y + 5.5, a + .5, a + 2.2});
      if (j == 0)
        o.push_back({y + .5, y + 2.1, a, a + 2.3});
      else if (!(k == 3 && j == 3))
        o.push_back({y + 2.3, y + 3.4, a, a + 2.1});
      if (j && (k + j) % 3 == 2) o.push_back({y + 3.8, y + 5.6, a + .4, a + 2.3});
    }
    w.push_back({-1.7, 1.7, k ? a + 9 : a, k ? a + 9 : a + 2.6});
    if (k == 3) w.push_back({1.5, 5.2, a, a + 2.5});  // knocked through
    if (k == 0) o.push_back({1.2, 4.8, a, a + 2.6});
    if (k == 3) o.push_back({6.6, Y, a, 30});
    wall(false, c0, -Y + .15, Y - .15, a, e, .16, sOffice, sOffice, w),
        wall(false, c1, -Y + .15, Y - .15, a, e, .16, sOffice, sOffice, o);
    for (int j = 1; j < 4; j++) {
      const double y = -Y + 6. * j;
      const Skin n = j == 3 ? sTiles : sOffice;
      std::vector<Cut> cw, co;
      if (k == 0 && j == 2) cw.push_back({x0, c0, a, e});
      if ((k + j) % 2 == 0 && j != 3) cw.push_back({31.6, 34.2, a + (k == 2 ? .6 : 0), a + 2.3});
      if ((k + j) % 2 == 1 && j > 1) co.push_back({43.2, 45.6, a + (k == 1 ? .6 : 0), a + 2.3});
      if (k == 3 && j == 3) co.push_back({43.0, x1, a, 30});
      if (!(k == 0 && j == 2)) wall(true, y, x0 + .17, c0 - .08, a, e, .14, sOffice, n, cw);
      wall(true, y, c1 + .08, x1 - .15, a, e, .14, sOffice, sOffice, co);
    }
    // The shaft in the middle.
    wall(true, 9.07, c0 + .08, c1 - .08, a, e, .16, sOffice, sConcrete, {{c0 + .65, c1 - .65, a, a + 2.4}});
    // Stairs: two flights and a landing.
    if (k < 3) {
      const double m = (z(k) + z(k + 1)) / 2;
      flight(45.6, 47.8, -9.0, -6.1 + .0, z(k), m, false);
      block({43.2, -11.85, m - .2}, {47.85, -9.0 - 1.35, m}, sConcrete, sFloor, sPlaster);
      block({45.6, -9.0 - 1.36, m - .2}, {47.85, -9.0, m}, sConcrete, sFloor, sPlaster);
      flight(43.2, 45.3, -10.35, -6.6, m, z(k + 1), true);
    }
    if (k == 1 || k == 2) {
      block({41.4, -.2, a}, {42.0, 1.6, a + .75}, sWood), block({31, -4.4, a}, {31.5, -3.2, a + 1.9}, sGreen);
      turned({33.6, -9.2, a + .38}, {1.5, .7, .76}, sWood, Quat::axis({0, 0, 1}, .4));
    }
    rubble(39, -4 + 2.2 * k, a, 1.0, 9, .16), rubble(44.4, 2.2, a, 1.4, 12, .2), rubble(33.5, -8, a, 1.5, 12, .18);
  }
  // On the roof.
  block({c0 - .3, 8.8, z(4)}, {c0 + .08, 12, z(4) + 2.2}, sBrick),
      block({c1 - .08, 8.8, z(4)}, {c1 + .3, 12, z(4) + 2.2}, sBrick);
  block({c0 - .3, 8.8, z(4) + 2.2}, {c1 + .3, 9.2, z(4) + 2.4}, sConcrete);
  for (double y : {-8., -3.5}) block({34, y, z(4)}, {35.2, y + 1.2, z(4) + 1.1}, sSheet);
  rod({45, -4, z(4)}, {45, -4, z(4) + 7}, .05, sRust, 6), rod({45, -4.9, z(4) + 6}, {45, -3.1, z(4) + 6}, .02, sRust);
  rod({45, -4.7, z(4) + 5.2}, {45, -3.3, z(4) + 5.2}, .02, sRust);
}
void Factory::boilers() {
  const double x0 = -30, x1 = -12, y0 = 12, y1 = 22, H = 5.2, G = .1;
  block({x0 - .3, y0 + .3, -.5}, {x1 + .3, y1 + .3, G}, sConcrete, sFloor, sConcrete);
  wall(true, y1, x0 - .15, x1 + .15, -.4, H + .4, .3, sPlaster, sBrick,
       {{-28, -24.8, 1.3, 3.9}, {-22.6, -19.4, 1.3, 3.9}, {-17.2, -14, 1.3, 3.9}});
  bars(true, y1, -28, -24.8, 1.3, 3.9, 4, 3, .8), bars(true, y1, -17.2, -14, 1.3, 3.9, 4, 3, .6);
  wall(false, x0, y0 + .17, y1 - .15, -.4, H + .4, .3, sBrick, sPlaster, {{14.8, 18.6, G, 4.1}});
  wall(false, x1, y0 + .17, y1 - .15, -.4, H + .4, .3, sPlaster, sBrick, {{15.6, 19.2, G, 3.6}});
  for (int i = 0; i < 4; i++) block({x0 + 3.4 + 3.7 * i, y0 + .17, H - .45}, {x0 + 3.7 + 3.7 * i, y1 - .15, H}, sConcrete);
  slab(x0 + .15, x1 - .15, y0 + .17, y1 - .15, H, H + .15, {{-23, -16.4, 14.4, 19.5}}, sRoof, sPlaster);
  rebar({-23, 14.6, H + .08}, {-23, 19.3, H + .08}, {1, 0, 0}, 9),
      rebar({-22.8, 19.5, H + .08}, {-16.6, 19.5, H + .08}, {0, -1, 0}, 10);
  rubble(-19.6, 17, G, 2.2, 34, .5);
  for (int i = 0; i < 2; i++) {  // boilers lying on saddles
    const double y = 20.4 - 0 * i, x = -28.4 + 9.3 * i;
    rod({x, y, 1.55}, {x + 4.6, y, 1.55}, 1.05, i ? sRust : sGreen, 12);
    for (double q : {.8, 3.7}) block({x + q - .15, y - .8, G}, {x + q + .15, y + .8, .9}, sConcrete);
    rod({x + 2.3, y, 2.5}, {x + 2.3, y, 4.7}, .14, sRust, 6);
  }
  rod({-29.6, 13.2, 3.9}, {-12.4, 13.2, 3.9}, .16, sRust, 8);
}
void Factory::chimney(double x, double y) {
  const int n = 12;
  const double zs[6] = {-.4, 3.9, 8.8, 14.5, 21, 27}, ro[6] = {2.3, 2.24, 2.12, 1.98, 1.84, 1.72},
               ri[6] = {1.92, 1.9, 1.78, 1.64, 1.5, 1.4};
  for (int k = 0; k < 5; k++)
    for (int i = 0; i < n; i++) {
      if (k == 0 && (i % 6 == 0 || i % 6 == 5)) continue;  // openings to the east and west, where the flue came in
      if (k == 4 && (i == 3 || i == 4)) continue;          // the rim has crumbled
      const double a = 2 * kPi * i / n, e = 2 * kPi * (i + 1) / n;
      auto P = [&](double r, double t, double z) { return V3{x + r * std::cos(t), y + r * std::sin(t), z}; };
      const size_t f = b.w.faces.size();
      b.loft({P(ri[k], a, zs[k]), P(ro[k], a, zs[k]), P(ro[k], e, zs[k]), P(ri[k], e, zs[k])},
             {P(ri[k + 1], a, zs[k + 1]), P(ro[k + 1], a, zs[k + 1]), P(ro[k + 1], e, zs[k + 1]), P(ri[k + 1], e, zs[k + 1])},
             sBrick.c, sBrick.c);
      const V3 m{std::cos((a + e) / 2), std::sin((a + e) / 2), 0};
      skin(f, [&](V3 q) { return dot(q, m) < -.7 ? shade(sBrick, .72) : sBrick; });
    }
  for (double z : {6., 12., 18., 24.}) {  // iron hoops
    const double r = 2.27 - (z - 2.5) * .0216;
    for (int i = 0; i < n; i++) {
      const double a = 2 * kPi * i / n, e = 2 * kPi * (i + 1) / n;
      rod({x + r * std::cos(a), y + r * std::sin(a), z}, {x + r * std::cos(e), y + r * std::sin(e), z}, .04, sRust);
    }
  }
}
void Factory::yard() {
  // Perimeter of concrete panels; a few lie flat.
  const double X0 = -58, X1 = 62, Y0 = -42, Y1 = 38;
  auto side = [&](bool alongX, double c, double from, double to) {
    for (double t = from; t < to - 1; t += 3) {
      const double k = hash01(uint32_t(int(t) + 500), uint32_t(int(c) + 500), 5);
      const V3 p = alongX ? V3{t + 1.5, c, 0} : V3{c, t + 1.5, 0};
      const V3 s = alongX ? V3{2.92, .14, 2.7} : V3{.14, 2.92, 2.7};
      const double g = b.w.ground(p.x, p.y);
      if (k < .06) continue;
      if (k < .13)
        turned({p.x + (alongX ? 0 : 1.3), p.y + (alongX ? 1.3 : 0), g + .12}, alongX ? V3{2.92, 2.5, .14} : V3{2.5, 2.92, .14},
               sConcrete, Quat::axis({b.rnd(-1, 1), b.rnd(-1, 1), 0}, .05));
      else
        turned({p.x, p.y, g + .95}, s, sConcrete, Quat::axis(alongX ? V3{1, 0, 0} : V3{0, 1, 0}, b.rnd(-.03, .03)));
      const V3 q = alongX ? V3{t, c, 0} : V3{c, t, 0};
      block({q.x - .11, q.y - .11, g - .4}, {q.x + .11, q.y + .11, g + 2.45}, sConcrete);
    }
  };
  side(true, Y1, X0, X1), side(false, X1, Y0, Y1), side(false, X0, Y0, -8), side(false, X0, 1, Y1), side(true, Y0, X0, 6),
      side(true, Y0, 15, X1);
  // Shipping containers: 6.06 by 2.44 by 2.59 metres.
  auto box = [&](double x, double y, double z, double yaw, Skin s, bool open) {
    const Quat q = Quat::axis({0, 0, 1}, yaw);
    auto P = [&](V3 p) { return V3{x, y, z} + q.rot(p); };
    turned(P({0, 0, .08}), {6.06, 2.44, .16}, sWood, q), turned(P({0, 0, 2.55}), {6.06, 2.44, .08}, s, q);
    for (int k : {-1, 1}) turned(P({0, k * 1.19, 1.33}), {5.8, .05, 2.36}, s, q);
    for (int i : {-1, 1})
      for (int k : {-1, 1}) turned(P({i * 2.96, k * 1.15, 1.33}), {.14, .14, 2.36}, s, q);
    if (!open) turned(P({-2.98, 0, 1.33}), {.05, 2.2, 2.36}, s, q);
    for (int k : {-1, 1}) turned(P({3.0 + .45, k * 1.62, 1.33}), {.05, 1.15, 2.3}, s, q * Quat::axis({0, 0, 1}, k * -.9));
  };
  box(-4, -24, 0, .12, sOchre, true), box(3.6, -28.2, 0, 1.35, sBlue, true), box(-4.2, -23.8, 2.62, .30, sGreen, true);
  box(22, 27, 0, -.5, sSheet, true);
  // Sewer pipes, two metres wide.
  auto pipe = [&](V3 c, double yaw, double L) {
    const Quat q = Quat::axis({0, 0, 1}, yaw);
    const int n = 12;
    for (int i = 0; i < n; i++) {
      const double a = 2 * kPi * i / n, e = 2 * kPi * (i + 1) / n;
      auto P = [&](double x, double r, double t) { return c + q.rot({x, r * std::cos(t), r * std::sin(t)}); };
      const size_t f = b.w.faces.size();
      b.loft({P(-L / 2, .95, a), P(-L / 2, 1.1, a), P(-L / 2, 1.1, e), P(-L / 2, .95, e)},
             {P(L / 2, .95, a), P(L / 2, 1.1, a), P(L / 2, 1.1, e), P(L / 2, .95, e)}, sConcrete.c, sConcrete.c);
      skin(f, [&](V3) { return sConcrete; });
    }
  };
  pipe({27, -27, 1.05}, 1.45, 2.6), pipe({29.3, -26.7, 1.05}, 1.45, 2.6), pipe({28.1, -26.9, 2.95}, 1.45, 2.6),
      pipe({33.2, -24, 1.05}, .5, 2.6);
  // Water tower.
  const double tx = -46, ty = -22;
  for (int i : {-1, 1})
    for (int k : {-1, 1}) {
      rod({tx + 2.4 * i, ty + 2.4 * k, -.3}, {tx + 1.7 * i, ty + 1.7 * k, 13}, .13, sRust, 6);
      block({tx + 2.4 * i - .4, ty + 2.4 * k - .4, -.4}, {tx + 2.4 * i + .4, ty + 2.4 * k + .4, .35}, sConcrete);
    }
  for (double z : {4.2, 8.6}) {
    const double r = 2.4 - .7 * z / 13;
    for (int i : {-1, 1})
      rod({tx - r, ty + r * i, z}, {tx + r, ty + r * i, z}, .05, sRust),
          rod({tx + r * i, ty - r, z}, {tx + r * i, ty + r, z}, .05, sRust);
  }
  for (int i : {-1, 1})
    rod({tx - 2.35, ty + 2.35 * i, .5}, {tx + 2.17, ty + 2.17 * i, 4.2}, .025, sRust),
        rod({tx + 2.17 * i, ty + 2.17, 4.2}, {tx + 1.94 * i, ty - 1.94, 8.6}, .025, sRust);
  rod({tx, ty, 13}, {tx, ty, 17.2}, 2.7, sSheet, 16);
  {
    const size_t f = b.w.faces.size();
    b.cone({tx, ty, 17.2}, 2.85, .2, 1.2, 16, sRust.c, sRust.c), skin(f, [&](V3) { return sRust; });
  }
  rod({tx, ty, -.3}, {tx, ty, 13}, .16, sRust, 8);
  // Pipe bridge from the boiler house to the tower side.
  for (double y : {-16., -6., 4., 13.}) {
    if (y == 4.) continue;
    block({-41.2, y - .12, -.3}, {-40.9, y + .12, 5.4}, sRust), block({-39.4, y - .12, -.3}, {-39.1, y + .12, 5.4}, sRust);
    block({-41.4, y - .1, 5.4}, {-38.9, y + .1, 5.6}, sRust);
  }
  rod({-40.7, -20, 5.85}, {-40.7, 13.6, 5.85}, .26, sSheet, 8), rod({-39.8, -13, 5.78}, {-39.8, 13.6, 5.78}, .19, sRust, 8);
  rod({-39.8, -13, 5.78}, {-39.3, -16.4, .4}, .19, sRust, 8);
  // Odds and ends.
  const double drums[9][3] = {
      {-34.9, -9.6, 0},  {-34.2, -9.9, 0},   {-34.6, -8.9, 0},    {-33.5, -10.1, 0}, {-33.9, -9.2, 0},
      {-32.8, -8.5, .4}, {-35.4, -7.6, 1.9}, {-32.6, -10.9, 2.7}, {-34.3, -6.7, 5.6}};  // x, y, turn; 5 stand
  for (int i = 0; i < 9; i++) {
    const double x = drums[i][0], y = drums[i][1], a = drums[i][2];
    if (i < 5)
      rod({x, y, 0}, {x, y, .88}, .29, i & 1 ? sBlue : sRust, 12);
    else
      rod({x, y, .29}, {x + .88 * std::cos(a), y + .88 * std::sin(a), .29}, .29, i == 6 ? sBlue : sRust, 12);
  }
  for (int i = 0; i < 6; i++) {
    turned({19.5 + b.rnd(-.06, .06), -16.2 + b.rnd(-.06, .06), .07 + .145 * i}, {1.2, .8, .025}, sWood,
           Quat::axis({0, 0, 1}, .2));
    for (double k : {-.35, 0., .35})
      turned({19.5 - k * std::sin(.2), -16.2 + k * std::cos(.2), .02 + .145 * i}, {1.2, .1, .08}, sWood,
             Quat::axis({0, 0, 1}, .2));
  }
  rubble(56, 11, 0, 3, 30, .6), rubble(-6, 26, 0, 3.4, 44, .7), rubble(24, -34, 0, 2.6, 26, .5);
  for (double x : {-24., 6., 36.}) {  // lamp posts along the road
    rod({x, -19, -.3}, {x, -19, 7.4}, .09, sConcrete, 6), rod({x, -19, 7.35}, {x, -17.2, 7.7}, .04, sRust);
    block({x - .12, -17.5, 7.62}, {x + .12, -16.8, 7.78}, sSheet);
  }
}
}  // namespace
void factory(Build& b) {
  Factory f(b);
  f.hall(), f.office(), f.boilers(), f.chimney(-36, 17), f.yard();
}
}  // namespace fpv
