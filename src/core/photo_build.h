// What the buildings of all photographic maps are made of: walls with openings, slabs, rods, stairs, rubble. Sizes in metres.
// Their surfaces carry photographs and baked light, see render/real.h.
#pragma once
#include "scenery_build.h"
namespace fpv::photo {
struct Skin {
  uint8_t mat;
  C c;
};
inline const Skin sConcrete{rConcrete, {126, 121, 113}}, sFloor{rFloor, {104, 98, 89}}, sPlaster{rPlaster, {168, 162, 147}},
    sOffice{rOffice, {172, 170, 154}}, sBrick{rBrick, {114, 84, 71}}, sRust{rRust, {92, 60, 43}}, sSheet{rSheet, {118, 104, 90}},
    sWood{rWood, {104, 88, 70}}, sTiles{rTiles, {164, 167, 158}}, sRoof{rRoof, {80, 78, 73}}, sRubble{rRubble, {118, 110, 99}},
    sGreen{rSheet, {74, 98, 84}}, sBlue{rSheet, {66, 88, 112}}, sOchre{rSheet, {146, 104, 58}};
struct Cut {
  double a, b, z0, z1;
};  // an opening: from a to b along the wall, z0 to z1
struct Works {
  Build& b;
  explicit Works(Build& x) : b(x) {}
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
  void rail(V3 a, V3 e, double h = 1.0, Skin k = sRust) {
    const double L = len(e - a);
    const int n = std::max(1, (int)std::lround(L / 1.8));
    for (int i = 0; i <= n; i++) rod(a + (e - a) * (double(i) / n), a + (e - a) * (double(i) / n) + V3{0, 0, h}, .022, k);
    for (double z : {h, h * .5}) rod(a + V3{0, 0, z}, e + V3{0, 0, z}, .02, k);
  }
  // Scaffold along x, .9 m deep.
  void scaffold(double x0, double x1, double y, int levels, Skin steel, Skin board, double from = .05) {
    const double w = .9, h = 2.0;
    const int n = (int)std::lround((x1 - x0) / 2.57);
    const double dx = (x1 - x0) / n, H = from + levels * h + 1.05;
    for (int i = 0; i <= n; i++)
      for (double d : {0., w}) rod({x0 + dx * i, y + d, from}, {x0 + dx * i, y + d, H}, .024, steel);
    for (int k = 1; k <= levels; k++) {
      const double z = from + .1 + h * k;
      block({x0, y + .03, z - .05}, {x1, y + w - .03, z}, board, board, board);
      if (k <= levels)
        for (double q : {.5, 1.0}) rod({x0, y, z + q}, {x1, y, z + q}, .02, steel);
      block({x0, y - .01, z}, {x1, y + .02, z + .15}, board);
      for (int i = 0; i <= n; i += 1) rod({x0 + dx * i, y, z - .06}, {x0 + dx * i, y + w, z - .06}, .02, steel);
      const int d = (k * 2) % n;
      rod({x0 + dx * d, y - .03, z - h}, {x0 + dx * (d + 1), y - .03, z}, .02, steel);
    }
  }
  // Fills a rectangular opening above an arch: from its springing zs up to zt. Pointed, or round when rise is about half its width.
  void arch(bool alongX, double c, double a, double e, double zs, double zt, double th, double rise, Skin low, Skin high, Skin rim,
            bool pointed = true, int n = 4) {
    const double h = (e - a) / 2, m = (a + e) / 2;
    for (int s : {-1, 1})
      for (int i = 0; i < n; i++) {
        auto P = [&](int k) {
          const double t = double(k) / n, g = kPi - t * (pointed ? kPi / 3 : kPi / 2), r = pointed ? 2 * h : h,
                       x = (pointed ? h : 0) + r * std::cos(g), z = std::sin(g) / (pointed ? .8660254 : 1);
          return std::pair<double, double>{m - s * (k == n ? 0. : x), zs + rise * z};
        };
        const auto [x0, z0] = P(i);
        const auto [x1, z1] = P(i + 1);
        if (zt - std::min(z0, z1) < .02) continue;
        auto Q = [&](double x, double z, double d) { return alongX ? V3{x, c + d, z} : V3{c + d, x, z}; };
        std::vector<V3> u, v;
        for (int k = 0; k < 2; k++) {
          const double d = k ? th / 2 : -th / 2;
          (k ? v : u) = std::vector<V3>{Q(x0, z0, d), Q(x1, z1, d), Q(x1, std::max(zt, z1 + .01), d), Q(x0, zt, d)};
        }
        const size_t f = b.w.faces.size();
        b.loft(u, v, low.c, low.c);
        skin(f, [&](V3 q) {
          const double k = alongX ? q.y : q.x;
          return k < -.9 ? low : k > .9 ? high : rim;
        });
      }
  }
  struct Arch {
    double a, e, z0, zs, rise;
    bool pointed = true;
  };
  // A wall whose openings end in arches.
  void arcade(bool alongX, double c, double from, double to, double z0, double z1, double th, Skin low, Skin high, Skin rim,
              const std::vector<Arch>& holes, std::vector<Cut> cuts = {}, int n = 4) {
    for (auto& h : holes) cuts.push_back({h.a, h.e, h.z0, h.zs + h.rise + .02});
    wall(alongX, c, from, to, z0, z1, th, low, high, cuts, rim);
    for (auto& h : holes) arch(alongX, c, h.a, h.e, h.zs, h.zs + h.rise + .02, th, h.rise, low, high, rim, h.pointed, n);
  }
  // Ceiling like a tunnel with an arch as its section, from p to q along x or y.
  void vault(bool alongX, double p, double q, double mid, double half, double zs, double rise, double th, Skin in, Skin out, bool pointed = true,
             int n = 4) {
    for (int s : {-1, 1})
      for (int i = 0; i < n; i++) {
        auto P = [&](int k, double g_) {
          const double t = double(k) / n, g = kPi - t * (pointed ? kPi / 3 : kPi / 2), r = pointed ? 2 * half : half,
                       x = (pointed ? half : 0) + r * std::cos(g), z = std::sin(g) / (pointed ? .8660254 : 1);
          const double nx = std::cos(g), nz = std::sin(g);
          return std::pair<double, double>{mid - s * ((k == n ? 0. : x) + (k == n ? 0. : nx * g_)), zs + rise * z + (k == n ? g_ * 1.15 : nz * g_)};
        };
        std::vector<V3> u, v;
        const std::pair<double, double> c[4] = {P(i, 0), P(i + 1, 0), P(i + 1, th), P(i, th)};
        for (auto& [y, z] : c) u.push_back(alongX ? V3{p, y, z} : V3{y, p, z}), v.push_back(alongX ? V3{q, y, z} : V3{y, q, z});
        const size_t f = b.w.faces.size();
        b.loft(u, v, in.c, in.c);
        skin(f, [&](V3 k) { return k.z < -.05 ? in : out; });
      }
  }
  // Any prism between two outlines, all in one skin (top: faces that look up).
  void prism(std::vector<V3> u, std::vector<V3> v, Skin s, Skin top) {
    const size_t f = b.w.faces.size();
    b.loft(u, v, s.c, s.c);
    skin(f, [&](V3 k) { return k.z > .12 ? top : s; });
  }
  // A pipe to fly through, lying along x before it is turned. r: inside.
  void pipe(V3 c, double yaw, double L, double r, double th, Skin s, int n = 12) {
    const Quat q = Quat::axis({0, 0, 1}, yaw);
    for (int i = 0; i < n; i++) {
      const double a = 2 * kPi * i / n, e = 2 * kPi * (i + 1) / n;
      auto P = [&](double x, double k, double t) { return c + q.rot({x, k * std::cos(t), k * std::sin(t)}); };
      const size_t f = b.w.faces.size();
      b.loft({P(-L / 2, r, a), P(-L / 2, r + th, a), P(-L / 2, r + th, e), P(-L / 2, r, e)},
             {P(L / 2, r, a), P(L / 2, r + th, a), P(L / 2, r + th, e), P(L / 2, r, e)}, s.c, s.c);
      skin(f, [&](V3) { return s; });
    }
  }
  // Outside wall of a finished house from a to e (its outside is on the right hand): windows are glass behind the wall face.
  struct Pane {
    double a, b, z0, z1;
    bool open = false;  // no glass: a way in
  };
  void front(bool alongX, double c, double from, double to, double z0, double z1, double th, int out, Skin s, Skin in,
             const std::vector<Pane>& panes, Skin glass, Skin frame) {
    std::vector<Cut> cuts;
    for (auto& p : panes) cuts.push_back({p.a, p.b, p.z0, p.z1});
    wall(alongX, c, from, to, z0, z1, th, out < 0 ? s : in, out < 0 ? in : s, cuts, s);
    auto B = [&](double a0, double a1, double d0, double d1, double za, double zb, Skin k) {  // d: depth behind the outside
      const double o = c + out * th / 2, p = o - out * d0, q = o - out * d1, lo = std::min(p, q), hi = std::max(p, q);
      alongX ? block({a0, lo, za}, {a1, hi, zb}, k) : block({lo, a0, za}, {hi, a1, zb}, k);
    };
    for (auto& p : panes) {
      if (p.open) continue;
      B(p.a, p.b, th * .55, th * .55 + .05, p.z0, p.z1, glass);
      if (p.z1 - p.z0 > .8) B(p.a - .06, p.b + .06, -.06, .10, p.z0 - .07, p.z0, frame);  // sill
      B((p.a + p.b) / 2 - .035, (p.a + p.b) / 2 + .035, th * .55 - .06, th * .55, p.z0, p.z1, frame);
    }
  }

  void flight(double x0, double x1, double y0, double y1, double z0, double z1, bool up) {  // stairs along y
    const int n = std::max(2, (int)std::lround((z1 - z0) / .183));
    const double dy = (y1 - y0) / n, dz = (z1 - z0) / n;
    for (int i = 0; i < n; i++) {
      const double z = up ? z0 + dz * (i + 1) : z1 - dz * i;
      block({x0, y0 + dy * i, z - .30}, {x1, y0 + dy * (i + 1), z}, sConcrete, sFloor, sPlaster);
    }
  }
};
}  // namespace fpv::photo
