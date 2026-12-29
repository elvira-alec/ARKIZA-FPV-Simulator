// Fractal plants: every branch splits into smaller copies of itself, twigs end in cut-out leaf cards.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "world.h"
namespace fpv::hd {
struct Vtx {
  float p[3], uv[3];
  int8_t n[4], t[4];
  uint8_t c[4], m[4];
};
inline void pack(int8_t* o, V3 v) {
  for (int i = 0; i < 3; i++) o[i] = (int8_t)std::lround(clampv(v[i], -1.0, 1.0) * 127);
  o[3] = 0;
}
struct Plantlet {
  std::vector<Vtx> v;
  uint32_t seed = 1, k = 0;
  double rnd(double a = 0, double b = 1) { return a + (b - a) * hash01(seed, ++k, 57); }
  void put(V3 p, V3 n, V3 t, double u, double w, double shade, int mat, bool leaf, double sway) {
    Vtx x{};
    for (int i = 0; i < 3; i++) x.p[i] = (float)p[i];
    x.uv[0] = (float)u, x.uv[1] = (float)w, x.uv[2] = 999;
    pack(x.n, n), pack(x.t, t);
    uint8_t s = (uint8_t)clampv(shade * 127, 0.0, 255.0);
    x.c[0] = x.c[1] = x.c[2] = s, x.c[3] = 255;
    x.m[0] = (uint8_t)mat, x.m[1] = leaf ? 255 : 0, x.m[2] = (uint8_t)clampv(sway * 255, 0.0, 255.0);
    v.push_back(x);
  }
  Color3 bark{104, 80, 60};
  void tube(V3 a, V3 b, double ra, double rb, int n, double sway) {
    V3 d = norm(b - a), x = norm(std::fabs(d.z) < .9 ? cross(d, {0, 0, 1}) : cross(d, {1, 0, 0})), y = cross(d, x);
    double l = len(b - a);
    for (int i = 0; i < n; i++) {
      double p = i * 2 * kPi / n, q = (i + 1) * 2 * kPi / n;
      V3 np = x * std::cos(p) + y * std::sin(p), nq = x * std::cos(q) + y * std::sin(q);
      double u0 = double(i) / n, u1 = double(i + 1) / n;
      V3 P[4] = {a + np * ra, a + nq * ra, b + nq * rb, b + np * rb}, N[4] = {np, nq, nq, np};
      double U[4] = {u0, u1, u1, u0}, W[4] = {0, 0, l * .7, l * .7};
      for (int k2 : {0, 1, 2, 0, 2, 3}) {
        put(P[k2], N[k2], cross(d, N[k2]), U[k2], W[k2], 1, 12, false, sway);
        v.back().c[0] = bark.r, v.back().c[1] = bark.g, v.back().c[2] = bark.b;
      }
    }
  }
  void card(V3 c, V3 x, V3 y, V3 n, double shade, int mat, double sway, bool fromEdge = false) {  // half axes
    V3 P[4] = {c - x - y, c + x - y, c + x + y, c - x + y};
    if (fromEdge) P[0] = c - y, P[1] = c + x * 2 - y, P[2] = c + x * 2 + y, P[3] = c + y;
    static const double U[4] = {0, 1, 1, 0}, W[4] = {0, 0, 1, 1};
    for (int k2 : {0, 1, 2, 0, 2, 3}) put(P[k2], n, norm(x), U[k2], W[k2], shade, mat, true, sway);
  }
  struct Tip {
    V3 p, d;
  };
  std::vector<Tip> tips;
  void grow(V3 a, V3 d, double l, double r, int level, int depth, double spread, double keep, int draw) {
    V3 mid = a + d * (l * .55) + V3{rnd(-1, 1), rnd(-1, 1), rnd(-.2, .6)} * (l * .07),
       e = mid + norm(d + V3{rnd(-.25, .25), rnd(-.25, .25), rnd(0, .3)}) * (l * .5);
    if (level < draw) {
      int n = level == 0 ? 9 : level == 1 ? 6 : level == 2 ? 5 : 3;
      tube(a - d * (r * .5), mid, r, r * .86, n, level * .05), tube(mid, e, r * .86, r * .70, n, level * .05);
    }
    if (level >= depth - 1) tips.push_back({mid, d});
    if (level >= depth) return void(tips.push_back({e, d}));
    int kids = level == 0 ? 5 : 3;
    double a0 = rnd(0, 6.28);
    V3 x = norm(std::fabs(d.z) < .95 ? cross(d, {0, 0, 1}) : V3{1, 0, 0}), y = cross(d, x);
    for (int i = 0; i < kids; i++) {
      double az = a0 + i * 2 * kPi / kids + rnd(-.4, .4), an = spread * rnd(.65, 1.15);
      if (i == 0 && level) an *= .35;  // one goes on nearly straight
      V3 nd = norm(d * std::cos(an) + (x * std::cos(az) + y * std::sin(az)) * std::sin(an) + V3{0, 0, .10});
      grow(level == 0 && i > 1 ? a + (e - a) * rnd(.62, .95) : e, nd, l * keep * rnd(.8, 1.12), r * .60, level + 1, depth, spread,
           keep, draw);
    }
  }
  void leaves(int per, double size, int skip, double grown) {
    V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
    for (auto& t : tips)
      for (int a = 0; a < 3; a++) lo[a] = std::min(lo[a], t.p[a]), hi[a] = std::max(hi[a], t.p[a]);
    V3 c = (lo + hi) * .5, h = (hi - lo) * .5 + V3{.01, .01, .01};
    int i = 0;
    for (auto& t : tips)
      for (int q = 0; q < per; q++, i++) {
        if (i % skip) continue;
        V3 p = t.p + V3{rnd(-1, 1), rnd(-1, 1), rnd(-.7, .9)} * (size * .55);
        V3 e{(p.x - c.x) / h.x, (p.y - c.y) / h.y, (p.z - c.z) / h.z};
        double out = std::min(1.0, len(e));
        V3 o = norm(e + V3{0, 0, .35});
        double a = rnd(0, 6.28), b = rnd(-1.0, 1.0);
        V3 x{std::cos(a) * std::cos(b), std::sin(a) * std::cos(b), std::sin(b)},
            y = norm(cross(x, norm(V3{rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)})));
        double s = size * grown * rnd(.8, 1.2) * .5;
        card(p, x * s, y * s, norm(o + cross(x, y) * .15), (.42 + .58 * out * out) * (.80 + .22 * e.z) * rnd(.88, 1.12), 13,
             .35 + .5 * out);
      }
  }
  void fit(double& height, double& radius) {  // crown radius and height become 1
    height = radius = 1e-6;
    for (auto& x : v)
      height = std::max(height, (double)x.p[2]),
      radius = std::max({radius, std::fabs((double)x.p[0]), std::fabs((double)x.p[1])});
    radius *= .94;
    for (auto& x : v) x.p[0] /= (float)radius, x.p[1] /= (float)radius, x.p[2] /= (float)height;
    for (auto& x : v) x.m[2] = (uint8_t)std::max<int>(x.m[2], (int)clampv(x.p[2] * x.p[2] * 150.0, 0.0, 255.0));
  }
};
// lod 0 is the finest
inline std::vector<Vtx> plant(char kind, int variant, int lod, int quality) {
  Plantlet b;
  b.seed = kind * 131 + variant * 7 + 5;
  const int skip = lod == 0 ? 1 : lod == 1 ? 3 : 9;
  const double grown = lod == 0 ? 1 : lod == 1 ? 1.55 : 2.4;
  const int depth = quality > 1 ? 4 : 3;
  if (kind == 'o') {
    b.grow({0, 0, -.3}, {0, 0, 1}, 1.9, .24, 0, depth, .92, .74, lod == 0 ? 5 : lod == 1 ? 3 : 1);
    b.leaves(quality > 1 ? 3 : 6, quality > 1 ? .72 : .92, skip, grown);
  } else if (kind == 'b') {
    b.bark = {214, 210, 200};
    b.grow({0, 0, -.3}, {0, 0, 1}, 3.0, .13, 0, depth, .62, .55, lod == 0 ? 5 : lod == 1 ? 3 : 1);
    b.leaves(quality > 1 ? 3 : 5, quality > 1 ? .55 : .72, skip, grown);
  } else if (kind == 'u') {
    for (int i = 0; i < 30; i++) {
      double a = i * 2.4, z = b.rnd(.05, .8), r = std::sqrt(1 - z * z * .9) * b.rnd(.45, .85);
      b.tips.push_back({{r * std::cos(a), r * std::sin(a), z}, {0, 0, 1}});
    }
    b.leaves(quality > 1 ? 4 : 3, .55, skip, grown);
  } else if (kind == 'p') {
    const double H = 8, R = 1.75;
    b.bark = {98, 72, 54};
    for (int i = 0; i < (lod ? 2 : 5); i++) {
      int n = lod ? 2 : 5;
      b.tube({0, 0, H * i / n - (i ? 0 : .4)}, {0, 0, H * (i + 1) / n}, .20 * (1 - i / double(n)) + .01,
             .20 * (1 - (i + 1) / double(n)) + .01, lod ? 4 : 7, 0);
    }
    if (lod == 2) {  // far away single needles would fall between the pixels, so the boughs become solid
      for (int i = 0; i < 4; i++) {
        double z0 = H * (.10 + .21 * i), z1 = std::min(H, z0 + H * .34), r = R * std::pow(1 - i * .235, .9);
        for (int k = 0; k < 7; k++) {
          double a0 = (k + i * .5) * 2 * kPi / 7, a1 = a0 + 2 * kPi / 7;
          V3 A{r * std::cos(a0), r * std::sin(a0), z0}, B{r * std::cos(a1), r * std::sin(a1), z0}, C{0, 0, z1};
          V3 n = norm(cross(B - A, C - A)), t = norm(B - A);
          b.put(A, n, t, k * .5, 0, .72, 3, true, .3), b.put(B, n, t, k * .5 + .5, 0, .72, 3, true, .3),
              b.put(C, n, t, k * .5 + .25, .8, 1.05, 3, true, .3);
        }
      }
      double h, r;
      b.fit(h, r);
      return b.v;
    }
    int levels = lod == 0 ? (quality > 1 ? 32 : 25) : lod == 1 ? 16 : 10;
    for (int i = 0; i < levels; i++) {
      double t = (i + b.rnd(0, .5)) / levels, z = H * (.10 + .88 * t), r = R * std::pow(1 - t, .82) + .12;
      int n = lod == 0 ? 9 : lod == 1 ? 7 : 6;
      for (int k = 0; k < n; k++) {
        double a = i * 2.4 + k * 2 * kPi / n + b.rnd(-.2, .2), droop = .34 - .75 * t + b.rnd(-.08, .08), l = r * b.rnd(.85, 1.12);
        V3 x{std::cos(a) * std::cos(droop), std::sin(a) * std::cos(droop), -std::sin(droop)}, s{-std::sin(a), std::cos(a), 0},
            u = norm(cross(x, s));
        double w = l * (lod == 0 ? .56 : lod == 1 ? .70 : .90);
        V3 o = norm(V3{std::cos(a), std::sin(a), .55});
        b.card({0, 0, z}, x * (l * .5), s * w, o, .80 + .25 * t, 14, .5, true);
        if (lod == 0) b.card({0, 0, z}, x * (l * .47), norm(u + s * .8) * (w * .7), o, .70 + .25 * t, 14, .5, true);
      }
    }
  } else if (kind == 'm') {
    V3 p{0, 0, -.3};
    b.bark = {150, 122, 92};
    for (int i = 1; i <= 7; i++) {
      double t = i / 7.0;
      V3 n{.9 * t * t, 0, 6 * t};
      b.tube(p, n, .21 - .015 * i, .195 - .015 * i, lod ? 5 : 9, t * .3);
      p = n;
    }
    for (int i = 0; i < (lod == 2 ? 9 : 17); i++) {
      double a = i * 2.4, up = .95 - 1.25 * (i / 17.0), l = b.rnd(2.5, 3.1);
      V3 q = p, d{std::cos(a) * std::cos(up), std::sin(a) * std::cos(up), std::sin(up)};
      const int seg = lod ? 3 : 6;
      V3 s{-std::sin(a), std::cos(a), 0};
      for (int k = 0; k < seg; k++) {
        V3 e = q + d * (l / seg), nd = norm(d + V3{0, 0, -.95 / seg});
        double w = .55;
        V3 n = norm(cross(d, s)), P[4] = {q - s * w, e - s * w, e + s * w, q + s * w};
        if (n.z < 0) n = -n;
        double U[4] = {k / double(seg), (k + 1) / double(seg), (k + 1) / double(seg), k / double(seg)}, W[4] = {0, 0, 1, 1};
        for (int z : {0, 1, 2, 0, 2, 3}) b.put(P[z], n, d, U[z], W[z], .95, 16, true, .5 + .5 * k / seg);
        q = e, d = nd;
      }
    }
  }
  double h, r;
  b.fit(h, r);
  return b.v;
}
// Points with a smallest distance between them, repeating at the borders of a square of side L.
inline std::vector<V3> poissonDisk(double L, double dmin, uint32_t seed) {
  std::vector<V3> p;
  double c = dmin / std::sqrt(2.0);
  int n = std::max(1, (int)std::floor(L / c));
  c = L / n;
  std::vector<int> grid(size_t(n) * n, -1);
  const int tries = int(L * L / (dmin * dmin) * 22);
  for (int i = 0; i < tries; i++) {
    double x = hash01(i, 1, seed) * L, y = hash01(i, 2, seed) * L;
    int gx = std::min(n - 1, int(x / c)), gy = std::min(n - 1, int(y / c));
    bool ok = true;
    for (int b = -2; b <= 2 && ok; b++)
      for (int a = -2; a <= 2 && ok; a++) {
        int q = grid[size_t((gy + b + n) % n) * n + (gx + a + n) % n];
        if (q < 0) continue;
        double dx = std::fabs(p[q].x - x), dy = std::fabs(p[q].y - y);
        dx = std::min(dx, L - dx), dy = std::min(dy, L - dy);
        ok = dx * dx + dy * dy >= dmin * dmin;
      }
    if (!ok) continue;
    grid[size_t(gy) * n + gx] = (int)p.size();
    p.push_back({x, y, hash01(i, 3, seed)});
  }
  return p;
}
}  // namespace fpv::hd
