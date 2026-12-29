// Detailed quad models with reflective shading. The 5-inch uses the plate outlines of the open
// TBS Source One V6 drawing; the whoop is modelled by hand after the BETAFPV Air75 II.
// Included by scene.cpp only. Model units are metres, x forward, y left, z up, origin at the frame centre.
#pragma once
#include <map>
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
  ModelMesh body, arm[2], bell, blade[2], hub;  // arm: motor on +x, second one mirrored; blade: counter-clockwise, clockwise
  double armTop = 0, bellZ = 0, propZ = 0;      // heights above the frame centre
};
const uint8_t kPatCarbon = 60, kPatWeave = 130, kPatBrushed = 200;  // values of m[2], see the shader
const Color3 kCarbon{34, 36, 40}, kSteelC{176, 180, 188}, kBlackAl{30, 31, 35}, kGold{214, 162, 74}, kCopper{196, 104, 52},
    kPcb{18, 26, 24};

// Paint chosen by the pilot. Plastic may be see-through, carbon and metal may not.
inline void skin(ModelMesh& m, const QuadParams& p, int part, Color3 sold, int alpha, int gl, int me = 0, int pat = 0,
                 bool plastic = true) {
  const Paint& k = kPaint[clampv(p.config.paint[part], 0, kPaints - 1)];
  const bool own = p.config.paint[part] > 0;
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
  }
};
inline void screw(ModelMesh& m, V3 p, double r = 0.0026, double h = 0.0016) {  // button head with a hex socket
  if (gFine < .9) return;
  m.mat({52, 54, 60}, 170, 200);
  m.lathe(p, {}, {{r, 0}, {r * .95, h * .5}, {r * .7, h * .9}, {r * .42, h}, {r * .42, h * .45}, {0, h * .45}}, 10);
}
// Outrunner: base and windings belong to the arm, the bell turns. z0 is the mounting surface.
inline double motorBase(ModelMesh& m, V3 c, double sd, double sh, bool whoop) {
  double R = sd / 2 + (whoop ? .0009 : .0027), base = whoop ? .0012 : .0042;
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
inline double motorBell(ModelMesh& m, double sd, double sh, bool whoop,
                        Color3 tone) {  // z = 0 at the lower rim; returns the height
  double R = sd / 2 + (whoop ? .0011 : .0030), h = sh + (whoop ? .0016 : .0052), w = whoop ? .0005 : .0012;
  int n = whoop ? 20 : 36;
  m.mat(kSteelC, 215, 235, kPatBrushed);  // steel flux ring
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
           sweep = R * .035 * (std::sin(x * 3.0) - x * x) * x;  // starts in the middle of the hub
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
  const Color3 frame = painted(p.config, 0, kCarbon);
  auto trim = [&](Color3 k) { return painted(p.config, 1, k); };
  auto rubber = [&](Color3 k) { return painted(p.config, 5, k); };
  b.mat(frame, cg, 0, kPatCarbon);
  b.plate(kPlateFront, .002, false, flat(-.005));
  b.plate(kPlateRear, .002, false, flat(.003));
  b.plate(kPlateTop, .002, false, flat(.027));
  for (int s = -1; s <= 1; s += 2) {  // camera side plates stand on edge
    b.mat(frame, cg, 0, kPatCarbon);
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
  for (int i = 0; i < 2; i++) {
    auto& m = q.arm[i];
    int s = i ? -1 : 1;
    m.mat(frame, cg, 0, kPatCarbon);
    m.plate(kPlateArm, .006, i == 1, flat(-.003), .0004);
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
  for (int i = 0; i < 2; i++) {
    auto& m = q.arm[i];
    const int s = i ? -1 : 1;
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
inline void buildAir75(QuadModel& q, const QuadParams& p) {
  auto& b = q.body;
  const Color3 dark{28, 29, 34};
  auto shell = [&](ModelMesh& m) { skin(m, p, 0, {34, 35, 40}, 255, 165); };  // the frame is sold in black and four clear tones
  auto canopy = [&](ModelMesh& m) { skin(m, p, 1, {226, 232, 240}, 120, 215); };  // milky polypropylene
  double D = p.frame.wheelbase / 2, R = p.propD / 2, ri = R * 1.045, h = .0098;
  // Arms: one duct each with its three struts and the motor pod.
  for (int i = 0; i < 2; i++) {
    auto& m = q.arm[i];
    shell(m);
    V3 c{D, 0, -.001};
    m.lathe(c, {},
            {{ri, .0006},
             {ri, h * .72},
             {ri + .0009, h * .95},
             {ri + .0016, h},
             {ri + .0018, h * .9},
             {ri + .0009, h * .7},
             {ri + .0009, .0004},
             {ri + .0002, 0},
             {ri, .0006}},
            48);
    for (int k = 0; k < 3; k++) {
      double a = kPi + k * 2 * kPi / 3;
      Quat t = Quat::axis({0, 0, 1}, a);
      m.box(c + t.rot({ri * .6, 0, .0010}), {ri * .42, .0011, .0009}, .0004, t);
      m.box(c + t.rot({ri * .6, 0, .0022}), {ri * .42, .0004, .0009}, .0002, t);
    }
    m.lathe(c, {}, {{0, 0}, {.0052, 0}, {.0056, .0005}, {.0056, .0018}, {.0040, .0022}, {0, .0022}}, 20);
    motorBase(m, c + V3{0, 0, .0022}, p.motor.statorD / 1000, p.motor.statorH / 1000, true);
    shell(m);  // bridge to the centre
    m.box({D - ri - .0035, 0, .0014}, {.0045, .0050, .0014}, .0005);
    for (int k = -1; k <= 1; k++) {
      m.mat(k ? k > 0 ? Color3{40, 90, 200} : Color3{200, 40, 40} : Color3{30, 30, 32}, 140);
      m.cable(
          {{D - .004, k * .0009, .0018}, {D - .012, k * .0010, .0024}, {D - ri - .002, k * .001, .0034}, {.009, k * .001, .0042}},
          .00035, 4);
    }
  }
  // Centre: flight controller on three soft posts, battery tray, canopy.
  shell(b);
  b.box({0, 0, .0008}, {.0125, .0125, .0008}, .0005, Quat::axis({0, 0, 1}, kPi / 4));
  for (int k = 0; k < 3; k++) {
    double a = k * 2 * kPi / 3;
    b.mat({226, 70, 60}, 60);
    b.cyl({.0128 * std::cos(a), .0128 * std::sin(a), .0010}, .0016, .0030, 8);
  }
  board(b, {0, 0, .0046}, .0128, 5, kPi / 4);
  V3 bd = p.battery.dims, bc{-.002, 0, -.0014 - bd.z / 2};
  shell(b);
  for (int s = -1; s <= 1; s += 2) {
    b.box({-.002, s * (bd.y / 2 + .0008), -.0008 - bd.z / 2}, {.0100, .0007, bd.z / 2 + .0012}, .0003);
    b.box({-.002 + s * .008, 0, -.0022 - bd.z}, {.0014, bd.y / 2 + .0014, .0006}, .0003);
  }
  battery(b, bc, bd, true);
  // Canopy: rounded shell, lofted from the board edge to a narrow top, open in front for the camera.
  auto ring = [&](double t, double a) {
    double w = 1 - .52 * std::pow(t, 1.7), e = 2.0 / (2 + 2.2 * (1 - t)), cs = std::cos(a), sn = std::sin(a);
    double x = .0148 * w * std::copysign(std::pow(std::fabs(cs), e), cs) + .0032 * t,
           y = .0136 * w * std::copysign(std::pow(std::fabs(sn), e), sn);
    return V3{x, y, .0058 + .0145 * std::sin(t * 1.5)};
  };
  const int nt = 9, na = 40;
  for (int i = 0; i < nt; i++)
    for (int k = 0; k < na; k++) {
      double t0 = double(i) / nt, t1 = double(i + 1) / nt, a0 = 2 * kPi * k / na, a1 = 2 * kPi * (k + 1) / na,
             am = std::fabs(std::remainder((a0 + a1) / 2, 2 * kPi));
      if (am < .62 && i >= 1 && i < 8) continue;                                // camera window
      bool vent = std::fabs(am - 1.75) < .5 && i >= 2 && i <= 5 && k % 3 != 1;  // side vents
      if (vent) continue;
      am < .8 || i == 0 ? b.mat(dark, 170) : canopy(b);
      auto N = [&](double t, double a) {
        V3 u = ring(t, a + .02) - ring(t, a - .02), w = ring(std::min(1.0, t + .02), a) - ring(std::max(0.0, t - .02), a);
        V3 n = norm(cross(u, w));
        return dot(n, V3{std::cos(a), std::sin(a), .3}) < 0 ? -n : n;
      };
      b.quad(ring(t0, a0), ring(t0, a1), ring(t1, a1), ring(t1, a0), N(t0, a0), N(t0, a1), N(t1, a1), N(t1, a0));
    }
  canopy(b);
  for (int k = 0; k < na; k++) {
    V3 z{0, 0, 1};
    b.tri(ring(1, 2 * kPi * k / na), ring(1, 2 * kPi * (k + 1) / na), {.0032, 0, ring(1, 0).z + .0003}, z, z, z);
  }
  Quat c = Quat::axis({0, 1, 0}, -p.config.cameraTilt * kPi / 180);
  V3 cp{.0072, 0, .0128};
  b.mat(painted(p.config, 4, {30, 31, 35}), 140, 30), b.box(cp, {.0040, .0056, .0056}, .0006, c);
  lens(b, cp + c.rot({.0040, 0, 0}), c, .0032);
  b.mat({24, 24, 26}, 120);  // video antenna and receiver whisker
  b.cable({{-.011, .002, .011}, {-.018, .003, .017}, {-.023, .004, .026}}, .0005);
  b.mat(painted(p.config, 5, {226, 70, 60}), 150),
      b.cyl({-.023, .004, .0255}, .0011, .0050, 8, .0004, Quat::axis({0, 1, 0}, -.35));
  b.mat({200, 170, 90}, 160, 60), b.cable({{-.010, -.004, .010}, {-.016, -.008, .012}, {-.018, -.014, .012}}, .00035, 4);
}
inline Color3 propSold(const QuadParams& p) { return p.frame.ducted ? Color3{96, 170, 240} : Color3{255, 132, 40}; }
inline void buildModel(QuadModel& q, const QuadParams& p, double fine) {
  gFine = fine;
  const bool w = p.frame.ducted;
  double sd = p.motor.statorD / 1000, sh = p.motor.statorH / 1000;
  q.armTop = w ? .0012 : .003;
  q.bellZ = q.armTop + (w ? .0013 : .0045);
  double bh = motorBell(q.bell, sd, sh, w, painted(p.config, 2, w ? Color3{150, 60, 190} : Color3{58, 60, 68}));
  q.propZ = q.bellZ + bh + (w ? .0006 : .0028);
  double pitch = p.prop.pitch;
  for (int k = 0; k < 2; k++) {
    skin(q.blade[k], p, 3, propSold(p), 214, 215);
    q.blade[k].alpha = std::min<uint8_t>(q.blade[k].alpha, 230);  // thin polycarbonate always lets some light through
    propBlade(q.blade[k], p.propD / 2, pitch, k ? -1 : 1, w);
  }
  q.hub.mat(painted(p.config, 3, propSold(p)), 215);
  if (w) {
    q.hub.lathe({}, {}, {{.0027, -.0009}, {.0030, 0}, {.0028, .0014}, {.0012, .0018}, {0, .0018}}, 14);
    q.hub.mat(kSteelC, 220, 230), q.hub.cyl({0, 0, .0016}, .0005, .0012, 8);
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
  w ? buildAir75(q, p) : p.propD < .1 ? buildToothpick3(q, p) : buildFreestyle5(q, p);
  if (gFine > .4) {
    const double r = p.radius * .75, up = p.radius * .45, D = p.frame.wheelbase / 2;
    SkyShade all({-r, -r, -up}, {r, r, up}, r / 72),
        arm({D - p.propD * .55, -p.propD * .55, -.02}, {D + p.propD * .55, p.propD * .55, .05}, p.propD / 80);
    all.add(q.body, {}, {});
    for (int i = 0; i < 4; i++) {
      const V3 m = p.motorPos[i] + p.com;
      all.add(q.arm[i == 1 || i == 2 ? 0 : 1], {}, Quat::axis({0, 0, 1}, std::atan2(m.y, m.x)));
    }
    arm.add(q.arm[0], {}, {}), arm.add(q.bell, {D, 0, q.bellZ}, {});
    all.bake(q.body), arm.bake(q.arm[0]), arm.bake(q.arm[1]);
  }
  for (auto* m : {&q.body, &q.arm[0], &q.arm[1], &q.bell, &q.blade[0], &q.blade[1], &q.hub}) m->upload();
}
}  // namespace fpv
