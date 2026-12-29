#include "real.h"
#include <cstring>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "external/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
namespace fpv {
const char* const kRealNames[kReals] = {"concrete", "floor", "plaster", "office", "brick", "rust",
                                        "sheet",    "wood",  "tiles",   "roof",   "rubble"};
const float kRealTile[kReals] = {3, 3, 3, 3, 2, 1.5f, 2, 1.5f, 1.6f, 3, 1.5f};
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
  RealLayout L;
  uint32_t key = 2166136261u;
  auto mix = [&](int64_t v) { key = (key ^ uint32_t(v)) * 16777619u; };
  for (auto& s : w.solids)
    for (uint32_t f = s.f0; f < s.f0 + s.nf; f++) {
      const Face& F = w.faces[f];
      if (F.mat < rConcrete || F.mat >= rEnd) continue;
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
      const int nu = clampv(int((a1 - a0) / .3), 1, 24), nw = clampv(int((b1 - b0) / .3), 1, 24);
      for (int i = 0; i <= nu && !seen; i++)
        for (int j = 0; j <= nw && !seen; j++) {
          V3 p = F.n * F.d + c.U * (a0 + (a1 - a0) * i / nu) + c.W * (b0 + (b1 - b0) * j / nw), n;
          p = p + (mid - p) * .02 + F.n * .006;
          double deep;
          seen = !w.contact(p, 1e-4, n, deep);
        }
      if (!seen) continue;
      const double dens = 6.5;
      const int tu = std::max(1, (int)std::ceil((a1 - a0) * dens)), tw = std::max(1, (int)std::ceil((b1 - b0) * dens));
      c.u0 = a0, c.w0 = b0, c.du = (a1 - a0) / tu, c.dw = (b1 - b0) / tw;
      c.w = tu + 3, c.h = tw + 3;
      for (double v : {a0, a1, b0, b1, F.d}) mix(std::llround(v * 1000));
      mix(F.mat);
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
  }
  L.h = y + row;
  L.key = key;
  return L;
}
RealMesh realMesh(const World& w, const RealLayout& L) {
  std::vector<RealVtx> by[kReals];
  for (auto& c : L.charts) {
    const Face& F = w.faces[c.face];
    V3 mid;
    for (int k = 0; k < F.nv; k++) mid += w.verts[F.v0 + k] * (1.0 / F.nv);
    V3 out[4];
    double off[4] = {99, 99, 99, 99};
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
    const double tile = kRealTile[F.mat - rConcrete], U0 = std::floor(dot(mid, c.U) / tile) * tile,
                 W0 = std::floor(dot(mid, c.W) / tile) * tile;
    auto put = [&](V3 p) {
      RealVtx x{};
      const double a = dot(p, c.U), b = dot(p, c.W);
      for (int i = 0; i < 3; i++) x.p[i] = (float)p[i], x.n[i] = int8_t(std::lround(F.n[i] * 127)), x.t[i] = int8_t(std::lround(c.U[i] * 127));
      x.uv[0] = float(a - U0), x.uv[1] = float(b - W0);
      x.lm[0] = float((c.x + 1.5 + (a - c.u0) / std::max(c.du, 1e-9)) / L.w);
      x.lm[1] = float((c.y + 1.5 + (b - c.w0) / std::max(c.dw, 1e-9)) / L.h);
      for (int i = 0; i < 4; i++) x.edge[i] = off[i] < 98 ? float(off[i] + dot(out[i], p)) : 99.f;
      x.c[0] = F.c.r, x.c[1] = F.c.g, x.c[2] = F.c.b, x.c[3] = 255, x.m[0] = uint8_t(F.mat - rConcrete);
      by[x.m[0]].push_back(x);
    };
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
Picture loadPicture(const std::string& path, int shrink) {
  Picture p;
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return p;
  int n;
  uint8_t* d = stbi_load_from_file(f, &p.w, &p.h, &n, 3);
  fclose(f);
  if (!d) return Picture{};
  p.px.assign(d, d + size_t(p.w) * p.h * 3);
  stbi_image_free(d);
  for (; shrink > 1 && p.w > 1 && p.h > 1; shrink /= 2) {
    const int W = p.w / 2, H = p.h / 2;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++)
        for (int k = 0; k < 3; k++) {
          const size_t a = (size_t(y) * 2 * p.w + x * 2) * 3 + k, b = a + size_t(p.w) * 3;
          p.px[(size_t(y) * W + x) * 3 + k] = uint8_t((p.px[a] + p.px[a + 3] + p.px[b] + p.px[b + 3] + 2) / 4);
        }
    p.w = W, p.h = H, p.px.resize(size_t(W) * H * 3);
  }
  return p;
}
static double noise(double x, double y, uint32_t s) {
  const int i = (int)std::floor(x), j = (int)std::floor(y);
  double u = x - i, v = y - j;
  u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
  auto h = [&](int a, int b) { return hash01(uint32_t(a), uint32_t(b), s); };
  return (h(i, j) * (1 - u) + h(i + 1, j) * u) * (1 - v) + (h(i, j + 1) * (1 - u) + h(i + 1, j + 1) * u) * v;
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
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      const double x = ((i + .5) / n * 2 - 1) * w.terrain.half, y = ((j + .5) / n * 2 - 1) * w.terrain.half;
      const double q = noise(x * .35, y * .35, 1) * .6 + noise(x * 1.1, y * 1.1, 2) * .4, r = noise(x * .06, y * .06, 3);
      const double yard = std::min({box(x, y, -57, 61, -21.5, -13.5), box(x, y, 6, 15, -130, -14), box(x, y, -57, -30.5, -14, 9),
                                    box(x, y, 49, 57, -21, 30)}),
                   house = std::min(box(x, y, -30, 48, -12, 12), box(x, y, -30, -12, 12, 22));
      const double asphalt = step(.9, -.9, yard + (q - .5) * 4.2 + (r > .62 ? (r - .62) * 14 : 0)),
                   gravel = std::max(step(5, .2, house + (q - .5) * 7), .75 * step(.60, .78, r + (q - .5) * .35)),
                   puddle = step(.66, .74, noise(x * .16 + 7, y * .16, 4) * .75 + q * .25) * step(3, -1, yard);
      uint8_t* p = &o[(size_t(j) * n + i) * 4];
      const double g = gravel * (1 - asphalt);
      p[0] = uint8_t(255 * asphalt), p[1] = uint8_t(255 * g), p[2] = uint8_t(255 * clampv(1 - asphalt - g, 0., 1.)),
      p[3] = uint8_t(255 * puddle);
    }
  return o;
}
}  // namespace fpv
