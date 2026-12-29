// Low-poly scenery built from convex solids. Local axes: x forward (direction of travel for
// things you fly through), y left, z up, origin on the ground.
#include <functional>
#include <map>
#include <stdexcept>
#include "world.h"
namespace fpv {
namespace {
using C = Color3;
const C kBark{104, 76, 54}, kWood{146, 106, 68}, kDarkWood{98, 68, 46}, kStone{158, 152, 142}, kStone2{136, 130, 122},
    kPlaster{232, 222, 200}, kRoof{172, 82, 58}, kSlate{88, 96, 110}, kWhite{240, 238, 232}, kBarn{160, 52, 44},
    kGlass{88, 126, 146}, kHay{216, 180, 92}, kIron{70, 74, 80};

struct Build {
  World& w;
  const PropDef& d;
  V3 o;
  Quat q;
  double s;
  uint32_t k = 0;
  Build(World& w_, const PropDef& d_) : w(w_), d(d_), o(d_.pos), q(Quat::axis({0, 0, 1}, d_.yaw)), s(d_.scale) {}
  double rnd() { return hash01(d.seed, ++k, 91); }
  double rnd(double a, double b) { return a + (b - a) * rnd(); }
  C vary(C c, double amt = 0.06) {
    double f = 1 + (rnd() * 2 - 1) * amt;
    auto m = [&](int v) { return (uint8_t)clampv(v * f, 0.0, 255.0); };
    return {m(c.r), m(c.g), m(c.b)};
  }
  V3 at(V3 p) const { return o + q.rot(p * s); }
  // Joins two rings of equal size. Side colour varies a little per face, which gives the hand-cut look.
  void loft(std::vector<V3> a, std::vector<V3> b, C side, C top, bool hard = true, double jitter = 0.05) {
    std::vector<std::vector<V3>> p;
    std::vector<C> c;
    for (auto& v : a) v = at(v);
    for (auto& v : b) v = at(v);
    size_t n = a.size();
    for (size_t i = 0; i < n; i++) {
      p.push_back({a[i], a[(i + 1) % n], b[(i + 1) % n], b[i]});
      c.push_back(vary(side, jitter));
    }
    p.push_back(a);
    c.push_back(side);
    p.push_back(b);
    c.push_back(vary(top, jitter));
    w.addSolid(p, c, hard);
  }
  // Box centred at c with full size z and rotation r; taper shrinks the top.
  void box(V3 c, V3 z, C col, Quat r = {}, double taper = 1, bool hard = true) {
    V3 h = z * 0.5;
    std::vector<V3> a, b;
    for (auto [x, y] : {std::pair<int, int>{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}) {
      a.push_back(c + r.rot({x * h.x, y * h.y, -h.z}));
      b.push_back(c + r.rot({x * h.x * taper, y * h.y * taper, h.z}));
    }
    loft(a, b, col, col, hard, 0.04);
  }
  void cone(V3 base, double r0, double r1, double h, int n, C side, C top, Quat r = {}, bool hard = true) {
    double ph = rnd() * 6.28;
    std::vector<V3> a, b;
    for (int i = 0; i < n; i++) {
      double t = ph + 2 * kPi * i / n;
      a.push_back(base + r.rot({r0 * std::cos(t), r0 * std::sin(t), 0}));
      b.push_back(base + r.rot({std::max(r1, 0.01) * std::cos(t), std::max(r1, 0.01) * std::sin(t), h}));
    }
    loft(a, b, side, top, hard, 0.07);
  }
  void beam(V3 a, V3 b, double r, C col, int n = 6, double r1 = -1) {
    V3 d_ = b - a, z = norm(d_), ax = cross({0, 0, 1}, z);
    double an = std::atan2(len(ax), z.z);
    cone(a, r, r1 < 0 ? r : r1, len(d_), n, col, col, len(ax) > 1e-6 ? Quat::axis(ax, an) : Quat{});
  }
  // Gable roof: ridge along x or y, over a rectangle.
  void gable(V3 c, double lx, double ly, double h, C col, bool ridgeX = true) {
    std::vector<V3> a, b;
    if (ridgeX) {
      a = {{-lx / 2, -ly / 2, 0}, {-lx / 2, ly / 2, 0}, {-lx / 2, 0, h}};
      b = {{lx / 2, -ly / 2, 0}, {lx / 2, ly / 2, 0}, {lx / 2, 0, h}};
    } else {
      a = {{-lx / 2, -ly / 2, 0}, {lx / 2, -ly / 2, 0}, {0, -ly / 2, h}};
      b = {{-lx / 2, ly / 2, 0}, {lx / 2, ly / 2, 0}, {0, ly / 2, h}};
    }
    for (auto& v : a) v += c;
    for (auto& v : b) v += c;
    loft(a, b, col, col);
  }
  // Irregular faceted lump: a ball cut by random planes. Used for rocks and leaves.
  void lump(V3 c, V3 r, C col, int cuts = 14, double rough = 0.22, bool hard = true) {
    struct P {
      V3 n;
      double d;
    };
    std::vector<P> pl;
    double ph = rnd() * 6.28;
    for (int i = 0; i < cuts; i++) {
      double z = 1 - 2 * (i + 0.5) / cuts, t = ph + i * 2.399963, m = std::sqrt(1 - z * z);
      V3 n = norm(V3{m * std::cos(t) + rnd(-.25, .25), m * std::sin(t) + rnd(-.25, .25), z + rnd(-.2, .2)});
      pl.push_back({n, 0.86 - rough * rnd()});
    }
    std::vector<std::vector<V3>> polys;
    std::vector<C> cols;
    for (size_t i = 0; i < pl.size(); i++) {
      V3 n = pl[i].n, u = norm(cross(n, std::fabs(n.z) < 0.8 ? V3{0, 0, 1} : V3{1, 0, 0})), v = cross(n, u), m = n * pl[i].d;
      std::vector<V3> p{m + u * 3 + v * 3, m - u * 3 + v * 3, m - u * 3 - v * 3, m + u * 3 - v * 3};
      for (size_t j = 0; j < pl.size() && p.size() >= 3; j++) {
        if (j == i) continue;
        std::vector<V3> o2;
        for (size_t a = 0; a < p.size(); a++) {
          V3 A = p[a], B = p[(a + 1) % p.size()];
          double da = dot(A, pl[j].n) - pl[j].d, db = dot(B, pl[j].n) - pl[j].d;
          if (da <= 0) o2.push_back(A);
          if ((da < 0) != (db < 0) && da != db) o2.push_back(A + (B - A) * (da / (da - db)));
        }
        p = o2;
      }
      if (p.size() < 3) continue;
      for (auto& x : p) x = at(c + V3{x.x * r.x, x.y * r.y, x.z * r.z});
      polys.push_back(p);
      cols.push_back(vary(col, 0.09));
    }
    w.addSolid(polys, cols, hard);
  }
  double groundAt(double x, double y) const {  // local height of the terrain below a local point
    V3 p = at({x, y, 0});
    return (w.ground(p.x, p.y) - o.z) / s;
  }
  double low(double lx, double ly) const {  // lowest ground under a footprint
    double m = 0;
    for (int i = -1; i <= 1; i++)
      for (int j = -1; j <= 1; j++) m = std::min(m, groundAt(i * lx / 2, j * ly / 2));
    return m - 0.3;
  }
};

void pine(Build& b) {
  double h = b.rnd(6.5, 10), r = h * b.rnd(0.19, 0.25);
  C g = b.d.variant == 1 ? C{74, 112, 92} : C{46, 98, 66};
  b.cone({0, 0, -0.4}, 0.24, 0.12, h * 0.45, 5, kBark, kBark);
  for (int i = 0; i < 4; i++) {
    double t = i / 4.0, z = h * (0.16 + 0.205 * i);
    C c{uint8_t(g.r + 14 * i), uint8_t(g.g + 11 * i), uint8_t(g.b + 6 * i)};
    b.cone({b.rnd(-.06, .06), b.rnd(-.06, .06), z}, r * (1 - 0.72 * t), r * 0.10 * (1 - t), h * 0.34, 7, c, c,
           Quat::axis({b.rnd(-1, 1), b.rnd(-1, 1), 0}, 0.05));
  }
}
void oak(Build& b, C leaf, double tall = 1) {
  double h = b.rnd(2.4, 3.2) * tall;
  b.cone({0, 0, -0.4}, 0.34, 0.2, h + 0.4, 6, kBark, kBark);
  int n = 3 + int(b.rnd() * 3);
  double a0 = b.rnd() * 6.28;
  for (int i = 0; i < n; i++) {
    double a = a0 + i * 2 * kPi / n, d = b.rnd(0.9, 1.4);
    V3 c{d * std::cos(a), d * std::sin(a), h + b.rnd(0.3, 1.1)};
    b.beam({0, 0, h * 0.7}, c, 0.13, kBark, 4, 0.06);
    b.lump(c, {b.rnd(1.2, 1.7), b.rnd(1.2, 1.7), b.rnd(1.0, 1.4)}, b.vary(leaf, 0.12));
  }
  b.lump({0, 0, h + 1.7}, {1.6, 1.6, 1.4}, b.vary(leaf, 0.12), 16);
}
void birch(Build& b, C leaf) {
  double h = b.rnd(5, 7.5);
  for (int i = 0; i < 6; i++)
    b.cone({0, 0, h * i / 6 - (i ? 0 : 0.4)}, 0.13 - 0.013 * i, 0.117 - 0.013 * i, h / 6 + (i ? 0 : 0.4), 5,
           i & 1 ? C{210, 206, 196} : kWhite, kWhite);
  for (int i = 0; i < 4; i++)
    b.lump({b.rnd(-.5, .5), b.rnd(-.5, .5), h * (0.55 + 0.16 * i)}, {1.25 - 0.2 * i, 1.25 - 0.2 * i, 0.95}, b.vary(leaf, 0.1),
           12);
}
void palm(Build& b) {
  double h = b.rnd(5, 7.5), lean = b.rnd(0.6, 1.6);
  V3 p{0, 0, -0.4};
  for (int i = 1; i <= 5; i++) {
    double t = i / 5.0;
    V3 n{lean * t * t, 0, h * t};
    b.beam(p, n, 0.2 - 0.02 * i, i & 1 ? C{150, 118, 84} : C{134, 102, 72}, 6);
    p = n;
  }
  double a0 = b.rnd() * 6.28;
  for (int i = 0; i < 8; i++) {
    double a = a0 + i * kPi / 4;
    Quat r = Quat::axis({0, 0, 1}, a);
    b.box(p + r.rot({0.85, 0, 0.18}), {1.7, 0.5, 0.05}, {74, 138, 70}, r * Quat::axis({0, 1, 0}, -0.12));
    b.box(p + r.rot({2.2, 0, -0.2}), {1.3, 0.34, 0.05}, {92, 156, 76}, r * Quat::axis({0, 1, 0}, 0.75));
  }
  for (int i = 0; i < 3; i++)
    b.lump(p + V3{0.22 * std::cos(i * 2.1), 0.22 * std::sin(i * 2.1), -0.15}, {.16, .16, .16}, {110, 78, 48}, 8);
}
void rock(Build& b) {
  C c = b.vary(b.d.variant == 1 ? C{176, 154, 122} : C{138, 134, 128}, 0.1);
  b.lump({0, 0, 0.25}, {b.rnd(.9, 1.4), b.rnd(.8, 1.2), b.rnd(.6, 1.0)}, c, 13, 0.3);
  if (b.rnd() > 0.4) b.lump({b.rnd(.8, 1.3), b.rnd(-.6, .6), 0.1}, {.55, .5, .4}, c, 11, 0.3);
}
void footing(Build& b, double x, double y, double r, C c) {  // reaches the sea bed or a slope below
  double g = b.groundAt(x, y);
  if (g < -0.4) b.cone({x, y, g - 0.4}, r * 1.35, r, 0.9 - g, 7, c, c);
}
void crag(Build& b) {  // tall rock outcrop
  C c = b.vary(b.d.variant == 1 ? C{186, 150, 112} : C{140, 136, 130}, 0.06);
  footing(b, 0, 0, 2.6, c);
  for (int i = 0; i < 6; i++) {
    double a = i * 1.1 + b.rnd(), d = i ? b.rnd(1.2, 2.6) : 0, h = i ? b.rnd(1.6, 3.6) : 5.2;
    b.lump({d * std::cos(a), d * std::sin(a), h * 0.35}, {b.rnd(1.2, 2.0), b.rnd(1.1, 1.8), h * 0.75}, c, 15, 0.25);
  }
}
void window(Build& b, V3 c, bool alongX, double wd = 0.9, double h = 1.1) {
  V3 f = alongX ? V3{wd + 0.24, 0.1, h + 0.24} : V3{0.1, wd + 0.24, h + 0.24}, g = alongX ? V3{wd, 0.14, h} : V3{0.14, wd, h};
  b.box(c, f, kWhite);
  b.box(c, g, kGlass);
}
void house(Build& b) {
  static const C walls[4] = {{232, 222, 200}, {214, 188, 150}, {186, 200, 204}, {226, 206, 186}},
                 roofs[4] = {kRoof, kSlate, {142, 70, 58}, {120, 88, 62}};
  int v = b.d.variant ? b.d.variant - 1 : int(b.rnd() * 4);
  double L = b.rnd(7, 9), W = b.rnd(5, 6), H = b.rnd(2.8, 3.4), z = b.low(L, W);
  b.box({0, 0, z / 2 + 0.12}, {L + 0.3, W + 0.3, 0.25 - z}, kStone2);
  b.box({0, 0, H / 2}, {L, W, H}, walls[v & 3]);
  b.gable({0, 0, H}, L, W, W * 0.52, walls[v & 3]);
  double sl = std::atan2(W * 0.52, W / 2), rl = std::hypot(W * 0.52, W / 2) + 0.55;
  for (int s = -1; s <= 1; s += 2)
    b.box({0, s * (W / 4 + 0.16), H + W * 0.26 - 0.06}, {L + 0.8, rl, 0.16}, roofs[v & 3], Quat::axis({1, 0, 0}, -s * sl));
  b.box({L * 0.28, W * 0.18, H + W * 0.5}, {0.7, 0.7, 1.6}, {150, 96, 80});
  b.box({0.4, -W / 2, 1.05}, {1.0, 0.16, 2.1}, kDarkWood);
  b.box({0.4, -W / 2 - 0.6, 0.12}, {1.6, 1.1, 0.24}, kStone);
  for (double x : {-L * 0.32, L * 0.33}) window(b, {x, -W / 2, 1.7}, true), window(b, {x, W / 2, 1.7}, true);
  for (int s = -1; s <= 1; s += 2) window(b, {s * L / 2, 0, 1.7}, false), window(b, {s * L / 2, 0, H + 0.7}, false, 0.7, 0.8);
}
// Barn with doors open at both ends: fly through along x.
void barn(Build& b) {
  double w = b.d.w, h = b.d.h, L = b.d.len ? b.d.len : 11, W = w + 3.4, H = h + 0.7, z = b.low(L, W), t = 0.2;
  for (int s = -1; s <= 1; s += 2) {
    b.box({0, s * W / 2, (H + z) / 2}, {L, t, H - z}, kBarn);
    for (int i = -2; i <= 2; i++) b.box({i * L / 5, s * (W / 2 + 0.12), H / 2}, {0.18, 0.06, H}, {136, 42, 36});
    for (int e = -1; e <= 1; e += 2) {
      double x = e * L / 2, sw = (W - w) / 2;
      b.box({x, s * (w / 2 + sw / 2), (H + z) / 2}, {t, sw, H - z}, kBarn);
      b.box({x + e * 0.06, s * (w / 2 + 0.08), h / 2}, {0.24, 0.16, h}, kWhite);
      b.box({x + e * 0.16, s * (w / 2 + 0.22 + sw / 2 + 0.2), h / 2}, {0.08, sw + 0.2, h - 0.1},
            {150, 48, 40});  // door slid aside
      b.box({x + e * 0.22, s * (w / 2 + 0.22 + sw / 2 + 0.2), h / 2}, {0.05, 0.14, std::hypot(sw, h) * 0.86}, kWhite,
            Quat::axis({1, 0, 0}, s * std::atan2(sw, h)));
    }
  }
  double top = W * 0.42;
  for (int e = -1; e <= 1; e += 2) {
    double x = e * L / 2;
    b.box({x, 0, (h + H) / 2}, {t, w, H - h}, kBarn);
    b.box({x + e * 0.06, 0, h + 0.08}, {0.24, w + 0.32, 0.16}, kWhite);
    b.gable({x, 0, H}, t, W, top, kBarn);
    window(b, {x, 0, H + top * 0.32}, false, 0.9, 0.9);
  }
  double sl = std::atan2(top, W / 2), rl = std::hypot(top, W / 2) + 0.6;
  for (int s = -1; s <= 1; s += 2)
    b.box({0, s * (W / 4 + 0.16), H + top / 2 + 0.02}, {L + 1, rl, 0.16}, {106, 104, 108}, Quat::axis({1, 0, 0}, -s * sl));
  for (int i = -1; i <= 1; i++) b.box({i * L / 3.2, 0, H + 0.05}, {0.2, W, 0.2}, kDarkWood);
}
// Masonry arch. The clear opening is d.w by d.h; depth along x.
void archWay(Build& b, double depth, double pier, C c1, C c2, bool deck) {
  double w = b.d.w, h = b.d.h, r = w / 2 + 0.25, spring = h - w * 0.30, z = b.low(depth, w + 2 * pier);
  auto col = [&](int i) { return i & 1 ? c1 : c2; };
  for (int s = -1; s <= 1; s += 2) {
    int n = 4;
    for (int i = 0; i < n; i++) {
      double lo = i ? spring * i / n : z, hi = spring * (i + 1) / n;
      b.box({b.rnd(-.03, .03), s * (r + pier / 2 + b.rnd(-.03, .03)), (lo + hi) / 2}, {depth * b.rnd(.97, 1.03), pier, hi - lo},
            col(i + (s > 0)));
    }
    b.box({0, s * (r + pier / 2), spring + 0.02}, {depth + 0.25, pier + 0.25, 0.22}, c2);
  }
  const int n = 9;  // wedge stones
  auto P = [&](double x, double rad, double a) { return V3{x, rad * std::cos(a), spring + 0.1 + rad * std::sin(a)}; };
  double R = r + std::max(0.55, pier * 0.7);
  for (int i = 0; i < n; i++) {
    double a = kPi * i / n, e = kPi * (i + 1) / n, x = depth / 2 * (i == n / 2 ? 1.12 : 1), k = i == n / 2 ? R + 0.18 : R;
    b.loft({P(-x, r, a), P(-x, k, a), P(-x, k, e), P(-x, r, e)}, {P(x, r, a), P(x, k, a), P(x, k, e), P(x, r, e)}, col(i),
           col(i));
  }
  if (!deck) return;
  double top = spring + 0.1 + R, full = r + pier;
  for (int s = -1; s <= 1; s += 2) {
    const int m = 5;  // spandrel walls, stepped to follow the ring
    for (int i = 0; i < m; i++) {
      double y0 = full * i / m, y1 = full * (i + 1) / m,
             zz = y1 < R ? spring + 0.1 + std::sqrt(std::max(0.0, R * R - y1 * y1)) : spring;
      zz = std::min(zz, top - 0.05);
      b.box({0, s * (y0 + y1) / 2, (zz + top) / 2}, {depth * 0.94, y1 - y0, top - zz}, b.vary(kStone));
    }
  }
}
void stoneBridge(Build& b) {
  archWay(b, 4.2, 1.6, kStone, kStone2, true);
  double r = b.d.w / 2 + 0.25, R = r + 1.12, top = b.d.h - b.d.w * 0.30 + 0.1 + R, full = r + 1.6;
  b.box({0, 0, top + 0.12}, {4.4, 2 * full, 0.24}, kStone2);
  for (int s = -1; s <= 1; s += 2) {
    b.box({s * 2.0, 0, top + 0.6}, {0.3, 2 * full, 0.8}, kStone);
    double L = 9;  // ramps down to the banks
    double g = std::max(b.groundAt(0, s * (full + L)), -1.0);
    V3 A{0, s * full, top + 0.24}, B{0, s * (full + L), g + 0.1};
    for (int e = -1; e <= 1; e += 2) {
      std::vector<V3> p, q2;
      double x0 = e * 1.85, x1 = e * 2.15;
      auto quad = [&](double x) {
        return std::vector<V3>{{x, A.y, b.low(4, 4) - 1}, {x, B.y, g - 1.5}, {x, B.y, B.z + 0.7}, {x, A.y, A.z + 0.75}};
      };
      b.loft(quad(x0), quad(x1), kStone, kStone);
    }
    auto fill = [&](double x) {
      return std::vector<V3>{{x, A.y, b.low(4, 4) - 1}, {x, B.y, g - 1.5}, {x, B.y, B.z}, {x, A.y, A.z}};
    };
    b.loft(fill(-1.85), fill(1.85), kStone2, kStone2);
  }
}
void ruinArch(Build& b) {
  archWay(b, 1.3, 1.1, {176, 164, 142}, {156, 146, 128}, false);
  double e = b.d.w / 2 + 1.4;
  for (int s = -1; s <= 1; s += 2) {
    double h = b.d.h * b.rnd(0.45, 0.8);
    for (int i = 0; i < 4; i++)
      b.box({b.rnd(-.05, .05), s * (e + 0.6 + i * 0.95), h * (1 - i * 0.24) / 2 - 0.5}, {1.0, 0.95, h * (1 - i * 0.24) + 1},
            b.vary({166, 156, 136}));
    b.lump({b.rnd(-1.4, 1.4), s * (e + 2.4), 0.1}, {.8, .7, .5}, kStone2, 11);
  }
}
void rockArch(Build& b) {  // natural arch
  double w = b.d.w, h = b.d.h, r = w / 2 + 1.1;
  C c = b.d.variant == 1 ? C{190, 148, 108} : C{142, 137, 130};
  for (int s = -1; s <= 1; s += 2) {
    footing(b, 0, s * (w / 2 + 2.1), 1.5, c);
    b.lump({0, s * (w / 2 + 1.75), h * 0.18}, {1.9, 1.7, h * 0.52}, c, 16, 0.12);
    b.lump({0.2, s * (w / 2 + 1.55), h * 0.62}, {1.6, 1.45, h * 0.40}, b.vary(c), 15, 0.12);
    b.lump({0, s * (w / 2 + 1.5), h * 0.93 + 0.35}, {1.55, 1.4, 1.45 + h * 0.06}, b.vary(c), 14, 0.08);
    b.lump({b.rnd(-.8, .8), s * (w / 2 + 3.6), 0.2}, {1.5, 1.4, 1.3}, b.vary(c), 13);
  }
  for (int i = 0; i < 5; i++) {
    double a = kPi * (0.12 + 0.76 * i / 4);
    b.lump({b.rnd(-.2, .2), r * std::cos(a) * 1.05, h + 0.95 + 0.75 * std::sin(a)}, {1.45, r * 0.42 + 0.35, 1.02}, b.vary(c), 14,
           0.10);
  }
  b.lump({0.3, 0.8, h + 2.45}, {0.9, 1.1, 0.35}, {96, 138, 72}, 11);
}
void fallenLog(Build& b) {  // big trunk resting on two boulders, fly underneath
  double w = b.d.w, h = b.d.h;
  for (int s = -1; s <= 1; s += 2) b.lump({0, s * (w / 2 + 1.35), h * 0.38}, {1.5, 1.3, h * 0.74}, {140, 136, 128}, 15, 0.1);
  V3 A{0, -w / 2 - 4.2, h + 0.62}, B{0, w / 2 + 3.4, h + 0.72};
  b.beam(A, B, 0.55, {120, 88, 60}, 8, 0.46);
  b.beam(B, B + V3{0, 0.05, 0}, 0.4, {196, 158, 110}, 8);
  for (int i = 0; i < 3; i++)
    b.beam(A + V3{0, 1.6 + i * 2.3, 0.2}, A + V3{b.rnd(-1.2, 1.2), 1.9 + i * 2.3, 1.7}, 0.13, kBark, 5, 0.05);
  b.lump({0, 0.6, h + 1.1}, {.55, 1.6, .2}, {92, 134, 66}, 11);
}
void timberGate(Build& b) {  // ranch entrance; variant 1 carries the start banner
  double w = b.d.w, h = b.d.h, y = w / 2 + 0.2;
  for (int s = -1; s <= 1; s += 2) {
    b.cone({0, s * y, b.groundAt(0, s * y) - 0.4}, 0.2, 0.16, h + 1.6 - b.groundAt(0, s * y), 7, kWood, kWood);
    b.beam({0, s * y, h - 0.9}, {0, s * (y - 0.75), h + 0.12}, 0.08, kDarkWood, 5);
    b.lump({0.1, s * (y + 0.45), 0.05}, {.5, .45, .4}, kStone2, 10);
  }
  b.beam({0, -y - 0.8, h + 0.2}, {0, y + 0.8, h + 0.2}, 0.16, kDarkWood, 7);
  if (b.d.variant == 1) {
    int n = 10;
    for (int i = 0; i < n; i++)
      for (int k = 0; k < 2; k++)
        b.box({0, (i - n / 2 + 0.5) * (w / n), h + 0.55 + k * 0.4}, {0.06, w / n, 0.4}, (i + k) & 1 ? C{32, 34, 38} : kWhite);
    b.beam({0, -y - 0.6, h + 1.05}, {0, y + 0.6, h + 1.05}, 0.09, kDarkWood, 6);
  } else {
    for (int s = -1; s <= 1; s += 2)
      b.box({s * 0.5, 0, h + 1.05}, {1.25, w + 2.2, 0.1}, {128, 80, 56}, Quat::axis({0, 1, 0}, s * 0.5));
  }
}
void tunnel(Build& b) {  // stone vault under a rocky mound
  double w = b.d.w, h = b.d.h, L = b.d.len ? b.d.len : 16;
  int n = std::max(2, (int)std::lround(L / 3.2));
  PropDef d = b.d;
  for (int i = 0; i < n; i++) {
    d.pos = b.at({(i - (n - 1) / 2.0) * L / n, 0, 0});
    d.seed = b.d.seed * 31 + i;
    Build seg(b.w, d);
    archWay(seg, L / n + 0.05, 0.9, {150, 144, 134}, {134, 128, 120}, false);
  }
  double top = h + 1.0;
  for (int i = 0; i < n * 2 - 1; i++) {
    double x = (i - (n - 1.0)) * L / (2 * n);
    if (std::fabs(x) > L / 2 - 1.2) continue;
    b.lump({x, b.rnd(-.4, .4), top + 1.35}, {2.0, w * 0.62, 1.15}, {100, 136, 74}, 14, 0.12);
    for (int s = -1; s <= 1; s += 2)
      b.lump({x, s * (w / 2 + 3.3), top * 0.35}, {2.3, 1.95, top * 0.85}, i & 1 ? C{112, 142, 80} : C{138, 134, 126}, 14, 0.12);
  }
}
void battlement(Build& b, V3 c, double lx, double ly, C col) {
  for (int s = -1; s <= 1; s += 2) {
    int nx = std::max(2, (int)(lx / 1.3)), ny = std::max(2, (int)(ly / 1.3));
    for (int i = 0; i < nx; i++)
      b.box(c + V3{(i - (nx - 1) / 2.0) * lx / nx, s * (ly / 2 - 0.2), 0.4}, {lx / nx * 0.55, 0.4, 0.8}, col);
    for (int i = 0; i < ny; i++)
      b.box(c + V3{s * (lx / 2 - 0.2), (i - (ny - 1) / 2.0) * ly / ny, 0.4}, {0.4, ly / ny * 0.55, 0.8}, col);
  }
}
void tower(Build& b) {  // variant 0: roofed, 1: broken top
  double R = 2.6, H = b.d.h ? b.d.h : 11, z = b.low(5, 5);
  C c = b.vary({172, 162, 144}, 0.03);
  for (int i = 0; i < 4; i++)
    b.cone({0, 0, i ? H * i / 4 : z}, R * (1.06 - 0.02 * i), R * (1.05 - 0.02 * i), i ? H / 4 : H / 4 - z, 10,
           i & 1 ? c : b.vary(c), kStone2);
  b.cone({0, 0, H}, R * 1.0, R * 1.22, 0.6, 10, kStone2, kStone2);
  if (b.d.variant == 1) {
    for (int i = 0; i < 10; i++)
      if (b.rnd() > 0.35) {
        double a = i * kPi / 5;
        b.box({R * std::cos(a), R * std::sin(a), H + 0.6 + 0.6}, {0.5, 1.2, b.rnd(.7, 1.9)}, c, Quat::axis({0, 0, 1}, a));
      }
  } else {
    b.cone({0, 0, H + 0.6}, R * 1.12, R * 1.12, 1.1, 10, c, c);
    b.cone({0, 0, H + 1.7}, R * 1.4, 0.05, 4.2, 10, kSlate, kSlate);
    b.beam({0, 0, H + 5.6}, {0, 0, H + 7.4}, 0.05, kIron, 4);
    b.box({0.55, 0, H + 7.0}, {1.1, 0.04, 0.6}, {190, 60, 50});
  }
  for (int i = 0; i < 4; i++) {
    double a = i * kPi / 2 + 0.3;
    b.box({R * 1.02 * std::cos(a), R * 1.02 * std::sin(a), H * (0.4 + 0.13 * i)}, {0.2, 0.35, 1.2}, {60, 58, 62},
          Quat::axis({0, 0, 1}, a));
  }
}
void castleWall(Build& b) {  // runs along y
  double L = b.d.len ? b.d.len : 12, H = b.d.h ? b.d.h : 5;
  int n = std::max(1, (int)(L / 4));
  for (int i = 0; i < n; i++) {
    double y = (i - (n - 1) / 2.0) * L / n, z = std::min(b.groundAt(0, y - 2), b.groundAt(0, y + 2)) - 0.5;
    b.box({0, y, (H + z) / 2}, {1.5, L / n, H - z}, b.vary({170, 160, 142}, 0.05), {}, 0.985);
  }
  battlement(b, {0, 0, H}, 1.6, L, {162, 152, 136});
}
void windmill(Build& b) {
  double H = 9, z = b.low(5, 5);
  b.cone({0, 0, z}, 2.9, 2.75, 1 - z, 8, kStone2, kStone2);
  b.cone({0, 0, 1}, 2.5, 1.65, H - 1, 8, kPlaster, kPlaster);
  b.cone({0, 0, H}, 1.95, 0.1, 2.1, 8, kRoof, kRoof);
  b.box({2.35, 0, 1.9}, {0.3, 1.1, 2.0}, kDarkWood);
  window(b, {2.12, 0, 5.2}, false, 0.6, 0.8);
  V3 hub{2.5, 0, H - 0.3};
  b.beam({1.0, 0, H - 0.3}, hub + V3{0.35, 0, 0}, 0.2, kDarkWood, 6);
  for (int i = 0; i < 4; i++) {
    Quat r = Quat::axis({1, 0, 0}, i * kPi / 2 + 0.5);
    b.box(hub + r.rot({0, 0, 3.0}), {0.14, 0.18, 6}, kWood, r);
    b.box(hub + r.rot({0.02, 0.62, 3.7}), {0.06, 1.1, 4.3}, {236, 228, 208}, r);
    for (int k = 0; k < 4; k++) b.box(hub + r.rot({0.07, 0.62, 2.0 + k * 1.15}), {0.06, 1.2, 0.08}, kDarkWood, r);
  }
}
void silo(Build& b) {
  b.cone({0, 0, -0.5}, 1.7, 1.7, 8.5, 10, {190, 194, 198}, {190, 194, 198});
  b.cone({0, 0, 8}, 1.8, 0.35, 1.3, 10, {150, 60, 52}, kWhite);
  for (int i = 1; i < 5; i++) b.cone({0, 0, i * 1.6}, 1.76, 1.76, 0.12, 10, {150, 154, 160}, {150, 154, 160});
}
void lighthouse(Build& b) {
  double H = 18, z = b.low(7, 7);
  b.cone({0, 0, z}, 4.2, 3.9, 1.2 - z, 10, kStone2, kStone);
  for (int i = 0; i < 6; i++)
    b.cone({0, 0, 1.2 + (H - 1.2) * i / 6}, 2.6 - 0.18 * i, 2.42 - 0.18 * i, (H - 1.2) / 6, 12, i & 1 ? C{200, 58, 50} : kWhite,
           kWhite);
  b.cone({0, 0, H}, 2.3, 2.3, 0.3, 12, kIron, kIron);
  b.cone({0, 0, H + 0.3}, 1.1, 1.1, 1.8, 8, {250, 228, 140}, kIron);
  b.cone({0, 0, H + 2.1}, 1.6, 0.08, 1.4, 8, {190, 52, 46}, kIron);
  for (int i = 0; i < 12; i++)
    b.beam({2.15 * std::cos(i * kPi / 6), 2.15 * std::sin(i * kPi / 6), H + 0.3},
           {2.15 * std::cos(i * kPi / 6), 2.15 * std::sin(i * kPi / 6), H + 1.2}, 0.04, kWhite, 4);
  b.box({2.6, 0, 2.3}, {0.3, 1.1, 2.1}, kDarkWood);
}
void fence(Build& b) {  // along x, follows the ground
  double L = b.d.len ? b.d.len : 12;
  int n = std::max(1, (int)std::lround(L / 2.4));
  double st = L / n;
  for (int i = 0; i <= n; i++) {
    double x = -L / 2 + i * st, g = b.groundAt(x, 0);
    b.box({x, 0, g + 0.45}, {0.14, 0.14, 1.5}, b.vary(kWood));
    if (i < n)
      for (double z : {0.5, 0.95}) b.beam({x, 0.08, g + z}, {x + st, 0.08, b.groundAt(x + st, 0) + z}, 0.05, kWood, 4);
  }
}
void hay(Build& b) { b.cone({0, -0.7, 0.72}, 0.75, 0.75, 1.4, 9, kHay, {232, 204, 126}, Quat::axis({1, 0, 0}, -kPi / 2)); }
void boat(Build& b) {
  auto ring = [](double z, double k) {
    return std::vector<V3>{
        {-2 * k, -.8 * k, z}, {.9 * k, -.85 * k, z}, {2.6 * k, 0, z}, {.9 * k, .85 * k, z}, {-2 * k, .8 * k, z}};
  };
  C c = b.rnd() > .5 ? C{60, 110, 150} : C{186, 72, 56};
  b.loft(ring(-0.3, 0.7), ring(0.55, 1.0), c, kWood);
  b.box({-0.6, 0, 1.0}, {1.3, 1.0, 0.95}, kWhite);
  b.box({-0.6, 0, 1.52}, {1.6, 1.25, 0.1}, c);
  b.beam({0.4, 0, 0.5}, {0.4, 0, 3.4}, 0.05, kWood, 5);
}
void dock(Build& b) {  // out along +x, z = deck height
  double L = b.d.len ? b.d.len : 14;
  for (int i = 0; i < int(L / 1.0); i++) b.box({i * 1.0 + 0.5, 0, 0}, {0.9, 2.2, 0.12}, b.vary(kWood, 0.12));
  for (int i = 0; i <= int(L / 3.5); i++)
    for (int s = -1; s <= 1; s += 2) b.cone({i * 3.4 + 0.3, s * 1.05, -4}, 0.14, 0.14, 4.6, 6, kDarkWood, kBark);
}
void well(Build& b) {
  b.cone({0, 0, -0.4}, 0.95, 0.9, 1.3, 9, kStone, {60, 80, 92});
  for (int s = -1; s <= 1; s += 2)
    b.box({0, s * 0.8, 1.6}, {0.14, 0.14, 1.7}, kDarkWood),
        b.box({s * 0.42, 0, 2.6}, {1.05, 2.2, 0.08}, kRoof, Quat::axis({0, 1, 0}, s * 0.6));
}
void waterTower(Build& b) {
  for (int i = 0; i < 4; i++) {
    double x = i & 1 ? 1.6 : -1.6, y = i & 2 ? 1.6 : -1.6;
    b.beam({x * 1.25, y * 1.25, b.groundAt(x, y) - 0.3}, {x, y, 7}, 0.13, kDarkWood, 5);
  }
  for (int i = 0; i < 4; i++) {
    Quat r = Quat::axis({0, 0, 1}, i * kPi / 2);
    b.beam(r.rot({1.9, -1.9, 1.4}), r.rot({1.65, 1.65, 5.8}), 0.06, kWood, 4);
  }
  b.cone({0, 0, 7}, 2.6, 2.6, 0.2, 10, kDarkWood, kWood);
  b.cone({0, 0, 7.2}, 2.2, 2.1, 3, 10, {166, 118, 78}, kWood);
  b.cone({0, 0, 10.2}, 2.5, 0.1, 1.5, 10, kSlate, kSlate);
}
void boardwalkFlag(Build& b) {
  b.beam({0, 0, -0.3}, {0, 0, 4.2}, 0.05, kWhite, 5);
  b.box({0.5, 0, 3.5}, {1.0, 0.03, 1.2}, b.d.variant ? C{60, 140, 190} : C{230, 120, 40}, {}, 0.7);
}
void stump(Build& b) { b.cone({0, 0, -0.3}, 0.42, 0.34, 0.8, 7, kBark, {198, 164, 116}); }
void bush(Build& b, C c) {
  b.lump({0, 0, 0.35}, {.75, .7, .6}, c, 12, 0.2, false);
  b.lump({.5, .3, 0.25}, {.5, .5, .45}, b.vary(c), 11, 0.2, false);
}
void tuft(Build& b, C c) {
  for (int i = 0; i < 3; i++) {
    double a = i * 2.1 + b.rnd(), r = 0.1;
    b.cone({r * std::cos(a), r * std::sin(a), -0.03}, 0.055, 0.004, b.rnd(.22, .42), 3, c, c,
           Quat::axis({-std::sin(a), std::cos(a), 0}, 0.3), false);
  }
}
void flower(Build& b) {
  static const C k[4] = {{236, 208, 72}, {226, 92, 92}, {238, 238, 244}, {150, 110, 200}};
  C c = k[int(b.rnd() * 4) & 3];
  for (int i = 0; i < 3; i++) {
    double x = b.rnd(-.35, .35), y = b.rnd(-.35, .35), h = b.rnd(.18, .32);
    b.cone({x, y, -0.02}, 0.012, 0.01, h, 3, {86, 134, 62}, c, {}, false);
    b.cone({x, y, h}, 0.02, 0.06, 0.05, 5, c, c, {}, false);
  }
}

// ---- open and ruined buildings, all made to be flown through ----
struct Hole {
  double x, w, z0, z1;
};
// Wall from a to b (local, at height a.z) with rectangular openings. ragged > 0 breaks the top edge.
void wall(Build& b, V3 a, V3 e, double h, double th, C c, std::vector<Hole> holes, double ragged = 0, double foot = 0) {
  V3 d = e - a;
  double L = len(d);
  Quat r = Quat::axis({0, 0, 1}, std::atan2(d.y, d.x));
  std::vector<double> cut{0, L};
  for (auto& q : holes) cut.push_back(q.x - q.w / 2), cut.push_back(q.x + q.w / 2);
  std::sort(cut.begin(), cut.end());
  auto put = [&](double x0, double x1, double z0, double z1) {
    if (x1 - x0 > 0.03 && z1 - z0 > 0.03)
      b.box(a + r.rot({(x0 + x1) / 2, 0, (z0 + z1) / 2}), {x1 - x0, th, z1 - z0}, b.vary(c, 0.05), r);
  };
  for (size_t i = 0; i + 1 < cut.size(); i++) {
    double x0 = clampv(cut[i], 0.0, L), x1 = clampv(cut[i + 1], 0.0, L);
    if (x1 - x0 < 0.03) continue;
    int n = ragged > 0 ? std::max(1, (int)std::lround((x1 - x0) / 1.1)) : 1;
    for (int k = 0; k < n; k++) {
      double u = x0 + (x1 - x0) * k / n, v = x0 + (x1 - x0) * (k + 1) / n, m = (u + v) / 2, top = h * (1 - ragged * b.rnd()),
             z = foot;
      for (auto& q : holes)
        if (std::fabs(m - q.x) < q.w / 2) {
          put(u, v, z, std::min(q.z0, top));
          z = q.z1;
        }
      put(u, v, z, top);
    }
  }
}
void rubble(Build& b, double lx, double ly, int n, C c) {
  for (int i = 0; i < n; i++) {
    double x = b.rnd(-lx, lx), y = b.rnd(-ly, ly), s = b.rnd(.2, .5);
    if (std::fabs(y) < 1.3) y += y < 0 ? -1.3 : 1.3;  // keeps the way through clear
    b.lump({x, y, b.groundAt(x, y) + 0.05}, {s, s * .8, s * .6}, b.vary(c), 10, 0.25);
  }
}
void ruinHouse(Build& b) {  // roofless cottage, door to door along x
  double L = 8, W = 6.4, H = 3.4, z = b.low(L, W);
  C c = b.rnd() > .5 ? C{196, 182, 156} : C{170, 160, 146};
  for (int s = -1; s <= 1; s += 2) {
    wall(b, {-L / 2, s * W / 2, 0}, {L / 2, s * W / 2, 0}, H, 0.4, c, {{2.2, 1.7, 0.9, 2.7}, {5.8, 1.7, 0.9, 2.7}},
         s > 0 ? 0.25 : 0.65, z);
    wall(b, {s * L / 2, -W / 2, 0}, {s * L / 2, W / 2, 0}, H * (s > 0 ? 1 : .95), 0.4, c, {{W / 2, 2.4, 0, 2.9}},
         s > 0 ? 0 : 0.12, z);
  }
  b.gable({L / 2, 0, H}, 0.4, W, W * .45, c);
  for (int i = 0; i < 3; i++)
    b.beam({-L / 2 + 1.6 + i * 2.2, -W / 2, H * .97}, {-L / 2 + 1.6 + i * 2.2, W / 2, H * (i == 1 ? .9 : .97)}, 0.12, kDarkWood,
           5);
  b.box({L / 2 - 0.9, W / 2 - .6, H * .8}, {0.9, 0.9, H * 1.6}, {150, 110, 92});
  rubble(b, L * .7, W * .75, 9, c);
}
void abbey(Build& b) {  // long roofless nave with tall windows, open at both ends
  double L = 22, W = 9, H = 7.5, z = b.low(L, W);
  C c{178, 168, 148};
  for (int s = -1; s <= 1; s += 2) {
    std::vector<Hole> h;
    for (int i = 0; i < 5; i++) h.push_back({2.6 + i * 4.2, 2.1, 1.6, 5.6});
    wall(b, {-L / 2, s * W / 2, 0}, {L / 2, s * W / 2, 0}, H, 0.6, c, h, s > 0 ? 0.12 : 0.55, z);
    for (int i = 0; i < 6; i++)
      b.box({-L / 2 + 0.5 + i * 4.2, s * (W / 2 + 0.7), (H * .7 + z) / 2}, {0.8, 1.0, H * .7 - z}, b.vary(c), {}, 0.7);
  }
  wall(b, {L / 2, -W / 2, 0}, {L / 2, W / 2, 0}, H, 0.7, c, {{W / 2, 3.4, 0, 4.6}}, 0, z);
  b.gable({L / 2, 0, H}, 0.7, W, 4.2, c);
  wall(b, {-L / 2, -W / 2, 0}, {-L / 2, W / 2, 0}, H * .8, 0.7, c, {{W / 2, 4.4, 0, 9}}, 0.4, z);
  for (int i = 0; i < 2; i++) {  // two roof ribs still standing
    double x = L / 2 - 4 - i * 4.2;
    for (int s = -1; s <= 1; s += 2) b.beam({x, s * W / 2, H * .9}, {x, 0, H + 3.4}, 0.22, kStone2, 5);
  }
  rubble(b, L * .55, W * .8, 14, c);
}
void bando(Build& b) {  // gutted concrete building: three open floors with holes and missing walls
  double bay = 5, F = 3.4;
  int nx = 4, ny = 3, floors = 3;
  double L = nx * bay, W = ny * bay, z = b.low(L, W);
  C con{164, 162, 158}, con2{142, 142, 142}, brick{158, 92, 72};
  b.box({0, 0, z / 2 + .05}, {L + .6, W + .6, .1 - z}, con2);
  for (int f = 0; f < floors; f++) {
    for (int i = 0; i <= nx; i++)
      for (int j = 0; j <= ny; j++) {
        if (f == floors - 1 && i > 2 && j > 1) continue;  // collapsed corner
        b.box({-L / 2 + i * bay, -W / 2 + j * bay, f * F + F / 2}, {.45, .45, F}, b.vary(con));
      }
    for (int i = 0; i < nx; i++)
      for (int j = 0; j < ny; j++) {
        bool shaft = i == 1 && j == 1, broken = f == floors - 1 && i >= 2 && j >= 1,
             random = f && hash01(b.d.seed, i * 7 + j, f) < .12;
        if (shaft || broken || random) continue;
        b.box({-L / 2 + (i + .5) * bay, -W / 2 + (j + .5) * bay, (f + 1) * F - .12}, {bay, bay, .26}, b.vary(con));
      }
    for (int s = -1; s <= 1; s += 2) {
      for (int i = 0; i < nx; i++) {
        double k = b.rnd(), x = -L / 2 + i * bay;
        V3 A{x + .2, s * W / 2, f * F}, B{x + bay - .2, s * W / 2, f * F};
        if (k < .3)
          wall(b, A, B, F - .25, .22, brick, {{bay / 2 - .2, 2.3, .9, 2.7}});
        else if (k < .5)
          wall(b, A, B, 1.0, .22, brick, {}, .5);
        else if (k < .62)
          wall(b, A, B, F - .25, .22, con2, {{1.4, 1.7, .3, 2.6}, {3.5, 1.2, 1.0, 2.4}});
      }
      for (int j = 0; j < ny; j++) {
        double k = b.rnd(), y = -W / 2 + j * bay;
        if (j == 1) continue;  // the middle bay stays open from end to end
        V3 A{s * L / 2, y + .2, f * F}, B{s * L / 2, y + bay - .2, f * F};
        if (k < .5)
          wall(b, A, B, F - .25, .22, brick, {{bay / 2 - .2, 2.4, .8, 2.7}});
        else if (k < .7)
          wall(b, A, B, 1.1, .22, brick, {}, .5);
      }
    }
  }
  b.box({L / 2 - 2.5, W / 2 - 2.0, 1.55}, {5.4, 4.2, .24}, con, Quat::axis({0, 1, 0}, .55));  // fallen slab
  for (int i = 0; i < 5; i++)
    b.beam({-L / 2 + i * bay, W / 2, floors * F}, {-L / 2 + i * bay + b.rnd(-.3, .3), W / 2 + b.rnd(-.2, .2), floors * F + 1.1},
           .03, {150, 84, 56}, 4);
  rubble(b, L * .62, W * .7, 16, con2);
}
void aqueduct(Build& b) {  // row of tall arches along y; one has fallen
  int n = b.d.len ? (int)b.d.len : 6, miss = 1 + int(b.rnd() * (n - 2));
  double w = 4.6, h = 8.5, pier = 1.3, pitch = w + 2 * .25 + pier;
  C c1{180, 168, 146}, c2{160, 150, 132};
  double r = w / 2 + .25, sp = h - r;
  for (int i = 0; i <= n; i++) {
    double y = (i - n / 2.0) * pitch, g = b.groundAt(0, y) - .5;
    bool stub = i == miss || i == miss + 1;
    double top = stub ? sp * b.rnd(.75, .95) : sp;
    for (int k = 0; k < 3; k++)
      b.box({0, y, g + (top - g) * (k + .5) / 3}, {2.0 - .1 * k, pier - .05 * k, (top - g) / 3}, k & 1 ? c1 : c2);
  }
  for (int i = 0; i < n; i++) {
    if (i == miss) {
      for (int k = 0; k < 6; k++)
        b.lump({b.rnd(-1.6, 1.6), (i - n / 2.0 + .5) * pitch + b.rnd(-1.8, 1.8), b.groundAt(0, (i - n / 2.0 + .5) * pitch) + .2},
               {.7, .6, .5}, b.vary(c2), 11);
      continue;
    }
    double y = (i - n / 2.0 + .5) * pitch;
    const int m = 7;
    for (int k = 0; k < m; k++) {
      double a = kPi * k / m, e = kPi * (k + 1) / m;
      auto P = [&](double x, double rad, double t) { return V3{x, y + rad * std::cos(t), sp + rad * std::sin(t)}; };
      b.loft({P(-.9, r, a), P(-.9, r + .7, a), P(-.9, r + .7, e), P(-.9, r, e)},
             {P(.9, r, a), P(.9, r + .7, a), P(.9, r + .7, e), P(.9, r, e)}, k & 1 ? c1 : c2, c1);
    }
    b.box({0, y, h + 1.0}, {1.7, pitch, .75}, c1);
    for (int s = -1; s <= 1; s += 2) {
      b.box({s * .75, y, h + 1.6}, {.25, pitch, .5}, c2);
      b.box({0, y + s * (pitch / 2 - .55), h - .2}, {1.6, 1.1, 1.7}, b.vary(c1));
    }
  }
}
void frameBarn(Build& b) {  // barn that lost its boards: posts, beams and rafters
  double L = 12, W = 7, H = 3.8;
  for (int i = 0; i < 5; i++) {
    double x = -L / 2 + i * 3;
    for (int s = -1; s <= 1; s += 2) {
      b.box({x, s * W / 2, (H + b.low(L, W)) / 2}, {.24, .24, H - b.low(L, W)}, b.vary(kWood, .1));
      b.beam({x, s * W / 2, H}, {x, 0, H + 2.6}, .11, kDarkWood, 5);
      if (i < 4 && b.rnd() < .45)
        b.box({x + 1.5, s * (W / 4 + .1), H + 1.4}, {3, 3.6, .08}, {132, 96, 72}, Quat::axis({1, 0, 0}, -s * .64));
      if (i < 4 && b.rnd() < .35) b.box({x + 1.5, s * (W / 2 + .1), .9}, {3, .08, 1.7}, {150, 62, 50});
    }
    b.beam({x, -W / 2, H}, {x, W / 2, H}, .11, kDarkWood, 5);
  }
  for (int s = -1; s <= 1; s += 2) b.beam({-L / 2, s * W / 2, H}, {L / 2, s * W / 2, H}, .11, kDarkWood, 5);
  b.beam({-L / 2, 0, H + 2.6}, {L / 2, 0, H + 2.6}, .12, kDarkWood, 5);
}
void henge(Build& b) {
  const int n = 9;
  for (int i = 0; i < n; i++) {
    double a = 2 * kPi * i / n, R = 7;
    Quat r = Quat::axis({0, 0, 1}, a);
    for (int s = -1; s <= 1; s += 2) {
      if (s > 0 && i == 4) continue;
      V3 p = r.rot({R, s * 1.35, 0});
      b.box({p.x, p.y, 1.8 + b.groundAt(p.x, p.y) - .3}, {.8, 1.0, 4.2}, b.vary({150, 148, 142}, .08),
            r * Quat::axis({b.rnd(-1, 1), b.rnd(-1, 1), 0}, .05), .88);
    }
    if (i != 4 && i != 7) b.box(r.rot({R, 0, 3.95}), {.9, 3.9, .7}, b.vary({158, 154, 146}, .08), r);
  }
  b.lump({0, 0, .3}, {1.5, .9, .5}, kStone2, 13);
}
void shipwreck(Build& b) {  // broken hull, fly along the ribs
  C w1{112, 84, 62}, w2{92, 70, 54};
  b.beam({-9, 0, .1}, {8, 0, .2}, .3, w2, 6);
  for (int i = 0; i < 9; i++) {
    double x = -8 + i * 2, k = 1 - .055 * std::pow(std::fabs(i - 3.5), 1.5), W = 3.6 * k,
           H = 4.6 * (i > 5 ? 1.15 : .75 + .25 * b.rnd());
    for (int s = -1; s <= 1; s += 2) {
      V3 A{x, 0, .15}, B{x, s * W * .8, .9}, D{x, s * W, 2.4}, E{x, s * W * .95, H};
      b.beam(A, B, .17, w1, 5);
      b.beam(B, D, .16, w1, 5);
      if (b.rnd() > .12) b.beam(D, E, .15, w1, 5, .09);
      if (i < 8 && b.rnd() < .7)
        b.box({x + 1, s * W * .93, 1.8}, {2.05, .12, 1.1}, b.vary(w2, .1), Quat::axis({1, 0, 0}, -s * .15));
      if (i < 8 && b.rnd() < .35) b.box({x + 1, s * W * 1.0, 3.1}, {2.05, .12, .9}, b.vary(w1, .1));
    }
  }
  b.beam({8, 0, 0}, {11.5, 0, 6.2}, .28, w2, 6, .12);
  b.beam({-3, -1.7, .4}, {-6.5, -4.2, 8.5}, .22, kWood, 6, .12);  // leaning mast
  b.beam({-7.2, -5.2, 6.2}, {-4.6, -1.2, 7.0}, .1, kWood, 5);
}
void lookout(Build& b) {  // timber tower: open legs, an open deck and a roof
  double H = 6.5;
  for (int i = 0; i < 4; i++) {
    double x = i & 1 ? 1.7 : -1.7, y = i & 2 ? 1.7 : -1.7;
    b.beam({x * 1.35, y * 1.35, b.groundAt(x * 1.35, y * 1.35) - .3}, {x, y, H}, .15, kWood, 6);
    b.box({x, y, H + 1.4}, {.16, .16, 2.8}, kDarkWood);
  }
  for (int i = 0; i < 4; i++) {
    Quat r = Quat::axis({0, 0, 1}, i * kPi / 2);
    b.beam(r.rot({2.2, -2.15, 3.4}), r.rot({1.8, 1.8, 6.2}), .07, kDarkWood, 4);
    b.box(r.rot({1.95, 0, H + .75}), {.08, 3.8, .1}, kWood, r);
  }
  b.box({0, 0, H}, {4.2, 4.2, .2}, b.vary(kWood));
  double ph = kPi / 4;
  std::vector<V3> a, t;
  for (int i = 0; i < 4; i++)
    a.push_back({3.4 * std::cos(ph + i * kPi / 2), 3.4 * std::sin(ph + i * kPi / 2), H + 2.8}),
        t.push_back({.05 * std::cos(ph + i * kPi / 2), .05 * std::sin(ph + i * kPi / 2), H + 4.4});
  b.loft(a, t, kRoof, kRoof);
}
void pavilion(Build& b) {
  C c{226, 220, 206};
  double z = b.low(8, 8);
  b.cone({0, 0, z}, 4.6, 4.4, .35 - z, 8, kStone, kStone);
  for (int i = 0; i < 8; i++) {
    double a = i * kPi / 4 + kPi / 8;
    b.cone({3.6 * std::cos(a), 3.6 * std::sin(a), .3}, .24, .2, 3.4, 7, c, c);
  }
  b.cone({0, 0, 3.7}, 4.2, 4.3, .45, 8, c, c);
  b.cone({0, 0, 4.15}, 4.4, .3, 1.9, 8, {96, 132, 128}, c);
}
void gapWall(Build& b) {  // free-standing broken wall with two holes at different heights
  double L = 11, H = 5.2;
  C c{172, 162, 144};
  wall(b, {0, -L / 2, 0}, {0, L / 2, 0}, H, .8, c, {{L / 2, 2.6, 0.7, 3.2}, {9.2, 1.7, 2.6, 4.2}}, .35, b.low(2, L));
  rubble(b, 3, L * .55, 8, c);
}
using Fn = std::function<void(Build&)>;
const std::map<std::string, Fn>& catalogue() {
  static const std::map<std::string, Fn> m{
      {"pine", pine},
      {"oak", [](Build& b) { oak(b, {92, 142, 62}); }},
      {"autumn",
       [](Build& b) {
         static const C k[4] = {{206, 120, 44}, {196, 76, 44}, {220, 166, 60}, {150, 146, 62}};
         oak(b, k[int(b.rnd() * 4) & 3]);
       }},
      {"birch", [](Build& b) { birch(b, {142, 178, 78}); }},
      {"birch_gold", [](Build& b) { birch(b, {226, 184, 70}); }},
      {"palm", palm},
      {"rock", rock},
      {"crag", crag},
      {"house", house},
      {"barn", barn},
      {"bridge", stoneBridge},
      {"ruin_arch", ruinArch},
      {"rock_arch", rockArch},
      {"log", fallenLog},
      {"timber_gate", timberGate},
      {"tunnel", tunnel},
      {"tower", tower},
      {"castle_wall", castleWall},
      {"castle_gate",
       [](Build& b) {
         archWay(b, 3.0, 2.2, {172, 162, 144}, {156, 146, 130}, true);
         battlement(b, {0, 0, b.d.h - b.d.w * 0.3 + 0.1 + b.d.w / 2 + 0.25 + 1.54}, 3, b.d.w + 4.9, {162, 152, 136});
       }},
      {"ruin_house", ruinHouse},
      {"abbey", abbey},
      {"bando", bando},
      {"aqueduct", aqueduct},
      {"frame_barn", frameBarn},
      {"henge", henge},
      {"shipwreck", shipwreck},
      {"lookout", lookout},
      {"pavilion", pavilion},
      {"gap_wall", gapWall},
      {"windmill", windmill},
      {"silo", silo},
      {"lighthouse", lighthouse},
      {"fence", fence},
      {"hay", hay},
      {"boat", boat},
      {"dock", dock},
      {"well", well},
      {"water_tower", waterTower},
      {"flag", boardwalkFlag},
      {"stump", stump},
      {"bush", [](Build& b) { bush(b, {86, 128, 58}); }},
      {"bush_autumn", [](Build& b) { bush(b, b.rnd() > .5 ? C{178, 96, 48} : C{158, 140, 62}); }},
      {"grass", [](Build& b) { tuft(b, {134, 170, 78}); }},
      {"grass_dry", [](Build& b) { tuft(b, {190, 168, 92}); }},
      {"flower", flower},
      {"cloud", [](Build& b) { b.lump({0, 0, 0}, {1, .8, .42}, kWhite, 15, 0.15, false); }},
      {"pebble", [](Build& b) { b.lump({0, 0, 0.02}, {.16, .13, .1}, {150, 144, 134}, 8, 0.2, false); }},
  };
  return m;
}
}  // namespace
void addProp(World& w, const PropDef& d) {
  auto it = catalogue().find(d.type);
  if (it == catalogue().end()) throw std::runtime_error("map uses unknown scenery '" + d.type + "'");
  Build b(w, d);
  it->second(b);
}
}  // namespace fpv
