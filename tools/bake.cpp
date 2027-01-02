// Works out the light of a photographic map: fpv_bake data/maps/bando.json OUT [rays] [panorama.pfm]
// Writes OUT_light.ppm (indirect light, cube root of a third), OUT_way.ppm (where it comes from: x, y; sun), and the
// same two for the ground. Not part of the game; tools/bake.sh turns the results into the pictures that are.
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <thread>
#include "things.h"
using namespace fpv;
struct F3 {
  float x = 0, y = 0, z = 0;
  F3 operator+(F3 b) const { return {x + b.x, y + b.y, z + b.z}; }
  F3 operator*(float k) const { return {x * k, y * k, z * k}; }
  F3 operator*(F3 b) const { return {x * b.x, y * b.y, z * b.z}; }
};
static float lum(F3 c) { return c.x * .2126f + c.y * .7152f + c.z * .0722f; }
static double lin(int v) { return std::pow(v / 255.0, 2.2); }
struct Tri {
  V3 a, e1, e2, n;
  int chart;  // -1: ground, -2: a thing
};
struct Node {
  float lo[3], hi[3];
  int left, n;  // n > 0: leaf with triangles from left on
};
static std::vector<Tri> T;
static std::vector<Node> N;
static World W;
static RealLayout L;
static int G = 1024;  // ground picture
static int gUsed;
static double middle(const Tri& t, int k) { return (t.a[k] * 3 + t.e1[k] + t.e2[k]) / 3; }
static void build(int id, int from, int to) {
  Node b{{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}, from, to - from};
  V3 cl{1e9, 1e9, 1e9}, ch = -cl;
  for (int i = from; i < to; i++) {
    const V3 p[3] = {T[i].a, T[i].a + T[i].e1, T[i].a + T[i].e2}, c = (p[0] + p[1] + p[2]) * (1 / 3.);
    for (int k = 0; k < 3; k++) {
      for (auto& q : p) b.lo[k] = std::min(b.lo[k], float(q[k]) - 1e-4f), b.hi[k] = std::max(b.hi[k], float(q[k]) + 1e-4f);
      cl[k] = std::min(cl[k], c[k]), ch[k] = std::max(ch[k], c[k]);
    }
  }
  if (to - from > 4) {
    double best = 1e30;
    int ax = 0;
    double cut = 0;
    auto area = [](V3 lo, V3 hi) {
      const V3 e = hi - lo;
      return e.x < 0 ? 0 : e.x * e.y + e.y * e.z + e.z * e.x;
    };
    for (int k = 0; k < 3; k++)
      for (int s = 1; s < 12; s++) {
        const double c = cl[k] + (ch[k] - cl[k]) * s / 12;
        V3 l0{1e9, 1e9, 1e9}, h0 = -l0, l1 = l0, h1 = h0;
        int n0 = 0;
        for (int i = from; i < to; i++) {
          const V3 p[3] = {T[i].a, T[i].a + T[i].e1, T[i].a + T[i].e2};
          const bool low = middle(T[i], k) < c;
          n0 += low;
          for (auto& q : p)
            for (int m = 0; m < 3; m++)
              (low ? l0 : l1)[m] = std::min((low ? l0 : l1)[m], q[m]), (low ? h0 : h1)[m] = std::max((low ? h0 : h1)[m], q[m]);
        }
        const double v = n0 * area(l0, h0) + (to - from - n0) * area(l1, h1);
        if (n0 && n0 < to - from && v < best) best = v, ax = k, cut = c;
      }
    if (best < 1e29) {
      const int m = int(std::partition(T.begin() + from, T.begin() + to,
                                       [&](const Tri& t) { return middle(t, ax) < cut; }) -
                        T.begin());
      b.left = gUsed, b.n = 0, gUsed += 2;
      N[id] = b;
      build(b.left, from, m), build(b.left + 1, m, to);
      return;
    }
  }
  N[id] = b;
}
static int trace(V3 o, V3 d, double far_, double& dist, bool any) {
  const float O[3] = {(float)o.x, (float)o.y, (float)o.z}, I[3] = {float(1 / d.x), float(1 / d.y), float(1 / d.z)};
  float best = (float)far_;
  int hit = -1, st[64], sp = 0;
  st[sp++] = 0;
  while (sp) {
    const Node& b = N[st[--sp]];
    float a = 0, e = best;
    for (int k = 0; k < 3; k++) {
      const float u = (b.lo[k] - O[k]) * I[k], v = (b.hi[k] - O[k]) * I[k];
      a = std::max(a, std::min(u, v)), e = std::min(e, std::max(u, v));
    }
    if (a > e) continue;
    if (!b.n) {
      const Node &l = N[b.left], &r = N[b.left + 1];
      const float dl = std::fabs(l.lo[0] + l.hi[0] - 2 * O[0]) + std::fabs(l.lo[1] + l.hi[1] - 2 * O[1]),
                  dr = std::fabs(r.lo[0] + r.hi[0] - 2 * O[0]) + std::fabs(r.lo[1] + r.hi[1] - 2 * O[1]);
      st[sp++] = dl < dr ? b.left + 1 : b.left, st[sp++] = dl < dr ? b.left : b.left + 1;
      continue;
    }
    for (int i = b.left; i < b.left + b.n; i++) {
      const Tri& t = T[i];
      const V3 p = cross(d, t.e2);
      const double det = dot(t.e1, p);
      if (std::fabs(det) < 1e-12) continue;
      const V3 s = o - t.a;
      const double u = dot(s, p) / det;
      if (u < -1e-6 || u > 1 + 1e-6) continue;
      const V3 q = cross(s, t.e1);
      const double v = dot(d, q) / det;
      if (v < -1e-6 || u + v > 1 + 1e-6) continue;
      const double m = dot(t.e2, q) / det;
      if (m > 1e-4 && m < best) {
        best = (float)m, hit = i;
        if (any) return hit;
      }
    }
  }
  dist = best;
  return hit;
}
static std::vector<F3> E, gE;          // indirect light so far
static std::vector<float> sunA, gSun;  // share of the sun
static F3 sunCol{3.23f, 2.87f, 2.05f};  // the map may have another one
static Picture none;
static std::vector<float> pano;
static int pw, ph;
static double turn = 0;
static F3 sky(V3 d) {
  if (pw && d.z < 0) return W.theme.night ? F3{.05f, .06f, .11f} : F3{.20f, .21f, .13f};
  if (pw) {
    double u = turn - std::atan2(d.y, d.x) / (2 * kPi), v = std::acos(clampv(d.z, -1., 1.)) / kPi;
    u -= std::floor(u);
    const int x = std::min(pw - 1, int(u * pw)), y = std::min(ph - 1, int(v * ph));
    const float* p = &pano[(size_t(y) * pw + x) * 3];
    return F3{p[0], p[1], p[2]};
  }
  if (d.z < 0) return {.16f, .15f, .12f};
  const float k = (float)std::pow(d.z, .55);
  F3 c = F3{.58f, .65f, .70f} * (1 - k) + F3{.16f, .28f, .47f} * k;
  const float s = (float)std::max(0., dot(d, W.theme.sun));
  return c + sunCol * (.09f * s * s * s * s);
}
static F3 colour(const Tri& t) {
  if (t.chart < 0) return {.17f, .16f, .12f};
  const Color3 c = W.faces[L.charts[t.chart].face].c;
  return {(float)lin(c.r), (float)lin(c.g), (float)lin(c.b)};
}
template <class V>
static auto pick(const std::vector<V>& v, int w, int h, double x, double y, int x0, int y0, int x1, int y1) {
  x = clampv(x - .5, (double)x0, x1 - 1.001), y = clampv(y - .5, (double)y0, y1 - 1.001);
  (void)h;
  const int i = (int)x, j = (int)y;
  const float a = float(x - i), b = float(y - j);
  const size_t q = size_t(j) * w + i;
  const int R = i + 1 < x1 ? 1 : 0, D = j + 1 < y1 ? w : 0;
  return (v[q] * (1 - a) + v[q + R] * a) * (1 - b) + (v[q + D] * (1 - a) + v[q + D + R] * a) * b;
}
static F3 leaving(const Tri& t, V3 p, V3 d) {  // what a surface sends back
  V3 n = t.n;
  F3 e;
  float s;
  if (t.chart == -2) return {.025f, .022f, .02f};
  if (t.chart < 0) {
    if (n.z < 0) n = -n;
    const double x = (p.x / W.groundLight * .5 + .5) * G, y = (p.y / W.groundLight * .5 + .5) * G;
    e = pick(gE, G, G, x, y, 0, 0, G, G), s = pick(gSun, G, G, x, y, 0, 0, G, G);
  } else {
    if (dot(n, d) > 0) return {};
    const Chart& c = L.charts[t.chart];
    const double x = c.x + 1.5 + (dot(p, c.U) - c.u0) / std::max(c.du, 1e-9),
                 y = c.y + 1.5 + (dot(p, c.W) - c.w0) / std::max(c.dw, 1e-9);
    e = pick(E, L.w, L.h, x, y, c.x, c.y, c.x + c.w, c.y + c.h), s = pick(sunA, L.w, L.h, x, y, c.x, c.y, c.x + c.w, c.y + c.h);
  }
  return colour(t) * (e + sunCol * (s * (float)std::max(0., dot(n, W.theme.sun))));
}
static void parallel(int n, const std::function<void(int)>& f) {
  std::atomic<int> i{0};
  std::vector<std::thread> t;
  for (int k = 0; k < (int)std::max(1u, std::thread::hardware_concurrency()); k++)
    t.emplace_back([&] {
      for (int j; (j = i++) < n;) f(j);
    });
  for (auto& x : t) x.join();
}
struct Rng {
  uint32_t s;
  double operator()() {
    s ^= s << 13, s ^= s >> 17, s ^= s << 5;
    return s / 4294967296.0;
  }
};
struct Got {
  F3 e;
  V3 way;
};
static Got gather(V3 p, V3 n, int rays, Rng& r) {
  const V3 u = norm(cross(n, std::fabs(n.z) < .8 ? V3{0, 0, 1} : V3{1, 0, 0})), v = cross(n, u);
  const double r0 = r(), r1 = r();
  Got g;
  for (int i = 0; i < rays; i++) {
    double a = (i + r0) / rays, b = i * .6180339887 + r1;
    b = (b - std::floor(b)) * 2 * kPi;
    const double q = std::sqrt(a), z = std::sqrt(1 - a);
    const V3 d = u * (q * std::cos(b)) + v * (q * std::sin(b)) + n * z;
    double t;
    const int h = trace(p, d, 400, t, false);
    F3 c = h < 0 ? sky(d) : leaving(T[h], p + d * t, d);
    const float l = lum(c);
    if (l > 4) c = c * (4 / l);
    g.e = g.e + c * (1.f / rays), g.way += d * (lum(c) / rays);
  }
  return g;
}
// Signs and lamps, asked one by one: rays into the blue would hardly ever meet them.
struct Lamp {
  V3 p, u, v, n;
  F3 c;
  double area, r;
};
static std::vector<Lamp> lamps;
static std::vector<int> lampsNear(V3 mid, double r) {  // those that can matter around a place
  std::vector<int> o;
  for (size_t i = 0; i < lamps.size(); i++) {
    const double d = std::max(len(lamps[i].p - mid) - r - lamps[i].r, .3);
    if (lum(lamps[i].c) * lamps[i].area / (kPi * d * d) > .0025) o.push_back((int)i);
  }
  return o;
}
static Got lampLight(V3 p, V3 n, const std::vector<int>& near_, int most, Rng& r) {
  Got g;
  for (int i : near_) {
    const Lamp& l = lamps[i];
    const V3 to = l.p - p;
    const double d2 = dot(to, to) + l.area * .1;
    if (dot(n, to) < -l.r || dot(l.n, to) > 0 || lum(l.c) * l.area / (kPi * d2) < .002) continue;
    const double size = std::sqrt(l.area / d2);
    const int k = std::max(1, std::min(most, int(most * size * 1.6) + 1));
    const double j0 = r(), j1 = r();
    for (int s = 0; s < k; s++) {
      double a = (s + j0) / k, b = s * .6180339887 + j1;
      b -= std::floor(b);
      if (len(l.u) > len(l.v)) std::swap(a, b);  // the even steps along the long side
      const V3 q = l.p + l.u * (b * 2 - 1) + l.v * (a * 2 - 1) + l.n * .02, v = q - p;
      const double d = std::max(len(v), .05), c0 = dot(n, v) / d, c1 = -dot(l.n, v) / d;
      if (c0 <= 0 || c1 <= 0) continue;
      double t;
      if (trace(p, v * (1 / d), d - .03, t, true) >= 0) continue;
      const F3 c = l.c * float(std::min(c0 * c1 * l.area / (kPi * std::max(d * d, l.area * .05)), 1.) / k);
      g.e = g.e + c, g.way += v * (lum(c) / d);
    }
  }
  return g;
}
static float sunAt(V3 p, V3 n, int rays, Rng& r) {
  const V3 s = W.theme.sun;
  if (dot(n, s) <= .001) return 0;
  const V3 u = norm(cross(s, {0, 0, 1})), v = cross(s, u);
  float k = 0;
  for (int i = 0; i < rays; i++) {
    const double a = 2 * kPi * r(), q = .006 * std::sqrt(r());
    double t;
    k += trace(p, norm(s + u * (q * std::cos(a)) + v * (q * std::sin(a))), 400, t, true) < 0;
  }
  return k / rays;
}
// Texels of the rim lie beyond the edge of their face. On a level wall that is fine, but next to a corner they would be
// inside the other wall, so they are pulled back until they are in the open.
static bool place(const Chart& c, double x, double y, V3& p) {
  const Face& F = W.faces[c.face];
  V3 mid, n;
  for (int k = 0; k < F.nv; k++) mid += W.verts[F.v0 + k] * (1. / F.nv);
  const V3 q = c.at(W, c.x + x, c.y + y);  // x and y count from the corner of the chart
  double deep;
  for (double k : {0., .5, 1., 2., 3.5, 6.}) {
    const V3 to = mid - q;
    const double l = len(to), step = k * .16;
    p = q + to * (l > 1e-6 ? std::min(1., step / l) : 0) + F.n * .012;
    if (!W.contact(p, 2e-3, n, deep)) return true;
  }
  // Something stands on the way to the middle: look around in growing circles, but stay on the face.
  const double u1 = c.u0 + c.du * (c.w - 3), w1 = c.w0 + c.dw * (c.h - 3);
  for (double r = .08; r < 1.3; r *= 1.6)
    for (int k = 0; k < 8; k++) {
      const V3 t = q + c.U * (r * std::cos(k * kPi / 4)) + c.W * (r * std::sin(k * kPi / 4));
      const double a = dot(t, c.U), b = dot(t, c.W);
      if (a < c.u0 || a > u1 || b < c.w0 || b > w1) continue;
      p = t + F.n * .012;
      if (!W.contact(p, 2e-3, n, deep)) return true;
    }
  return false;
}
static void save(const std::string& f, int w, int h, const std::function<void(size_t, uint8_t*)>& px) {
  std::vector<uint8_t> d(size_t(w) * h * 3);
  for (size_t i = 0; i < size_t(w) * h; i++) px(i, &d[i * 3]);
  std::ofstream o(f, std::ios::binary);
  o << "P6\n" << w << " " << h << "\n255\n";
  o.write((char*)d.data(), std::streamsize(d.size()));
}
static uint8_t by(double v) { return (uint8_t)clampv(std::lround(v * 255), 0L, 255L); }
int main(int argc, char** argv) {
  if (argc < 3) return fprintf(stderr, "usage: fpv_bake map.json out [rays] [panorama.pfm]\n"), 1;
  W = World::load(argv[1]);
  sunCol = {(float)W.theme.sunLight.x, (float)W.theme.sunLight.y, (float)W.theme.sunLight.z};
  if (const auto cells = signCells(W.light); !cells.empty())
    for (auto& g : W.glows)
      if (g.power > 0) {
        const double* c = cells[g.cell].colour;
        const V3 k = norm(cross(g.u, g.v));
        const double top = std::max({g.light.x, g.light.y, g.light.z, 1e-6});
        lamps.push_back({g.pos, g.u, g.v, k, {float(c[0] * g.light.x / top * g.power), float(c[1] * g.light.y / top * g.power), float(c[2] * g.light.z / top * g.power)}, 4 * len(g.u) * len(g.v), len(g.u) + len(g.v)});
      }
  if (W.groundLight > 120) G = 2048;
  L = realLayout(W);
  const std::string out = argv[2];
  const int rays = argc > 3 ? atoi(argv[3]) : 64;
  if (argc > 4) {
    std::ifstream f(argv[4], std::ios::binary);
    std::string m;
    double sc;
    f >> m >> pw >> ph >> sc;
    f.get();
    std::vector<float> d(size_t(pw) * ph * 3);
    f.read((char*)d.data(), std::streamsize(d.size() * 4));
    pano.resize(d.size());
    for (int y = 0; y < ph; y++) memcpy(&pano[size_t(y) * pw * 3], &d[size_t(ph - 1 - y) * pw * 3], size_t(pw) * 12);
    turn = W.theme.skySun / 360 + std::atan2(W.theme.sun.y, W.theme.sun.x) / (2 * kPi);
  }
  for (size_t i = 0; i < L.charts.size(); i++) {
    const Face& F = W.faces[L.charts[i].face];
    for (int k = 1; k + 1 < F.nv; k++) {
      const V3 a = W.verts[F.v0];
      T.push_back({a, W.verts[F.v0 + k] - a, W.verts[F.v0 + k + 1] - a, F.n, (int)i});
    }
  }
  for (auto& s : W.solids)
    for (uint32_t f = s.f0; s.hard && f < s.f0 + s.nf; f++) {
      const Face& F = W.faces[f];
      if (F.mat >= rConcrete && F.mat < rEnd) continue;
      for (int k = 1; k + 1 < F.nv; k++) {
        const V3 a = W.verts[F.v0];
        T.push_back({a, W.verts[F.v0 + k] - a, W.verts[F.v0 + k + 1] - a, F.n, -2});
      }
    }
  const Terrain& t = W.terrain;
  for (int j = 0; j + 1 < t.n; j++)
    for (int i = 0; i + 1 < t.n; i++) {
      auto P = [&](int a, int b) { return V3{(i + a) * t.cell - t.half, (j + b) * t.cell - t.half, t.at(i + a, j + b)}; };
      const V3 a = P(0, 0), b = P(1, 0), c = P(1, 1), d = P(0, 1);
      T.push_back({a, b - a, c - a, norm(cross(b - a, c - a)), -1}),
          T.push_back({a, c - a, d - a, norm(cross(c - a, d - a)), -1});
    }
  N.resize(T.size() * 2 + 2), gUsed = 1;
  build(0, 0, (int)T.size());
  const size_t n = size_t(L.w) * L.h;
  E.assign(n, {}), sunA.assign(n, 0), gE.assign(size_t(G) * G, {}), gSun.assign(size_t(G) * G, 0);
  std::vector<V3> way(n), gWay(size_t(G) * G);
  auto ground = [&](int x, int y, V3& p, V3& nn) {
    const double X = ((x + .5) / G * 2 - 1) * W.groundLight, Y = ((y + .5) / G * 2 - 1) * W.groundLight;
    p = {X, Y, t.height(X, Y, &nn) + .012};
    V3 k;
    double deep;
    return !W.contact(p + V3{0, 0, .01}, 1e-3, k, deep);
  };
  parallel((int)L.charts.size(), [&](int i) {
    const Chart& c = L.charts[i];
    Rng r{uint32_t(i) * 2654435761u + 7};
    for (int y = 0; y < c.h; y++)
      for (int x = 0; x < c.w; x++) {
        float s = 0;
        for (int k = 0; k < 4; k++) {
          V3 p;
          if (place(c, x + .25 + .5 * (k & 1) - .5, y + .25 + .5 * (k >> 1) - .5, p))
            s += .25f * sunAt(p, W.faces[c.face].n, 6, r);
        }
        sunA[size_t(c.y + y) * L.w + c.x + x] = s;
      }
  });
  parallel(G, [&](int y) {
    Rng r{uint32_t(y) * 2654435761u + 99};
    for (int x = 0; x < G; x++) {
      V3 p, nn;
      if (ground(x, y, p, nn)) gSun[size_t(y) * G + x] = sunAt(p, nn, 16, r);
    }
  });
  for (int pass = 0; pass < 3; pass++) {
    const int k = pass == 2 ? rays : clampv(rays / 4, 16, 32);
    std::vector<F3> e2(n), g2(size_t(G) * G);
    parallel((int)L.charts.size(), [&](int i) {
      const Chart& c = L.charts[i];
      Rng r{uint32_t(i + pass * 77777) * 2654435761u + 13};
      const V3 nn = W.faces[c.face].n;
      std::vector<Got> g(size_t(c.w) * c.h);
      const std::vector<int> lit = lampsNear(c.at(W, c.x + c.w / 2., c.y + c.h / 2.), std::hypot(c.w * c.du, c.h * c.dw) / 2);
      std::vector<char> ok(g.size(), 0);
      for (int y = 0; y < c.h; y++)
        for (int x = 0; x < c.w; x++) {
          V3 p;
          Got& o = g[size_t(y) * c.w + x];
          if (!(ok[size_t(y) * c.w + x] = place(c, x, y, p))) continue;
          o = gather(p, nn, k, r);
          if (pass == 2 && lum(o.e) < .08f) {  // dark corners get four times the rays: few of them find any light
            const Got m = gather(p, nn, k * 3, r);
            o = {o.e * .25f + m.e * .75f, o.way * .25 + m.way * .75};
          }
          if (!lit.empty()) {
            const Got m = lampLight(p, nn, lit, pass == 2 ? (rays < 32 ? 3 : 12) : 2, r);
            o.e = o.e + m.e, o.way += m.way;
          }
        }
      // Against the noise: neighbours are averaged, but only where they are about as bright, so shadows keep their edges.
      for (int step : {1, 1, 2}) {
        auto from = g;
        for (int y = 0; y < c.h; y++)
          for (int x = 0; x < c.w; x++) {
            F3 s;
            V3 v;
            float q = 0;
            const bool here = ok[size_t(y) * c.w + x];
            const float l0 = lum(from[size_t(y) * c.w + x].e) + .002f;
            for (int b2 = -1; b2 <= 1; b2++)
              for (int a2 = -1; a2 <= 1; a2++) {
                const int X = x + a2 * step, Y = y + b2 * step;
                if (X < 0 || Y < 0 || X >= c.w || Y >= c.h || !ok[size_t(Y) * c.w + X]) continue;
                auto& o = from[size_t(Y) * c.w + X];
                const float d = std::log((lum(o.e) + .002f) / l0) * (l0 > .1f ? 4.f : 1.6f),
                            m = (a2 ? .5f : 1) * (b2 ? .5f : 1) * (here ? std::exp(-d * d) : 1);
                s = s + o.e * m, v += o.way * m, q += m;
              }
            if (q > 0) g[size_t(y) * c.w + x] = {s * (1 / q), v * (1 / q)};
          }
      }
      for (int y = 0; y < c.h; y++)
        for (int x = 0; x < c.w; x++) {
          const size_t d = size_t(c.y + y) * L.w + c.x + x;
          e2[d] = g[size_t(y) * c.w + x].e, way[d] = g[size_t(y) * c.w + x].way;
        }
    });
    // The sun draws sharp edges on the ground, the sky does not: on large maps every second point is enough for it.
    const int H = G / 1024, g0 = G / H;
    std::vector<Got> half(size_t(g0) * g0);
    std::vector<char> there(half.size(), 0);
    parallel(g0, [&](int y) {
      Rng r{uint32_t(y + pass * 5555) * 2654435761u + 5};
      std::vector<int> lit;
      for (int x = 0; x < g0; x++)
        for (int m = 0; m < H * H && !there[size_t(y) * g0 + x]; m++) {
          V3 p, nn;
          if (!ground(x * H + m % H, y * H + m / H, p, nn)) continue;
          Got& o = half[size_t(y) * g0 + x];
          o = gather(p, nn, std::max(16, k / 2), r), there[size_t(y) * g0 + x] = 1;
          if (lamps.empty()) continue;
          if (x % 16 == 0 || lit.empty()) lit = lampsNear({((x / 16 * 16 + 8) / double(g0) * 2 - 1) * W.groundLight, p.y, 0}, 2.);
          const Got a = lampLight(p, nn, lit, pass == 2 ? (rays < 32 ? 3 : 12) : 2, r);
          o.e = o.e + a.e, o.way += a.way;
        }
    });
    parallel(G, [&](int y) {
      for (int x = 0; x < G; x++) {
        const double u = (x + .5) / H - .5, v = (y + .5) / H - .5;
        Got o;
        float q = 0;
        for (int m = 0; m < 4; m++) {
          const int X = int(std::floor(u)) + (m & 1), Y = int(std::floor(v)) + (m >> 1);
          if (X < 0 || Y < 0 || X >= g0 || Y >= g0 || !there[size_t(Y) * g0 + X]) continue;
          const float w = float((1 - std::fabs(u - X)) * (1 - std::fabs(v - Y)));
          const Got& a = half[size_t(Y) * g0 + X];
          o.e = o.e + a.e * w, o.way += a.way * w, q += w;
        }
        if (q > 1e-4f) g2[size_t(y) * G + x] = o.e * (1 / q), gWay[size_t(y) * G + x] = o.way * (1 / q);
      }
    });
    E = e2, gE = g2;
    fprintf(stderr, "bounce %d done\n", pass + 1);
  }
  auto light = [](F3 c, uint8_t* o) {
    o[0] = by(std::cbrt(c.x / 3)), o[1] = by(std::cbrt(c.y / 3)), o[2] = by(std::cbrt(c.z / 3));
  };
  save(out + "_light.ppm", L.w, L.h, [&](size_t i, uint8_t* o) { light(E[i], o); });
  std::vector<int> own(n, -1);
  for (size_t i = 0; i < L.charts.size(); i++) {
    auto& c = L.charts[i];
    for (int y = 0; y < c.h; y++)
      for (int x = 0; x < c.w; x++) own[size_t(c.y + y) * L.w + c.x + x] = (int)i;
  }
  save(out + "_way.ppm", L.w, L.h, [&](size_t i, uint8_t* o) {
    const float l = std::max(lum(E[i]), 1e-4f);
    const V3 u = own[i] < 0 ? V3{} : L.charts[own[i]].U, v = own[i] < 0 ? V3{} : L.charts[own[i]].W;
    o[0] = by(dot(way[i], u) / l * .5 + .5), o[1] = by(dot(way[i], v) / l * .5 + .5), o[2] = by(sunA[i]);
  });
  save(out + "_ground.ppm", G, G, [&](size_t i, uint8_t* o) { light(gE[i], o); });
  save(out + "_groundway.ppm", G, G, [&](size_t i, uint8_t* o) {
    const float l = std::max(lum(gE[i]), 1e-4f);
    o[0] = by(gWay[i].x / l * .5 + .5), o[1] = by(gWay[i].y / l * .5 + .5), o[2] = by(gSun[i]);
  });
  std::ofstream kf(out + "_key.txt");
  kf << L.key << " " << thingsKey(W) << "\n";
  Rng tr{4711};
  for (auto& o : W.things) {  // the light that reaches each side of an object
    F3 side[6], all;
    bool ok[6] = {};
    int got = 0;
    float sun = 0;
    const V3 half = o.size * (o.scale / 2);
    for (int a = 0; a < 3; a++)
      for (int g = 0; g < 2; g++) {
        const int k = a * 2 + g;
        V3 d;
        d[a] = g ? -1 : 1;
        const V3 n = o.q.rot(d);
        int m = 0;
        for (double q : {-.5, 0., .5}) {
          V3 l = d * (half[a] + .12);
          l[(a + 1) % 3] = q * half[(a + 1) % 3];
          const V3 p = o.pos + o.q.rot(l + V3{0, 0, half.z});
          V3 nn;
          double deep;
          if (n.z < -.7 || p.z < W.ground(p.x, p.y) + .03 || W.contact(p, .03, nn, deep)) continue;
          side[k] = side[k] + gather(p, n, rays * 2, tr).e + lampLight(p, n, lampsNear(p, .1), 12, tr).e, m++;
        }
        if (m) side[k] = side[k] * (1.f / m), all = all + side[k], ok[k] = true, got++;
      }
    int tries = 0;
    for (int i = 0; i < 40; i++) {
      const V3 p = o.pos + o.q.rot({(tr() * 2 - 1) * half.x, (tr() * 2 - 1) * half.y, half.z}) +
                   V3{0, 0, 1} * (std::max({half.x, half.y, half.z}) + .15);
      V3 nn;
      double deep;
      if (!W.contact(p, .02, nn, deep)) sun += sunAt(p, W.theme.sun, 4, tr), tries++;
    }
    for (int k = 0; k < 6; k++) {
      if (!ok[k]) side[k] = all * (.35f / std::max(got, 1));
      kf << side[k].x << " " << side[k].y << " " << side[k].z << " ";
    }
    kf << (tries ? sun / tries : 0) << "\n";
  }
  // Views for the author: OUT_viewN.ppm, no textures.
  struct View {
    V3 p;
    double yaw, pitch;
  };
  const View views[] = {{{-52, -14, 5}, 22, 2}, {{-27, -3, 2.4}, 8, 4},    {{4, 4, 5.6}, -20, -10},
                        {{39, -9, 5.2}, 90, 0}, {{62, 34, 14}, -140, -12}, {{-10, -40, 9}, 80, -6}};
  int id = 0;
  for (auto& w : views) {
    const int X = 800, Y = 450;
    std::vector<F3> im(size_t(X) * Y);
    parallel(Y, [&](int y) {
      for (int x = 0; x < X; x++) {
        const double a = std::tan(50 * kPi / 180), sx = (1 - (x + .5) / X * 2) * a, sy = (1 - (y + .5) / Y * 2) * a * Y / X;
        const Quat q = Quat::axis({0, 0, 1}, w.yaw * kPi / 180) * Quat::axis({0, 1, 0}, -w.pitch * kPi / 180);
        const V3 d = norm(q.rot({1, sx, sy}));
        double tt;
        const int h = trace(w.p, d, 900, tt, false);
        im[size_t(y) * X + x] = h < 0 ? sky(d) : leaving(T[h], w.p + d * tt, d);
      }
    });
    save(out + "_view" + std::to_string(id++) + ".ppm", X, Y, [&](size_t i, uint8_t* o) {
      auto f = [](float v) { return by(std::pow(std::max(0.f, 1 - std::exp(-v * 1.9f)), 1 / 2.2f)); };
      o[0] = f(im[i].x), o[1] = f(im[i].y), o[2] = f(im[i].z);
    });
  }
}
