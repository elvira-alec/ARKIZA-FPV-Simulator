// Helpers shared by the scenery files. Local axes: x forward (direction of travel for things you
// fly through), y left, z up, origin on the ground.
#pragma once
#include <algorithm>
#include <functional>
#include <map>
#include <stdexcept>
#include "world.h"
namespace fpv {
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
  uint8_t mat = 255;  // surface pattern of the next solids: 0 grass 1 dirt 2 rock 3 leaves 4 masonry 5 planks 6 tiles 7 brick 8
                      // concrete 9 metal
  Build(World& w_, const PropDef& d_) : w(w_), d(d_), o(d_.pos), q(Quat::axis({0, 0, 1}, d_.yaw)), s(d_.scale) {}
  // Never two calls among the arguments of one function: compilers differ in their order, and server and players would get
  // different maps. Inside { } the order is fixed. test_core compares the maps with the numbers they must have.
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
    w.addSolid(p, c, hard, mat);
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
    const uint32_t f0 = (uint32_t)w.faces.size();
    const size_t had = w.solids.size();
    loft(a, b, side, top, hard, 0.07);
    if (hard && n >= 5 && w.solids.size() > had && std::max(r0, r1) * s > .015)
      w.rounds.push_back({at(base), at(base + r.rot({0, 0, h})), r0 * s, std::max(r1, 0.01) * s, f0, (uint16_t)n});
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
    uint8_t m = mat;
    if (mat == 255) mat = 6;
    loft(a, b, col, col);
    mat = m;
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
    w.addSolid(polys, cols, hard, mat != 255 ? mat : col.g > col.r * 1.02 || col.b < std::max(col.r, col.g) * 0.5 ? 3 : 2);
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

struct Hole {
  double x, w, z0, z1;
};
// Wall from a to b (local, at height a.z) with rectangular openings. ragged > 0 breaks the top edge.
inline void wall(Build& b, V3 a, V3 e, double h, double th, C c, std::vector<Hole> holes, double ragged = 0, double foot = 0) {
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
inline void rubble(Build& b, double lx, double ly, int n, C c) {
  for (int i = 0; i < n; i++) {
    double x = b.rnd(-lx, lx), y = b.rnd(-ly, ly), s = b.rnd(.2, .5);
    if (std::fabs(y) < 1.3) y += y < 0 ? -1.3 : 1.3;  // keeps the way through clear
    b.lump({x, y, b.groundAt(x, y) + 0.05}, {s, s * .8, s * .6}, b.vary(c), 10, 0.25);
  }
}
using PropFn = std::function<void(Build&)>;
void addBuildings(std::map<std::string, PropFn>&);  // buildings.cpp
void addLandmarks(std::map<std::string, PropFn>&);
void factory(Build&);  // factory.cpp
void town2(Build&);    // town2.cpp
void neon(Build&);     // neon.cpp
}  // namespace fpv
