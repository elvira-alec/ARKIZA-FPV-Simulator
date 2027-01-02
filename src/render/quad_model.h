// Detailed quad models with reflective shading. The 5-inch uses the plate outlines of the open
// TBS Source One V6 drawing; the whoops are modelled by hand after the BETAFPV Air75 II and Meteor75 Pro, the Pavo20 Pro II
// follows the drawing of its maker (tools/gen_pavo.py).
// Included by scene.cpp only. Model units are metres, x forward, y left, z up, origin at the frame centre.
#pragma once
#include <map>
#include "pavo_plates.h"
#include "source_one.h"
namespace fpv {
// 1 for the model right in front of the eye, less for the plainer ones seen from further away.
inline double gFine = 1;
struct ModelMesh {
  struct Vtx {
    float p[3], uv[2], n[3];
    uint8_t c[4], m[4];  // m: metal, gloss, pattern, how much of the sky it sees
  };
  std::vector<Vtx> v;
  unsigned vao = 0, vbo = 0;
  int count = 0, glass = 0;  // from vertex glass on it is see-through
  // Current material.
  Color3 color;
  uint8_t alpha = 255, metal = 0, gloss = 90, pattern = 0;
  void mat(Color3 c, int gl = 90, int me = 0, int pat = 0, int al = 255) {
    color = c, gloss = (uint8_t)gl, metal = (uint8_t)me, pattern = (uint8_t)pat, alpha = (uint8_t)al;
  }
  void add(V3 p, V3 n, double u, double w) {
    v.push_back({{(float)p.x, (float)p.y, (float)p.z},
                 {(float)u, (float)w},
                 {(float)n.x, (float)n.y, (float)n.z},
                 {color.r, color.g, color.b, alpha},
                 {metal, gloss, pattern, 255}});
  }
  void tri(V3 a, V3 b, V3 c, V3 na, V3 nb, V3 nc) { add(a, na, a.x, a.y), add(b, nb, b.x, b.y), add(c, nc, c.x, c.y); }
  void quad(V3 a, V3 b, V3 c, V3 d, V3 na, V3 nb, V3 nc, V3 nd) { tri(a, b, c, na, nb, nc), tri(a, c, d, na, nc, nd); }
  void quad(V3 a, V3 b, V3 c, V3 d) {
    V3 n = norm(cross(b - a, d - a));
    quad(a, b, c, d, n, n, n, n);
  }
  // Box with bevelled edges, which catch the light like real parts do.
  void box(V3 c, V3 h, double bevel = 0.0004, Quat q = {}) {
    if (gFine < .9 && std::max({h.x, h.y, h.z}) < .0012 / gFine) return;  // too small to be seen
    if (gFine < .4) {
      for (int a = 0; a < 3; a++)
        for (int s = -1; s <= 1; s += 2) {
          V3 n, u, w;
          n[a] = s, u[(a + 1) % 3] = h[(a + 1) % 3], w[(a + 2) % 3] = h[(a + 2) % 3];
          const V3 o = c + q.rot(n * h[a]);
          n = q.rot(n), u = q.rot(u), w = q.rot(w);
          quad(o - u - w, o + u - w, o + u + w, o - u + w, n, n, n, n);
        }
      return;
    }
    bevel = std::min(bevel, std::min({h.x, h.y, h.z}) * 0.7);
    auto P = [&](V3 s, int ax) {  // corner s, pushed out along axis ax
      V3 p{s.x * (h.x - (ax == 0 ? 0 : bevel)), s.y * (h.y - (ax == 1 ? 0 : bevel)), s.z * (h.z - (ax == 2 ? 0 : bevel))};
      return c + q.rot(p);
    };
    for (int a = 0; a < 3; a++)
      for (int s = -1; s <= 1; s += 2) {
        int b = (a + 1) % 3, d = (a + 2) % 3;
        auto S = [&](int u, int w) {
          V3 k;
          k[a] = s, k[b] = u, k[d] = w;
          return k;
        };
        V3 n;
        n[a] = s;
        n = q.rot(n);
        quad(P(S(-1, -1), a), P(S(1, -1), a), P(S(1, 1), a), P(S(-1, 1), a), n, n, n, n);
        // the bevel between faces a and b, on the side (s, u)
        for (int u = -1; u <= 1; u += 2) {
          V3 m;
          m[b] = u;
          m = q.rot(m);
          V3 e = norm(n + m);
          quad(P(S(u, -1), a), P(S(u, 1), a), P(S(u, 1), b), P(S(u, -1), b), n, n, e, e);
        }
      }
    for (int i = 0; i < 8; i++) {
      V3 s{i & 1 ? 1. : -1., i & 2 ? 1. : -1., i & 4 ? 1. : -1.}, n = q.rot(norm(s));
      tri(P(s, 0), P(s, 1), P(s, 2), n, n, n);
    }
  }
  // Solid of revolution around axis z of frame (o, q). Points are (radius, height); sharp corners stay sharp.
  void lathe(V3 o, Quat q, const std::vector<std::pair<double, double>>& p, int n, double a0 = 0, double a1 = 2 * kPi) {
    if (gFine < .9) n = std::max(gFine < .4 ? 6 : 7, int(n * gFine));
    for (size_t i = 0; i + 1 < p.size(); i++) {
      auto nrm = [&](size_t k) {
        V3 t{p[k + 1].first - p[k].first, 0, p[k + 1].second - p[k].second};
        return norm(V3{t.z, 0, -t.x});
      };
      V3 m = nrm(i), lo = m, hi = m;
      if (i > 0 && dot(nrm(i - 1), m) > 0.8) lo = norm(m + nrm(i - 1));
      if (i + 2 < p.size() && dot(nrm(i + 1), m) > 0.8) hi = norm(m + nrm(i + 1));
      for (int k = 0; k < n; k++) {
        double A = a0 + (a1 - a0) * k / n, B = a0 + (a1 - a0) * (k + 1) / n;
        auto at = [&](double a, size_t j) {
          return o + q.rot({p[j].first * std::cos(a), p[j].first * std::sin(a), p[j].second});
        };
        auto N = [&](double a, V3 l) { return q.rot({l.x * std::cos(a), l.x * std::sin(a), l.z}); };
        quad(at(A, i), at(B, i), at(B, i + 1), at(A, i + 1), N(A, lo), N(B, lo), N(B, hi), N(A, hi));
      }
    }
  }
  void cyl(V3 o, double r, double h, int n = 12, double bevel = 0, Quat q = {}) {
    lathe(o, q, {{0, 0}, {r, 0}, {r, h - bevel}, {r - bevel, h}, {0, h}}, n);
  }
  // Round cable through a list of points, smoothed.
  void cable(std::vector<V3> p, double r, int n = 6) {
    if (gFine < .4) return;
    if (gFine < .9) n = 3;
    for (int k = 0; k < (gFine < .9 ? 1 : 2); k++) {
      std::vector<V3> o{p[0]};
      for (size_t i = 0; i + 1 < p.size(); i++)
        o.push_back(p[i] * .75 + p[i + 1] * .25), o.push_back(p[i] * .25 + p[i + 1] * .75);
      o.push_back(p.back());
      p = o;
    }
    std::vector<V3> pa, na;
    for (size_t i = 0; i < p.size(); i++) {
      V3 t = norm(p[std::min(i + 1, p.size() - 1)] - p[i ? i - 1 : 0]),
         u = norm(cross(t, std::fabs(t.z) < .8 ? V3{0, 0, 1} : V3{1, 0, 0})), w = cross(t, u);
      for (int k = 0; k <= n; k++) {
        double a = 2 * kPi * k / n;
        V3 d = u * std::cos(a) + w * std::sin(a);
        pa.push_back(p[i] + d * r), na.push_back(d);
      }
      if (i)
        for (int k = 0; k < n; k++) {
          size_t b = i * (n + 1) + k, a = b - n - 1;
          quad(pa[a], pa[a + 1], pa[b + 1], pa[b], na[a], na[a + 1], na[b + 1], na[b]);
        }
    }
  }
  // Flat part cut from a sheet, with bevelled edges and holes. f maps (x, y, height 0..t) to model space.
  template <class F>
  void plate(const PlateShape& s, double t, bool mirror, F f, double bev = 0.00025) {
    std::vector<V3> p, out;
    double my = mirror ? -1 : 1;
    for (int r = 0, a = 0; r < s.rings; a = s.ends[r++])
      for (int i = a, n = s.ends[r] - a; i < s.ends[r]; i++) {
        auto P = [&](int k) { return V3{s.v[a + (k + n) % n][0] * 1e-5, s.v[a + (k + n) % n][1] * 1e-5 * my, 0}; };
        V3 c = P(i - a), e = norm(c - P(i - a - 1)), g = norm(P(i - a + 1) - c), m = norm(V3{e.y + g.y, -e.x - g.x, 0}) * my;
        p.push_back(c), out.push_back(m);
      }
    const uint8_t weave = pattern;
    V3 o = f(V3{0, 0, 0});
    auto N = [&](V3 n) { return norm(f(n) - o); };
    V3 up = N({0, 0, 1}), dn = -up;
    for (int k = 0; k < s.tris; k++) {
      V3 q[3], w[3];
      for (int j = 0; j < 3; j++) {
        int i = s.tri[k * 3 + j];
        q[j] = p[i] - out[i] * bev, w[j] = q[j];
        q[j].z = t;
      }
      auto T = [&](V3* x, V3 n) {
        for (int j = 0; j < 3; j++) add(f(x[j]), n, x[j].x, x[j].y);
      };
      T(q, up), T(w, dn);
    }
    pattern = 0;  // the cut edges show no weave
    for (int r = 0, a = 0; r < s.rings; a = s.ends[r++])
      for (int i = a; i < s.ends[r]; i++) {
        int j = i + 1 < s.ends[r] ? i + 1 : a;
        V3 na = out[i], nb = out[j], fl = norm(V3{p[j].y - p[i].y, -(p[j].x - p[i].x), 0}) * my;
        if (dot(na, fl) < .9) na = fl;
        if (dot(nb, fl) < .9) nb = fl;
        auto Q = [&](int k, double in, double z) {
          V3 x = p[k] - out[k] * in;
          x.z = z;
          return f(x);
        };
        if (gFine < .9) {
          quad(Q(i, 0, 0), Q(j, 0, 0), Q(j, 0, t), Q(i, 0, t), N(na), N(nb), N(nb), N(na));
          continue;
        }
        V3 A = N(na), B = N(nb), Au = norm(A + up), Bu = norm(B + up), Ad = norm(A + dn), Bd = norm(B + dn);
        quad(Q(i, 0, bev), Q(j, 0, bev), Q(j, 0, t - bev), Q(i, 0, t - bev), A, B, B, A);
        quad(Q(i, 0, t - bev), Q(j, 0, t - bev), Q(j, bev, t), Q(i, bev, t), Au, Bu, Bu, Au);
        quad(Q(i, bev, 0), Q(j, bev, 0), Q(j, 0, bev), Q(i, 0, bev), Ad, Bd, Bd, Ad);
      }
    pattern = weave;
  }
  void bind() {
    rlEnableVertexBuffer(vbo);
    const int st = sizeof(Vtx);
    rlSetVertexAttribute(0, 3, RL_FLOAT, false, st, 0);
    rlSetVertexAttribute(1, 2, RL_FLOAT, false, st, 12);
    rlSetVertexAttribute(2, 3, RL_FLOAT, false, st, 20);
    rlSetVertexAttribute(3, 4, RL_UNSIGNED_BYTE, true, st, 32);
    rlSetVertexAttribute(4, 4, RL_UNSIGNED_BYTE, true, st, 36);
    for (int i = 0; i < 5; i++) rlEnableVertexAttribute(i);
  }
  void upload() {
    std::vector<Vtx> see;
    size_t o = 0;
    for (size_t i = 0; i + 2 < v.size(); i += 3)
      for (int k = 0; k < 3; k++) v[i].c[3] < 255 ? see.push_back(v[i + k]) : (void)(v[o++] = v[i + k]);
    v.resize(o);
    glass = (int)o;
    v.insert(v.end(), see.begin(), see.end());
    count = (int)v.size();
    if (!count) return;
    vao = rlLoadVertexArray();
    rlEnableVertexArray(vao);
    vbo = rlLoadVertexBuffer(v.data(), int(v.size() * sizeof(Vtx)), false);
    bind();
    rlDisableVertexArray();
    rlDisableVertexBuffer();
    v = {};
  }
  void draw(bool see) {  // the solid part or the see-through one
    const int a = see ? glass : 0, n = see ? count - glass : glass;
    if (!n) return;
    if (!rlEnableVertexArray(vao)) bind();
    rlDrawVertexArray(a, n);
    if (!vao) rlDisableVertexAttribute(4);
    rlDisableVertexArray();
    rlDisableVertexBuffer();
  }
  void free() {
    if (vbo) rlUnloadVertexBuffer(vbo), rlUnloadVertexArray(vao);
    vbo = vao = 0;
    count = 0;
  }
};
struct QuadModel {
  ModelMesh body, arm[4], bell, blade[2],
      hub, shape;                           // shape: all of it in one piece, for the edge around it. arm: RR, FR, RL, FL, each with its motor on +x; blade: counter-clockwise, clockwise
  double armTop = 0, bellZ = 0, propZ = 0;  // heights above the frame centre
};
const uint8_t kPatCarbon = 60, kPatWeave = 130, kPatBrushed = 200, kPatStripes = 95;  // values of m[2], see the shader
const Color3 kCarbon{34, 36, 40}, kSteelC{176, 180, 188}, kBlackAl{30, 31, 35}, kGold{214, 162, 74}, kCopper{196, 104, 52},
    kPcb{18, 26, 24};

// Paint chosen by the pilot. Plastic may be see-through, carbon and metal may not.
inline void skin(ModelMesh& m, const QuadParams& p, int part, Color3 sold, int alpha, int gl, int me = 0, int pat = 0,
                 bool plastic = true) {
  const Paint& k = kPaint[clampv(p.config.paint[part], 0, kPaints - 1)];
  const bool own = p.config.paint[part] > 0;
  if (own && k.finish) return m.mat(k.c, k.finish == 1 ? 215 : 150, k.finish == 1 ? 210 : 0, k.finish == 1 ? pat : kPatStripes);
  m.mat(own ? k.c : sold, gl, me, pat, !plastic ? 255 : own ? k.alpha : alpha);
}
// Baked shadows: how much of the sky each corner of the model sees, found by walking through a coarse block model of it.
struct SkyShade {
  V3 lo;
  double cell;
  int n[3];
  std::vector<uint8_t> full;
  SkyShade(V3 a, V3 b, double c) : lo(a), cell(c) {
    for (int i = 0; i < 3; i++) n[i] = int((b[i] - a[i]) / c) + 2;
    full.assign(size_t(n[0]) * n[1] * n[2], 0);
  }
  uint8_t* at(V3 p) {
    const int x = (int)std::floor((p.x - lo.x) / cell), y = (int)std::floor((p.y - lo.y) / cell),
              z = (int)std::floor((p.z - lo.z) / cell);
    if (x < 0 || y < 0 || z < 0 || x >= n[0] || y >= n[1] || z >= n[2]) return nullptr;
    return &full[(size_t(z) * n[1] + y) * n[0] + x];
  }
  void add(const ModelMesh& m, V3 o, Quat q) {
    auto P = [&](size_t i) { return o + q.rot({m.v[i].p[0], m.v[i].p[1], m.v[i].p[2]}); };
    for (size_t i = 0; i + 2 < m.v.size(); i += 3) {
      if (m.v[i].c[3] < 255) continue;
      const V3 a = P(i), u = P(i + 1) - a, w = P(i + 2) - a;
      const int k = std::min(200, 1 + int(std::max({len(u), len(w), len(u - w)}) / (cell * .8)));
      for (int s = 0; s <= k; s++)
        for (int t = 0; s + t <= k; t++)
          if (uint8_t* f = at(a + u * (double(s) / k) + w * (double(t) / k))) *f = 1;
    }
  }
  void bake(ModelMesh& m) {
    static const std::vector<V3> dirs = [] {
      std::vector<V3> d;
      for (int i = 0; i < 26; i++) {
        const double z = 1 - (2 * i + 1) / 26.0, a = i * 2.39996, r = std::sqrt(1 - z * z);
        d.push_back({r * std::cos(a), r * std::sin(a), z});
      }
      return d;
    }();
    for (auto& x : m.v) {
      const V3 k{x.n[0], x.n[1], x.n[2]}, o = V3{x.p[0], x.p[1], x.p[2]} + k * (cell * 1.7);
      double got = 0, all = 0;
      for (auto& d : dirs) {
        const double c = dot(d, k);
        if (c < .12) continue;
        const double w = c * (d.z > 0 ? 1.4 : .7);
        double open = 1;
        for (int s = 1; s <= 12; s++)
          if (const uint8_t* f = at(o + d * (cell * 1.15 * s)); f && *f) {
            open = s / 16.0;
            break;
          }
        got += w * open, all += w;
      }
      x.m[3] = uint8_t(255 * clampv(all > 0 ? got / all : 1, 0.0, 1.0));
    }
    // The blocks are coarse, so corners close together that look the same way share one value.
    std::map<std::array<int, 6>, std::pair<double, int>> sum;
    const double k = 1 / (cell * 5);
    auto key = [&](const ModelMesh::Vtx& x, int a, int b, int c) {
      return std::array<int, 6>{int(std::floor(x.p[0] * k)) + a, int(std::floor(x.p[1] * k)) + b, int(std::floor(x.p[2] * k)) + c,
                                (int)std::lround(x.n[0]),        (int)std::lround(x.n[1]),        (int)std::lround(x.n[2])};
    };
    for (auto& x : m.v) {
      auto& e = sum[key(x, 0, 0, 0)];
      e.first += x.m[3], e.second++;
    }
    for (auto& x : m.v) {
      double v = 0, w = 0;
      for (int a = -1; a <= 1; a++)
        for (int b = -1; b <= 1; b++)
          for (int c = -1; c <= 1; c++)
            if (auto it = sum.find(key(x, a, b, c)); it != sum.end()) {
              const double u = std::sqrt((double)it->second.second) * (a || b || c ? .5 : 1);
              v += u * it->second.first / it->second.second, w += u;
            }
      x.m[3] = uint8_t(v / w);
    }
  }
};
inline void screw(ModelMesh& m, V3 p, double r = 0.0026, double h = 0.0016) {  // button head with a hex socket
  if (gFine < .9) return;
  m.mat({52, 54, 60}, 170, 200);
  m.lathe(p, {}, {{r, 0}, {r * .95, h * .5}, {r * .7, h * .9}, {r * .42, h}, {r * .42, h * .45}, {0, h * .45}}, 10);
}
// Outrunner: base and windings belong to the arm, the bell turns. z0 is the mounting surface.
inline double motorBase(ModelMesh& m, V3 c, double sd, double sh, bool whoop) {
  double R = sd / 2 + (whoop ? .0009 : .0027), base = whoop ? .0012 : std::min(.0042, sd * .19);
  m.mat(whoop ? Color3{40, 42, 48} : kBlackAl, 190, 170);
  m.lathe(c, {}, {{0, 0}, {R * .72, 0}, {R * .72, base * .35}, {R * .96, base * .7}, {R * .96, base}, {R * .4, base}},
          whoop ? 16 : 24);
  if (!whoop)
    for (int k = 0; k < 4; k++)
      screw(m, c + V3{sd * .51 * std::cos(k * kPi / 2 + .785), sd * .51 * std::sin(k * kPi / 2 + .785), 0}, sd * .1);
  if (gFine < .4) return base;
  int poles = whoop ? 9 : 12;  // copper coils between the stator teeth
  for (int k = 0; k < poles; k++) {
    Quat q = Quat::axis({0, 0, 1}, 2 * kPi * k / poles);
    m.mat(kCopper, 170, 150);
    m.box(c + q.rot({sd * .33, 0, base + sh * .5 + .0004}), {sd * .13, sd * .055, sh * .5}, sd * .03, q);
    m.mat({60, 62, 68}, 120, 160);
    m.box(c + q.rot({sd * .485, 0, base + sh * .5 + .0004}), {sd * .015, sd * .105, sh * .42}, .0001, q);
  }
  return base;
}
inline double motorBell(ModelMesh& m, double sd, double sh, bool whoop, Color3 tone,
                        Color3 ring) {  // z = 0 at the lower rim; returns the height
  double R = sd / 2 + (whoop ? .0011 : std::min(.0030, sd * .13)), h = sh + (!whoop ? .0052 : sd < .010 ? .0016 : .0027), w = whoop ? .0005 : .0012;
  int n = whoop ? 20 : 36;
  m.mat(ring, 215, 235, kPatBrushed);  // steel flux ring
  m.lathe({}, {}, {{R - w, 0}, {R, 0}, {R, h * .62}}, n);
  m.mat(tone, 225, 150);
  m.lathe({}, {},
          {{R, h * .62},
           {R + w * .25, h * .64},
           {R + w * .25, h * .80},
           {R * .97, h * .93},
           {R * .90, h},
           {R * .74, h},
           {R * .74, h * .86}},
          n);
  m.mat({26, 27, 30}, 130, 120);  // magnets on the inside
  m.lathe({}, {}, {{R - w, h * .84}, {R - w, 0}}, n);
  for (int k = 0; k < (gFine < .9 ? 0 : 14); k++) {
    Quat q = Quat::axis({0, 0, 1}, 2 * kPi * k / 14);
    m.mat({150, 152, 160}, 190, 220);
    m.box(q.rot({R - w * 1.7, 0, h * .36}), {w * .5, R * .17, h * .32}, w * .2, q);
  }
  int sp = whoop ? 3 : 6;  // swept spokes; the windings show between them
  for (int k = 0; k < sp; k++) {
    Quat q = Quat::axis({0, 0, 1}, 2 * kPi * k / sp);
    m.mat(tone, 225, 150);
    m.box(q.rot({R * .5, R * .06, h * .93}), {R * .30, R * (whoop ? .13 : .085), h * .055}, w * .3,
          q * Quat::axis({0, 0, 1}, .28));
  }
  m.mat(tone, 225, 150);
  m.lathe({}, {}, {{R * .30, h * .8}, {R * .30, h * .99}, {R * .26, h * 1.02}, {0, h * 1.02}}, 16);
  return h;
}
inline double chordAt(double x, bool whoop) {  // of a blade, in radii, at x radii from the hub
  return whoop ? .17 + .21 * std::sin(std::min(1.0, x * 1.15) * 2.2) : .115 + .115 * std::sin(std::min(1.0, x * 1.25) * 2.45);
}
inline void propBlade(ModelMesh& m, double R, double pitch, int spin, bool whoop) {
  const int nu = gFine < .4 ? 4 : gFine < .9 ? 8 : 16, nc = gFine < .4 ? 1 : gFine < .9 ? 2 : 5;
  std::vector<V3> p[17], nn[17];
  double r0 = whoop ? .0026 : R < .05 ? .0036 : .0062;
  for (int i = 0; i <= nu; i++) {
    double u = double(i) / nu, r = r0 + (R - r0) * u, x = r / R;
    double ch = R * chordAt(x, whoop);
    if (u > .86) ch *= std::sqrt(std::max(0.03, 1 - std::pow((u - .86) / .145, 2.0)));  // rounded tip
    double th = std::min(.95, std::atan(pitch / (2 * kPi * std::max(r, R * .16)))),
           sweep =
               whoop ? R * .035 * (std::sin(x * 3.0) - x * x) * x : R * (.20 - .27 * x) * x;  // starts in the middle of the hub
    for (int k = 0; k <= nc; k++) {
      double e = double(k) / nc - .5 + .08 * x, y = sweep - e * ch, camber = ch * .07 * (1 - std::pow(e / .58, 2.0));
      p[i].push_back({r, spin * y * std::cos(th), y * std::sin(th) + camber});
    }
  }
  for (int i = 0; i <= nu; i++)
    for (int k = 0; k <= nc; k++) {
      V3 a = p[std::min(i + 1, nu)][k] - p[std::max(i - 1, 0)][k], b = p[i][std::min(k + 1, nc)] - p[i][std::max(k - 1, 0)];
      V3 n = norm(cross(a, b));
      nn[i].push_back(n.z < 0 ? -n : n);
    }
  for (int i = 0; i < nu; i++)
    for (int k = 0; k < nc; k++) {
      m.quad(p[i][k], p[i + 1][k], p[i + 1][k + 1], p[i][k + 1], nn[i][k], nn[i + 1][k], nn[i + 1][k + 1], nn[i][k + 1]);
    }
}
inline void lens(ModelMesh& m, V3 o, Quat q, double r) {  // looks along +x of q
  Quat z = q * Quat::axis({0, 1, 0}, kPi / 2);
  m.mat({24, 25, 28}, 160, 60);
  m.lathe(o, z, {{r * 1.25, 0}, {r * 1.25, r * .5}, {r, r * .6}, {r, r * 1.5}, {r * .86, r * 1.55}, {r * .78, r * 1.25}}, 20);
  m.mat({24, 34, 74}, 255, 110);
  m.lathe(o, z, {{r * .78, r * 1.25}, {r * .6, r * 1.42}, {r * .3, r * 1.52}, {0, r * 1.55}}, 20);
}
inline void battery(ModelMesh& m, V3 c, V3 d, bool whoop) {
  V3 h = d * .5;
  if (whoop) {
    m.mat({28, 30, 38}, 200);
    m.box(c, h, h.z * .55);
    m.mat({120, 90, 220}, 210);
    m.box(c + V3{-h.x * .1, 0, 0}, {h.x * .42, h.y * 1.004, h.z * 1.008}, h.z * .55);
    m.mat({238, 238, 244}, 200);
    m.box(c + V3{h.x * .42, 0, 0}, {h.x * .06, h.y * 1.006, h.z * 1.01}, h.z * .55);
    m.mat({235, 190, 60}, 170);
    m.box(c + V3{-h.x * 1.05, 0, 0}, {h.x * .07, h.y * .42, h.z * .7}, .0004);  // BT2.0 plug
    return;
  }
  m.mat({26, 28, 33}, 150);  // heat-shrink wrap with printed bands
  m.box(c, h, .003);
  auto band = [&](double x, double w, Color3 k, double g = 1.004) {
    m.mat(k, 190), m.box(c + V3{x * h.x, 0, 0}, {w * h.x, h.y * g, h.z * g}, .003);
  };
  band(.52, .10, {226, 60, 44});
  band(.36, .03, {240, 240, 244});
  band(-.42, .22, {44, 48, 58});
  m.mat({236, 238, 242}, 150);
  for (int k = 0; k < 3; k++) m.box(c + V3{-h.x * (.30 + k * .1), 0, h.z * 1.006}, {h.x * .018, h.y * .5, .0001}, .00005);
  m.mat({34, 35, 40}, 60, 0, kPatWeave);  // strap and its buckle
  m.box(c + V3{-h.x * .02, 0, -.0006}, {.010, h.y + .0013, h.z + .0016}, .0032);
  m.mat({60, 62, 68}, 120);
  m.box(c + V3{-h.x * .02, h.y * .3, h.z + .0018}, {.0112, .004, .0009}, .0005);
  V3 e = c + V3{-h.x, 0, 0};
  for (int s = -1; s <= 1; s += 2) {  // main leads to an XT60
    m.mat(s > 0 ? Color3{196, 34, 30} : Color3{22, 22, 24}, 150);
    m.cable({e + V3{.002, s * .006, h.z * .3}, e + V3{-.012, s * .006, h.z * .3}, e + V3{-.020, s * .0045, -h.z * .7},
             e + V3{-.012, s * .0045, -h.z * 1.35}},
            .0020);
  }
  m.mat({238, 192, 40}, 140);
  m.box(e + V3{-.006, 0, -h.z * 1.35}, {.008, .0078, .0040}, .0012);
  m.mat({236, 236, 236}, 110);  // balance lead
  m.box(e + V3{-.001, -h.y * .62, h.z * .45}, {.0035, .008, .0025}, .0004);
  for (int k = 0; k < 7; k++) {
    m.mat(k == 0 ? Color3{20, 20, 20} : k == 6 ? Color3{200, 40, 36} : Color3{230, 230, 232}, 120);
    m.cable({e + V3{.002, -h.y * .3 + k * .0011, h.z * .5}, e + V3{-.008, -h.y * .4 + k * .0011, h.z * .75},
             e + V3{-.003, -h.y * .62 - .0034 + k * .0011, h.z * .45}},
            .0005, 4);
  }
}
inline void board(ModelMesh& m, V3 c, double s, int seed, double yaw = 0) {  // circuit board with parts on top
  Quat q = Quat::axis({0, 0, 1}, yaw);
  m.mat(kPcb, 175, 20);
  m.box(c, {s, s, .0008}, .0003, q);
  for (int k = 0; k < 4; k++) {
    V3 o{(k & 1 ? 1 : -1) * s * .85, (k & 2 ? 1 : -1) * s * .85, 0};
    m.mat(kGold, 200, 220);
    m.lathe(c + q.rot(o), q, {{s * .13, .0009}, {s * .13, .0011}, {s * .07, .0011}}, 10);
  }
  uint32_t n = 0;
  auto R = [&] { return hash01(seed, ++n, 77); };
  for (int k = 0; k < 22; k++) {
    double x = (R() * 2 - 1) * s * .72, y = (R() * 2 - 1) * s * .72, w = s * (.04 + .13 * R()), l = s * (.04 + .13 * R());
    k % 3 == 0 ? m.mat({30, 31, 34}, 150) : k % 3 == 1 ? m.mat(kSteelC, 190, 220) : m.mat({150, 120, 90}, 120);
    m.box(c + q.rot({x, y, .0008 + .0006}), {w, l, .0004 + .0004 * R()}, .0001, q);
  }
  m.mat({24, 25, 28}, 190);
  m.box(c + V3{0, 0, .0016}, {s * .27, s * .27, .0008}, .0002, q * Quat::axis({0, 0, 1}, .785));
}
inline void buildFreestyle5(QuadModel& q, const QuadParams& p) {
  auto flat = [](double z) { return [z](V3 a) { return V3{a.x, a.y, a.z + z}; }; };
  auto& b = q.body;
  const int cg = 150;
  auto trim = [&](Color3 k) { return painted(p.config, 1, k); };
  auto rubber = [&](Color3 k) { return painted(p.config, 5, k); };
  skin(b, p, 0, kCarbon, 255, cg, 0, kPatCarbon, false);
  b.plate(kPlateFront, .002, false, flat(-.005));
  b.plate(kPlateRear, .002, false, flat(.003));
  b.plate(kPlateTop, .002, false, flat(.027));
  for (int s = -1; s <= 1; s += 2) {  // camera side plates stand on edge
    skin(b, p, 0, kCarbon, 255, cg, 0, kPatCarbon, false);
    b.plate(kPlateSide, .002, false, [s](V3 a) { return V3{a.x, s * .0111 + a.z - .001, a.y}; });
  }
  auto post = [&](double x, double y, double z0, double h) {  // knurled aluminium standoff with screws
    b.mat(trim(Color3{196, 44, 38}), 225, 190, kPatBrushed);
    b.lathe({x, y, z0}, {}, {{.0025, 0}, {.0025, h * .18}, {.0021, h * .24}, {.0021, h * .76}, {.0025, h * .82}, {.0025, h}}, 12);
    screw(b, {x, y, .029});
  };
  for (int s = -1; s <= 1; s += 2) {
    post(.0529, s * .0147, -.003, .030), post(.0279, s * .0147, -.003, .030);
    post(-.0283, s * .0147, .005, .022), post(-.0805, s * .0112, .005, .022);
  }
  // Electronics: speed controller, flight controller, capacitor, video transmitter, receiver.
  for (int k = 0; k < 4; k++) {
    b.mat({40, 42, 46}, 80);
    b.cyl({(k & 1 ? 1 : -1) * .01525, (k & 2 ? 1 : -1) * .01525, .005}, .0024, .013, 8);
  }
  board(b, {0, 0, .0095}, .0185, 3), board(b, {0, 0, .0165}, .0170, 8);
  b.mat({28, 30, 60}, 200, 30);
  b.lathe({-.021, -.006, .0125}, Quat::axis({0, 1, 0}, -kPi / 2),
          {{0, 0}, {.0048, 0}, {.005, .0008}, {.005, .015}, {.0046, .016}}, 14);
  b.mat(kSteelC, 220, 230);
  b.lathe({-.037, -.006, .0125}, Quat::axis({0, 1, 0}, -kPi / 2), {{.0046, 0}, {0, .0002}}, 14);
  b.mat({42, 44, 50}, 170, 190, kPatBrushed);  // finned transmitter
  b.box({-.055, 0, .0095}, {.0135, .0125, .0028}, .0005);
  for (int k = -4; k <= 4; k++) b.box({-.055, k * .0027, .0132}, {.0125, .0005, .0012}, .0002);
  b.mat({238, 192, 40}, 140);
  b.box({-.030, .013, .015}, {.007, .0040, .0078}, .001);
  for (int s = 0; s < 2; s++)
    b.mat(s ? Color3{196, 34, 30} : Color3{22, 22, 24}, 150),
        b.cable({{-.026, .013, .012 + s * .006}, {-.018, .017, .012}, {-.012, .013 - s * .004, .0105}}, .0018);
  b.mat({200, 206, 214}, 150);
  b.cable({{.050, .003, .012}, {.036, .008, .016}, {.018, .005, .018}, {.010, .010, .0175}}, .0008);
  b.mat({226, 200, 70}, 150), b.cable({{.050, .000, .012}, {.036, .005, .017}, {.018, .003, .0185}, {.010, .007, .0175}}, .0006);
  // Antennas: SMA with a pagoda-style cap in a printed mount, and the immortal T of the receiver.
  b.mat(rubber(Color3{214, 60, 44}), 70);
  b.box({-.084, 0, .020}, {.0045, .010, .0065}, .002);
  Quat up = Quat::axis({0, 1, 0}, -.62);
  V3 a{-.084, 0, .023};
  b.mat(kGold, 220, 230), b.cyl(a, .0031, .008, 8, .0004, up);
  b.mat({24, 24, 26}, 120), b.cyl(a + up.rot({0, 0, .008}), .0017, .034, 10, 0, up);
  b.mat(rubber(Color3{222, 58, 46}), 190);
  b.lathe(a + up.rot({0, 0, .040}), up, {{0, 0}, {.006, 0}, {.0076, .0015}, {.0076, .010}, {.0062, .0125}, {0, .0135}}, 20);
  b.mat({24, 24, 26}, 110);
  b.cable({{-.074, .012, .0315}, {-.083, .017, .033}, {-.090, .020, .036}}, .0009);
  b.box({-.091, .020, .037}, {.0014, .030, .0016}, .0006);
  // Camera between the side plates.
  Quat c = Quat::axis({0, 1, 0}, -p.config.cameraTilt * kPi / 180);
  V3 cp{.066, 0, .0125};
  b.mat(painted(p.config, 4, {30, 31, 35}), 130, 40);
  b.box(cp, {.0085, .0095, .0095}, .0012, c);
  b.mat(painted(p.config, 4, {52, 54, 60}), 190, 60);
  b.box(cp + c.rot({.0075, 0, 0}), {.0016, .0080, .0080}, .001, c);
  lens(b, cp + c.rot({.0085, 0, 0}), c, .0056);
  for (int s = -1; s <= 1; s += 2) {
    b.mat({52, 54, 60}, 170, 200);
    b.cyl({cp.x, s * .0121, cp.z}, .0018, .001, 10, .0002, Quat::axis({1, 0, 0}, -s * kPi / 2));
  }
  b.mat({38, 40, 46}, 50, 0, kPatWeave);  // rubber pad below the pack
  b.box({-.004, 0, .0297}, {.034, .0165, .0008}, .0003);
  battery(b, p.frame.batteryPos + V3{0, 0, .0297 + .0008 + p.battery.dims.z / 2 - p.frame.batteryPos.z}, p.battery.dims, false);
  // Arms, seen with the motor on +x.
  double D = p.frame.wheelbase / 2;
  for (int i = 0; i < 4; i++) {
    auto& m = q.arm[i];
    const bool turned = i == 0 || i == 3;
    int s = turned ? -1 : 1;
    skin(m, p, 0, kCarbon, 255, cg, 0, kPatCarbon, false);
    m.plate(kPlateArm, .006, turned, flat(-.003), .0004);
    motorBase(m, {D, 0, .003}, p.motor.statorD / 1000, p.motor.statorH / 1000, false);
    m.mat({22, 22, 25}, 60, 0, kPatWeave);  // sleeved motor wires
    for (int k = -1; k <= 1; k++)
      m.cable({{D - .010, k * .0026 * s, .0050},
               {D - .022, k * .0024 * s, .0042},
               {.060, k * .0022 * s, .0042},
               {.034, k * .0024 * s, .0050},
               {.021, k * .003 * s, .0100}},
              .0011, 5);
    m.mat({26, 27, 30}, 150);  // tape over the wires
    for (double x : {.052, .086}) m.box({x, 0, .0034}, {.0055, .0092, .0022}, .001);
    m.mat({210, 226, 255}, 250);  // LED strip under the arm
    m.box({D - .038, 0, -.0036}, {.014, .0028, .0006}, .0002);
    for (int k = 0; k < 3; k++) screw(m, {D + (k - 1) * 0, 0, -.003}, .0001, .0001);
  }
}
// Light 3-inch: flat carbon X, everything on one board, the pack on top of a short plate.
inline void buildToothpick3(QuadModel& q, const QuadParams& p) {
  auto& b = q.body;
  const Frame& f = p.frame;
  const double D = f.wheelbase / 2, t = f.armThick / 2, L = f.body.x / 2, up = f.batteryPos.z - p.battery.dims.z / 2 - .0026;
  auto carbon = [&](ModelMesh& m) { skin(m, p, 0, kCarbon, 255, 150, 0, kPatCarbon, false); };
  carbon(b);
  b.box({0, 0, 0}, {.0185, .0150, t}, .0004);
  b.box({.024, 0, 0}, {.0120, .0100, t}, .0004), b.box({-.024, 0, 0}, {.0120, .0100, t}, .0004);
  b.box({-.001, 0, up}, {L * .86, .0125, .0008}, .0003);
  for (int s = -1; s <= 1; s += 2) {
    for (double x : {-.0275, .0265}) {
      b.mat(painted(p.config, 1, {196, 44, 38}), 225, 190, kPatBrushed);
      b.lathe(
          {x, s * .0092, t}, {},
          {{.0019, 0}, {.0019, .002}, {.0016, .0026}, {.0016, up - t - .0034}, {.0019, up - t - .0028}, {.0019, up - t - .0008}},
          10);
      screw(b, {x, s * .0092, up + .0008}, .0018, .0011);
    }
    carbon(b);  // cheeks that hold the camera
    b.box({L * .84, s * .0084, .0088}, {.0085, .0007, .0078}, .0003);
  }
  board(b, {0, 0, .0066}, .0165, 11, kPi / 4);
  for (int k = 0; k < 4; k++)
    b.mat({226, 120, 50}, 60),
        b.cyl({k & 1 ? .0 : (k ? -.0180 : .0180), k & 1 ? (k > 1 ? -.0180 : .0180) : .0, t}, .0022, .0046, 8);
  b.mat({44, 46, 52}, 160, 120);  // video transmitter
  b.box({-.021, 0, .0085}, {.0095, .0080, .0016}, .0004);
  const Quat c = Quat::axis({0, 1, 0}, -p.config.cameraTilt * kPi / 180);
  const V3 cp{L * .86, 0, .0090};
  b.mat(painted(p.config, 4, {30, 31, 35}), 130, 40), b.box(cp, {.0062, .0070, .0070}, .0009, c);
  lens(b, cp + c.rot({.0060, 0, 0}), c, .0042);
  b.mat({200, 206, 214}, 150), b.cable({{L * .72, .002, .008}, {.026, .006, .012}, {.012, .006, .0078}}, .0006);
  const Quat a = Quat::axis({0, 1, 0}, -.75);
  const V3 o{-L * .82, 0, up - .003};
  b.mat({24, 24, 26}, 120), b.cyl(o, .0009, .030, 8, 0, a);
  b.mat(painted(p.config, 5, {222, 58, 46}), 190);
  b.lathe(o + a.rot({0, 0, .029}), a, {{0, 0}, {.0040, 0}, {.0050, .001}, {.0050, .0065}, {.0040, .008}, {0, .0085}}, 16);
  b.mat({24, 24, 26}, 110), b.box({-L * .84, 0, up - .0040}, {.0009, .024, .0010}, .0004);
  b.mat({38, 40, 46}, 50, 0, kPatWeave), b.box({-.001, 0, up + .0013}, {.024, .0085, .0006}, .0002);
  battery(b, {f.batteryPos.x, 0, up + .0019 + p.battery.dims.z / 2}, p.battery.dims, false);
  for (int i = 0; i < 4; i++) {
    auto& m = q.arm[i];
    const int s = i == 0 || i == 3 ? -1 : 1;
    carbon(m);
    const double w = f.armWidth / 2, x0 = .010, x1 = D - .004;  // slimmer towards the motor
    auto P = [&](double x, double y, double z) { return V3{x, y, z}; };
    const double w1 = w * .72;
    m.quad(P(x0, -w, t), P(x1, -w1, t), P(x1, w1, t), P(x0, w, t));
    m.quad(P(x0, w, -t), P(x1, w1, -t), P(x1, -w1, -t), P(x0, -w, -t));
    const uint8_t weave = m.pattern;
    m.pattern = 0;
    m.quad(P(x0, -w, -t), P(x1, -w1, -t), P(x1, -w1, t), P(x0, -w, t));
    m.quad(P(x1, w1, -t), P(x0, w, -t), P(x0, w, t), P(x1, w1, t));
    m.pattern = weave;
    m.cyl({D, 0, -t}, .0082, 2 * t, 24, .0003);
    motorBase(m, {D, 0, t}, p.motor.statorD / 1000, p.motor.statorH / 1000, false);
    m.mat({22, 22, 25}, 60, 0, kPatWeave);
    for (int k = -1; k <= 1; k++)
      m.cable({{D - .007, k * .0015 * s, t + .0012},
               {D - .016, k * .0014 * s, t + .0008},
               {.026, k * .0014 * s, t + .0008},
               {.016, k * .0018 * s, .0070}},
              .0006, 5);
    m.mat({26, 27, 30}, 150), m.box({D * .62, 0, t + .0004}, {.0035, w * .92, .0012}, .0005);
  }
}
// ---- helpers for the drones built after photos and drawings of their makers ----
inline void put(ModelMesh& to, const ModelMesh& m, V3 o, Quat q) {
  for (auto x : m.v) {
    const V3 p = o + q.rot({x.p[0], x.p[1], x.p[2]}), n = q.rot({x.n[0], x.n[1], x.n[2]});
    for (int a = 0; a < 3; a++) x.p[a] = (float)p[a], x.n[a] = (float)n[a];
    to.v.push_back(x);
  }
}
// Flat strap along a smoothed path. side: across it; w: half widths at the points; t: half thickness.
inline void strap(ModelMesh& m, std::vector<V3> p, V3 side, std::vector<double> w, double t, int fine = 2) {
  if (gFine < .4) fine = 0;
  w.resize(p.size(), w.back());
  for (int k = 0; k < fine; k++) {
    std::vector<V3> o{p[0]};
    std::vector<double> u{w[0]};
    for (size_t i = 0; i + 1 < p.size(); i++) {
      o.push_back(p[i] * .75 + p[i + 1] * .25), o.push_back(p[i] * .25 + p[i + 1] * .75);
      u.push_back(w[i] * .75 + w[i + 1] * .25), u.push_back(w[i] * .25 + w[i + 1] * .75);
    }
    o.push_back(p.back()), u.push_back(w.back());
    p = o, w = u;
  }
  const size_t n = p.size();
  std::vector<V3> S(n), U(n);
  for (size_t i = 0; i < n; i++) {
    const V3 d = norm(p[std::min(n - 1, i + 1)] - p[i ? i - 1 : 0]);
    S[i] = norm(side - d * dot(side, d)), U[i] = cross(d, S[i]);
  }
  for (size_t i = 0; i + 1 < n; i++) {
    const V3 a = S[i] * w[i], b = S[i + 1] * w[i + 1], c = U[i] * t, d = U[i + 1] * t, A = p[i], B = p[i + 1];
    m.quad(A - a + c, A + a + c, B + b + d, B - b + d, U[i], U[i], U[i + 1], U[i + 1]);
    m.quad(A + a - c, A - a - c, B - b - d, B + b - d, -U[i], -U[i], -U[i + 1], -U[i + 1]);
    const uint8_t weave = m.pattern;
    m.pattern = 0;  // cut edges show no weave
    m.quad(A + a + c, A + a - c, B + b - d, B + b + d, S[i], S[i], S[i + 1], S[i + 1]);
    m.quad(A - a - c, A - a + c, B - b + d, B - b - d, -S[i], -S[i], -S[i + 1], -S[i + 1]);
    m.pattern = weave;
  }
  for (size_t i : {size_t(0), n - 1}) {
    const V3 a = S[i] * w[i], c = U[i] * t;
    m.quad(p[i] - a - c, p[i] + a - c, p[i] + a + c, p[i] - a + c);
  }
}
// Plate with any outline that is convex or nearly so. Only the half with y >= 0 is given, from front to back.
inline void sheet(ModelMesh& m, std::vector<std::pair<double, double>> h, double z0, double z1) {
  std::vector<V3> p;
  for (auto& a : h) p.push_back({a.first, a.second, 0});
  for (size_t i = h.size(); i-- > 0;)
    if (h[i].second > 1e-6) p.push_back({h[i].first, -h[i].second, 0});
  const size_t n = p.size();
  V3 c;
  for (auto& a : p) c += a * (1.0 / n);
  const V3 up{0, 0, 1}, lo{0, 0, z0}, hi{0, 0, z1};
  for (size_t i = 0; i < n; i++) {
    const V3 a = p[i], b = p[(i + 1) % n];
    m.tri(c + hi, a + hi, b + hi, up, up, up), m.tri(c + lo, b + lo, a + lo, -up, -up, -up);
    const uint8_t k = m.pattern;
    m.pattern = 0, m.quad(a + lo, b + lo, b + hi, a + hi), m.pattern = k;
  }
}
// Straight bar of carbon from a to b, w0 and w1 half as wide as the ends.
inline void bar(ModelMesh& m, V3 a, V3 b, double w0, double w1, double t) {
  strap(m, {a, b}, cross(V3{0, 0, 1}, norm(b - a)), {w0, w1}, t, 0);
}
inline void dish(ModelMesh& m, V3 c, Quat q, double r, double len) {  // antenna cap
  m.lathe(c, q, {{0, 0}, {r * .8, 0}, {r, len * .1}, {r, len * .85}, {r * .85, len}, {0, len}}, 20);
}
struct ArmFrame {  // where an arm sits: built in the axes of the quad, then turned so that its motor lies on +x
  V3 motor;
  Quat back;
  ArmFrame(const QuadParams& p, int i) : motor(p.motorPos[i] + p.com) {
    motor.z = 0;
    back = Quat::axis({0, 0, 1}, -std::atan2(motor.y, motor.x));
  }
};
// LAVA pack: yellow and green with black flashes, black end cap, white plug
inline void lavaPack(ModelMesh& b, V3 bc, V3 bh) {
  const V3 X{1, 0, 0}, U{0, 0, 1};
  b.mat({28, 30, 32}, 190), b.box(bc, bh, .0008);
  b.mat({242, 228, 36}, 190), b.box(bc + X * .002, {bh.x - .003, bh.y - .0007, bh.z + .00005}, .0004);
  for (int k = 0; k < 9; k++) {
    const double x = -bh.x + .0085 + k * .0058;
    b.mat(k % 3 == 1 ? Color3{28, 30, 32} : Color3{84, 214, 92}, 190);
    for (int s = -1; s <= 1; s += 2)
      b.box(bc + V3{x + s * .001, s * bh.y * (k % 2 ? .62 : .48), 0}, {.0016, bh.y * .26, bh.z + .0001}, .0001,
            Quat::axis(U, .35));
  }
  b.mat({24, 25, 27}, 150), b.box(bc - X * (bh.x - .002), {.0032, bh.y + .0002, bh.z + .0002}, .0006);
  b.mat({238, 239, 242}, 130), b.box(bc - X * (bh.x + .0040), {.0036, .0024, .0016}, .0003),
      b.box(bc - X * (bh.x + .0088), {.0020, .0042, .0026}, .0004);
}
// BETAFPV Air75 II: photos, drawing and sizes from betafpv.com (75 mm, ducts 42 mm inside and 4.5 mm high, 99.1 mm across,
// 16.2 mm high, four braces per duct, 25.5 mm board holes, 16.3 x 6.3 mm battery slot; Air II canopy).
inline void buildAir75(QuadModel& q, const QuadParams& p) {
  auto& b = q.body;
  const double Z = -.0085;  // underside of the motor mounts
  auto shell = [&](ModelMesh& m) { skin(m, p, 0, {88, 184, 240}, 150, 150); };
  auto canopy = [&](ModelMesh& m) { skin(m, p, 1, {232, 235, 240}, 196, 150); };
  static const double brace[4] = {-.133, .895, 2.733, -1.908};  // front left duct, seen in the axes of the quad
  for (int i = 0; i < 4; i++) {
    ArmFrame f(p, i);
    ModelMesh m;
    const double sx = f.motor.x > 0 ? 1 : -1, sy = f.motor.y > 0 ? 1 : -1;
    const V3 c = f.motor + V3{0, 0, Z};
    shell(m);
    m.lathe(c, {},
            {{.0212, .0117},
             {.0210, .0145},
             {.0215, .0159},
             {.0224, .0162},
             {.02305, .0158},
             {.0229, .0150},
             {.0221, .0142},
             {.0219, .0117},
             {.0212, .0117}},
            56);
    m.lathe(c, {}, {{.0020, 0}, {.0046, 0}, {.0046, .0012}, {.0020, .0012}, {.0020, 0}}, 18);
    for (double a : brace) {
      const V3 d{sx * std::cos(a), sy * std::sin(a), 0}, e{-d.y, d.x, 0}, z{0, 0, 1};
      strap(m,
            {c + d * .0040 + z * .0007, c + d * .0095 + z * .0008, c + d * .0150 + z * .0020, c + d * .0192 + z * .0058,
             c + d * .0214 + z * .0105, c + d * .0222 + z * .0150},
            e, {.0009, .0007, .0007, .0007, .0008, .0010}, .0008);
    }
    for (int k = 0; k < 3; k++) {
      const double a = std::atan2(sy, sx) + kPi + k * 2 * kPi / 3;
      const V3 o = c + V3{.0033 * std::cos(a), .0033 * std::sin(a), 0};
      shell(m), m.cyl(o + V3{0, 0, -.0003}, .0017, .0018, 10);
      m.mat({26, 27, 30}, 170, 120), m.cyl(o + V3{0, 0, -.0007}, .0011, .0005, 8);
    }
    motorBase(m, c + V3{0, 0, .0013}, p.motor.statorD / 1000, p.motor.statorH / 1000, true);
    const V3 in = norm(-f.motor), sd{-in.y, in.x, 0};
    m.mat({22, 22, 25}, 120),
        m.box(c + in * .0058 + V3{0, 0, .0022}, {.0014, .0019, .0010}, .0004, Quat::axis({0, 0, 1}, std::atan2(in.y, in.x)));
    for (int k = -1; k <= 1; k++)
      m.cable({c + in * .0066 + sd * (k * .0011) + V3{0, 0, .0022}, c + in * .014 + sd * (k * .0011) + V3{0, 0, .0034},
               c + in * .0225 + sd * (k * .0010) + V3{0, 0, .0066}},
              .00055, 6);
    put(q.arm[i], m, {}, f.back);
  }
  // Centre: links between the ducts, four posts, battery slot, bumpers at both ends.
  const V3 X{1, 0, 0}, Y{0, 1, 0}, U{0, 0, 1};
  shell(b);
  for (int s = -1; s <= 1; s += 2) {
    strap(b,
          {{.0076, s * .0352, Z + .0116},
           {.0035, s * .0370, Z + .0112},
           {-.0035, s * .0370, Z + .0112},
           {-.0076, s * .0352, Z + .0116}},
          U, {.0011}, .0007);
    strap(b,
          {{.0066, s * .0181, Z + .0122},
           {.0030, s * .0181, Z + .0082},
           {-.0030, s * .0181, Z + .0082},
           {-.0066, s * .0181, Z + .0122}},
          Y, {.0008}, .0008);
    strap(b,
          {{s * .0195, .0066, Z + .0118},
           {s * .0183, .0025, Z + .0082},
           {s * .0183, -.0025, Z + .0082},
           {s * .0195, -.0066, Z + .0118}},
          X, {.0008}, .0008);
    strap(b,
          {{.0128, s * .0087, Z + .0125},
           {.0095, s * .0087, Z + .0052},
           {-.0095, s * .0087, Z + .0052},
           {-.0128, s * .0087, Z + .0125}},
          U, {.0016, .0030, .0030, .0016}, .0006);
    b.box({s * .0050, 0, Z + .0001}, {.0014, .0089, .0006}, .0002),
        b.box({s * .0082, 0, Z + .0076}, {.0013, .0089, .0006}, .0002);
    for (int e = -1; e <= 1; e += 2) b.box({s * .0050, e * .0087, Z + .0020}, {.0014, .0006, .0020}, .0002);
    // wedge between the ducts at the nose and the tail
    const V3 a{s * .0318, .0046, 0}, c{s * .0318, -.0046, 0}, t{s * .0372, 0, 0}, lo{0, 0, Z + .0112}, hi{0, 0, Z + .0150};
    b.tri(a + hi, c + hi, t + hi, U, U, U), b.tri(a + lo, t + lo, c + lo, -U, -U, -U);
    b.quad(a + lo, t + lo, t + hi, a + hi), b.quad(t + lo, c + lo, c + hi, t + hi), b.quad(c + lo, a + lo, a + hi, c + hi);
  }
  const V3 post[4] = {{.0181, 0, 0}, {0, .0181, 0}, {-.0181, 0, 0}, {0, -.0181, 0}};
  const double F = Z + .0122;  // feet of the canopy
  for (auto& o : post) {
    shell(b), b.cyl(o + V3{0, 0, Z + .0070}, .0025, .0018, 14);
    b.mat({24, 24, 27}, 70),
        b.lathe(o + V3{0, 0, Z + .0086}, {},
                {{.0021, 0}, {.0024, .0004}, {.0021, .0010}, {.0021, .0022}, {.0024, .0028}, {.0021, .0033}, {0, .0033}}, 12);
    b.mat({30, 31, 34}, 200, 160), b.cyl(o + V3{0, 0, F + .0005}, .0017, .0009, 12, .0003);
  }
  board(b, {0, 0, Z + .0100}, .0146, 5, kPi / 4);
  b.mat({238, 239, 242}, 120);  // motor plugs below the board
  for (int k = 0; k < 4; k++) {
    const double a = kPi / 4 + k * kPi / 2;
    b.box({.0125 * std::cos(a), .0125 * std::sin(a), Z + .0080}, {.0016, .0026, .0013}, .0003, Quat::axis(U, a));
  }
  b.mat({206, 34, 38}, 140), b.cable({{.004, -.010, Z + .0112}, {-.002, .001, Z + .0122}, {-.007, .010, Z + .0112}}, .00035, 5);
  const V3 bh = p.battery.dims * .5;
  lavaPack(b, {-.001, 0, Z + .0008 + bh.z}, bh);
  // Air II canopy: a ring that holds the camera, one slotted leg in front, two at the sides, a strap over the top to the back
  const Quat c = Quat::axis(Y, -p.config.cameraTilt * kPi / 180);
  const V3 cp{.0105, 0, F + .0142}, ax = c.rot(X), cu = c.rot(U);
  const Quat along = Quat::axis(Y, kPi / 2 - p.config.cameraTilt * kPi / 180);  // z of a lathe along the view
  canopy(b);
  b.lathe(cp - ax * .0024, along, {{.0051, 0}, {.0059, 0}, {.0059, .0046}, {.0051, .0050}, {.0051, 0}}, 32);
  for (int s = -1; s <= 1; s += 2)  // the visor reaches out at both sides
    b.lathe(cp + ax * .0020, along * Quat::axis(U, s * kPi / 2),
            {{.0051, 0}, {.0059, 0}, {.0064, .0040}, {.0056, .0041}, {.0051, 0}}, 12, -.75, .75);
  for (int s = -1; s <= 1; s += 2) {
    strap(
        b,
        {{.0190, s * .0010, F}, {.0170, s * .0011, F + .0006}, {.0145, s * .0012, F + .0040}, cp - cu * .0056 + Y * (s * .0012)},
        Y, {.0005}, .0005);
    strap(b,
          {cp + Y * (s * .0055) - ax * .001,
           {.0085, s * .0068, F + .0090},
           {.0062, s * .0095, F + .0038},
           {.0028, s * .0140, F + .0010},
           {0, s * .0181, F}},
          X, {.0024, .0013, .0010, .0010, .0016}, .0005);
    strap(b,
          {cp + cu * .0055 + Y * (s * .0034),
           {.0050, s * .0034, F + .0222},
           {.0010, s * .0028, F + .0212},
           {-.0025, s * .0026, F + .0170},
           {-.0055, s * .0021, F + .0100},
           {-.0090, s * .0014, F + .0040}},
          Y, {.0009}, .0005);
  }
  for (auto [x, z, w] : {std::tuple{.0030, .0216, .0030}, {-.0035, .0150, .0024}}) b.box({x, 0, F + z}, {.0009, w, .0005}, .0002);
  strap(b, {{-.0085, 0, F + .0046}, {-.0125, 0, F + .0012}, {-.0181, 0, F}, {-.0245, 0, F + .0002}}, Y,
        {.0022, .0022, .0021, .0017}, .0005);
  b.cyl({.0186, 0, F - .0004}, .0019, .0009, 14);
  // Camera with its board, antenna
  b.mat(painted(p.config, 4, {24, 25, 28}), 150, 30);
  b.lathe(cp - ax * .0040, along,
          {{0, 0}, {.0044, 0}, {.0050, .0008}, {.0050, .0082}, {.0046, .0088}, {.0039, .0088}, {.0036, .0078}}, 28);
  lens(b, cp + ax * .0034, c, .0036);
  b.mat({30, 32, 34}, 150), b.box(cp - ax * .0052, {.0006, .0062, .0066}, .0002, c);
  b.mat(kGold, 200, 200);
  for (int k = -1; k <= 1; k++) b.box(cp - ax * .0046 + cu * .0052 + Y * (k * .0018), {.0002, .0006, .0006}, .0001, c);
  const Quat up = Quat::axis(Y, -1.03);
  b.mat(painted(p.config, 5, {26, 26, 29}), 90);
  b.lathe({-.0020, 0, F + .0115}, up,
          {{0, 0}, {.0012, 0}, {.0019, .0012}, {.0019, .0068}, {.0014, .0090}, {.0014, .0220}, {0, .0220}}, 14);
}
// Moulded shell: the surface at(u, v) with u, v from 0 to 1, t thick, cut wherever keep(point) is below zero. Holes get smooth
// edges with a wall as thick as the plastic.
template <class F, class G>
inline void moulded(ModelMesh& m, F at, G keep, int nu, int nv, double t, V3 middle) {
  if (gFine < .9) nu = std::max(12, int(nu * gFine)), nv = std::max(5, int(nv * gFine));
  struct P {
    double u, v, k;
    V3 p, n;
  };
  auto point = [&](double u, double v) {
    const double e = 1e-3;
    P o{u, v, 0, at(u, v), {}};
    const double w = clampv(v, .02, .995);
    o.n = norm(cross(at(u + e, w) - at(u - e, w), at(u, w + e) - at(u, w - e)));
    if (dot(o.n, o.p - middle) < 0) o.n = -o.n;
    o.k = keep(o.p);
    return o;
  };
  auto wall = [&](const P& a, const P& b) {
    const V3 n = norm(cross(b.p - a.p, a.n)), i = a.p - a.n * t, j = b.p - b.n * t;
    m.quad(a.p, b.p, j, i, n, n, n, n);
  };
  auto edge = [&](const P& x, const P& y) {  // where the cut crosses from x to y
    P in = x.k > 0 ? x : y, out = x.k > 0 ? y : x;
    for (int i = 0; i < 9; i++) {
      const P h = point((in.u + out.u) / 2, (in.v + out.v) / 2);
      (h.k > 0 ? in : out) = h;
    }
    return in;
  };
  auto cell = [&](const P& a, const P& b, const P& c, const P& d, bool last) {
    if (last && c.k > 0 && d.k > 0) wall(d, c);
    for (auto& tr : {std::array<const P*, 3>{&a, &b, &c}, {&a, &c, &d}}) {
      P q[4], cut[2];
      int n = 0, cuts = 0;
      for (int e = 0; e < 3; e++) {
        const P &x = *tr[e], &y = *tr[(e + 1) % 3];
        if (x.k > 0) q[n++] = x;
        if ((x.k > 0) != (y.k > 0)) q[n++] = cut[cuts++] = edge(x, y);
      }
      for (int e = 2; e < n; e++) {
        m.tri(q[0].p, q[e - 1].p, q[e].p, q[0].n, q[e - 1].n, q[e].n);
        m.tri(q[0].p - q[0].n * t, q[e].p - q[e].n * t, q[e - 1].p - q[e - 1].n * t, -q[0].n, -q[e].n, -q[e - 1].n);
      }
      if (cuts == 2) wall(cut[0], cut[1]);
    }
  };
  std::vector<P> g;
  for (int j = 0; j <= nv; j++)
    for (int i = 0; i <= nu; i++) g.push_back(point(double(i) / nu, double(j) / nv));
  for (int j = 0; j < nv; j++)
    for (int i = 0; i < nu; i++) {
      const P &a = g[j * (nu + 1) + i], &b = g[j * (nu + 1) + i + 1], &c = g[(j + 1) * (nu + 1) + i + 1], &d = g[(j + 1) * (nu + 1) + i];
      const double big = std::max(len(c.p - a.p), len(d.p - b.p));
      const double close = std::min({std::fabs(a.k), std::fabs(b.k), std::fabs(c.k), std::fabs(d.k)});
      if (close > big * .7 || gFine < .4) {  // finer only where something is cut
        if (a.k > 0 || b.k > 0 || c.k > 0 || d.k > 0) cell(a, b, c, d, j == nv - 1);
        continue;
      }
      constexpr int n = 2;
      P s[n + 1][n + 1];
      for (int y = 0; y <= n; y++)
        for (int x = 0; x <= n; x++) s[y][x] = point((i + double(x) / n) / nu, (j + double(y) / n) / nv);
      for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) cell(s[y][x], s[y][x + 1], s[y + 1][x + 1], s[y + 1][x], j == nv - 1 && y == n - 1);
    }
}
// BETAFPV Meteor75 Pro, analog: photos from above, below and all sides, weights and parts from oscarliang.com (80 mm between
// the motors, 45 mm propellers, six braces per duct in three pairs, white helmet with the camera in it, pack below).
inline void buildMeteor75(QuadModel& q, const QuadParams& p) {
  auto& b = q.body;
  const double Z = q.armTop - .0013, top = Z + .0157, low = Z + .0097;  // underside; rim and lower edge of the ducts
  const V3 X{1, 0, 0}, Y{0, 1, 0}, U{0, 0, 1};
  auto shell = [&](ModelMesh& m) { skin(m, p, 0, {104, 178, 224}, 255, 120); };
  auto canopy = [&](ModelMesh& m) { skin(m, p, 1, {238, 240, 242}, 255, 110); };
  static const double brace[6] = {225, 182, 105, 62, -15, -58};  // front left duct, seen in the axes of the quad
  for (int i = 0; i < 4; i++) {
    ArmFrame f(p, i);
    ModelMesh m;
    const double sx = f.motor.x > 0 ? 1 : -1, sy = f.motor.y > 0 ? 1 : -1;
    const V3 c = f.motor + V3{0, 0, Z};
    shell(m);
    m.lathe(c, {},
            {{.0232, .0097},
             {.0240, .0097},
             {.0243, .0139},
             {.0247, .0149},
             {.0245, .0155},
             {.0239, .0157},
             {.0233, .0155},
             {.0231, .0149},
             {.0232, .0097}},
            56);
    m.lathe(c, {}, {{.0024, 0}, {.0064, 0}, {.0068, .0004}, {.0068, .0013}, {.0024, .0013}, {.0024, 0}}, 28);
    for (double a : brace) {
      const V3 d{sx * std::cos(a * kPi / 180), sy * std::sin(a * kPi / 180), 0}, e{-d.y, d.x, 0};
      strap(m,
            {c + d * .0058 + U * .0007, c + d * .0120 + U * .0007, c + d * .0185 + U * .0011, c + d * .0226 + U * .0030,
             c + d * .0240 + U * .0068, c + d * .0241 + U * .0105, c + d * .0241 + U * .0140},
            e, {.0013, .0008, .0008, .0008, .0008, .0008, .0007}, .0008, 1);
    }
    for (int k = 0; k < 3; k++) {
      const double a = std::atan2(sy, sx) + kPi / 3 + k * 2 * kPi / 3;
      const V3 o = c + V3{.0040 * std::cos(a), .0040 * std::sin(a), 0};
      m.mat({186, 188, 194}, 210, 220), m.cyl(o + V3{0, 0, -.0006}, .0011, .0007, 12, .0002);
      m.mat({30, 30, 33}, 90), m.box(o + V3{0, 0, -.0006}, {.0007, .0002, .00008}, .00004), m.box(o + V3{0, 0, -.0006}, {.0002, .0007, .00008}, .00004);
    }
    motorBase(m, c + V3{0, 0, .0013}, p.motor.statorD / 1000, p.motor.statorH / 1000 + .0008, true);
    // three black leads, hanging a little, to a white plug at the side of the board
    const V3 plug{sx * .0036, sy * .0150, Z + .0088}, off = plug - c, dir = norm(V3{off.x, off.y, 0}), sd{-dir.y, dir.x, 0};
    m.mat({22, 22, 25}, 120), m.box(c + dir * .0072 + U * .0024, {.0016, .0021, .0010}, .0004, Quat::axis(U, std::atan2(dir.y, dir.x)));
    for (int k = -1; k <= 1; k++)
      m.cable({c + dir * .0080 + sd * (k * .0013) + U * .0025, c + dir * .0120 + sd * (k * .0015 + .0006) + U * .0021,
               c + dir * .0170 + sd * (k * .0012 + .0010) + U * .0030, plug + V3{k * .0011, sy * .0030, -.0010}, plug + V3{k * .0011, 0, 0}},
              .00058, 5);
    put(q.arm[i], m, {}, f.back);
    b.mat({240, 240, 238}, 120), b.box(plug, {.0023, .0019, .0014}, .0003);
    b.mat({60, 60, 62}, 90), b.box(plug + V3{0, sy * .0018, 0}, {.0018, .0002, .0008}, .0001);
  }
  // Between the ducts: a curved band outside, a double web inside that carries the post of the helmet and the board.
  const double M = std::fabs(p.motorPos[1].x + p.com.x), post = .0181;
  for (int k = 0; k < 4; k++) {
    const Quat r = Quat::axis(U, k * kPi / 2);
    auto at = [&](double out, double side, double z) { return r.rot({M + out, side, z}); };
    const V3 across = r.rot(Y);
    const double mid = (top + low) / 2;
    shell(b);
    strap(b, {at(.0165, -.0112, mid), at(.0118, -.0066, mid), at(.0100, 0, mid), at(.0118, .0066, mid), at(.0165, .0112, mid)}, U,
          {.0028}, .0006, 2);
    for (double o : {.0002, -.0052}) strap(b, {at(o, -.0050, mid - .0004), at(o, .0050, mid - .0004)}, U, {.0024}, .0005, 0);
    for (int s = -1; s <= 1; s += 2) {
      strap(b, {at(-.0002, 0, mid), at(-.0052, s * .0042, mid)}, U, {.0014}, .0005, 0);
      strap(b, {at(-.0052, s * .0010, mid), at(post - M + .0016, s * .0020, mid)}, U, {.0022}, .0006, 0);
      strap(b, {at(post - M, s * .0021, mid + .0006), at(post - M - .0010, s * .0062, mid)}, U, {.0016}, .0006, 0);
    }
    const V3 o = r.rot({post, 0, 0});
    b.cyl(o + U * low, .0027, .0036, 16);
    b.mat({24, 24, 27}, 70), b.cyl(o + U * (low + .0036), .0023, .0014, 14);
    (void)across;
  }
  const double F = top - .0007;  // feet of the helmet
  board(b, {0, 0, F - .0014}, .0146, 5, kPi / 4);
  // Slot for the pack: two loops below
  shell(b);
  for (int s = -1; s <= 1; s += 2) {
    const double x = s * .0093, w = p.battery.dims.y / 2 + .0011;
    strap(b,
          {{x, -w, low + .0010}, {x, -w, Z + .0034}, {x, -w + .0006, Z + .0004}, {x, 0, Z + .0003}, {x, w - .0006, Z + .0004}, {x, w, Z + .0034}, {x, w, low + .0010}},
          X, {.0018}, .0006, 1);
    for (int e = -1; e <= 1; e += 2) strap(b, {{x, e * w, low + .0010}, {s * .0131, e * .0118, low + .0024}}, U, {.0016}, .0007, 0);
    strap(b, {{x, -w, low + .0004}, {x, w, low + .0004}}, X, {.0010}, .0005, 0);
  }
  const V3 bh = p.battery.dims * .5;
  lavaPack(b, {-.002, 0, Z + .0010 + bh.z}, bh);
  // white and blue lead from the board to the plug behind the pack
  for (int s = 0; s < 2; s++)
    b.mat(s ? Color3{112, 142, 214} : Color3{236, 236, 238}, 140),
        b.cable({{-.0120, .0030 + s * .0016, F - .0024}, {-.0250, .0050 + s * .0016, low + .0010}, {-.0400, .0060 + s * .0014, Z + .0070},
                 {-.0470, .0030 + s * .0010, Z + .0050}, {-.0440, s * .0014, Z + .0044}},
                .00075, 7);
  // Helmet: from the point on top down to its outline on the board, with a different fall to the front, the sides and the back.
  const Quat c = Quat::axis(Y, -p.config.cameraTilt * kPi / 180), along = Quat::axis(Y, kPi / 2 - p.config.cameraTilt * kPi / 180);
  const V3 cp{.0098, 0, F + .0106}, ax = c.rot(X), cu = c.rot(U);  // camera
  auto along3 = [](const double (*k)[2], int n, double v) {  // smooth curve through points
    int i = 0;
    while (i < n - 2 && v > k[i + 1][0]) i++;
    auto slope = [&](int j) {
      const int a = std::max(0, j - 1), e = std::min(n - 1, j + 1);
      return (k[e][1] - k[a][1]) / (k[e][0] - k[a][0]);
    };
    const double h = k[i + 1][0] - k[i][0], t = (v - k[i][0]) / h, t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * k[i][1] + (t3 - 2 * t2 + t) * h * slope(i) + (3 * t2 - 2 * t3) * k[i + 1][1] + (t3 - t2) * h * slope(i + 1);
  };
  static const double front[][2] = {{0, 1}, {.28, .95}, {.50, .83}, {.80, .46}, {1, 0}}, side[][2] = {{0, 1}, {.40, .955}, {.70, .80}, {.90, .46}, {1, 0}},
                      back[][2] = {{0, 1}, {.20, .965}, {.42, .85}, {.68, .53}, {.88, .19}, {1, .01}};
  // half width of the outline at each place from the nose to the back
  static const double wide[][2] = {{-.0205, .0026}, {-.0150, .0046}, {-.0080, .0088}, {0, .0119}, {.0060, .0118}, {.0120, .0094}, {.0170, .0056}, {.0196, 0}};
  const V3 peak{.0070, 0, F + .0188};
  std::vector<V3> rim;  // outline by angle around the peak
  for (int i = 0; i <= 96; i++) {
    const double a = 2 * kPi * i / 96, dx = std::cos(a), dy = std::fabs(std::sin(a));
    double lo = 0, hi = .030;
    for (int k = 0; k < 30; k++) {
      const double r = (lo + hi) / 2, x = peak.x + dx * r;
      (x > -.0205 && x < .0196 && dy * r < along3(wide, 8, x) ? lo : hi) = r;
    }
    rim.push_back({dx * lo, std::sin(a) * lo, 0});
  }
  auto helmet = [&](double u, double v) {
    u -= std::floor(u);
    const double g = u * 96, a = 2 * kPi * u, ca = std::cos(a);
    const int i = std::min(95, int(g));
    const V3 e = rim[i] * (i + 1 - g) + rim[i + 1] * (g - i);
    const double f = ca > 0 ? ca * ca : 0, r = ca < 0 ? std::pow(-ca, 3) : 0;
    const double h = f * along3(front, 5, v) + r * along3(back, 6, v) + (1 - f - r) * along3(side, 5, v);
    return V3{peak.x + e.x * v, e.y * v, F + (peak.z - F) * h};
  };
  auto keep = [&](V3 o) {
    const double z = o.z - F, y = std::fabs(o.y);
    auto oval = [](double x, double y, double a, double b) { return (std::sqrt(x * x / (a * a) + y * y / (b * b)) - 1) * std::min(a, b); };
    auto slot = [](double x, double y, double a, double b, double r) {
      const double dx = std::fabs(x) - a + r, dy = std::fabs(y) - b + r;
      return std::hypot(std::max(dx, 0.0), std::max(dy, 0.0)) + std::min(std::max(dx, dy), 0.0) - r;
    };
    double k = 1;
    if (const V3 d = o - cp; o.x > cp.x) k = std::min(k, len(d - ax * dot(d, ax)) - .0053);       // lens
    if (y > .003 && o.x > .004) k = std::min(k, oval(o.x - .0098 + (z - .0058) * .25, z - .0060, .0030, .0043));  // window beside the camera
    if (y > .003) k = std::min(k, oval(o.x - .0020, z - .0116, .0016, .0013));
    // open side, up to the band that runs down the back
    k = std::min(k, std::max(oval(o.x + .0064, z + .0005, .0086, .0100), .0046 + .12 * std::min(0.0, o.x + .006) - y));
    if (z > .009) k = std::min(k, slot(o.x + .0052, y - .0027, .0015, .0008, .0004));               // slots on top
    if (z > .012) k = std::min(k, slot(o.x - .0040, y - .0062, .0015, .0006, .0004));
    if (z > .0035 && z < .009) k = std::min(k, slot(o.x + .0131, o.y, .0016, .0017, .0005));  // the antenna comes out here
    return k;
  };
  canopy(b);
  moulded(b, helmet, keep, 60, 16, .0008, {.004, 0, F + .003});
  auto ear = [&](V3 o, V3 to) {  // flat foot with a screw
    canopy(b), b.cyl(o + U * -.0002, .0029, .0011, 20, .0003);
    strap(b, {o + U * .0004, o * .45 + to * .55 + U * .0006, to + U * .0022}, cross(U, norm(to - o)), {.0028, .0030, .0036}, .0005);
    b.mat({190, 192, 198}, 215, 225), b.lathe(o + U * .0009, {}, {{.0018, 0}, {.0018, .0004}, {.0012, .0009}, {0, .0010}}, 14);
    b.mat({34, 34, 38}, 90), b.box(o + U * .0018, {.0009, .00025, .00015}, .00005), b.box(o + U * .0018, {.00025, .0009, .00015}, .00005);
  };
  for (int s = -1; s <= 1; s += 2) ear({0, s * post, F}, {.0036, s * .0116, F});
  ear({-post, 0, F}, {-.0150, 0, F + .0016});
  // Camera behind the opening, video board across the open sides, antenna out of the back
  b.mat(painted(p.config, 4, {26, 27, 30}), 120, 20);
  b.box(cp - ax * .0030 - cu * .0002, {.0030, .0050, .0050}, .0010, c);
  b.lathe(cp + ax * .0000, along, {{.0048, 0}, {.0050, .0006}, {.0050, .0050}, {.0046, .0056}, {.0040, .0056}, {.0036, .0044}}, 32);
  lens(b, cp + ax * .0018, c, .0030);
  board(b, {-.0040, 0, F + .0034}, .0072, 9);
  b.mat({150, 134, 84}, 120), b.box({-.0040, 0, F + .0026}, {.0074, .0074, .0004}, .0002);
  b.mat({240, 240, 240}, 110), b.cyl({-.0104, .0046, F}, .0009, .0052, 10), b.cyl({-.0104, -.0046, F}, .0009, .0052, 10);
  b.mat({206, 34, 38}, 140), b.cable({{.0050, .0010, F + .0080}, {.0010, .0030, F + .0098}, {-.0030, .0036, F + .0050}}, .00035, 5);
  b.mat({226, 196, 60}, 140), b.cable({{.0050, 0, F + .0080}, {.0010, .0020, F + .0104}, {-.0030, .0026, F + .0050}}, .00035, 5);
  b.mat({24, 24, 27}, 110);
  b.cable({{-.0080, 0, F + .0046}, {-.0130, 0, F + .0062}, {-.0190, 0, F + .0066}, {-.0240, 0, F + .0082}}, .00075, 7);
  const Quat up = Quat::axis(Y, -1.27);
  b.mat(painted(p.config, 5, {26, 26, 29}), 80);
  b.lathe({-.0232, 0, F + .0079}, up,
          {{0, 0}, {.0012, 0}, {.0021, .0008}, {.0021, .0106}, {.0016, .0114}, {.0016, .0146}, {0, .0146}}, 16);
  b.mat({206, 208, 212}, 200, 220), b.cyl(V3{-.0232, 0, F + .0079} + up.rot(U * .0146), .00025, .0075, 6, 0, up);
}
inline void motorWires(ModelMesh& m, V3 from, V3 to, double z, double r, double gap) {  // three, flat on the arm
  const V3 d = norm(to - from), s{-d.y, d.x, 0};
  m.mat({24, 24, 27}, 110);
  for (int k = -1; k <= 1; k++)
    m.cable({from + s * (k * gap) + V3{0, 0, z + r}, from * .5 + to * .5 + s * (k * gap) + V3{0, 0, z + r},
             to + s * (k * gap) + V3{0, 0, z + r}, to + d * .006 + s * (k * gap * 1.4) + V3{0, 0, z + .006}},
            r, 6);
}
inline ModelMesh turnedPack(V3 dims) {  // battery with its leads towards the nose
  ModelMesh a, o;
  battery(a, {}, dims, false);
  put(o, a, {}, Quat::axis({0, 0, 1}, kPi));
  return o;
}
// GEPRC Vapor X5: photos and data from geprc.com (230 mm, arms 5 mm, plates 2.5 / 2 / 2 mm, 2207E motors); motors 180 mm
// apart sideways and 143 mm lengthways, measured in the picture from above.
inline void buildVaporX5(QuadModel& q, const QuadParams& p) {
  auto& b = q.body;
  const V3 Y{0, 1, 0}, U{0, 0, 1};
  auto carbon = [&](ModelMesh& m) { skin(m, p, 0, {40, 41, 45}, 255, 150, 0, kPatCarbon, false); };
  auto trim = [&](ModelMesh& m) { skin(m, p, 1, {30, 31, 34}, 255, 80, 0, 0, false); };  // printed and moulded parts
  const double top = .0270;
  for (int i = 0; i < 4; i++) {
    ArmFrame f(p, i);
    ModelMesh m;
    const double sx = f.motor.x > 0 ? 1 : -1, sy = f.motor.y > 0 ? 1 : -1;
    const V3 root{sx * .010, sy * .008, 0}, o = f.motor, d = norm(o - root), s{-d.y, d.x, 0};
    carbon(m), bar(m, root, o, .0066, .0056, .0025);
    m.cyl(o - U * .0025, .0118, .0050, 8);
    for (int k = -1; k <= 1; k += 2) m.cyl(o + d * .0085 + s * (k * .0085) - U * .0025, .0044, .0050, 8);
    trim(m);  // cover over the wires, bumper around the end of the arm
    bar(m, root + d * .026 + U * .0042, o - d * .020 + U * .0042, .0062, .0052, .0019);
    const Quat t = Quat::axis(U, std::atan2(d.y, d.x));
    m.box(o + d * .0105 - U * .0050, {.0062, .0135, .0036}, .0024, t);
    m.box(o - U * .0062, {.0095, .0105, .0030}, .0024, t);
    for (int k = -1; k <= 1; k += 2) m.box(o + d * .0060 + s * (k * .0128) - U * .0010, {.0085, .0014, .0045}, .0008, t);
    m.mat({10, 10, 12}, 60);
    for (int k = 0; k < 3; k++) m.box(root + d * (.044 + k * .005) + U * .0061, {.0012, .0030, .0001}, .00004, t);
    motorBase(m, o + U * .0025, p.motor.statorD / 1000, p.motor.statorH / 1000, false);
    motorWires(m, o - d * .013, o - d * .021, .0030, .0011, .0026);
    motorWires(m, root + d * .026, root + d * .010, .0034, .0011, .0026);
    put(q.arm[i], m, {}, f.back);
  }
  carbon(b);
  sheet(b, {{.066, .0120}, {.058, .0170}, {.022, .0180}, {-.022, .0180}, {-.034, .0165}, {-.085, .0130}, {-.090, .0100}}, -.0050,
        -.0025);
  sheet(b, {{.030, .0170}, {-.030, .0170}, {-.036, .0155}, {-.085, .0130}}, .0025, .0045);
  sheet(b,
        {{.060, .0135},
         {.054, .0178},
         {.016, .0182},
         {.008, .0160},
         {-.016, .0160},
         {-.026, .0182},
         {-.046, .0172},
         {-.084, .0125},
         {-.088, .0105}},
        top, top + .0020);
  b.mat({52, 54, 58}, 40);  // silicone ribs on the top plate, an X between two straight lines
  for (int s = -1; s <= 1; s += 2) {
    b.box({-.034, s * .0040, top + .0026}, {.040, .0016, .0007}, .0004);
    b.box({.024, s * .0088, top + .0026}, {.017, .0014, .0007}, .0004, Quat::axis(U, s * .25));
    for (double x : {-.066, -.040, -.014})
      b.box({x, s * .0088, top + .0026}, {.0062, .0013, .0007}, .0004, Quat::axis(U, s * (x < -.05 ? .75 : -.75)));
  }
  for (int s = -1; s <= 1; s += 2)
    for (auto [x, y] : {std::pair{.052, .0148}, {.027, .0150}, {-.025, .0150}, {-.078, .0106}}) {
      trim(b), b.cyl({x, s * y, .0045}, .0025, top - .0045, 10);
      b.mat(kSteelC, 210, 220), b.cyl({x, s * y, top + .0020}, .0027, .0014, 12, .0006);
    }
  // nose: camera cage of angular side plates with bright edges, printed bumper, mount for an action camera
  for (int s = -1; s <= 1; s += 2) {
    carbon(b);
    const double y = s * .0125;
    for (auto [a, c] : {std::pair{V3{.058, y, .0250}, V3{.084, y, .0215}},
                        {V3{.084, y, .0215}, V3{.092, y, .0090}},
                        {V3{.092, y, .0090}, V3{.084, y, -.0030}},
                        {V3{.084, y, -.0030}, V3{.058, y, -.0030}},
                        {V3{.062, y, .0240}, V3{.070, y, -.0020}}})
      strap(b, {a, c}, cross(Y, norm(c - a)), {.0026}, .0011, 0);
    b.mat({176, 180, 188}, 215, 210);
    strap(b, {{.0855, y + s * .0012, .0205}, {.0930, y + s * .0012, .0090}, {.0855, y + s * .0012, -.0022}}, Y, {.0004}, .0008,
          0);
    trim(b), b.box({.074, s * .0155, -.0045}, {.018, .0022, .0030}, .0014);
  }
  trim(b);
  b.box({.088, 0, -.0045}, {.0060, .0150, .0026}, .0018), b.box({.066, 0, top + .0032}, {.0110, .0125, .0030}, .0016);
  for (int k = -1; k <= 1; k++) b.box({.066, k * .0062, top + .0120}, {.0062, .0015, .0070}, .0014);
  const Quat c = Quat::axis(Y, -p.config.cameraTilt * kPi / 180);
  const V3 cp{.0800, 0, .0092}, ax = c.rot({1, 0, 0});
  b.mat(painted(p.config, 4, {26, 27, 30}), 130, 30), b.box(cp, {.0095, .0098, .0098}, .0022, c);
  b.mat(painted(p.config, 4, {56, 58, 64}), 200, 120), b.box(cp + ax * .0092, {.0014, .0086, .0086}, .0012, c);
  lens(b, cp + ax * .0106, c, .0062);
  // electronics
  for (int k = 0; k < 4; k++)
    b.mat({34, 35, 38}, 60), b.cyl({(k & 1 ? 1 : -1) * .01525, (k & 2 ? 1 : -1) * .0128, .0045}, .0024, .0150, 8);
  board(b, {0, 0, .0088}, .0180, 3), board(b, {0, 0, .0165}, .0165, 8);
  b.mat({216, 182, 60}, 210, 200);
  for (int s = -1; s <= 1; s += 2)
    for (int k = -3; k <= 3; k++) b.box({k * .0038, s * .0176, .0092}, {.0012, .0008, .0010}, .0002);
  b.mat({40, 42, 46}, 160, 150), b.box({-.055, 0, .0115}, {.0170, .0125, .0062}, .0006);
  for (int k = -5; k <= 5; k++) b.box({-.055 + k * .0028, 0, .0186}, {.0006, .0115, .0012}, .0002);
  b.mat({232, 206, 90}, 140), b.cable({{.066, .003, .010}, {.044, .007, .016}, {.024, .004, .020}, {.012, .008, .0180}}, .0008);
  for (int s = 0; s < 2; s++)  // power lead over the front of the top plate to the pack
    b.mat(s ? Color3{214, 34, 30} : Color3{22, 22, 24}, 150), b.cable({{.018, .006 - s * .011, .010},
                                                                       {.034, .004 - s * .008, .016},
                                                                       {.046, .003 - s * .006, .030},
                                                                       {.042, .003 - s * .006, .043},
                                                                       {.038, .003 - s * .006, .046}},
                                                                      .0022, 8);
  const double pad = top + .0034;
  put(b, turnedPack(p.battery.dims), {p.frame.batteryPos.x, 0, pad + p.battery.dims.z / 2}, {});
  // tail: mount with the antenna standing up and the receiver aerial lying across
  trim(b), b.box({-.092, 0, .0180}, {.0075, .0115, .0100}, .0026), b.box({-.097, 0, .0030}, {.0070, .0060, .0025}, .0012);
  const Quat up = Quat::axis(Y, -.24);
  const V3 a{-.094, 0, top};
  b.mat({24, 24, 26}, 120), b.cyl(a, .0015, .036, 10, 0, up);
  b.mat(painted(p.config, 5, {30, 30, 33}), 120), dish(b, a + up.rot(U * .034), up, .0072, .0150);
  b.mat({24, 24, 26}, 110), b.box({-.103, 0, .0036}, {.0011, .030, .0011}, .0005);
}
// DeepSpace Seeker3: photos and data from the review on oscarliang.com and from newbeedrone.com (139 mm, arms 3.5 x 7.5 mm,
// plates 2 mm, 1505 motors); motors 111 mm apart sideways and 86 mm lengthways, measured in the picture from below.
inline void buildSeeker3(QuadModel& q, const QuadParams& p) {
  auto& b = q.body;
  const V3 Y{0, 1, 0}, U{0, 0, 1};
  auto carbon = [&](ModelMesh& m) { skin(m, p, 0, {58, 60, 65}, 255, 150, 0, kPatCarbon, false); };
  auto trim = [&](ModelMesh& m) { skin(m, p, 1, {30, 31, 34}, 255, 70, 0, 0, false); };
  const double top = .0255;
  for (int i = 0; i < 4; i++) {
    ArmFrame f(p, i);
    ModelMesh m;
    const double sy = f.motor.y > 0 ? 1 : -1;
    const V3 root = f.motor.x > 0 ? V3{.029, sy * .006, 0} : V3{-.006, sy * .006, 0}, o = f.motor, d = norm(o - root),
             s{-d.y, d.x, 0};
    const Quat t = Quat::axis(U, std::atan2(d.y, d.x));
    carbon(m), bar(m, root, o, .0044, .0037, .00175);
    m.cyl(o - U * .00175, .0080, .0035, 16);
    trim(m);  // printed guard that is also the foot
    m.box(o + d * .0062 - U * .0010, {.0048, .0074, .0030}, .0014, t);
    m.lathe(o + d * .0072 - U * .0040, Quat::axis(s, kPi), {{.0052, -.001}, {.0046, .0022}, {.0014, .0074}, {0, .0078}}, 6);
    motorBase(m, o + U * .00175, p.motor.statorD / 1000, p.motor.statorH / 1000, false);
    motorWires(m, o - d * .009, root + d * .012, .0018, .0008, .0018);
    m.mat({44, 46, 52}, 200), m.box(o * .55 + root * .45 + U * .0032, {.0070, .0040, .0013}, .0006, t);  // shrink tube
    put(q.arm[i], m, {}, f.back);
  }
  carbon(b);
  sheet(b, {{.068, .0110}, {.064, .0150}, {.036, .0155}, {-.012, .0155}, {-.030, .0140}, {-.052, .0140}, {-.058, .0105}}, -.00375,
        -.00175);
  sheet(b, {{.036, .0120}, {-.012, .0150}, {-.030, .0140}, {-.052, .0135}}, .00175, .00375);
  sheet(b, {{.050, .0125}, {.044, .0150}, {-.050, .0150}, {-.056, .0115}}, top, top + .0020);
  skin(b, p, 1, {206, 214, 226}, 255, 210, 90, 0, false);  // silver grip sheet on the top plate, with its windows
  sheet(b, {{.026, .0085}, {.020, .0125}, {-.044, .0125}, {-.048, .0090}}, top + .0020, top + .0026);
  b.mat({22, 23, 26}, 60);
  for (double x : {.014, -.006, -.026, -.042})
    for (int s = -1; s <= 1; s += 2) b.box({x, s * .0056, top + .00262}, {.0052, .0030, .00008}, .00003, Quat::axis(U, s * .22));
  for (int k = 0; k < 6; k++) {  // cut-outs seen from below
    const double x = .056 - k * .0205;
    for (int s = -1; s <= 1; s += 2) b.box({x, s * .0050, -.00378}, {.0058, .0026, .00006}, .00002, Quat::axis(U, s * .2));
  }
  for (int s = -1; s <= 1; s += 2)
    for (auto [x, y] : {std::pair{.040, .0125}, {-.009, .0130}, {-.049, .0122}}) {
      b.mat({26, 27, 30}, 190, 120), b.cyl({x, s * y, .00375}, .0021, top - .00375, 10);
      b.mat({150, 152, 158}, 210, 210), b.cyl({x, s * y, top + .0020}, .0021, .0012, 10, .0005);
    }
  // milled camera mount: black cheeks with a bright bevel leaning forward
  for (int s = -1; s <= 1; s += 2) {
    const double y = s * .0128;
    const V3 e[5] = {{.040, y, top}, {.0555, y, top}, {.0700, y, .0060}, {.0660, y, -.0040}, {.040, y, -.0020}};
    b.mat({24, 25, 28}, 190, 120);
    V3 c;
    for (auto& a : e) c += a * .2;
    for (int k = 0; k < 5; k++)
      for (int f = -1; f <= 1; f += 2) {
        const V3 o{0, f * .0011, 0}, n{0, double(f), 0};
        b.tri(c + o, e[k] + o, e[(k + 1) % 5] + o, n, n, n);
        if (f > 0) b.quad(e[k] - o, e[(k + 1) % 5] - o, e[(k + 1) % 5] + o, e[k] + o);
      }
    b.mat({222, 226, 232}, 220, 180);
    strap(b, {{.0560, y, top}, {.0706, y, .0062}, {.0664, y, -.0040}}, Y, {.0016}, .0007, 0);
    b.mat({176, 178, 184}, 210, 220);
    for (V3 o : {V3{.0500, 0, .0175}, V3{.0520, 0, .0040}})
      b.cyl({o.x, y + s * .0010, o.z}, .0019, .0010, 10, .0003, Quat::axis({1, 0, 0}, -s * kPi / 2));
  }
  trim(b), b.box({.067, 0, -.0040}, {.0040, .0130, .0018}, .0012);
  const Quat c = Quat::axis(Y, -p.config.cameraTilt * kPi / 180),
             along = Quat::axis(Y, kPi / 2 - p.config.cameraTilt * kPi / 180);
  const V3 cp{.0540, 0, .0105}, ax = c.rot({1, 0, 0});
  b.mat(painted(p.config, 4, {28, 29, 32}), 110, 20), b.box(cp, {.0078, .0098, .0098}, .0030, c);
  b.lathe(cp + ax * .0070, along, {{.0098, 0}, {.0096, .0040}, {.0086, .0050}, {.0080, .0050}, {.0074, .0040}}, 32);
  lens(b, cp + ax * .0108, c, .0068);
  // satellite receiver in its printed mount
  trim(b), b.box({.0420, 0, top + .0062}, {.0092, .0098, .0044}, .0014);
  b.mat({240, 112, 34}, 120), b.box({.0420, 0, top + .0106}, {.0070, .0070, .0004}, .0002);
  b.mat({26, 27, 30}, 150), b.box({.0420, 0, top + .0109}, {.0054, .0054, .0003}, .0002);
  b.mat({232, 234, 238}, 150), b.box({.0420, 0, top + .0112}, {.0020, .0014, .0001}, .00004);
  // electronics on orange rubber
  for (int k = 0; k < 4; k++)
    b.mat({244, 118, 36}, 60), b.cyl({.009 + (k & 1 ? 1 : -1) * .0100, (k & 2 ? 1 : -1) * .0100, .00375}, .0026, .0145, 12);
  board(b, {.009, 0, .0078}, .0140, 4), board(b, {.009, 0, .0148}, .0130, 9);
  b.mat({186, 190, 196}, 200, 220), b.box({.009, .0128, .0162}, {.0044, .0024, .0014}, .0006);
  b.mat({34, 35, 38}, 150, 60), b.box({-.034, 0, .0110}, {.0170, .0125, .0062}, .0010);
  for (int s = -1; s <= 1; s += 2)
    for (int k = -4; k <= 4; k++)
      b.mat({12, 12, 14}, 60), b.box({-.034 + k * .0032, s * .0125, .0110}, {.0010, .0003, .0036}, .0001);
  for (int s = 0; s < 2; s++)
    b.mat(s ? Color3{206, 32, 30} : Color3{22, 22, 24}, 150), b.cable({{-.002, .005 - s * .010, .010},
                                                                       {-.016, .005 - s * .007, .0195},
                                                                       {-.036, .003 - s * .006, .0215},
                                                                       {-.052, .002 - s * .004, .0220}},
                                                                      .0015, 7);
  b.mat({44, 96, 214}, 130), b.cable({{.048, .003, .012}, {.036, .007, .014}, {.022, .006, .0160}}, .0007, 5);
  b.mat({242, 206, 60}, 130), b.cable({{.048, .001, .013}, {.036, .005, .016}, {.022, .002, .0165}}, .0007, 5);
  // pack with an orange strap
  const V3 bd = p.battery.dims, bc{p.frame.batteryPos.x, 0, top + .0030 + bd.z / 2};
  battery(b, bc, bd, false);
  b.mat({244, 122, 34}, 60, 0, kPatWeave), b.box(bc + V3{.004, 0, -.0004}, {.0085, bd.y / 2 + .0015, bd.z / 2 + .0020}, .0034);
  // tail: plug mount, two antennas standing apart, aerial across
  trim(b), b.box({-.0565, 0, .0140}, {.0042, .0130, .0115}, .0014), b.box({-.0600, 0, .0010}, {.0052, .0090, .0020}, .0010);
  b.mat({238, 192, 40}, 140), b.box({-.0560, 0, top + .0040}, {.0034, .0050, .0042}, .0006);
  for (int s = -1; s <= 1; s += 2) {
    const Quat up = Quat::axis({1, 0, 0}, -s * .30) * Quat::axis(Y, -.62);
    const V3 a{-.0590, s * .0080, .0200};
    trim(b), b.box(a, {.0040, .0036, .0044}, .0012, up);
    b.mat({24, 24, 26}, 120), b.cyl(a, .0014, .030, 10, 0, up);
    b.mat(painted(p.config, 5, {30, 30, 33}), 100), dish(b, a + up.rot(U * .028), up, .0064, .0130);
  }
  b.mat({24, 24, 26}, 110), b.box({-.0655, 0, .0004}, {.0009, .026, .0009}, .0004);
}
// BETAFPV Pavo20 Pro II with the DJI O4 Pro: sizes from the drawing of the maker, looks from photos on betafpv.com and
// oscarliang.com. Carbon plate on top, motors hang below it, thin rings round the propellers, pack at the bottom.
// Small print made of strokes, h high and centred; f maps the page (x to the right, y up) to model space. Near model only.
template <class F>
inline void print(ModelMesh& m, const char* text, double h, F f, double bold = .16) {
  if (gFine < .9) return;
  static const std::map<char, const char*> font = {  // pairs of points on a page of 2 x 4
      {'A', "001420140121"}, {'B', "000404141413130202121211111000" "10"}, {'D', "000404141413131111100010"}, {'E', "0004041402120010"},
      {'F', "000404140212"}, {'I', "0004"}, {'K', "0004021402100210"}, {'L', "00040010"}, {'N', "000404101014"}, {'O', "0004041414101000"},
      {'P', "0004041414121202"}, {'R', "000404141412120202100210"}, {'T', "04241014"}, {'U', "040000101014"}, {'V', "04101024"},
      {'0', "0004041414101000"}, {'1', "0004"}, {'2', "0414141212020200" "0010"}, {'3', "041414101000" "0212"}, {'4', "040202121410"},
      {'5', "1404040202121210" "1000"}, {'8', "00040414141010000212"}, {'/', "0014"}, {'.', "0001"}};
  auto wide = [](char c) { return c == ' ' ? 1. : c == 'I' || c == '1' || c == '.' ? .7 : c == 'V' || c == 'A' || c == 'T' ? 2.8 : 2.1; };
  double all = 0;
  for (const char* c = text; *c; c++) all += wide(*c);
  double x0 = -all / 2;
  const double k = h / 4, b = bold * 1.15;
  for (const char* c = text; *c; x0 += wide(*c++)) {
    const auto g = font.find(*c);
    if (g == font.end()) continue;
    const double sx = *c == 'V' || *c == 'A' || *c == 'T' ? 1 : 1.25, sy = *c == '.' ? .5 : 1;
    for (const char* p = g->second; *p && p[1] && p[2] && p[3]; p += 4) {
      const double ax = x0 + .3 + (p[0] - '0') * sx, ay = (p[1] - '0') * sy - 2, bx = x0 + .3 + (p[2] - '0') * sx, by = (p[3] - '0') * sy - 2,
                   l = std::max(1e-6, std::hypot(bx - ax, by - ay)), ux = (bx - ax) / l * b, uy = (by - ay) / l * b;
      m.quad(f((ax - ux - uy) * k, (ay - uy + ux) * k), f((ax - ux + uy) * k, (ay - uy - ux) * k), f((bx + ux + uy) * k, (by + uy - ux) * k),
             f((bx + ux - uy) * k, (by + uy + ux) * k));
    }
  }
}
inline double pavoBell(ModelMesh& out, Color3 tone, Color3 ring) {  // hangs down from z = 0, its open side; 15.2 mm wide
  const double R = .0076, h = .0078;
  ModelMesh m;
  m.mat(tone, 170, 120);
  m.lathe({}, {}, {{R - .0006, 0}, {R, .0002}, {R, h * .62}}, 32);
  m.mat(ring, 220, 200), m.lathe({}, {}, {{R, h * .62}, {R + .00006, h * .63}, {R + .00006, h * .68}, {R, h * .69}}, 32);
  m.mat(tone, 170, 120);
  m.lathe({}, {}, {{R, h * .69}, {R, h * .90}, {R - .0007, h}, {R * .78, h}, {R * .78, h * .88}}, 32);
  m.mat({24, 25, 28}, 120, 90), m.lathe({}, {}, {{R - .0006, h * .86}, {R - .0006, 0}}, 20);
  m.mat(tone, 170, 120);
  for (int k = 0; k < 3; k++) {
    const Quat a = Quat::axis({0, 0, 1}, 2 * kPi * k / 3);
    m.box(a.rot({R * .56, 0, h * .94}), {R * .26, R * .20, h * .055}, .0003, a);
  }
  m.lathe({}, {}, {{R * .46, h * .84}, {R * .46, h}, {0, h}}, 18);
  // print: the name in a white field with the size beside it, the maker opposite; it stands on its head like the motor
  auto round = [&](double a0, double z0, double lift) {
    return [=](double x, double y) { return V3{(R + lift) * std::cos(a0 + x / R), (R + lift) * std::sin(a0 + x / R), z0 + y}; };
  };
  if (gFine > .9) {
    const auto at = round(0, h * .33, .00004);
    m.mat({228, 229, 232}, 90);
    for (int k = -4; k < 4; k++) m.quad(at(k * .00062, -.00115), at((k + 1) * .00062, -.00115), at((k + 1) * .00062, .00115), at(k * .00062, .00115));
    m.mat({28, 30, 33}, 90), print(m, "LAVA", .0014, round(0, h * .33, .00008), .24);
    m.mat({222, 224, 228}, 90);
    print(m, "1104", .00085, round(.62, h * .33 + .0006, .00004)), print(m, "5500KV", .00085, round(.70, h * .33 - .0007, .00004));
    print(m, "BETAFPV", .0013, round(kPi, h * .33, .00004), .2);
  }
  put(out, m, {}, Quat::axis({1, 0, 0}, kPi));
  return h;
}
inline void buildPavo20(QuadModel& q, const QuadParams& p) {
  auto& b = q.body;
  const V3 X{1, 0, 0}, Y{0, 1, 0}, U{0, 0, 1};
  const Quat down = Quat::axis(X, kPi);
  const Color3 black{42, 43, 47};
  auto shell = [&](ModelMesh& m) { skin(m, p, 0, black, 255, 178); };
  auto cage = [&] { skin(b, p, 1, black, 255, 150); };
  auto bolt = [](ModelMesh& m, V3 o, double r, double h) {  // polished button head
    const size_t a = m.v.size();
    screw(m, o, r, h);
    for (size_t i = a; i < m.v.size(); i++) {
      const bool head = (i - a) < (m.v.size() - a) * 3 / 5;
      m.v[i].c[0] = head ? 168 : 22, m.v[i].c[1] = head ? 160 : 21, m.v[i].c[2] = head ? 154 : 21, m.v[i].m[0] = head ? 225 : 60, m.v[i].m[1] = head ? 215 : 60;
    }
  };
  auto flat = [](double z, Quat a = {}) { return [z, a](V3 v) { return a.rot(v) + V3{0, 0, z}; }; };
  const bool far = gFine < .4;
  for (int i = 0; i < 4; i++) {
    ArmFrame f(p, i);
    ModelMesh m, t;
    const V3 c = f.motor, in = norm(-c), sd{-in.y, in.x, 0};
    shell(m);
    m.lathe(c, {},
            {{.0295, -.0176}, {.0305, -.0174}, {.0308, -.0168}, {.0309, -.0136}, {.0318, -.0118}, {.0336, -.0106}, {.0337, -.0102},
             {.0330, -.0101}, {.0312, -.0106}, {.0296, -.0118}, {.0289, -.0132}, {.0289, -.0172}, {.0295, -.0176}},
            72);
    t.mat({40, 42, 46}, 190, 150);  // mount, windings
    t.lathe({}, {}, {{0, 0}, {.0060, 0}, {.0062, .0004}, {.0062, .0013}, {.0030, .0013}}, 20);
    for (int k = 0; k < (far ? 0 : 9); k++) {
      const Quat a = Quat::axis(U, 2 * kPi * k / 9);
      t.mat(kCopper, 170, 150), t.box(a.rot({.0046, 0, .0030}), {.0020, .0011, .0016}, .0006, a);
      t.mat({60, 62, 68}, 120, 160), t.box(a.rot({.0066, 0, .0036}), {.0002, .0016, .0012}, .0001, a);
    }
    put(m, t, c + V3{0, 0, -.001}, down);
    for (int k = 0; k < 4; k++)
      bolt(m, c + V3{.0045 * std::cos(k * kPi / 2 + .08), .0045 * std::sin(k * kPi / 2 + .08), .001}, .0018, .0013);
    m.mat({20, 20, 23}, 100);
    for (int k = -1; k <= 1; k++)
      m.cable({c + in * .0060 + sd * (k * .0013) + V3{0, 0, -.0025}, c + in * .0120 + sd * (k * .0015) + V3{0, 0, -.0030},
               c + in * .0200 + sd * (k * .0014) + V3{0, 0, -.0022}, c + in * .0310 + sd * (k * .0016) + V3{0, 0, -.0050}},
              .0006, 6);
    put(q.arm[i], m, {}, f.back);
  }
  // Carbon plate, webs between the rings, tray of the pack
  skin(b, p, 0, kCarbon, 255, 140, 0, kPatCarbon, false);
  if (far) {
    b.box({}, {.024, .021, .001});
    for (int s = -1; s <= 1; s += 2) {
      bar(b, {-.0332, s * .0332, 0}, {.0332, s * .0332, 0}, .0018, .0018, .001);
      bar(b, {-.037, s * -.037, 0}, {.037, s * .037, 0}, .004, .004, .001);
    }
  } else {
    b.plate(kPavoPlate, .002, false, flat(-.001));
  }
  for (int k = 0; k < 4; k++) {
    const Quat a = Quat::axis(U, k * kPi / 2);
    const V3 o = a.rot({.0182, 0, 0});
    shell(b);
    if (far) {
      b.box(a.rot({.034, 0, -.0139}), {.019, .0035, .0036}, 0, a);
      continue;
    }
    b.plate(kPavoWeb, .0066, false, flat(-.0172, a), .0005);
    b.lathe(o, {}, {{.0066, -.0110}, {.0050, -.0098}, {.0040, -.0075}, {.0036, -.0045}, {.0034, -.0012}, {0, -.0012}}, 18);
    {  // the web rises like a tent from the two rings to the post
      const int nx = gFine < .9 ? 6 : 14, ny = gFine < .9 ? 6 : 14;
      auto at = [&](double u, double v) {
        const double x = .0138 + .0222 * u, d = x - .0332, w = .0332 - std::sqrt(.0294 * .0294 - d * d), t = 2 * v - 1,
                     up = x < .0172 ? std::max(0., (x - .0138) / .0034) : std::pow(std::max(0., 1 - (x - .0172) / .0188), 2.2),
                     side = std::pow(1 - std::fabs(t), 1.9 + 1.2 * (1 - up));
        return a.rot({x, t * w, -.0110 + .0094 * up * side});
      };
      auto normal = [&](double u, double v) {
        const double e = .01;
        const V3 n = norm(cross(at(u + e, v) - at(u - e, v), at(u, std::min(1., v + e)) - at(u, std::max(0., v - e))));
        return n.z < 0 ? -n : n;
      };
      for (int i = 0; i < nx; i++)
        for (int j = 0; j < ny; j++) {
          const double u0 = double(i) / nx, u1 = double(i + 1) / nx, v0 = double(j) / ny, v1 = double(j + 1) / ny;
          b.quad(at(u0, v0), at(u1, v0), at(u1, v1), at(u0, v1), normal(u0, v0), normal(u1, v0), normal(u1, v1), normal(u0, v1));
        }
    }
    bolt(b, o + U * .001, .0020, .0011);
    b.mat(kGold, 190, 200), b.cyl(o + U * -.0177, .0016, .0004, 10);  // brass insert seen from below
  }
  shell(b);
  if (!far) b.plate(kPavoTray, .0016, false, flat(-.0178), .0003);
  const V3 bh = p.battery.dims * .5, bc{p.frame.batteryPos.x, 0, -.0184 - bh.z};
  b.mat({46, 47, 52}, 40);
  for (int s = -1; s <= 1; s += 2) b.box({0, s * .0080, -.0180}, {.0100, .0018, .0004}, .0002);  // rubber
  {  // flight controller below the plate, its plugs, wires to the pack
    ModelMesh m;
    board(m, {}, .0150, 5);
    put(b, m, {0, 0, -.0070}, down);
  }
  for (int s = -1; s <= 1; s += 2)
    for (int e = -1; e <= 1; e += 2)
      b.mat({210, 110, 50}, 60), b.cyl({e * .013, s * .013, -.0064}, .0020, .0054, 10);
  b.mat({236, 237, 240}, 120);
  b.box({-.0262, .0034, .0026}, {.0026, .0034, .0017}, .0003), b.box({-.0262, -.0046, .0026}, {.0026, .0028, .0017}, .0003);
  for (int s = -1; s <= 1; s += 2) {  // the two buttons
    b.mat({206, 207, 210}, 190, 190), b.box({-.0264, s * .0108 - .0004, .0019}, {.0017, .0022, .0009}, .0002);
    b.mat({24, 24, 26}, 110), b.box({-.0284, s * .0108 - .0004, .0020}, {.0005, .0011, .0005}, .0001);
  }
  b.mat(kPcb, 175, 20), b.box({-.0245, 0, .0007}, {.0042, .0138, .0005}, .0002);
  for (int k = 0; k < 4; k++) {
    b.mat(k == 0 ? Color3{200, 36, 34} : k == 1 ? Color3{26, 26, 28} : k == 2 ? Color3{226, 196, 52} : Color3{232, 232, 234}, 130);
    b.cable({{-.0286, .0016 + k * .0011, .0028}, {-.0318, .0016 + k * .0011, .0016}, {-.0306, .0012 + k * .0010, -.0050},
             {-.0180, .0008 + k * .0010, -.0066}},
            .00042, 5);
  }
  // pack: dark grey, printed on both sides, black plugs
  b.mat({70, 72, 77}, 120), b.box(bc, bh, .0022);
  for (int s = -1; s <= 1; s += 2) {
    const V3 o = bc + Y * (s * bh.y);
    b.mat({206, 226, 52}, 150), b.box(o + X * .002, {bh.x - .0046, .00012, bh.z - .0010}, .00005);
    if (gFine < .9) continue;
    for (int k = 0; k < 22; k++) {  // torn chequers in two greens towards the ends
      const double x = (k & 1 ? 1 : -1) * (bh.x * (.50 + .022 * (k / 2 % 6)) + .0012 * (k % 3)) + .002, z = ((k * 5) % 9 - 4) * bh.z * .20;
      b.mat(k % 3 ? Color3{58, 176, 66} : Color3{30, 46, 34}, 150);
      b.box(o + V3{x, 0, z}, {.0017, .00020, .0013}, .00005, Quat::axis(Y, .45));
    }
    b.mat({24, 26, 28}, 120);
    auto dash = [&](double x, double z, double l, double a) {  // x in reading direction
      b.box(o + V3{-s * x + .004, 0, z}, {l, .00026, .0007}, .00006, Quat::axis(Y, s * a));
    };
    const double g = -kPi / 2 + .35, h = -kPi / 2 - .35;
    dash(-.0125, 0, .0042, -kPi / 2), dash(-.0104, -.0036, .0022, 0);
    dash(-.0062, 0, .0043, h), dash(-.0034, 0, .0043, g), dash(-.0048, -.0014, .0013, 0);
    dash(.0008, 0, .0043, g), dash(.0036, 0, .0043, h);
    dash(.0078, 0, .0043, h), dash(.0106, 0, .0043, g), dash(.0092, -.0014, .0013, 0);
  }
  b.mat({30, 31, 34}, 50, 0, kPatWeave);  // strap round the pack, with its reflecting stripe and ring
  b.box(bc + V3{.006, 0, .0002}, {.0062, bh.y + .0011, bh.z + .0009}, .0022);
  b.mat({176, 180, 186}, 190, 60), b.box(bc + V3{.006, 0, .0002}, {.0030, bh.y + .0013, bh.z + .0011}, .0022);
  const V3 xt{bc.x - bh.x - .0125, 0, bc.z + .0060};
  for (int s = -1; s <= 1; s += 2) {
    b.mat(s > 0 ? Color3{200, 34, 32} : Color3{24, 24, 27}, 150);
    b.cable({{bc.x - bh.x + .002, s * .0040, bc.z}, {bc.x - bh.x - .0045, s * .0032, bc.z + .001}, xt + V3{.0060, s * .0024, 0}}, .0012);
    b.cable({xt + V3{-.0060, s * .0024, 0}, xt + V3{-.0095, s * .0032, .0020}, xt + V3{-.0060, s * .0038, .0085}, xt + V3{.0060, s * .0040, .0110}, {-.0170, s * .0040, -.0078}},
            .0012);
  }
  b.mat({26, 27, 30}, 130), b.box(xt + X * .0030, {.0032, .0050, .0026}, .0006);
  b.mat({30, 31, 34}, 120), b.box(xt - X * .0032, {.0032, .0052, .0028}, .0006);
  // Video unit in its cage
  b.mat({44, 46, 51}, 110, 90), b.box({-.0015, 0, .0102}, {.0205, .0150, .0072}, .0008);
  b.mat({36, 38, 42}, 110, 90);
  for (int k = -6; k <= 6; k++) {
    b.box({.0215, k * .0023, .0108}, {.0022, .0006, .0064}, .0002);
    for (double x : {.0165, -.0170}) b.box({x, k * .0021, .0180}, {.0036, .0005, .0010}, .0002);
  }
  if (gFine > .9)
    for (int s = -1; s <= 1; s += 2) {
      b.mat({12, 12, 14}, 40);
      for (int k = 0; k < 14; k++) b.box({.0095 - k * .0013, s * .0150, .0092}, {.0004, .00012, .0022}, .00005);
      for (int k = 0; k < 9; k++) b.box({.0100 - k * .0021, s * .0150, .0160}, {.0006, .00012, .0008}, .00005);
      auto side = [s](double x0, double z0) { return [=](double x, double y) { return V3{x0 - s * x, s * .01516, z0 + y}; }; };
      if (s > 0) {  // card and button
        b.box({.0010, .0150, .0134}, {.0052, .00014, .0005}, .00005), b.box({-.0108, .0150, .0086}, {.0009, .00014, .0006}, .00005);
        b.mat({224, 226, 230}, 90), print(b, "BIND", .0011, side(-.0100, .0107));
        b.box({-.0090, .0151, .0139}, {.0006, .0001, .0008}, .00004);
      } else {  // USB-C
        b.mat({168, 170, 176}, 200, 200), b.box({-.0012, -.0151, .0134}, {.0046, .0002, .0016}, .0006);
        b.mat({14, 14, 16}, 60), b.box({-.0012, -.0153, .0134}, {.0040, .0002, .0011}, .0004);
        b.mat({150, 152, 158}, 180, 160), b.box({-.0012, -.0155, .0134}, {.0030, .0001, .0003}, .0001);
      }
    }
  cage();
  b.plate(kPavoDeck, .0021, false, flat(.0178), .0004);
  for (int k = 0; k < (far ? 2 : 5); k++) {  // ribs round the corners
    const double z = far ? .006 + k * .008 : .0044 + k * .0029;
    for (int s = -1; s <= 1; s += 2) {
      strap(b, {{.0266, s * .0092, z}, {.0206, s * .0178, z}, {.0100, s * .0178, z}}, {0, 0, 1}, {.0009}, .0011, 0);
      strap(b, {{-.0250, s * .0112, z}, {-.0206, s * .0178, z}, {-.0134, s * .0178, z}}, {0, 0, 1}, {.0009}, .0011, 0);
    }
  }
  for (int s = -1; s <= 1; s += 2) {
    b.box({.0236, s * .0125, .0106}, {.0008, .0009, .0078}, .0003), b.box({-.0228, s * .0135, .0106}, {.0008, .0009, .0078}, .0003);
    b.box({.0148, s * .0170, .0034}, {.0068, .0022, .0018}, .0006), b.box({-.0172, s * .0170, .0034}, {.0052, .0022, .0018}, .0006);
    b.box({.0148, s * .0165, .0106}, {.0010, .0008, .0078}, .0003), b.box({-.0158, s * .0165, .0106}, {.0010, .0008, .0078}, .0003);
  }
  if (!far) {  // the label on top: the three letters of the maker, a line below
    b.mat({232, 234, 238}, 120);
    const V3 o{-.0016, 0, .0175};
    auto dash = [&](double x, double y, double l, double w) { b.box(o + V3{x, y, 0}, {l, w, .00012}, .00004); };
    dash(.0008, .0018, .0024, .00042), dash(.0000, .0036, .0015, .00042), dash(.0013, .0027, .00042, .0010), dash(-.0013, .0027, .00042, .0010);
    dash(.0002, .0002, .0018, .00042), dash(-.0016, .0010, .00042, .0009), dash(.0026, .0002, .00042, .00042);
    dash(.0002, -.0012, .0016, .00042), dash(.0026, -.0012, .00042, .00042);
    auto page = [o](double x, double y) { return o + V3{y - .0036, -x + .0006, .00014}; };
    auto page2 = [o](double x, double y) { return o + V3{y - .0054, -x + .0006, .00014}; };
    print(b, "O4 AIR UNIT", .0011, page), print(b, "PRO", .0011, page2);
  }
  // Antennas on a holder at the back
  cage();
  {
    const Quat t = Quat::axis(Y, .45);  // leans forwards, the name raised on it
    const V3 o{-.0268, 0, .0178};
    b.box(o, {.0030, .0118, .0016}, .0007, t);
    skin(b, p, 1, {66, 68, 73}, 255, 150);
    print(b, "BETAFPV", .0022, [&](double x, double y) { return o + t.rot({-y - .0011, x, .00175}); }, .2);
    cage();
  }
  for (int s = -1; s <= 1; s += 2) {
    const V3 a{-.0270, s * .0112, .0108}, d = norm(V3{-.70, s * .24, .68});
    const Quat k = Quat::axis(norm(cross(U, d)), std::acos(d.z));
    cage(), b.lathe(a - d * .0010, k, {{0, 0}, {.0036, 0}, {.0038, .0004}, {.0038, .0084}, {.0034, .0090}, {.0024, .0090}}, 16);
    b.box(a + V3{.0024, 0, .0046}, {.0030, .0022, .0050}, .0006);
    b.mat(painted(p.config, 5, {25, 25, 28}), 90);
    b.lathe(a, k, {{.0025, .0080}, {.0027, .0115}, {.0026, .0135}, {.0016, .0165}, {.0015, .0335}, {.0009, .0335}, {.0009, .0320}, {0, .0320}}, 14);
  }
  // Camera: two cheeks, a hood with a window over it, slots for the tilt
  const V3 A{.0455, .0062, .0301}, B{.0512, .0134, .0246}, C{.0250, .0080, .0252}, E{.0274, .0139, .0212};
  auto face = [](V3 o, V3 e, V3 a, double my) {
    const V3 u = norm(e - o), v = norm(a - o - u * dot(a - o, u));
    V3 n = cross(u, v);
    if (n.z > 0) n = -n;  // thickness goes inwards
    return [=](V3 x) {
      const V3 r = o + u * x.x + v * x.y + n * x.z;
      return V3{r.x, r.y * my, r.z};
    };
  };
  cage();
  b.plate(kPavoRoof, .0014, false, face(A, C, {A.x, -A.y, A.z}, 1));
  for (int s = -1; s <= 1; s += 2) {
    cage();
    b.plate(kPavoSlope, .0014, false, face(B, E, A, s));
    b.plate(kPavoCheek, .0016, false, [s](V3 a) { return V3{a.x, s * (.0145 - a.z), a.y}; }, .0004);
    b.box({.0268, s * .0135, .0100}, {.0030, .0030, .0070}, .0008);
    if (s > 0) {
      b.mat({214, 217, 222}, 90);
      auto cheek = [](double x0, double z0) {
        return [=](double x, double y) {
          const double c1 = .955, s1 = .297;  // along the slanted window
          return V3{x0 - x * c1 - y * s1, .01464, z0 + x * s1 * -1 + y * c1};
        };
      };
      print(b, "1/1.3", .0016, cheek(.0476, .0196)), print(b, "F2.8", .0016, cheek(.0482, .0172));
    }
    b.mat({52, 56, 62}, 235), b.plate(kPavoWindow, .0003, false, [s](V3 a) { return V3{a.x, s * (.0146 - a.z), a.y}; }, .0001);
    for (auto [x, z] : {std::pair{.0364, .0168}, {.0420, .0015}}) {
      ModelMesh m;
      bolt(m, {}, .0019, .0014);
      put(b, m, {x, s * .0145, z}, Quat::axis(X, -s * kPi / 2));
    }
  }
  const Quat c = Quat::axis(Y, -p.config.cameraTilt * kPi / 180), look = c * Quat::axis(Y, kPi / 2);
  const V3 cp{.0395, 0, .0097};  // the camera turns about the middle of its housing
  const Color3 cam = painted(p.config, 4, {38, 40, 44});
  b.mat(cam, 120, 40), b.box(cp, {.0095, .0110, .0108}, .0018, c);
  const V3 cf = cp + c.rot(X * .0085);
  b.mat(cam, 120);
  const int nc = far ? 8 : gFine < .9 ? 20 : 48;
  auto rim = [&](double half, double x, double k, double power) {  // a ring of points from round (power 2) to square
    const double a = 2 * kPi * (k + .5) / nc, c0 = std::cos(a), s0 = std::sin(a),
                 l = half / std::pow(std::pow(std::fabs(c0), power) + std::pow(std::fabs(s0), power), 1 / power);
    return cf + c.rot({x, l * c0, l * s0});
  };
  struct Ring { double half, x, power; };
  const Ring ring[] = {{.0118, -.0010, 6}, {.0122, .0000, 6}, {.0122, .0042, 6}, {.0108, .0058, 4.5}, {.0098, .0059, 2.4}, {.0094, .0052, 2}};
  for (int i = 0; i + 1 < 6; i++)
    for (int k = 0; k < nc; k++) {
      const Ring &u = ring[i], &v = ring[i + 1];
      b.quad(rim(u.half, u.x, k, u.power), rim(u.half, u.x, k + 1, u.power), rim(v.half, v.x, k + 1, v.power), rim(v.half, v.x, k, v.power));
    }
  b.mat({12, 13, 15}, 225, 40);
  b.lathe(cf, look, {{.0095, .0052}, {.0084, .0056}, {.0080, .0052}}, 44);
  b.mat({9, 12, 15}, 255, 70);
  b.lathe(cf, look, {{.0080, .0052}, {.0066, .0064}, {.0046, .0074}, {.0024, .0080}}, 40);
  b.mat({20, 34, 36}, 255, 120), b.lathe(cf, look, {{.0024, .0080}, {.0012, .0082}}, 24);
  b.mat({96, 128, 104}, 255, 130), b.lathe(cf, look, {{.0012, .0082}, {0, .0083}}, 16);
}
struct Sold {  // colours of the shop
  Color3 prop, bell, ring;
  int alpha;
};
inline Sold soldAs(const QuadParams& p) {
  const std::string& f = p.config.frame;
  if (f == "meteor75pro") return {{242, 243, 245}, {150, 36, 26}, {27, 28, 31}, 255};
  if (f == "pavo20pro2") return {{150, 157, 166}, {33, 35, 39}, {196, 98, 54}, 96};
  if (p.frame.ducted) return {{232, 238, 246}, {64, 178, 232}, kSteelC, 112};
  if (f == "vapor_x5") return {{54, 56, 61}, {40, 41, 45}, {36, 37, 41}, 222};
  if (f == "seeker3") return {{24, 24, 27}, {52, 68, 72}, {46, 60, 64}, 244};
  return {{255, 132, 40}, {58, 60, 68}, kSteelC, 215};
}
inline Color3 propSold(const QuadParams& p) { return soldAs(p).prop; }
inline void buildModel(QuadModel& q, const QuadParams& p, double fine) {
  gFine = fine;
  const bool w = p.frame.ducted;
  double sd = p.motor.statorD / 1000, sh = p.motor.statorH / 1000;
  const Sold as = soldAs(p);
  q.armTop = w ? -.0072 : p.frame.armThick / 2;
  q.bellZ = q.armTop + (w ? .0013 : std::min(.0042, sd * .19) + .0003);
  const bool pusher = p.frame.pusher;
  double bh = pusher ? pavoBell(q.bell, painted(p.config, 2, as.bell), as.ring) : motorBell(q.bell, sd, sh, w, painted(p.config, 2, as.bell), w ? as.ring : painted(p.config, 2, as.ring));
  q.propZ = q.bellZ + bh + (w ? .0024 : p.propD < .1 ? .0020 : .0028);
  if (pusher) q.armTop = -p.frame.armThick / 2, q.bellZ = q.armTop - .0032, q.propZ = q.bellZ - bh - .0024;
  double pitch = p.prop.pitch;
  for (int k = 0; k < 2; k++) {
    skin(q.blade[k], p, 3, as.prop, as.alpha, 215);
    q.blade[k].alpha = std::min<uint8_t>(q.blade[k].alpha, 230);  // thin polycarbonate always lets some light through
    propBlade(q.blade[k], p.propD / 2, pitch, k ? -1 : 1, w);
  }
  skin(q.hub, p, 3, as.prop, w ? 150 : 255, 215);
  if (pusher) {  // 4.8 mm thick, on the shaft and two screws from below
    q.hub.lathe({}, {}, {{0, -.0024}, {.0036, -.0024}, {.0044, -.0018}, {.0046, .0020}, {.0044, .0024}, {0, .0024}}, 20);
    ModelMesh m;
    for (int s = -1; s <= 1; s += 2) screw(m, {0, s * .0025, .0024}, .0012, .0008);
    m.mat(kSteelC, 220, 235), m.cyl({0, 0, .0020}, p.motor.shaft / 2000, .0016, 8);
    put(q.hub, m, {}, Quat::axis({1, 0, 0}, kPi));
  } else if (w) {
    q.hub.lathe({}, {}, {{.0021, -.0020}, {.0024, -.0016}, {.0024, .0020}, {.0020, .0026}, {.0012, .0026}, {.0012, .0010}}, 16);
    q.hub.mat(kSteelC, 220, 230), q.hub.cyl({0, 0, -.0016}, p.motor.shaft / 2000, .0042, 8);
  } else {
    const double k = p.propD < .1 ? .58 : 1;  // the small ones sit on two screws beside a thin shaft
    q.hub.lathe({}, {},
                {{.0062 * k, -.0030 * k},
                 {.0066 * k, -.0026 * k},
                 {.0066 * k, .0026 * k},
                 {.0062 * k, .0030 * k},
                 {k < 1 ? 0 : .0026, .0030 * k}},
                18);
    if (k < 1) {
      for (int s = -1; s <= 1; s += 2) screw(q.hub, {0, s * .0023, .0030 * k}, .0011, .0009);
      q.hub.mat(kSteelC, 220, 235), q.hub.cyl({0, 0, .0016}, .00075, .0022, 8);
    } else {
      q.hub.mat(painted(p.config, 2, {150, 154, 162}), 225, 200);  // M5 lock nut and shaft
      q.hub.lathe({0, 0, .0030}, {}, {{.0060, 0}, {.0060, .0008}, {.0046, .0011}, {.0046, .0044}, {.0040, .0050}, {.0026, .0050}},
                  6);
      q.hub.mat(kSteelC, 220, 235), q.hub.cyl({0, 0, .0030}, .0025, .0066, 12, .0005);
    }
  }
  p.config.frame == "meteor75pro" ? buildMeteor75(q, p)
  : pusher                       ? buildPavo20(q, p)
  : w                            ? buildAir75(q, p)
  : p.config.frame == "vapor_x5" ? buildVaporX5(q, p)
  : p.config.frame == "seeker3"  ? buildSeeker3(q, p)
  : p.propD < .1                 ? buildToothpick3(q, p)
                                 : buildFreestyle5(q, p);
  if (gFine > .4) {
    const double r = p.radius * .75, up = p.radius * .45, D = p.frame.wheelbase / 2;
    SkyShade all({-r, -r, -up}, {r, r, up}, r / 72),
        arm({D - p.propD * .55, -p.propD * .55, -.02}, {D + p.propD * .55, p.propD * .55, .05}, p.propD / 80);
    all.add(q.body, {}, {});
    for (int i = 0; i < 4; i++) {
      const V3 m = p.motorPos[i] + p.com;
      all.add(q.arm[i], {}, Quat::axis({0, 0, 1}, std::atan2(m.y, m.x)));
    }
    arm.add(q.arm[0], {}, {}), arm.add(q.bell, {D, 0, q.bellZ}, {});
    all.bake(q.body);
    for (auto& a : q.arm) arm.bake(a);
  }
  if (gFine < .4) {
    put(q.shape, q.body, {}, {});
    for (int i = 0; i < 4; i++) {
      const V3 m = p.motorPos[i] + p.com;
      const double D = std::hypot(m.x, m.y);
      const Quat a = Quat::axis({0, 0, 1}, std::atan2(m.y, m.x));
      put(q.shape, q.arm[i], {}, a), put(q.shape, q.bell, a.rot({D, 0, q.bellZ}), a);
    }
    for (auto& x : q.shape.v) x.c[3] = 255;  // see-through parts belong to it too
    q.shape.upload();
  }
  for (auto* m : {&q.body, &q.arm[0], &q.arm[1], &q.arm[2], &q.arm[3], &q.bell, &q.blade[0], &q.blade[1], &q.hub}) m->upload();
}
}  // namespace fpv
