#include "trim.h"
#include <array>
#include <map>
#include <set>
namespace fpv {
namespace {
struct Skin {
  int mat;
  Color3 c;
};
Color3 times(Color3 c, double k) {
  auto m = [&](int v) { return uint8_t(clampv(v * k, 0., 255.)); };
  return {m(c.r), m(c.g), m(c.b)};
}
struct Maker {
  const World& w;
  const RealLayout& L;
  std::map<std::pair<int, int>, std::vector<RealVtx>> cells;  // 24 m each
  const Chart* chart = nullptr;                               // whose light the next pieces take
  uint32_t seed = 1, count = 0;
  double any() { return hash01(seed, ++count, 84); }
  bool solid(V3 p, double r = 1e-4) const {
    V3 n;
    double d;
    return w.contact(p, r, n, d);
  }
  bool air(V3 p, double r = 1e-4) const { return !solid(p, r) && p.z > w.ground(p.x, p.y) + r; }
  void quad(const V3 (&p)[4], V3 n, V3 along, Skin s, float v0, float v1, double dark = 1) {
    if (dot(cross(p[1] - p[0], p[2] - p[0]), n) < 0) return quad({p[3], p[2], p[1], p[0]}, n, along, s, v1, v0, dark);
    const Face& F = w.faces[chart->face];
    const Color3 c = times(s.c, dark);
    std::vector<RealVtx>& o = cells[{int(std::floor(p[0].x / 24)), int(std::floor(p[0].y / 24))}];
    const float slide = float(hash01(seed, 5, 61) * 7);
    RealVtx q[4]{};
    for (int k = 0; k < 4; k++) {
      RealVtx& x = q[k];
      const V3 f = p[k] - F.n * (dot(p[k], F.n) - F.d);
      const double a = clampv((dot(f, chart->U) - chart->u0) / std::max(chart->du, 1e-9), .5, chart->w - 3.5),
                   b = clampv((dot(f, chart->W) - chart->w0) / std::max(chart->dw, 1e-9), .5, chart->h - 3.5);
      for (int i = 0; i < 3; i++) x.p[i] = (float)p[k][i], x.n[i] = int8_t(std::lround(n[i] * 127)), x.t[i] = int8_t(std::lround(along[i] * 127));
      if (s.mat == rWood) {  // the grain follows the piece
        const V3 across = cross(n, along);
        for (int i = 0; i < 3; i++) x.t[i] = int8_t(std::lround(across[i] * 127));
        x.uv[0] = (k == 0 || k == 1 ? v0 : v1) + slide * 1.7f, x.uv[1] = slide - float(dot(p[k], along));
      } else
        x.uv[0] = float(dot(p[k], along)) + slide, x.uv[1] = (k == 0 || k == 1 ? v0 : v1) + slide * 1.7f;
      x.lm[0] = float((chart->x + 1.5 + a) / L.w), x.lm[1] = float((chart->y + 1.5 + b) / L.h);
      for (float& e : x.edge) e = 99;
      x.c[0] = c.r, x.c[1] = c.g, x.c[2] = c.b, x.c[3] = 255, x.m[0] = uint8_t(s.mat - rConcrete), x.m[1] = 255;
      const size_t ci = size_t(chart - L.charts.data());
      x.m[2] = uint8_t(ci), x.m[3] = uint8_t(ci >> 8);
    }
    for (int k : {0, 1, 2, 0, 2, 3}) o.push_back(q[k]);
  }
  // A profile drawn from A to B. a goes across (along the surface), n away from it; pts: {across, out}. Ends are closed when asked.
  void draw(V3 A, V3 B, V3 a, V3 n, const std::vector<std::pair<double, double>>& pts, Skin s, bool ends = true) {
    const V3 t = norm(B - A);
    double run = 0;
    V3 mid;
    for (auto& [x, y] : pts) mid += (a * x + n * y) * (1. / double(pts.size()));
    for (size_t i = 0; i + 1 < pts.size(); i++) {
      const V3 p = a * pts[i].first + n * pts[i].second, q = a * pts[i + 1].first + n * pts[i + 1].second;
      const double l = len(q - p);
      if (l < 1e-5) continue;
      V3 m = norm(cross(t, q - p));
      if (dot(m, (p + q) * .5 - mid) < 0) m = -m;
      quad({A + p, B + p, B + q, A + q}, m, t, s, (float)run, float(run + l), m.z < -.5 ? .55 : 1);
      run += l;
    }
    if (!ends) return;
    for (int e : {0, 1}) {
      const V3 O = e ? B : A, m = e ? t : -t;
      for (size_t i = 1; i + 1 < pts.size(); i += 2) {
        const auto& P = pts[0];
        const auto &Q = pts[i], &R = pts[i + 1], &S = pts[std::min(i + 2, pts.size() - 1)];
        auto at = [&](const std::pair<double, double>& x) { return O + a * x.first + n * x.second; };
        quad({at(P), at(Q), at(R), at(S)}, m, a, s, 0, .05f);
      }
    }
  }
  // Flat board on the surface: from the edge line inwards by wide, standing out by thick, front corners taken off.
  // rough: made by hand. Long ones are laid in pieces, each a few millimetres off, a little darker or lighter, and one is missing now and then.
  void board(V3 A, V3 B, V3 in, V3 n, double from, double wide, double thick, Skin s, bool rough = false) {
    if (rough) {
      const double l = len(B - A);
      const V3 t = (B - A) * (1 / std::max(l, 1e-6));
      auto r = [&] { return hash01(seed, ++count, 83); };
      for (double x = 0; x < l - .02;) {
        double e = x + .7 + .9 * r();
        if (e > l - .4) e = l;
        const double off = .009 * (r() - .5), out0 = .006 * r(), out1 = .006 * r(), w = wide * (.93 + .07 * r()), k = .9 + .2 * r(), gone = r();
        const double tilt = std::min(.008, .012 * (e - x)) * (r() - .5);
        if (l < 1.6 || gone > .035)
          board(A + t * (x + (x > 0 ? .003 : 0)) + n * out0 - in * std::min(0., -off - tilt), A + t * e + n * out1 - in * std::min(0., -off + tilt),
                in, n, from, w, thick, {s.mat, times(s.c, k)});
        x = e;
      }
      return;
    }
    const double c = std::min(.007, thick * .35), a = from + (from == 0 ? .002 : 0), b = from + wide, back = thick < .02 ? -.002 : -.09;  // reaches into the wall, whose edge may be chipped
    draw(A, B, in, n, {{a, back}, {a, thick - c}, {a + c, thick}, {b - c, thick}, {b, thick - c}, {b, back}}, s);
  }
  void tube(V3 A, V3 B, double r, Skin s, int k = 7) {
    const V3 t = norm(B - A), x = norm(cross(t, std::fabs(t.z) > .9 ? V3{1, 0, 0} : V3{0, 0, 1})), y = cross(t, x);
    for (int i = 0; i < k; i++) {
      const double a = 2 * kPi * i / k, b = 2 * kPi * (i + 1) / k, m = (a + b) / 2;
      const V3 p = (x * std::cos(a) + y * std::sin(a)) * r, q = (x * std::cos(b) + y * std::sin(b)) * r;
      quad({A + p, B + p, B + q, A + q}, x * std::cos(m) + y * std::sin(m), t, s, float(r * a), float(r * b));
    }
  }
};
bool isGlass(const World& w, uint32_t f) {
  const Face& F = w.faces[f];
  if (F.mat == rTiles && F.c.b > F.c.r + 6 && F.c.r < 90) return true;
  if (w.own.size() != w.faces.size() || F.mat != rSheet) return false;
  const Color3 c = w.own[f].c;
  return c.r > 70 && c.r < 106 && c.g > 104 && c.g < 148 && c.b > c.g + 8 && c.b < 170 && c.b > c.r + 40;
}
}  // namespace
Trim buildTrim(const World& w, const RealLayout& L) {
  Maker M{w, L, {}, nullptr, 1};
  Trim out;
  std::vector<int> chartOf(w.faces.size(), -1);
  for (size_t i = 0; i < L.charts.size(); i++) chartOf[L.charts[i].face] = (int)i;
  const V3 Z{0, 0, 1};
  const bool ruin = w.wear > .8, old = w.id.find("town") == 0;
  const bool works = w.id.find("site") == 0;  // a building site: glass in cabs and huts, heaps of soil, no finished houses
  const Skin iron{rSheet, {38, 40, 44}}, rust{rRust, {92, 60, 43}}, zinc{rSheet, {118, 124, 128}}, cable{rSheet, {30, 30, 32}},
      sealing{rSheet, {150, 152, 150}};
  std::set<std::array<int, 3>> done;  // ridges and pipes that two faces share
  auto once = [&](V3 p, int what, double cell = .25) {
    return done.insert({int(std::lround(p.x / cell)) * 4 + what, int(std::lround(p.y / cell)), int(std::lround(p.z / cell))}).second;
  };
  for (auto& c : L.charts) {
    const Face& F = w.faces[c.face];
    M.chart = &c;
    M.seed = uint32_t(std::lround(F.d * 50) * 7919 + std::lround(F.n.x * 20) * 131 + std::lround(F.n.y * 20) * 17 + F.mat);
    std::vector<V3> p;
    V3 mid;
    for (int k = 0; k < F.nv; k++) p.push_back(w.verts[F.v0 + k]), mid += p.back() * (1. / F.nv);
    double a0 = 1e9, a1 = -1e9, b0 = 1e9, b1 = -1e9;
    for (auto& q : p) a0 = std::min(a0, dot(q, c.U)), a1 = std::max(a1, dot(q, c.U)), b0 = std::min(b0, dot(q, c.W)), b1 = std::max(b1, dot(q, c.W));
    const double W = a1 - a0, H = b1 - b0;
    const bool upright = std::fabs(F.n.z) < .05;
    auto at = [&](double a, double b) { return F.n * F.d + c.U * a + c.W * b; };
    const bool outside = [&] {
      double d;
      V3 n;
      Color3 k;
      return !w.raycast(mid + F.n * .1, norm(F.n + V3{0, 0, F.n.z < .3 ? 1.6 : 1}), 40, d, n, k);
    }();
    // --- panes: a dark room behind glass, and bars in front
    if (upright && F.nv == 4 && isGlass(w, c.face) && W > .3 && H > .3 && W < 9) {
      const float s = float(hash01(uint32_t(std::lround(mid.x * 10) * 7919 + std::lround(mid.y * 10) * 31 + std::lround(mid.z * 10)), 3, 67));
      const float A[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
      const bool flip = dot(cross(c.U, c.W), F.n) < 0;
      for (int k = 0; k < 6; k++) {
        const float* q = A[flip ? 5 - k : k];
        GlassVtx x{};
        const V3 g = at(a0 + W * q[0], b0 + H * q[1]) + F.n * .004;
        for (int i = 0; i < 3; i++) x.p[i] = (float)g[i], x.n[i] = int8_t(std::lround(F.n[i] * 127)), x.t[i] = int8_t(std::lround(c.U[i] * 127));
        x.uv[0] = float(W * q[0]), x.uv[1] = float(H * q[1]), x.uv[2] = float(W), x.uv[3] = float(H), x.seed = works ? s * .25f : s,
        x.e[0] = outside ? 255 : 60;
        x.chart = int(&c - L.charts.data());
        out.glass.push_back(x);
      }
      static const Color3 paint[5] = {{214, 210, 196}, {206, 200, 184}, {96, 62, 42}, {70, 92, 78}, {188, 186, 180}};
      const Skin frame = works ? iron : Skin{rWood, old || !ruin ? paint[int(hash01(M.seed, 7, 67) * 4.99)] : Color3{120, 108, 92}};
      const V3 e[4] = {at(a0, b0), at(a1, b0), at(a1, b1), at(a0, b1)};
      for (int k = 0; k < 4; k++) {
        const V3 in = norm(mid - (e[k] + e[(k + 1) % 4]) * .5);
        if (M.air((e[k] + e[(k + 1) % 4]) * .5 + in * .03 + F.n * .012)) M.board(e[k], e[(k + 1) % 4], in, F.n, 0, .05, .024, frame);
      }
      const int nx = works ? 1 : std::max(1, (int)std::lround(W / .62)), nz = works || H < .9 ? 1 : std::max(2, (int)std::lround(H / .62));
      auto bar = [&](V3 A2, V3 B2, V3 a, double half) {  // not where a bar of the building itself is
        for (double t : {.2, .5, .8})
          if (!M.air(A2 + (B2 - A2) * t + F.n * .015)) return;
        M.board(A2, B2, a, F.n, -half, half * 2, .02, frame);
      };
      for (int i = 1; i < nx; i++) bar(at(a0 + W * i / nx, b0 + .05), at(a0 + W * i / nx, b1 - .05), c.U, i * 2 == nx ? .024 : .013);
      for (int i = 1; i < nz; i++) bar(at(a0 + .05, b0 + H * i / nz), at(a1 - .05, b0 + H * i / nz), c.W, .013);
      continue;
    }
    if (F.nv > 4 || W < .25 || H < .12) continue;
    const bool stone = F.mat == rConcrete || F.mat == rPlaster || F.mat == rOffice || F.mat == rBrick || F.mat == rRubble;
    const bool roof = F.n.z > .25 && F.n.z < .965 && (F.mat == rRoof || (F.mat == rRubble && !works) || F.mat == rSheet) && W * H > 1.2;
    if (upright && !stone && !(F.mat == rWood && W * H > 6)) continue;
    if (!upright && !roof) continue;
    const Skin own{F.mat, F.c};
    const double dark = hash01(M.seed, 1, 67);
    const Skin edge = ruin                     ? rust
                      : F.mat == rBrick || old ? Skin{rConcrete, times({196, 188, 168}, .85 + .2 * dark)}
                      : F.mat == rWood         ? Skin{rWood, times(F.c, .7)}
                                               : Skin{rConcrete, times(F.c, F.mat == rRubble ? 1.15 : .86)};
    const V3 inner = mid;
    const int ne = (int)p.size();
    std::vector<char> real_(size_t(ne), 0);
    for (int k = 0; k < ne; k++) {
      const V3 A = p[size_t(k)], B = p[size_t((k + 1) % ne)], e = B - A;
      const double l = len(e);
      if (l < .2) continue;
      V3 o = norm(cross(e, F.n));
      if (dot(o, A - inner) < 0) o = -o;
      const V3 t = e * (1 / l);
      int free_ = 0;
      for (double q : {.12, .5, .88}) free_ += M.air(A + e * q + o * .02 - F.n * .02) && M.air(A + e * q - o * .03 + F.n * .03);
      const V3 m = (A + B) * .5;
      if (roof) {
        const bool level = std::fabs(t.z) < .03;
        const V3 down = norm(F.n * F.n.z - Z);
        if (level && o.z > .1) {  // the ridge, or the top of a lean-to
          if (!M.air(m + Z * .06) || !M.air(m + Z * .06 + V3{o.x, o.y, 0} * .12) || F.mat == rSheet || !once(m, 0)) continue;
          const V3 a = norm(cross(t, Z));
          const int n = std::max(1, (int)std::lround(l / .36));
          for (int i = 0; i < n; i++) {
            const double u1 = hash01(M.seed, uint32_t(i), 78), u2 = hash01(M.seed, uint32_t(i), 79);
            if (u1 < .02 && i) continue;  // blown off
            const V3 wry = a * (.018 * (u2 - .5)) + Z * (.008 * u1), q0 = A + t * (l * i / n) + wry, q1 = A + t * (l * (i + 1.12) / n) - wry * .5;
            const double r = .085 + .006 * hash01(M.seed, uint32_t(i), 68);
            std::vector<std::pair<double, double>> arc;
            for (int j = 0; j <= 6; j++) arc.push_back({r * std::cos(kPi * j / 6), r * .8 * std::sin(kPi * j / 6) - .02});
            M.draw(q0, i + 1 < n ? q1 : B, a, Z, arc, {F.mat, times(F.c, .86 + .22 * hash01(M.seed, uint32_t(i), 69))});
          }
        } else if (level && o.z < -.1 && free_ >= 2) {  // the eaves
          if (F.mat == rRoof) {
            const int n = (int)std::lround(l / .21);
            for (int i = 0; i < n; i++) {
              const double u1 = hash01(M.seed, uint32_t(i), 80), u2 = hash01(M.seed, uint32_t(i), 81);
              if (u1 < .025) continue;
              const V3 q = A + t * (l * (i + .5) / n + .012 * (u2 - .5)) + F.n * (.004 + .008 * u2) + down * (.02 * (u1 - .5));
              std::vector<std::pair<double, double>> arc;
              for (int j = 0; j <= 4; j++) arc.push_back({.075 * std::cos(kPi * j / 4), .045 * std::sin(kPi * j / 4)});
              M.draw(q - down * .30, q + down * .035 + t * (.016 * (u1 - .5)), t, F.n, arc,
                     {F.mat, times(F.c, .84 + .28 * hash01(M.seed, uint32_t(i), 70))});
            }
          }
          if (outside && !works && l > 1.5) {  // half-round gutter close under the edge
            const V3 h = norm(V3{o.x, o.y, 0}), g = m + h * .05 - Z * .11;
            if (M.air(g, .03) && M.air(m + e * .4 + h * .05 - Z * .11, .03) && M.air(m - e * .4 + h * .05 - Z * .11, .03)) {
              std::vector<std::pair<double, double>> arc;
              for (int j = 0; j <= 6; j++) arc.push_back({.05 * std::cos(kPi * j / 6), -.055 * std::sin(kPi * j / 6)});
              M.draw(A + h * .05 - Z * .07, B + h * .05 - Z * .07, h, Z, arc, ruin ? rust : zinc);
              M.tube(A + h * .1 - Z * .07, B + h * .1 - Z * .07, .008, ruin ? rust : zinc, 5);
            }
          }
        } else if (!level && free_ >= 2 && l > .6) {  // the slanting edge: a board that covers the thickness of the roof
          const V3 s = norm(cross(t, F.n)), u = dot(s, o) > 0 ? s : -s;
          M.draw(A, B, u, F.n, {{-.09, 0}, {-.09, .028}, {.022, .028}, {.022, -.13}, {-.002, -.13}},
                 F.mat == rSheet ? zinc
                 : old           ? Skin{F.mat, times(F.c, .9)}
                                 : Skin{rWood, {92, 74, 58}});
        }
        continue;
      }
      if (free_ < 2) continue;
      real_[size_t(k)] = 1;
      // Does the wall go on beyond the gap? Then this is the edge of an opening.
      double gap = 0;
      for (double x = .3; x < 4.2 && !gap; x += .25)
        if (M.solid(m + o * x - F.n * .04) && !M.solid(m + o * x + F.n * .02)) gap = x;
      const bool top = o.z > .9, low = o.z < -.9, side = std::fabs(t.z) > .9;
      double room = 0;  // how far the face reaches back from this edge, at its narrower end
      for (double x = .02; x < .45 && M.solid(A + t * .05 - o * x - F.n * .02) && M.solid(B - t * .05 - o * x - F.n * .02); x += .02) room = x;
      const double left = M.solid(A - t * .1 - o * .05 - F.n * .03) && M.air(A - t * .1 - o * .05 + F.n * .03) ? .1 : 0,
                   right = M.solid(B + t * .1 - o * .05 - F.n * .03) && M.air(B + t * .1 - o * .05 + F.n * .03) ? .1 : 0;
      if (room < .05) continue;
      if (l < .45 || H < .3) continue;
      if (ruin) {  // bare concrete: steel angles that protected the edges are still there now and then
        if ((gap || low) && F.mat != rBrick && hash01(M.seed, uint32_t(k) + uint32_t(std::lround(m.x * 7 + m.y * 13)), 71) < .5 && l < 4)
          M.board(A, B, -o, F.n, 0, std::min(.05, room), .008, rust, true);
        continue;
      }
      if (top && !gap) {  // coping
        if (l > .6 && F.mat != rWood) M.board(A, B, -o, F.n, 0, std::min(.10, room), .035, edge, true);
      } else if (top) {  // sill: it stands out a little more and is wider than the opening
        if (l < 4.5)
          M.draw(A + F.n * (.006 * M.any()), B + F.n * (.006 * M.any()), o, F.n, {{-.07, 0}, {-.07, .04}, {-.012, .05}, {0, .048}, {0, 0}}, edge);
      } else if (low && m.z > w.ground(m.x, m.y) + .4)
        M.board(A - t * left, B + t * right, -o, F.n, 0, std::min(.13, room), .026, edge, true);  // lintel
      else if ((side && gap) || (!side && !low))
        M.board(A, B, -o, F.n, 0, std::min(side ? .09 : .14, room), .022, edge, true);
      else if (std::fabs(t.z) > .9995 && F.mat != rWood && (F.mat != rConcrete || old) && !gap && outside && H > .5 &&
               hash01(uint32_t(std::lround(m.x)) * 31u + uint32_t(std::lround(m.y)), 2, 72) < .55) {  // quoins on the corner
        const double z0 = std::min(A.z, B.z), z1 = std::max(A.z, B.z);
        const int turn = std::fabs(F.n.x) > .7;
        for (int i = (int)std::ceil(z0 / .3); (i + 1) * .3 <= z1 + .001; i++) {
          const V3 q = A.z < B.z ? A : B, a = q + Z * (i * .3 + .006 - z0), b = q + Z * ((i + 1) * .3 - .006 - z0);
          const double wide = std::min((i + turn) % 2 ? .40 : .24, room);
          const double q1 = hash01(M.seed, uint32_t(i), 76), q2 = hash01(M.seed, uint32_t(i), 77);
          if (q1 < .03) continue;
          M.board(a - o * (.008 * q1) + Z * (.004 * q2), b - o * (.008 * q2) - Z * (.005 * q1), -o, F.n, -.016, wide - .05 * q2, .013 + .010 * q1,
                  {edge.mat, times(edge.c, .84 + .28 * hash01(M.seed, uint32_t(i), 73))});
        }
      }
    }
    if (!upright || F.mat == rWood) {
      if (roof && F.mat == rSheet && F.nv == 4 && H > .8) {  // raised seams
        const int n = (int)std::lround(W / .55);
        for (int i = 1; i < n; i++) {
          const double a = a0 + W * i / n;
          if (M.solid(at(a, b0 + .06) - F.n * .02) && M.solid(at(a, b1 - .06) - F.n * .02) && M.air(at(a, (b0 + b1) / 2) + F.n * .03) &&
              M.air(at(a, b0 + .1) + F.n * .03))
            M.draw(at(a, b0 + .02), at(a, b1 - .02), c.U, F.n, {{-.012, 0}, {-.008, .026}, {.008, .026}, {.012, 0}}, {F.mat, times(F.c, .95)});
        }
      }
      continue;
    }
    // --- along the wall: whatever runs from one end of the face to the other needs the wall behind it and air in front
    auto runs = [&](double z, double reach, auto f) {  // calls f for every free stretch at this height
      const int n = std::max(2, (int)std::ceil(W / .25));
      int from = -1;
      for (int i = 0; i <= n; i++) {
        const V3 q = at(a0 + W * clampv((i + .5) / n, 0., 1.), z);
        const bool ok = i < n && M.air(q + F.n * reach, reach * .9) && M.solid(q - F.n * .02);
        if (ok && from < 0) from = i;
        if (!ok && from >= 0) {
          if ((i - from) * W / n > .4) f(at(a0 + W * from / n, z), at(a0 + W * i / n, z));
          from = -1;
        }
      }
    };
    const bool grounded = !M.air(at((a0 + a1) / 2, b0 - .05) + F.n * .03);
    if (!ruin && grounded && H > .5) {
      if (outside && w.ground(mid.x, mid.y) + .2 < b1) {
        if (hash01(M.seed, 4, 67) < .75) {
          const double g = std::max(b0, w.ground(mid.x, mid.y));
          runs(g + .16, .03, [&](V3 A, V3 B) {
            M.board(A - Z * (g + .16 - b0), B - Z * (g + .16 - b0), Z, F.n, 0, std::min(g - b0 + .38, H), .03, {edge.mat, times(edge.c, .8)}, true);
          });
        }
      } else if (!outside && (F.mat == rPlaster || F.mat == rOffice))
        runs(b0 + .05, .015, [&](V3 A, V3 B) { M.board(A - Z * .05, B - Z * .05, Z, F.n, 0, .10, .014, {rWood, {128, 104, 80}}); });
    }
    if (H > .55 && W > 3 && hash01(M.seed, uint32_t(std::lround(b1 * 3)), 74) < (ruin ? .55 : outside ? .35 : .15)) {  // cables on clips
      const double z = b1 - (ruin ? .22 : .16);
      const int many = 1 + int(hash01(M.seed, 9, 67) * 2.6);
      runs(z, .05, [&](V3 A, V3 B) {
        const double l = len(B - A);
        if (l < 2) return;
        const V3 t = (B - A) * (1 / l);
        const int n = std::max(1, (int)std::lround(l / .8));
        for (int q = 0; q < many; q++) {
          const double r = q ? .008 : .012, d = r + .012;
          V3 last = A + F.n * d - Z * (q * .035);
          for (int i = 1; i <= n * 3; i++) {  // it sags a little between the clips
            const double s = double(i) / (n * 3),
                         sag = .012 * std::sin(kPi * std::fmod(s * n, 1.)) * (1 + hash01(M.seed, uint32_t(i / 3 + q * 50), 75));
            const V3 x = A + t * (l * s) + F.n * d - Z * (q * .035 + sag);
            M.tube(last, x, r, q ? Skin{rSheet, {64, 60, 56}} : cable, 5), last = x;
          }
        }
        for (int i = 0; i <= n; i++) {
          const V3 x = A + t * clampv(l * (i + .12 * (M.any() - .5)) / n, .02, l - .02);
          if (M.any() < .06) continue;
          M.board(x - Z * (many * .035 - .01), x + Z * .022, t, F.n, -.011, .022, .028, ruin ? rust : sealing);
        }
      });
    }
    // Rain pipe down a corner of the house, from the highest face of a wall.
    if (outside && b1 - w.ground(mid.x, mid.y) > 3 && W > 2.5 && F.mat != rRubble && (ruin || F.mat != rConcrete))
      for (int s : {0, 1}) {
        const double a = s ? a1 - .22 : a0 + .22;
        const V3 q = at(a, b1);
        if (M.solid(q + Z * .5 - F.n * .05) || !once({q.x, q.y, 0}, 1, 3.0) || hash01(M.seed, 11 + uint32_t(s), 67) < .35) continue;
        double z = b1 - .1;
        const double g = std::max(w.ground(q.x, q.y), -50.) + .12;
        while (z > g && M.solid(at(a, z) - F.n * .03) && M.air(at(a, z) + F.n * .052, .04)) z -= .2;
        if (z > g + .3 || b1 - z < 2.5) continue;
        const V3 x = F.n * .045;
        M.tube(at(a, b1 - .1) + x, at(a, g + .1) + x, .035, ruin ? rust : zinc, 9);
        for (double k = g + .4; k < b1 - .2; k += 1.6) M.tube(at(a, k) + x, at(a, k + .035) + x, .041, iron, 9);
      }
  }
  for (auto& [k, v] : M.cells) {
    TrimChunk c;
    c.first = (int)out.v.size(), c.n = (int)v.size();
    for (auto& x : v)
      for (int i = 0; i < 3; i++) c.lo[i] = std::min(c.lo[i], (double)x.p[i]), c.hi[i] = std::max(c.hi[i], (double)x.p[i]);
    out.v.insert(out.v.end(), v.begin(), v.end());
    out.chunks.push_back(c);
  }
  return out;
}
}  // namespace fpv
