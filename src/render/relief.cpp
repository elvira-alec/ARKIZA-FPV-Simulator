#include "relief.h"
#include <map>
#include <thread>
namespace fpv {
namespace {
struct Stuff {
  int mat;
  Color3 c;
};
Color3 times(Color3 c, double k) {
  auto m = [&](int v) { return uint8_t(clampv(v * k, 0., 255.)); };
  return {m(c.r), m(c.g), m(c.b)};
}
struct Bag {
  std::vector<RealVtx> fine, plain;
};
constexpr double kStep = .08;  // along an edge
struct Weather {
  const World& w;
  const RealLayout& L;
  const int detail;
  const double wear;
  const bool ruin, old, castle;
  Weather(const World& x, const RealLayout& l, int d)
      : w(x), L(l), detail(d), wear(clampv(x.wear, 0., 1.)), ruin(x.wear > .8), old(x.id.find("town") == 0 || x.id.find("park") == 0 || x.id.find("race") == 0), castle(x.rocky) {}
  bool solid(V3 p) const {
    V3 n;
    double d;
    return w.contact(p, 1e-4, n, d);
  }
  bool air(V3 p) const { return !solid(p) && p.z > w.ground(p.x, p.y); }
  static uint32_t key(double x) { return uint32_t(int64_t(std::floor(x + .137))); }

  // ---- edges. Both faces of an edge work out the same line of breakage, each draws its half of it.
  struct Edge {
    V3 t, n, o, foot;
    uint32_t seed = 0;
    int mat = 0;
    bool on = false;
  };
  double raw(const Edge& e, int i) const {  // how much is gone at a point of the edge, in metres
    const double s = i * kStep;
    const bool stone = e.mat == rRubble, brick = e.mat == rBrick;
    if (e.mat == rWood) return .002 + .010 * std::pow(hash01(e.seed, uint32_t(i), 80), 5) * (.3 + wear);
    double d = .003 + (.004 + .010 * wear) * softNoise(s * 2.3, e.seed % 997, 81);
    if (stone || brick) {  // course by course
      const double h = stone ? .27 : .24, q = std::floor(s / h);
      const double r = hash01(e.seed, uint32_t(int(q)), 83);
      d += (stone ? castle ? .075 : .030 : .022 * (.35 + .65 * wear)) * r * r;
      if (std::fabs(s / h - q - .5) > .36) d += stone ? .014 : .005;
    }
    const double size[2] = {.42, 1.7}, many[2] = {.16 + .30 * wear, .10 + .32 * wear}, most[2] = {.045, .115};
    for (int k = 0; k < 2; k++) {  // small chips, and now and then a large piece
      const int c0 = (int)std::floor(s / size[k]);
      for (int c = c0 - 1; c <= c0 + 1; c++) {
        const uint32_t u = uint32_t(c);
        if (hash01(e.seed, u, 84 + k * 8) > many[k]) continue;
        const double at = (c + hash01(e.seed, u, 85 + k * 8)) * size[k], r = hash01(e.seed, u, 86 + k * 8);
        const double half = size[k] * (.14 + .36 * r), x = std::fabs(s - at) / half;
        if (x < 1) d = std::max(d, most[k] * (.25 + .75 * r * hash01(e.seed, u, 87 + k * 8)) * (.35 + .65 * wear) * (1 - x * x) * (.6 + .7 * hash01(e.seed, uint32_t(i), 88)));
      }
    }
    return d;
  }
  bool exposed(const Edge& e, V3 P) const {
    return solid(P - (e.o + e.n) * .015) && air(P + e.o * .02 - e.n * .02) && air(P - e.o * .02 + e.n * .02) && air(P + (e.o + e.n) * .015);
  }
  double gone(const Edge& e, int i) const {
    const V3 P = e.foot + e.t * (i * kStep);
    if (!exposed(e, P)) return -1;
    double d = raw(e, i);
    if (detail && d < .022) d = 0;
    if (d > .016) {  // thin things do not lose more than they have
      double room = .016;
      for (double x : {.03, .055, .09, .13}) {
        if (!solid(P - e.o * (x * 2.6) - e.n * .012) || !solid(P - e.n * (x * 2.6) - e.o * .012)) break;
        room = x;
      }
      d = std::min(d, room);
    }
    return d;
  }
  Edge edgeOf(const RealSkin& s, V3 A, V3 B) const {
    Edge e;
    const V3 d = B - A;
    if (len(d) < .12) return e;
    e.t = norm(d), e.n = s.F.n, e.mat = s.F.mat;
    const double big = std::max(std::fabs(e.t.x), std::max(std::fabs(e.t.y), std::fabs(e.t.z))) - 1e-4;
    const double lead = std::fabs(e.t.z) > big ? e.t.z : std::fabs(e.t.x) > big ? e.t.x : e.t.y;
    if (lead < 0) e.t = -e.t;
    e.o = norm(cross(d, e.n));
    if (dot(e.o, A - s.mid) < 0) e.o = -e.o;
    e.foot = A - e.t * dot(A, e.t);
    e.seed = key(e.foot.x * 25) * 7919u + key(e.foot.y * 25) * 104729u + key(e.foot.z * 25) * 1299709u;
    for (double q : {.5, .15, .85}) {  // the face around the corner must stand at a right angle
      const V3 P = A + d * q;
      double r;
      V3 n2;
      Color3 k;
      if (!air(P + e.o * .1 - e.n * .02) || !w.raycast(P + e.o * .1 - e.n * .02, -e.o, .3, r, n2, k)) continue;
      if (std::fabs(r - .1) < .004 && dot(n2, e.o) > .995) {
        e.on = true;
        break;
      }
    }
    return e;
  }
  Stuff broken(const Face& F, double d) const {
    switch (F.mat) {
      case rConcrete: case rFloor: return {rConcrete, times(F.c, 1.18)};
      case rPlaster: case rOffice: return d > .02 ? (ruin ? Stuff{rConcrete, {134, 104, 88}} : Stuff{rRubble, {150, 136, 116}}) : Stuff{rConcrete, {176, 168, 152}};
      case rBrick: return {rConcrete, times(F.c, 1.05)};
      case rRubble: return {rConcrete, times(F.c, 1.02)};
      default: return {F.mat, times(F.c, 1.05)};
    }
  }
  static RealVtx dress(const RealSkin& s, V3 p, V3 n, V3 t, Stuff m, double u, double v) {
    const V3 on = p - s.F.n * (dot(p, s.F.n) - s.F.d);
    RealVtx x = s.at(on);
    for (int i = 0; i < 3; i++)
      x.p[i] = (float)p[i], x.n[i] = int8_t(std::lround(n[i] * 127)), x.t[i] = int8_t(std::lround(t[i] * 127));
    const Chart& c = s.c;  // light only from its own place on the picture
    x.lm[0] = clampv(x.lm[0], float((c.x + 1.0) / s.L.w), float((c.x + c.w - 1.0) / s.L.w));
    x.lm[1] = clampv(x.lm[1], float((c.y + 1.0) / s.L.h), float((c.y + c.h - 1.0) / s.L.h));
    for (float& e : x.edge) e = 99;
    x.uv[0] = (float)u, x.uv[1] = (float)v;
    x.c[0] = m.c.r, x.c[1] = m.c.g, x.c[2] = m.c.b, x.m[0] = uint8_t(m.mat - rConcrete), x.m[1] = 255;
    return x;
  }
  static void tri(std::vector<RealVtx>& o, const RealSkin& s, V3 a, V3 b, V3 c, V3 like, Stuff m) {
    V3 n = cross(b - a, c - a);
    const double l = len(n);
    if (l < 1e-7) return;
    n = n * (1 / l);
    if (dot(n, like) < 0) std::swap(b, c), n = -n;
    const V3 t = norm(std::fabs(n.z) < .95 ? cross({0, 0, 1}, n) : cross(cross(n, {1, 0, 0}), n)), q = cross(n, t);
    for (V3 p : {a, b, c}) o.push_back(dress(s, p, n, t, m, dot(p, t) + 3.7, dot(p, q) + 1.3));
  }
  void face(const RealSkin& s, Bag& bag) const {
    const Face& F = s.F;
    std::vector<V3> P;
    for (int k = 0; k < F.nv; k++) P.push_back(w.verts[F.v0 + k]);
    for (int k = 1; k + 1 < F.nv; k++) {
      V3 A = P[0], B = P[size_t(k)], C = P[size_t(k) + 1];
      if (dot(cross(B - A, C - A), F.n) < 0) std::swap(B, C);
      for (V3 p : {A, B, C}) bag.plain.push_back(s.at(p));
    }
    const int n = F.nv;
    std::vector<Edge> E(static_cast<size_t>(n));
    std::vector<std::vector<std::pair<double, double>>> D(static_cast<size_t>(n));  // along the side from its start: place, loss
    bool any = false;
    const bool brittle = F.mat != rSheet && F.mat != rRust && F.mat != rTiles && F.mat != rRoof;
    if (n >= 3 && n <= 4 && brittle)
      for (int k = 0; k < n; k++) {
        const V3 A = P[size_t(k)], B = P[size_t((k + 1) % n)];
        if (s.off[k] > 98) continue;
        Edge& e = E[size_t(k)] = edgeOf(s, A, B);
        if (!e.on) continue;
        const double s0 = dot(A, e.t), s1 = dot(B, e.t), lo = std::min(s0, s1), hi = std::max(s0, s1);
        const int i0 = (int)std::floor(lo / kStep) - 1, i1 = (int)std::ceil(hi / kStep) + 1;
        std::vector<double> g;
        for (int i = i0; i <= i1; i++) g.push_back(gone(e, i));
        for (size_t i = 0; i < g.size(); i++)  // it runs out to nothing where the edge ends
          if (g[i] > 0 && ((i && g[i - 1] < 0) || (i + 1 < g.size() && g[i + 1] < 0))) g[i] = std::min(g[i], .006);
        auto end = [&](double q) {
          const int i = (int)std::floor(q / kStep) - i0;
          const double a = g[size_t(i)], b = g[size_t(i) + 1], f = q / kStep - std::floor(q / kStep);
          return a < 0 || b < 0 ? 0. : a + (b - a) * f;
        };
        auto& d = D[size_t(k)];
        d.push_back({lo, end(lo)});
        double most = d[0].second;
        for (int i = i0 + 1; i < i1; i++) {
          const double q = i * kStep;
          if (q <= lo + .004 || q >= hi - .004) continue;
          const double a = std::max(0., g[size_t(i - i0 - 1)]), b = std::max(0., g[size_t(i - i0)]), c = std::max(0., g[size_t(i - i0 + 1)]);
          if (i % 16 && std::fabs(a + c - 2 * b) < (detail ? .014 : .0075)) continue;
          d.push_back({q, b}), most = std::max(most, b);
        }
        d.push_back({hi, end(hi)}), most = std::max(most, d.back().second);
        if (most < .001) {
          e.on = false;
          continue;
        }
        any = true;
        for (auto& x : d) x.first = std::fabs(x.first - s0);
        if (s1 < s0) std::reverse(d.begin(), d.end());
      }
    if (!any) {
      bag.fine.insert(bag.fine.end(), bag.plain.end() - (n - 2) * 3, bag.plain.end());
      return;
    }
    double inset = .16;
    for (int k = 0; k < n; k++) {  // width across every side
      const V3 A = P[size_t(k)], o = norm(cross(P[size_t((k + 1) % n)] - A, F.n));
      double far_ = 0;
      for (auto& q : P) far_ = std::max(far_, std::fabs(dot(q - A, o)));
      inset = std::min(inset, far_ * .34);
    }
    auto out = [&](int k) {
      V3 o = norm(cross(P[size_t((k + 1) % n)] - P[size_t(k)], F.n));
      return dot(o, P[size_t(k)] - s.mid) < 0 ? -o : o;
    };
    auto corner = [&](int k, double before, double after) {  // vertex k moved inwards from the sides that meet there
      const V3 a = out((k + n - 1) % n), b = out(k);
      const double c = dot(a, b), m = 1 / std::max(1 - c * c, .05);
      return P[size_t(k)] - a * ((before - c * after) * m) - b * ((after - c * before) * m);
    };
    auto loss = [&](int k, bool last) { return E[size_t(k)].on ? std::min(last ? D[size_t(k)].back().second : D[size_t(k)][0].second, inset * .92) : 0.; };
    std::vector<V3> I, C;
    for (int k = 0; k < n; k++) {
      const int b = (k + n - 1) % n;
      I.push_back(corner(k, E[size_t(b)].on ? inset : 0, E[size_t(k)].on ? inset : 0));
      C.push_back(corner(k, loss(b, true), loss(k, false)));
    }
    auto T = [&](V3 a, V3 b, V3 c) {
      const V3 x = cross(b - a, c - a);
      if (dot(x, x) < 1e-14) return;
      if (dot(x, F.n) < 0) std::swap(b, c);
      for (V3 p : {a, b, c}) bag.fine.push_back(s.at(p));
    };
    for (int k = 1; k + 1 < n; k++) T(I[0], I[size_t(k)], I[size_t(k) + 1]);
    for (int k = 0; k < n; k++) {
      const size_t K = size_t(k), J = size_t((k + 1) % n);
      const Edge& e = E[K];
      if (!e.on) {
        T(C[K], C[J], I[J]), T(C[K], I[J], I[K]);
        continue;
      }
      const V3 A = P[K], t = norm(P[J] - A);
      auto& d = D[K];
      std::vector<V3> line;
      for (size_t i = 0; i < d.size(); i++)
        line.push_back(i == 0 ? C[K] : i + 1 == d.size() ? C[J] : A + t * d[i].first - e.o * std::min(d[i].second, inset * .92));
      const size_t half = line.size() / 2;
      for (size_t i = 0; i + 1 < line.size(); i++) T(line[i], line[i + 1], i < half ? I[K] : I[J]);
      T(line[half], I[J], I[K]);
      for (size_t i = 0; i + 1 < line.size(); i++) {  // the broken surface, as far as the middle of the corner
        const double a = std::min(d[i].second, inset * .92), b = std::min(d[i + 1].second, inset * .92);
        if (a < .0008 && b < .0008) continue;
        const V3 q = e.o + e.n, x = A + t * d[i].first - q * (a * .60), y = A + t * d[i + 1].first - q * (b * .60);
        const Stuff m = broken(F, std::max(a, b));
        tri(bag.fine, s, line[i], line[i + 1], y, q, m), tri(bag.fine, s, line[i], y, x, q, m);
      }
    }
  }

  // ---- surfaces
  void box(std::vector<RealVtx>& o, const RealSkin& s, V3 c, V3 x, V3 y, V3 z, Stuff m, uint32_t seed, double rough, bool bottom) const {
    V3 v[8];
    for (int i = 0; i < 8; i++) {
      auto j = [&](int q) { return 1 - rough * hash01(seed, uint32_t(i * 3 + q), 90); };
      v[i] = c + x * ((i & 1 ? 1 : -1) * j(0)) + y * ((i & 2 ? 1 : -1) * j(1)) + z * ((i & 4 ? 1 : -1) * j(2));
    }
    static const int f[6][4] = {{4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}, {0, 1, 3, 2}};
    for (int i = 0; i < (bottom ? 6 : 5); i++) {
      const V3 k = (v[f[i][0]] + v[f[i][1]] + v[f[i][2]] + v[f[i][3]]) * .25 - c;
      tri(o, s, v[f[i][0]], v[f[i][1]], v[f[i][2]], k, m), tri(o, s, v[f[i][0]], v[f[i][2]], v[f[i][3]], k, m);
    }
  }
  struct Field {  // the free part of an upright face
    double a0, a1, b0, b1;
  };
  bool open(const RealSkin& s, V3 p) const { return solid(p - s.F.n * .02) && air(p + s.F.n * .03); }
  // A ragged outline on the face that stays on it; false when something is in the way.
  bool blot(const RealSkin& s, const Field& f, double a, double b, double ra, double rb, uint32_t seed, int n, double jag, std::vector<V3>& o) const {
    o.clear();
    for (int i = 0; i < n; i++) {
      const double t = 2 * kPi * i / n;
      const double k = .72 + .5 * softNoise(std::cos(t) * 1.6 + 9, std::sin(t) * 1.6 + 9, seed % 9973) + jag * (hash01(seed, uint32_t(i), 91) - .5);
      const V3 p = s.F.n * s.F.d + s.c.U * clampv(a + std::cos(t) * ra * k, f.a0, f.a1) + s.c.W * clampv(b + std::sin(t) * rb * k, f.b0, f.b1);
      if (!open(s, p)) return false;
      o.push_back(p);
    }
    return open(s, s.F.n * s.F.d + s.c.U * a + s.c.W * b);
  }
  void hole(const RealSkin& s, Bag& bag, const std::vector<V3>& o, V3 mid, uint32_t seed, bool bricks) const {  // plaster has come off
    const V3 N = s.F.n;
    const size_t n = o.size();
    const double lip = .013 + .008 * hash01(seed, 1, 92);
    const Stuff bed = ruin ? Stuff{rConcrete, {128, 116, 102}} : Stuff{rRubble, {146, 132, 112}}, cut{rConcrete, {182, 174, 158}};
    std::vector<V3> outer, inner;
    for (size_t i = 0; i < n; i++) {
      const V3 r = norm(o[i] - mid);
      const double l = lip * (.55 + .8 * hash01(seed, uint32_t(i), 93));
      outer.push_back(o[i] + r * .13), inner.push_back(o[i] + N * l);
      if (!open(s, outer.back())) outer.back() = o[i] + r * .004;
    }
    for (size_t i = 0; i < n; i++) {
      const size_t j = (i + 1) % n;
      auto own = [&](V3 a, V3 b, V3 c) {  // the plaster around it stands off the wall and keeps its paint
        V3 x = norm(cross(b - a, c - a));
        if (dot(x, N) < 0) std::swap(b, c), x = -x;
        for (V3 p : {a, b, c}) {
          RealVtx q = s.at(p);
          for (int k = 0; k < 3; k++) q.n[k] = int8_t(std::lround(x[k] * 127));
          bag.fine.push_back(q);
        }
      };
      own(outer[i], outer[j], inner[j]), own(outer[i], inner[j], inner[i]);
      const V3 bi = o[i] + N * .002, bj = o[j] + N * .002, in = norm(mid - o[i]);
      tri(bag.fine, s, inner[i], inner[j], bj, in, cut), tri(bag.fine, s, inner[i], bj, bi, in, cut);
      tri(bag.fine, s, bi, bj, mid + N * .002, N, bed);
    }
    if (!bricks) return;
    auto inside = [&](double a, double b) {
      bool in = false;
      for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const double ax = dot(o[i], s.c.U), ay = dot(o[i], s.c.W), bx = dot(o[j], s.c.U), by = dot(o[j], s.c.W);
        if ((ay > b) != (by > b) && a < (bx - ax) * (b - ay) / (by - ay) + ax) in = !in;
      }
      return in;
    };
    double a0 = 1e9, a1 = -1e9, b0 = 1e9, b1 = -1e9;
    for (auto& p : o) a0 = std::min(a0, dot(p, s.c.U)), a1 = std::max(a1, dot(p, s.c.U)), b0 = std::min(b0, dot(p, s.c.W)), b1 = std::max(b1, dot(p, s.c.W));
    const double bw = ruin ? .25 : .34, bh = ruin ? .077 : .19;  // bricks there, field stones here
    for (int j = (int)std::floor(b0 / bh); j * bh < b1; j++)
      for (int i = (int)std::floor(a0 / bw) - 1; i * bw < a1; i++) {
        const uint32_t h = seed + uint32_t(i * 733 + j * 9176);
        const double a = (i + .5 + (j & 1 ? .5 : 0)) * bw, b = (j + .5) * bh, hw = bw * (ruin ? .475 : .40 + .08 * hash01(h, 4, 94)), hh = bh * (ruin ? .42 : .38 + .09 * hash01(h, 5, 94));
        if (hash01(h, 1, 94) < .07) continue;
        if (!inside(a - hw, b - hh) || !inside(a + hw, b + hh) || !inside(a - hw, b + hh) || !inside(a + hw, b - hh)) continue;
        const double top = .005 + .010 * hash01(h, 2, 94);
        static const Color3 clay[4] = {{134, 92, 74}, {118, 80, 66}, {146, 106, 84}, {108, 80, 68}}, rock[4] = {{150, 134, 110}, {132, 122, 106}, {164, 146, 116}, {120, 108, 94}};
        box(bag.fine, s, N * (s.F.d - .02 + top * .5) + s.c.U * a + s.c.W * b, s.c.U * hw, s.c.W * hh, N * (.02 + top * .5),
            {rConcrete, (ruin ? clay : rock)[int(hash01(h, 3, 94) * 3.99)]}, h, ruin ? .06 : .22, false);
      }
  }
  void surface(const RealSkin& s, Bag& bag) const {
    const Face& F = s.F;
    if (std::fabs(F.n.z) > .05 || F.nv != 4) return;
    double a0 = 1e9, a1 = -1e9, b0 = 1e9, b1 = -1e9;
    for (int k = 0; k < 4; k++) {
      const V3 p = w.verts[F.v0 + k];
      a0 = std::min(a0, dot(p, s.c.U)), a1 = std::max(a1, dot(p, s.c.U)), b0 = std::min(b0, dot(p, s.c.W)), b1 = std::max(b1, dot(p, s.c.W));
    }
    const double W = a1 - a0, H = b1 - b0;
    const uint32_t seed = key(s.mid.x * 9) * 7919u + key(s.mid.y * 9) * 104729u + key(s.mid.z * 9) * 1299709u + uint32_t(F.n.x * 2 + 5) * 31u + uint32_t(F.n.y * 2 + 5) * 17u;
    auto at = [&](double a, double b) { return F.n * F.d + s.c.U * a + s.c.W * b; };
    const Field f{a0 + .02, a1 - .02, b0 + .02, b1 - .02};
    std::vector<V3> o;
    if (W > .8 && H > .5) {
      const bool plaster = F.mat == rPlaster || F.mat == rOffice, brick = F.mat == rBrick, stone = F.mat == rRubble;
      const double per = plaster ? .030 + .075 * wear : 0;
      const double want = std::min(W * H * per, 60.);
      for (int i = 0; !w.theme.night && i < want + hash01(seed, 0, 96) - .5 && i < 60; i++) {
        const uint32_t h = seed + uint32_t(i) * 6151u;
        double r = .16 + 1.05 * std::pow(hash01(h, 1, 96), 2.6);
        if (detail && r < .45) continue;
        r = std::min(r, std::min(W, H * 1.3) * .42);
        const double low = std::pow(hash01(h, 3, 96), 1.5);  // damp rises: more goes near the bottom
        const double a = a0 + W * hash01(h, 2, 96), b = b0 + H * low;
        if (r < .12 || !blot(s, f, a, b, r, r * (.45 + .5 * hash01(h, 4, 96)), h, detail ? 11 : r > .5 ? 30 : 17, r > .5 ? .30 : .24, o)) continue;
        hole(s, bag, o, at(clampv(a, f.a0, f.a1), clampv(b, f.b0, f.b1)), h, !detail && r > .2);
      }
      if ((stone || (brick && !old)) && !detail) {  // single stones and bricks that stand out
        const double k = std::min(W * H * (stone ? .7 : .16), 160.);
        for (int i = 0; i < k; i++) {
          const uint32_t h = seed + uint32_t(i) * 3571u + 5;
          const double big = castle ? 1.45 : 1, hw = stone ? (.09 + .12 * hash01(h, 1, 97)) * big : .118, hh = stone ? (.06 + .07 * hash01(h, 2, 97)) * big : .034;
          double a = a0 + W * hash01(h, 3, 97), b = b0 + H * hash01(h, 4, 97);
          if (!stone) b = (std::floor(b / .077) + .5) * .077;
          if (a - hw < f.a0 || a + hw > f.a1 || b - hh < f.b0 || b + hh > f.b1 || !open(s, at(a - hw, b)) || !open(s, at(a + hw, b))) continue;
          const double top = stone ? .012 + (castle ? .055 : .026) * hash01(h, 5, 97) : .006 + .012 * hash01(h, 5, 97);
          const V3 c = at(a, b) + F.n * (top * .5 - .01);
          if (stone) {  // a boss: the photograph goes on over it
            V3 q[7], u[7];
            for (int j = 0; j < 7; j++) {
              const double t = 2 * kPi * j / 7 + hash01(h, uint32_t(j), 98) * .5, g = .8 + .3 * hash01(h, uint32_t(j), 99);
              q[j] = at(a + std::cos(t) * hw * g * 1.15, b + std::sin(t) * hh * g * 1.15), u[j] = at(a + std::cos(t) * hw * g * .72, b + std::sin(t) * hh * g * .72) + F.n * (top * (.75 + .4 * hash01(h, uint32_t(j), 100)));
            }
            auto put = [&](V3 x, V3 y, V3 z) {
              V3 m = norm(cross(y - x, z - x));
              if (dot(m, F.n) < 0) std::swap(y, z), m = -m;
              for (V3 p : {x, y, z}) {
                RealVtx v = s.at(p);
                for (int g = 0; g < 3; g++) v.n[g] = int8_t(std::lround(m[g] * 127));
                bag.fine.push_back(v);
              }
            };
            for (int j = 0; j < 7; j++) {
              const int l = (j + 1) % 7;
              put(q[j], q[l], u[l]), put(q[j], u[l], u[j]);
              if (j && j < 6) put(u[0], u[j], u[l]);
            }
          } else
            box(bag.fine, s, c, s.c.U * hw, s.c.W * hh, F.n * (top * .5 + .01), {rConcrete, times(F.c, .8 + .45 * hash01(h, 6, 97))}, h, .07, false);
        }
      }
    }
    foot(s, bag, a0, a1, b0, b1, seed);
  }
  // Top of a ruined wall: the last course has gone, single stones are still there.
  void crown(const RealSkin& s, Bag& bag) const {
    const Face& F = s.F;
    if (!castle || F.mat != rRubble || F.n.z < .97 || F.nv != 4) return;
    double a0 = 1e9, a1 = -1e9, b0 = 1e9, b1 = -1e9;
    for (int k = 0; k < 4; k++) {
      const V3 p = w.verts[F.v0 + k];
      a0 = std::min(a0, dot(p, s.c.U)), a1 = std::max(a1, dot(p, s.c.U)), b0 = std::min(b0, dot(p, s.c.W)), b1 = std::max(b1, dot(p, s.c.W));
    }
    if (std::min(a1 - a0, b1 - b0) > 1.5 || s.mid.z < w.ground(s.mid.x, s.mid.y) + .5) return;
    double dist;
    V3 n;
    Color3 k;
    if (w.raycast(s.mid + V3{0, 0, .1}, norm(V3{.1, .07, 1}), 40, dist, n, k)) return;
    const uint32_t seed = key(s.mid.x * 9) * 7919u + key(s.mid.y * 9) * 104729u + key(s.mid.z * 9);
    const double cell = detail ? .42 : .27;
    const int na = std::max(1, (int)std::lround((a1 - a0) / cell)), nb = std::max(1, (int)std::lround((b1 - b0) / cell));
    if (na * nb > 900) return;
    for (int i = 0; i < na; i++)
      for (int j = 0; j < nb; j++) {
        const uint32_t h = seed + uint32_t(i * 911 + j * 5501);
        const double a = a0 + (a1 - a0) * (i + .5 + .3 * (hash01(h, 1, 105) - .5)) / na, b = b0 + (b1 - b0) * (j + .5 + .3 * (hash01(h, 2, 105) - .5)) / nb;
        const V3 p = F.n * F.d + s.c.U * a + s.c.W * b;
        const double tall = .20 * clampv(softNoise((p.x + p.y) * .8, (p.x - p.y) * .8, 106) * 1.7 - .42, 0., 1.) * (.45 + .75 * hash01(h, 3, 105));
        if (tall < .03 || !air(p + V3{0, 0, .05})) continue;
        const double t = (hash01(h, 4, 105) - .5) * .7, ha = (a1 - a0) / na * (.40 + .16 * hash01(h, 5, 105)), hb = (b1 - b0) / nb * (.40 + .12 * hash01(h, 6, 105));
        const V3 x = s.c.U * std::cos(t) + s.c.W * std::sin(t), y = s.c.W * std::cos(t) - s.c.U * std::sin(t);
        box(bag.fine, s, p + V3{0, 0, tall * .5 - .03}, x * ha, y * hb, norm(V3{(hash01(h, 7, 105) - .5) * .3, (hash01(h, 8, 105) - .5) * .3, 1}) * (tall * .5 + .03),
            {rConcrete, times(F.c, .78 + .35 * hash01(h, 9, 105))}, h, .34, false);
      }
  }
  // Where the wall meets the ground: a wedge of dirt with a ragged border, and what has fallen down.
  void foot(const RealSkin& s, Bag& bag, double a0, double a1, double b0, double b1, uint32_t seed) const {
    const Face& F = s.F;
    if (w.theme.night || F.mat == rSheet || F.mat == rWood || F.mat == rRust || a1 - a0 < .35 || b1 - b0 < .15) return;
    const double step = detail ? .8 : .32;
    const int n = std::max(1, (int)std::lround((a1 - a0) / step));
    struct Pt {
      bool ok;
      V3 up, mid, out;
      bool soil;
    };
    std::vector<Pt> P;
    for (int i = 0; i <= n; i++) {
      const double a = a0 + (a1 - a0) * i / n, q = clampv(a, a0 + .015, a1 - .015);
      const V3 on = F.n * F.d + s.c.U * q;
      const double gz = w.ground(on.x + F.n.x * .05, on.y + F.n.y * .05);
      double z = b0;
      bool soil = false;
      Pt p{};
      if (gz > b0 - .02 && gz < b1 - .1) z = gz, soil = true;
      else if (!solid(on + F.n * .06 + V3{0, 0, b0 - .03})) {
        P.push_back(p);
        continue;
      }
      const double u = on.x + on.y, v = on.x - on.y;
      const double heap = softNoise(u * .55, v * .55, 101) * .7 + softNoise(u * 2.6, v * 2.6, 102) * .3;
      const double k = (.35 + .65 * wear) * clampv((heap - .22) * 1.7, .12, 1.1), h = (soil ? .13 : .075) * k, wide = (soil ? .42 : .34) * k + .03;
      const V3 base = F.n * F.d + s.c.U * a + V3{0, 0, z};
      p.up = base + V3{0, 0, h}, p.mid = base + F.n * (wide * .38) + V3{0, 0, h * .52};
      p.out = base + F.n * wide + V3{0, 0, -.004};
      p.ok = air(on + F.n * (wide + .02) + V3{0, 0, z + h + .03}) && (soil || solid(on + F.n * wide + V3{0, 0, z - .03})), p.soil = soil;
      if (soil) p.out.z = w.ground(p.out.x, p.out.y) - .006;
      P.push_back(p);
      if (detail || !p.ok || wear < .2) continue;
      const double many = 5.5 * std::pow(clampv(heap * 1.35 - .25, 0., 1.), 2) * wear * (step / .32);
      for (int j = 0; j < many + hash01(seed, uint32_t(i), 103) - .6; j++) {
        const uint32_t e = seed + uint32_t(i * 97 + j * 13);
        const double r = .014 + .075 * std::pow(hash01(e, 1, 104), 3.5), d = r + wide * 1.25 * std::pow(hash01(e, 2, 104), 1.4), al = a + (hash01(e, 3, 104) - .5) * step;
        if (al < a0 + r || al > a1 - r) continue;
        V3 c = F.n * (F.d + d) + s.c.U * al;
        if (!air(c + V3{0, 0, z + .1})) continue;
        c.z = (soil ? w.ground(c.x, c.y) : z) + std::max(0., h * (1 - d / wide)) + r * .35;
        const double t = hash01(e, 4, 104) * 6.28, l = .5 * (hash01(e, 5, 104) - .5);
        const V3 x = norm(V3{std::cos(t), std::sin(t), l}), y = norm(cross({0, 0, 1}, x)), up = cross(x, y);
        const Color3 bits = F.mat == rBrick || (ruin && hash01(e, 6, 104) < .3) ? Color3{132, 92, 74} : old && !ruin ? Color3{150, 138, 116} : Color3{150, 144, 132};
        box(bag.fine, s, c, x * (r * (1 + .7 * hash01(e, 7, 104))), y * (r * (.7 + .4 * hash01(e, 8, 104))), up * (r * (.45 + .4 * hash01(e, 9, 104))), {rConcrete, times(bits, .75 + .4 * hash01(e, 10, 104))}, e, .38, false);
      }
    }
    for (int i = 0; i < n; i++) {
      const Pt &a = P[size_t(i)], &b = P[size_t(i) + 1];
      if (!a.ok || !b.ok) continue;
      const Stuff m = a.soil ? Stuff{rRubble, old && !ruin ? Color3{104, 98, 74} : Color3{112, 104, 88}} : Stuff{rRubble, {126, 118, 104}};
      const V3 up = F.n + V3{0, 0, 1};
      tri(bag.fine, s, a.up, b.up, b.mid, up, m), tri(bag.fine, s, a.up, b.mid, a.mid, up, m);
      tri(bag.fine, s, a.mid, b.mid, b.out, up, m), tri(bag.fine, s, a.mid, b.out, a.out, up, m);
    }
  }
};
// A flat side of something round, bent out to the curve. It keeps its place on the light picture; the photograph goes round once.
void bend(const World& w, const RealSkin& s, const Round& q, Bag& bag) {
  const V3 d = q.b - q.a;
  const double L = len(d), R = std::max(q.r0, q.r1), slope = (q.r0 - q.r1) / L;
  const V3 z = d * (1 / L), x = norm(std::fabs(z.z) < .9 ? cross({0, 0, 1}, z) : cross({1, 0, 0}, z)), y = cross(z, x);
  const Face& F = s.F;
  const int total = roundSides(R, .005, 48), k = std::max(1, (total + q.sides - 1) / q.sides);
  auto ang = [&](V3 p) { const V3 o = p - q.a; return std::atan2(dot(o, y), dot(o, x)); };
  auto dir = [&](double a) { return x * std::cos(a) + y * std::sin(a); };
  auto move = [](RealVtx& v, V3 p, V3 n, V3 t) {
    for (int i = 0; i < 3; i++) v.p[i] = (float)p[i], v.n[i] = int8_t(std::lround(n[i] * 127)), v.t[i] = int8_t(std::lround(t[i] * 127));
  };
  auto tri3 = [&](RealVtx a, RealVtx b, RealVtx c) {
    V3 P[3];
    const RealVtx* q3[3] = {&a, &b, &c};
    for (int i = 0; i < 3; i++) P[i] = {q3[i]->p[0], q3[i]->p[1], q3[i]->p[2]};
    if (dot(cross(P[1] - P[0], P[2] - P[0]), F.n) < 0) std::swap(b, c);
    for (auto* o : {&bag.fine, &bag.plain}) o->push_back(a), o->push_back(b), o->push_back(c);
  };
  if (std::fabs(dot(F.n, z)) > .999) {  // a lid
    V3 m;
    for (int i = 0; i < F.nv; i++) m += w.verts[F.v0 + i] * (1. / F.nv);
    for (int i = 0; i < F.nv; i++) {
      const V3 A = w.verts[F.v0 + i], B = w.verts[F.v0 + (i + 1) % F.nv];
      const double a = ang(A), b = a + std::remainder(ang(B) - a, 2 * kPi), r = len(A - m);
      auto V = [&](int j) {
        const V3 flat = A + (B - A) * (double(j) / k), p = m + dir(a + (b - a) * j / k) * r;
        RealVtx v = s.at(flat);
        const RealVtx u = s.at(p);
        std::copy(u.uv, u.uv + 2, v.uv), std::copy(u.p, u.p + 3, v.p);
        return v;
      };
      for (int j = 0; j < k; j++) tri3(s.at(m), V(j), V(j + 1));
    }
    return;
  }
  if (F.nv != 4) return;
  V3 lo[2], hi[2];
  int nl = 0, nh = 0;
  for (int i = 0; i < 4; i++) {
    const V3 p = w.verts[F.v0 + i];
    if (dot(p - q.a, z) < L / 2) { if (nl < 2) lo[nl++] = p; } else if (nh < 2) hi[nh++] = p;
  }
  if (nl != 2 || nh != 2) return;
  auto gap = [&](V3 a, V3 b) { return std::fabs(std::remainder(ang(a) - ang(b), 2 * kPi)); };
  if (gap(lo[0], hi[0]) > gap(lo[0], hi[1])) std::swap(hi[0], hi[1]);
  const double a = ang(lo[0]), b = a + std::remainder(ang(lo[1]) - a, 2 * kPi), tile = w.tile[F.mat - rConcrete],
               round = std::max(1., std::round(2 * kPi * R / tile)) * tile, up = dot(q.a, z);
  auto V = [&](int j, int e) {
    const double t = double(j) / k, g = a + (b - a) * t;
    const V3 flat = e ? hi[0] + (hi[1] - hi[0]) * t : lo[0] + (lo[1] - lo[0]) * t, o = dir(g);
    RealVtx v = s.at(flat);
    move(v, (e ? q.b : q.a) + o * (e ? q.r1 : q.r0), norm(o + z * slope), y * std::cos(g) - x * std::sin(g));
    v.uv[0] = float(g / (2 * kPi) * round), v.uv[1] = float(up + (e ? L : 0));
    for (int i = 0; i < 4; i++) if (s.off[i] < 98 && std::fabs(dot(s.out[i], z)) < .5) v.edge[i] = 99;
    return v;
  };
  for (int j = 0; j < k; j++) tri3(V(j, 0), V(j + 1, 0), V(j + 1, 1)), tri3(V(j, 0), V(j + 1, 1), V(j, 1));
}
}  // namespace
Relief buildRelief(const World& w, const RealLayout& L, int detail, bool trim) {
  Trim T;
  std::thread more;
  const bool quiet = calm();
  if (trim) more = std::thread([&] { if (quiet) calmDown(); T = buildTrim(w, L); });
  const Weather M(w, L, detail);
  std::vector<int> round(w.faces.size(), -1);
  const std::vector<int> of = w.roundOf();
  for (size_t i = 0; i < of.size(); i++)
    if (of[i] >= 0) std::fill_n(round.begin() + w.solids[i].f0, w.solids[i].nf, of[i]);
  constexpr double kCell = 20;
  const int n = clampv((int)std::thread::hardware_concurrency() - quiet, 1, 8);
  std::vector<std::map<std::pair<int, int>, Bag>> part((size_t)n);
  std::vector<std::thread> th;
  for (int t = 0; t < n; t++)
    th.emplace_back([&, t] {
      if (quiet) calmDown();
      for (size_t i = size_t(t); i < L.charts.size(); i += size_t(n)) {
        const RealSkin s(w, L, L.charts[i]);
        Bag& b = part[size_t(t)][{int(std::floor(s.mid.x / kCell)), int(std::floor(s.mid.y / kCell))}];
        if (const int q = round[L.charts[i].face]; q >= 0) {
          bend(w, s, w.rounds[q], b);
          continue;
        }
        M.face(s, b), M.surface(s, b), M.crown(s, b);
      }
    });
  for (auto& x : th) x.join();
  std::map<std::pair<int, int>, Bag> all;
  for (auto& p : part)
    for (auto& [k, b] : p) {
      Bag& o = all[k];
      if (o.fine.empty() && o.plain.empty()) { o = std::move(b); continue; }
      o.fine.insert(o.fine.end(), b.fine.begin(), b.fine.end()), o.plain.insert(o.plain.end(), b.plain.begin(), b.plain.end()); b = {};
    }
  part.clear();
  if (trim) {
    more.join();
    for (size_t i = 0; i + 2 < T.v.size(); i += 3) {
      Bag& o = all[{int(std::floor(T.v[i].p[0] / kCell)), int(std::floor(T.v[i].p[1] / kCell))}];
      o.fine.insert(o.fine.end(), T.v.begin() + long(i), T.v.begin() + long(i) + 3);
    }
    T.v = {};
  }
  Relief r;
  r.glass = std::move(T.glass);
  { size_t n_ = 0; for (auto& [k, b] : all) n_ += b.fine.size() + b.plain.size(); r.v.reserve(n_); }
  for (auto& [k, b] : all) {
    ReliefCell c;
    for (auto* v : {&b.fine, &b.plain})
      for (auto& x : *v)
        for (int i = 0; i < 3; i++) c.lo[i] = std::min(c.lo[i], (double)x.p[i]), c.hi[i] = std::max(c.hi[i], (double)x.p[i]);
    c.first = (int)r.v.size(), c.n = (int)b.fine.size(), r.v.insert(r.v.end(), b.fine.begin(), b.fine.end());
    c.plain = (int)r.v.size(), c.plainN = (int)b.plain.size(), r.v.insert(r.v.end(), b.plain.begin(), b.plain.end());
    r.cells.push_back(c); b = {};
  }
  return r;
}
}  // namespace fpv
