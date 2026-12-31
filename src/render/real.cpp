#include "real.h"
#if defined(_WIN32)
extern "C" __declspec(dllimport) int __stdcall SetThreadPriority(void*, int);
extern "C" __declspec(dllimport) void* __stdcall GetCurrentThread(void);
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
namespace fpv {
static thread_local bool calm_ = false;
bool calm() { return calm_; }
void calmDown() {
  calm_ = true;
#if defined(_WIN32)
  SetThreadPriority(GetCurrentThread(), -1);
#elif defined(__linux__) && !defined(__EMSCRIPTEN__)
  setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 10);
#endif
}
const char* const kRealNames[kReals] = {"concrete", "floor", "plaster", "office", "brick", "rust",
                                        "sheet",    "wood",  "tiles",   "roof",   "rubble"};
static void axes(const World& w, const Face& F, V3& U, V3& W) {
  if (std::fabs(F.n.z) > .985) {  // floors follow their longest edge
    V3 e;
    for (int k = 0; k < F.nv; k++) {
      const V3 q = w.verts[F.v0 + (k + 1) % F.nv] - w.verts[F.v0 + k];
      if (dot(q, q) > dot(e, e) * 1.02) e = q;
    }
    U = norm(e);
    if (std::fabs(U.x) + 1e-6 < std::fabs(U.y) ? U.y < 0 : U.x < 0) U = -U;  // neighbours share one direction
  } else
    U = norm(cross({0, 0, 1}, F.n));
  W = cross(F.n, U);
}
RealLayout realLayout(const World& w) {
  // Baker and game run on different processors and must still agree on every texel. So nothing here may hang on the last
  // bit of a sum: sizes are rounded with a bias, and the distances of the test below are no multiples of any wall's.
  RealLayout L;
  uint32_t key = 2166136261u;
  auto mix = [&](int64_t v) { key = (key ^ uint32_t(v)) * 16777619u; };
  for (auto& s : w.solids)
    for (uint32_t f = s.f0; f < s.f0 + s.nf; f++) {
      const Face& F = w.faces[f];
      if (!photographed(F.mat)) continue;
      Chart c;
      c.face = f;
      axes(w, F, c.U, c.W);
      double a0 = 1e9, a1 = -1e9, b0 = 1e9, b1 = -1e9;
      V3 mid;
      for (int k = 0; k < F.nv; k++) {
        const V3 p = w.verts[F.v0 + k];
        const double a = dot(p, c.U), b = dot(p, c.W);
        a0 = std::min(a0, a), a1 = std::max(a1, a), b0 = std::min(b0, b), b1 = std::max(b1, b);
        mid += p * (1.0 / F.nv);
      }
      // A face is seen when some spot just in front of it is neither inside another body nor below the ground.
      bool seen = !s.hard;
      const int nu = clampv(int((a1 - a0) / .3), 2, 90), nw = clampv(int((b1 - b0) / .3), 2, 40);
      for (int i = 0; i <= nu && !seen; i++)
        for (int j = 0; j <= nw && !seen; j++) {
          V3 p = F.n * F.d + c.U * (a0 + (a1 - a0) * i / nu) + c.W * (b0 + (b1 - b0) * j / nw), n;
          p = p + (mid - p) * .02 + F.n * .01237;
          double deep;
          seen = !w.contact(p, 2.113e-3, n, deep);
        }
      if (!seen) continue;
      const double dens = w.lightDense;
      const int tu = std::max(1, (int)std::ceil((a1 - a0) * dens - .0137)),
                tw = std::max(1, (int)std::ceil((b1 - b0) * dens - .0137));
      c.u0 = a0, c.w0 = b0, c.du = (a1 - a0) / tu, c.dw = (b1 - b0) / tw;
      c.w = tu + 3, c.h = tw + 3;
      L.charts.push_back(c);
    }
  std::vector<uint32_t> order(L.charts.size());
  for (uint32_t i = 0; i < order.size(); i++) order[i] = i;
  std::sort(order.begin(), order.end(), [&](uint32_t a, uint32_t b) {
    auto &A = L.charts[a], &B = L.charts[b];
    return A.h != B.h ? A.h > B.h : A.w != B.w ? A.w > B.w : a < b;
  });
  int x = 0, y = 0, row = 0;
  for (uint32_t i : order) {
    Chart& c = L.charts[i];
    if (x + c.w > L.w) x = 0, y += row, row = 0;
    c.x = x, c.y = y, x += c.w, row = std::max(row, c.h);
    for (int v : {(int)c.face, c.x, c.y, c.w, c.h}) mix(v);
  }
  L.h = y + row;
  L.key = key;
  return L;
}
RealSkin::RealSkin(const World& wd, const RealLayout& l, const Chart& ch) : w(wd), L(l), c(ch), F(wd.faces[ch.face]) {
  for (int k = 0; k < F.nv; k++) mid += w.verts[F.v0 + k] * (1.0 / F.nv);
  const int ne = F.nv <= 4 ? F.nv : 0;
  for (int k = 0; k < ne; k++) {
    const V3 A = w.verts[F.v0 + k], B = w.verts[F.v0 + (k + 1) % F.nv], e = B - A;
    if (len(e) < 1e-6) continue;
    V3 o = norm(cross(e, F.n)), n;
    if (dot(o, A - mid) < 0) o = -o;
    double deep;
    int air = 0;  // an edge is one only where the surface does not go on behind it and no wall stands on it
    for (double t : {.12, .5, .88}) air += !w.contact(A + e * t + o * .02 - F.n * .02, 1e-4, n, deep);
    if (air >= 2) out[k] = -o, off[k] = dot(o, A);
  }
  const double tile = w.tile[F.mat - rConcrete];
  U0 = std::floor(dot(mid, c.U) / tile) * tile, W0 = std::floor(dot(mid, c.W) / tile) * tile;
  // Every plane starts somewhere else in the photograph. Walls only sideways, so that courses of stone meet at the corners.
  const uint32_t plane = uint32_t(std::lround(F.d * 50) * 7919 + std::lround(F.n.x * 20) * 131 + std::lround(F.n.y * 20) * 17 + F.mat);
  su = hash01(plane, 1, 57) * tile, sw = std::fabs(F.n.z) < .5 ? 0 : hash01(plane, 2, 57) * tile;
}
RealVtx RealSkin::at(V3 p) const {
  RealVtx x{};
  const double a = dot(p, c.U), b = dot(p, c.W);
  for (int i = 0; i < 3; i++)
    x.p[i] = (float)p[i], x.n[i] = int8_t(std::lround(F.n[i] * 127)), x.t[i] = int8_t(std::lround(c.U[i] * 127));
  x.uv[0] = float(a - U0 + su), x.uv[1] = float(b - W0 + sw);
  x.lm[0] = float((c.x + 1.5 + (a - c.u0) / std::max(c.du, 1e-9)) / L.w);
  x.lm[1] = float((c.y + 1.5 + (b - c.w0) / std::max(c.dw, 1e-9)) / L.h);
  for (int i = 0; i < 4; i++) x.edge[i] = off[i] < 98 ? float(off[i] + dot(out[i], p)) : 99.f;
  x.c[0] = F.c.r, x.c[1] = F.c.g, x.c[2] = F.c.b, x.c[3] = 255, x.m[0] = uint8_t(F.mat - rConcrete);
  const size_t i = size_t(&c - L.charts.data());
  x.m[2] = uint8_t(i), x.m[3] = uint8_t(i >> 8);
  return x;
}
RealMesh realMesh(const World& w, const RealLayout& L) {
  std::vector<RealVtx> by[kReals];
  for (auto& c : L.charts) {
    const RealSkin s(w, L, c);
    const Face& F = s.F;
    auto put = [&](V3 p) { by[F.mat - rConcrete].push_back(s.at(p)); };
    for (int k = 1; k + 1 < F.nv; k++) {
      V3 A = w.verts[F.v0], B = w.verts[F.v0 + k], C = w.verts[F.v0 + k + 1];
      if (dot(cross(B - A, C - A), F.n) < 0) std::swap(B, C);
      put(A), put(B), put(C);
    }
  }
  RealMesh m;
  for (int i = 0; i < kReals; i++) m.first[i] = (int)m.v.size(), m.v.insert(m.v.end(), by[i].begin(), by[i].end());
  m.first[kReals] = (int)m.v.size();
  return m;
}
double softNoise(double x, double y, uint32_t s) {
  const int i = (int)std::floor(x), j = (int)std::floor(y);
  double u = x - i, v = y - j;
  u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
  auto h = [&](int a, int b) { return hash01(uint32_t(a), uint32_t(b), s); };
  return (h(i, j) * (1 - u) + h(i + 1, j) * u) * (1 - v) + (h(i, j + 1) * (1 - u) + h(i + 1, j + 1) * u) * v;
}
static double landHeight(const World& w, double x, double y, double s, double rim, bool fine = false) {
  auto hill = [&](double f, uint32_t k) { return softNoise(x * f + 71, y * f + 37, k); };
  auto ease = [](double a, double b, double v) { return v = clampv((v - a) / (b - a), 0., 1.), v * v * (3 - 2 * v); };
  double ridge = 0, k = .55, f = .0034, x0 = x, y0 = y;
  if (fine) {  // bent ridges with shoulders and gullies instead of cones
    const double dx = 150 * (hill(.0052, 101) - .5) + 30 * (hill(.017, 102) - .5), dy = 150 * (hill(.0052, 103) - .5) + 30 * (hill(.017, 104) - .5);
    x += dx, y += dy;
  }
  for (int i = 0; i < (fine ? 6 : 4); i++, k *= .5, f *= 2.1) {
    const double v = 2 * hill(f, 90 + i) - 1;
    ridge += k * (1 - (fine ? std::sqrt(v * v + .012) : std::fabs(v)));
  }
  x = x0, y = y0;
  const double P = w.theme.peaks, near_ = ease(0, .12, s);
  return rim * (1 - ease(.0, .35, s)) + near_ * (10 + 26 * std::min(1., P + .3)) * (hill(.011, 95) * .7 + hill(.027, 96) * .3 - .22) +
         P * (ease(.18, .75, s) * 70 * hill(.0055, 97) + ease(.38, .95, s) * 330 * ridge * ridge);
}
V3 landAt(const World& w, double a, double s) {
  const double t = a * 2 * kPi, c = std::cos(t), q = std::sin(t), h = w.terrain.half * .992, r0 = h / std::max(std::fabs(c), std::fabs(q)),
               r = r0 + (1040 - r0) * (s * .35 + s * s * .65);
  return {r * c, r * q, landHeight(w, r * c, r * q, s, w.ground(r0 * c, r0 * q) - .12)};
}
std::vector<LandVtx> landMesh(const World& w, int detail) {
  if (w.ground(-w.terrain.half, -w.terrain.half) < w.waterZ) return {};  // an island
  const int N = detail ? 88 : 360, R = detail ? 13 : 52;
  std::vector<LandVtx> g(size_t(N) * (R + 1));
  auto P = [&](int i, int r) {
    const double a = double((i + N) % N) / N, s = double(r) / R;
    V3 p = landAt(w, a, s);
    if (!detail && s > .36) p.z = landHeight(w, p.x, p.y, s, 0, true);
    return p;
  };
  auto ease = [](double a, double b, double v) { return v = clampv((v - a) / (b - a), 0., 1.), v * v * (3 - 2 * v); };
  for (int r = 0; r <= R; r++)
    for (int i = 0; i < N; i++) {
      LandVtx& o = g[size_t(r) * N + i];
      o.p = P(i, r);
      V3 n = norm(cross(P(i + 1, r) - P(i - 1, r), P(i, std::min(R, r + 1)) - P(i, std::max(0, r - 1))));
      o.n = n.z < 0 ? -n : n;
      const double s = double(r) / R, x = o.p.x, y = o.p.y, q = softNoise(x * .021, y * .021, 98), q2 = softNoise(x * .006, y * .006, 99);
      const double wood = ease(.03, .16, s) * ease(.36, .52, q * .6 + q2 * .5), alps = w.snowZ < 1e8, low = std::min(210., w.snowZ), rock = ease(alps ? low * .3 : 105, alps ? low * .7 : 190, o.p.z + (alps ? 12 : 60) * q) * ease(.99, .90, o.n.z),
                   snow = ease(low, low + 55 * low / 210, o.p.z + low * .24 * (q - .5)) * ease(.45, .70, o.n.z);
      const double L = .8 * w.lush, field[3] = {(.115 + .05 * q2) * (1 - L) + .065 * L, (.125 + .03 * q) * (1 - L) + .115 * L, .050 * (1 - L) + .032 * L}, tree[3] = {.026, .040, .018}, stone[3] = {.17, .16, .145}, white[3] = {.72, .75, .80};
      for (int k = 0; k < 3; k++) {
        double c = field[k] + (tree[k] - field[k]) * wood;
        c += (stone[k] - c) * rock, c += (white[k] - c) * snow;
        o.c[k] = float(c);
      }
      o.wild = float(std::max({ease(.0, .10, s), wood, snow, alps * rock}));
    }
  std::vector<LandVtx> v;
  for (int r = 0; r < R; r++)
    for (int i = 0; i < N; i++) {
      auto at = [&](int a, int b) { return g[size_t(r + b) * N + (i + a) % N]; };
      const LandVtx q[4] = {at(0, 0), at(0, 1), at(1, 1), at(1, 0)};
      for (int k : {0, 1, 2, 0, 2, 3}) v.push_back(q[k]);
    }
  return v;
}
std::vector<uint8_t> groundCover(const World& w, int n) {
  std::vector<uint8_t> o(size_t(n) * n * 4);
  auto box = [](double x, double y, double x0, double x1, double y0, double y1) {  // distance, inside is negative
    const double a = std::max(x0 - x, x - x1), b = std::max(y0 - y, y - y1);
    return std::hypot(std::max(a, 0.), std::max(b, 0.)) + std::min(std::max(a, b), 0.);
  };
  auto step = [](double a, double b, double x) {
    x = clampv((x - a) / (b - a), 0., 1.);
    return x * x * (3 - 2 * x);
  };
  // Dirt tracks, as wide as they are, plus a soft edge.
  std::vector<float> track(size_t(n) * n, 1e3f);
  const double px = 2 * w.terrain.half / n;
  for (auto& P : w.paths)
    for (size_t k = 0; k + 3 < P.p.size(); k += 2) {
      const V3 a = (P.p[k] + P.p[k + 1]) * .5, b = (P.p[k + 2] + P.p[k + 3]) * .5;
      const double r = std::hypot(P.p[k].x - P.p[k + 1].x, P.p[k].y - P.p[k + 1].y) / 2, m = r + 4, ex = b.x - a.x, ey = b.y - a.y,
                   l2 = std::max(ex * ex + ey * ey, 1e-9);
      auto I = [&](double v) { return clampv(int((v + w.terrain.half) / px), 0, n - 1); };
      for (int j = I(std::min(a.y, b.y) - m); j <= I(std::max(a.y, b.y) + m); j++)
        for (int i = I(std::min(a.x, b.x) - m); i <= I(std::max(a.x, b.x) + m); i++) {
          const double x = (i + .5) * px - w.terrain.half, y = (j + .5) * px - w.terrain.half,
                       t = clampv(((x - a.x) * ex + (y - a.y) * ey) / l2, 0., 1.);
          float& o = track[size_t(j) * n + i];
          o = std::min(o, float(std::hypot(x - a.x - ex * t, y - a.y - ey * t) - r));
        }
    }
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      const double x = ((i + .5) / n * 2 - 1) * w.terrain.half, y = ((j + .5) / n * 2 - 1) * w.terrain.half;
      const double q = softNoise(x * .35, y * .35, 1) * .6 + softNoise(x * 1.1, y * 1.1, 2) * .4,
                   r = softNoise(x * .06, y * .06, 3);
      double yard = 1e3, house = 1e3;
      for (auto& r : w.paved) yard = std::min(yard, box(x, y, r.x0, r.x1, r.y0, r.y1));
      for (auto& r : w.built) house = std::min(house, box(x, y, r.x0, r.x1, r.y0, r.y1));
      const double asphalt = std::max(step(.9, -.9, yard + (q - .5) * 4.2 + (r > .62 ? (r - .62) * 14 : 0)),
                                      step(1.1, -.6, track[size_t(j) * n + i] + (q - .5) * 2.4)),
                   bare = w.soil > 0 ? step(5, -5, std::max(std::fabs(x), std::fabs(y)) - w.soil + (r - .5) * 16 + (q - .5) * 12) * step(.80, .66, q * .45 + r * .55) : 0,
                   gravel = w.built.empty() ? bare : std::max(step(5, .2, house + (q - .5) * 7), .75 * step(.60, .78, r + (q - .5) * .35)),
                   steep = [&] {
                     if (!w.rocky) return 0.;
                     V3 v;
                     const double z = w.terrain.height(x, y, &v);
                     return (w.snowZ < 1e8 ? 1 : step(1, .88, std::max(std::fabs(x), std::fabs(y)) / w.terrain.half)) * std::max(step(.12, .26, 1 - v.z + (q - .5) * .12), step(1.3, .4, z - w.waterZ + (q - .5) * .9));
                   }(),
                   puddle = step(.66, .74, softNoise(x * .16 + 7, y * .16, 4) * .75 + q * .25) * step(3, -1, yard);
      uint8_t* p = &o[(size_t(j) * n + i) * 4];
      const double g = std::max(gravel, steep) * (1 - asphalt);
      p[0] = uint8_t(255 * asphalt), p[1] = uint8_t(255 * g), p[2] = uint8_t(255 * clampv(1 - asphalt - g, 0., 1.)),
      p[3] = uint8_t(255 * puddle);
      if (w.snowZ < 1e8) {  // what is missing from the sum of the first three is snow
        V3 v;
        const double z = w.terrain.height(x, y, &v), s = step(-3, 5, z - w.snowZ + (r - .5) * 12 + (q - .5) * 7) * step(.55, .72, v.z);
        for (int m = 0; m < 3; m++) p[m] = uint8_t(p[m] * (1 - s));
      }
    }
  return o;
}
}  // namespace fpv
