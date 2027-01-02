#include <thread>
#include "world.h"
#include "photograph.h"
#include <atomic>
#include <fstream>
#include <stdexcept>
#include "../../third_party/json.hpp"
namespace fpv {
bool calm();  // the same for threads started here: real.cpp
void calmDown();
using nlohmann::json;
bool closed(const World& w, const Solid& s) {
  V3 hole;  // the sides of a closed body cancel out
  double area = 0;
  for (int f = 0; f < s.nf; f++) {
    auto& F = w.faces[s.f0 + f];
    V3 a;
    for (int k = 2; k < F.nv; k++) a += cross(w.verts[F.v0 + k - 1] - w.verts[F.v0], w.verts[F.v0 + k] - w.verts[F.v0]);
    if (dot(a, F.n) < 0) a = -a;
    hole += a, area += len(a);
  }
  return len(hole) <= area * 1e-3;
}
double hash01(uint32_t a, uint32_t b, uint32_t c) {
  uint32_t h = a * 0x8da6b343u ^ b * 0xd8163841u ^ c * 0xcb1ab31fu;
  h ^= h >> 15;
  h *= 0x2c1b3c6du;
  h ^= h >> 12;
  h *= 0x297a2d39u;
  h ^= h >> 15;
  return h / 4294967296.0;
}
static double smooth(double t) {
  t = clampv(t, 0.0, 1.0);
  return t * t * (3 - 2 * t);
}
static double valueNoise(double x, double y, uint32_t seed) {
  double fx = std::floor(x), fy = std::floor(y), u = smooth(x - fx), v = smooth(y - fy);
  auto g = [&](int i, int j) { return hash01(uint32_t(int(fx) + i), uint32_t(int(fy) + j), seed) * 2 - 1; };
  return (g(0, 0) * (1 - u) + g(1, 0) * u) * (1 - v) + (g(0, 1) * (1 - u) + g(1, 1) * u) * v;
}
static double fbm(double x, double y, uint32_t seed) {
  double s = 0, a = 1;
  for (int i = 0; i < 4; i++, x *= 2.03, y *= 2.03, a *= 0.45) s += a * valueNoise(x, y, seed + i);
  return s;
}
double Terrain::height(double x, double y, V3* nrm) const {
  if (!n) {
    if (nrm) *nrm = {0, 0, 1};
    return 0;
  }
  double gx = clampv((x + half) / cell, 0.0, n - 1.0001), gy = clampv((y + half) / cell, 0.0, n - 1.0001);
  int i = (int)gx, j = (int)gy;
  double u = gx - i, v = gy - j, a = at(i, j), b = at(i + 1, j), c = at(i, j + 1), d = at(i + 1, j + 1), dx, dy;
  if (u >= v)
    dx = b - a, dy = d - b;
  else
    dx = d - c, dy = c - a;
  if (nrm) *nrm = norm(V3{-dx / cell, -dy / cell, 1});
  return a + dx * u + dy * v;
}

void World::addSolid(const std::vector<std::vector<V3>>& polys, const std::vector<Color3>& cols, bool hard, uint8_t mat) {
  Solid s;
  s.f0 = (uint32_t)faces.size();
  s.hard = hard;
  s.lo = {1e9, 1e9, 1e9};
  s.hi = -s.lo;
  V3 mid;
  int cnt = 0;
  for (auto& p : polys)
    for (auto& v : p) {
      mid += v;
      cnt++;
      for (int k = 0; k < 3; k++) s.lo[k] = std::min(s.lo[k], v[k]), s.hi[k] = std::max(s.hi[k], v[k]);
    }
  if (!cnt) return;
  mid = mid * (1.0 / cnt);
  for (size_t i = 0; i < polys.size(); i++) {
    auto p = polys[i];
    V3 n, c;
    for (size_t k = 0; k < p.size(); k++) {
      n += cross(p[k] - p[0], p[(k + 1) % p.size()] - p[0]);
      c += p[k] * (1.0 / p.size());
    }
    if (len(n) < 1e-7) continue;
    n = norm(n);
    if (dot(n, c - mid) < 0) {
      n = -n;
      std::reverse(p.begin(), p.end());
    }
    faces.push_back({n, dot(n, c), (uint32_t)verts.size(), (uint16_t)p.size(), cols[i % cols.size()], mat});
    verts.insert(verts.end(), p.begin(), p.end());
  }
  s.nf = uint16_t(faces.size() - s.f0);
  if (s.nf >= 4) solids.push_back(s);
}
std::vector<char> World::buried() const {
  std::vector<char> o(faces.size(), 0);
  auto one = [&](const Face& F, std::vector<uint32_t>& near) {
    constexpr double kOff = .012, kStep = .12;  // just in front of the face; metres between two places looked at
    V3 c, lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
    for (int k = 0; k < F.nv; k++) {
      const V3 v = verts[F.v0 + k] + F.n * kOff;
      c += v * (1. / F.nv);
      for (int a = 0; a < 3; a++) lo[a] = std::min(lo[a], v[a]), hi[a] = std::max(hi[a], v[a]);
    }
    near.clear();
    auto cell = [&](double v) { return clampv((int)std::floor((v + gridHalf_) / gridCell_), 0, gridN_ - 1); };
    for (int y = cell(lo.y); gridN_ && y <= cell(hi.y); y++)
      for (int x = cell(lo.x); x <= cell(hi.x); x++)
        for (uint32_t k = cellStart_[size_t(y) * gridN_ + x]; k < cellStart_[size_t(y) * gridN_ + x + 1]; k++) {
          const Solid& s = solids[cellItems_[k]];
          if (s.hard && s.lo.x < hi.x && s.hi.x > lo.x && s.lo.y < hi.y && s.hi.y > lo.y && s.lo.z < hi.z && s.hi.z > lo.z) near.push_back(cellItems_[k]);
        }
    auto inside = [&](const Solid& s, V3 p) {
      for (int f = 0; f < s.nf; f++)
        if (dot(faces[s.f0 + f].n, p) > faces[s.f0 + f].d) return false;
      return true;
    };
    size_t last = 0;
    auto hidden = [&](V3 p) {
      if (last < near.size() && inside(solids[near[last]], p)) return true;
      for (size_t k = 0; k < near.size(); k++)
        if (inside(solids[near[k]], p)) {
          last = k;
          return true;
        }
      return p.z < ground(p.x, p.y) - .02;
    };
    if (!hidden(c)) return false;
    bool whole = last < near.size();  // one solid around all corners is around everything in between
    for (int k = 0; k < F.nv; k++) {
      const V3 v = c + (verts[F.v0 + k] + F.n * kOff - c) * .995;
      whole = whole && inside(solids[near[last]], v);
      if (!whole && !hidden(v)) return false;
    }
    if (whole) return true;
    for (int k = 0; k < F.nv; k++) {
      const V3 a = verts[F.v0 + k] + F.n * kOff, b = verts[F.v0 + (k + 1) % F.nv] + F.n * kOff;
      const int m = clampv(int(std::max(len(a - c), len(b - c)) / kStep), 2, 60);
      for (int j = m; j > 0; j--) {
        const double t = .995 * j / m;
        const int q = std::max(1, int(len(b - a) * t / kStep));
        for (int i = 0; i <= q; i++)
          if (!hidden(c + (a + (b - a) * (double(i) / q) - c) * t)) return false;
      }
    }
    return true;
  };
  auto some = [&](size_t first, size_t step) {
    std::vector<uint32_t> near;
    for (size_t i = first; i < solids.size(); i += step)
      if (solids[i].hard)
        for (int f = 0; f < solids[i].nf; f++) o[solids[i].f0 + f] = one(faces[solids[i].f0 + f], near);
  };
#ifdef __EMSCRIPTEN__
  some(0, 1);
#else
  const bool quiet = calm();
  std::vector<std::thread> th;
  for (size_t k = 0; k < 4; k++) th.emplace_back([&, k] { if (quiet) calmDown(); some(k, 4); });
  for (auto& t : th) t.join();
#endif
  return o;
}
std::vector<int> World::roundOf() const {
  std::vector<int> o(solids.size(), -1), at(faces.size(), -1);
  for (size_t i = 0; i < rounds.size(); i++) at[rounds[i].f0] = (int)i;
  for (size_t i = 0; i < solids.size(); i++)
    if (solids[i].hard && solids[i].nf >= 5) o[i] = at[solids[i].f0];
  return o;
}
int roundSides(double r, double off, int most) {
  return clampv((int)std::ceil(kPi / std::acos(1 - std::min(off / r, 0.9))), 8, most);
}
// Distance of p from a cone with flat ends, below 0 inside, and the way out.
static double roundGap(const Round& c, V3 p, V3& n) {
  const V3 ax = c.b - c.a, d = p - c.a;
  const double L = len(ax), t = dot(d, ax) / L;
  const V3 z = ax * (1 / L), side = d - z * t;
  const double q = len(side), dr = c.r0 - c.r1, l = std::sqrt(L * L + dr * dr), sz = dr / l, sq = L / l;
  const V3 o = q > 1e-9 ? side * (1 / q) : norm(std::fabs(z.z) < 0.9 ? cross({0, 0, 1}, z) : cross({1, 0, 0}, z));
  const double wall = (q - c.r0) * sq + t * sz, gap = std::max({wall, -t, t - L});
  if (gap <= 0) {
    n = gap == wall ? o * sq + z * sz : gap == -t ? -z : z;
    return gap;
  }
  const double k = clampv((t * L - (q - c.r0) * dr) / (l * l), 0.0, 1.0);  // nearest place on the wall, then on both ends
  double bt = t - k * L, bq = q - (c.r0 - k * dr), best = bt * bt + bq * bq;
  for (int e = 0; e < 2; e++) {
    const double x = t - e * L, y = std::max(q - (e ? c.r1 : c.r0), 0.0), d2 = x * x + y * y;
    if (d2 < best) best = d2, bt = x, bq = y;
  }
  const double g = std::sqrt(best);
  if (g > 1e-9) n = (z * bt + o * bq) * (1 / g);
  return g;
}
void World::buildGrid() {
  roundOf_ = roundOf();
  bulge_ = 0;
  for (auto& r : rounds) bulge_ = std::max(bulge_, std::max(r.r0, r.r1) * (1 - std::cos(kPi / r.sides)));
  gridHalf_ = std::max(terrain.half, size) + 8;
  gridN_ = (int)std::ceil(2 * gridHalf_ / gridCell_);
  cellStart_.assign(size_t(gridN_) * gridN_ + 1, 0);
  constexpr double kReach = 1.5;  // largest query radius
  auto each = [&](auto f) {
    for (uint32_t s = 0; s < solids.size(); s++) {
      if (!solids[s].hard) continue;
      auto c = [&](double v) { return clampv((int)std::floor((v + gridHalf_) / gridCell_), 0, gridN_ - 1); };
      for (int j = c(solids[s].lo.y - kReach); j <= c(solids[s].hi.y + kReach); j++)
        for (int i = c(solids[s].lo.x - kReach); i <= c(solids[s].hi.x + kReach); i++) f(size_t(j) * gridN_ + i, s);
    }
  };
  each([&](size_t c, uint32_t) { cellStart_[c + 1]++; });
  for (size_t i = 1; i < cellStart_.size(); i++) cellStart_[i] += cellStart_[i - 1];
  cellItems_.resize(cellStart_.back());
  auto pos = cellStart_;
  each([&](size_t c, uint32_t s) { cellItems_[pos[c]++] = s; });
}
bool World::raycast(V3 o, V3 d, double far_, double& dist, V3& n, Color3& c) const {
  double best = far_;
  bool hit = false;
  if (gridN_) {  // walk through the grid columns under the ray
    double x = (o.x + gridHalf_) / gridCell_, y = (o.y + gridHalf_) / gridCell_;
    int i = (int)std::floor(x), j = (int)std::floor(y), si = d.x > 0 ? 1 : -1, sj = d.y > 0 ? 1 : -1;
    double ax = std::fabs(d.x) > 1e-9 ? gridCell_ / std::fabs(d.x) : 1e30,
           ay = std::fabs(d.y) > 1e-9 ? gridCell_ / std::fabs(d.y) : 1e30;
    double tx = ax > 1e29 ? 1e30 : (si > 0 ? i + 1 - x : x - i) * ax, ty = ay > 1e29 ? 1e30 : (sj > 0 ? j + 1 - y : y - j) * ay,
           t = 0;
    while (i >= 0 && j >= 0 && i < gridN_ && j < gridN_ && t < best) {
      size_t k0 = size_t(j) * gridN_ + i;
      for (uint32_t k = cellStart_[k0]; k < cellStart_[k0 + 1]; k++) {
        const Solid& s = solids[cellItems_[k]];
        double a = 0, b = best;
        for (int q = 0; q < 3 && a <= b; q++) {
          if (std::fabs(d[q]) < 1e-12) {
            if (o[q] < s.lo[q] || o[q] > s.hi[q]) b = -1;
            continue;
          }
          double u = (s.lo[q] - o[q]) / d[q], v = (s.hi[q] - o[q]) / d[q];
          a = std::max(a, std::min(u, v)), b = std::min(b, std::max(u, v));
        }
        if (a > b) continue;
        double in = -1e30, out = best;
        int f = -1;
        for (uint32_t q = s.f0; q < s.f0 + s.nf && in <= out; q++) {  // convex: clip against every face
          double e = dot(faces[q].n, o) - faces[q].d, g = dot(faces[q].n, d);
          if (std::fabs(g) < 1e-12) {
            if (e > 0) in = 1e30;
          } else if (g < 0) {
            if (-e / g > in) in = -e / g, f = (int)q;
          } else
            out = std::min(out, -e / g);
        }
        if (in > out || in < 1e-4 || f < 0 || in >= best) continue;
        best = in, n = faces[f].n, c = faces[f].c, hit = true;
      }
      if (tx < ty)
        t = tx, tx += ax, i += si;
      else
        t = ty, ty += ay, j += sj;
    }
  }
  if (terrain.n && d.z < 0.9) {
    double step = terrain.cell * 0.5, t0 = 0;
    for (double t = std::min(step, 0.4); t0 < best; t0 = t, t += step * (1 + t * 0.02)) {
      V3 p = o + d * std::min(t, best);
      if (std::max(std::fabs(p.x), std::fabs(p.y)) > terrain.half) break;
      if (p.z > terrain.height(p.x, p.y)) continue;
      double a = t0, b = std::min(t, best);
      for (int k = 0; k < 8; k++) {
        double m = (a + b) / 2;
        V3 q = o + d * m;
        (q.z > terrain.height(q.x, q.y) ? a : b) = m;
      }
      best = b, hit = true;
      V3 q = o + d * b;
      terrain.height(q.x, q.y, &n);
      double x = (q.x + terrain.half) / terrain.cell, y = (q.y + terrain.half) / terrain.cell;
      int i = clampv((int)x, 0, terrain.n - 2), j = clampv((int)y, 0, terrain.n - 2);
      c = terrain.col[(size_t(j) * (terrain.n - 1) + i) * 2 + (y - j > x - i ? 1 : 0)];
      break;
    }
  }
  dist = best;
  return hit;
}
bool World::contact(V3 p, double r, V3& n, double& depth, bool round) const {
  depth = 0;
  V3 tn;
  double sd = (p.z - terrain.height(p.x, p.y, &tn));
  sd *= tn.z;
  if (sd < r) {
    depth = r - sd;
    n = tn;
  }
  if (!gridN_) return depth > 0;
  int i = (int)std::floor((p.x + gridHalf_) / gridCell_), j = (int)std::floor((p.y + gridHalf_) / gridCell_);
  if (i < 0 || j < 0 || i >= gridN_ || j >= gridN_) return depth > 0;
  size_t c = size_t(j) * gridN_ + i;
  const double R = round ? r + bulge_ : r;
  for (uint32_t k = cellStart_[c]; k < cellStart_[c + 1]; k++) {
    const Solid& s = solids[cellItems_[k]];
    if (p.x < s.lo.x - R || p.x > s.hi.x + R || p.y < s.lo.y - R || p.y > s.hi.y + R || p.z < s.lo.z - R || p.z > s.hi.z + R)
      continue;
    if (const int q = round ? roundOf_[cellItems_[k]] : -1; q >= 0) {
      V3 out;
      const double gap = roundGap(rounds[q], p, out);
      if (gap < r && std::fabs(gap) > 1e-9 && r - gap > depth) depth = r - gap, n = out;
      continue;
    }
    double top = -1e9;
    V3 ln;
    const Face* f = &faces[s.f0];
    for (int q = 0; q < s.nf; q++) {
      double e = dot(f[q].n, p) - f[q].d;
      if (e > top) top = e, ln = f[q].n;
      if (top >= r) break;
    }
    if (top >= r) continue;
    double dep = r - top;
    if (top > 0) {  // outside: distance to the closest point on the faces that can see p
      double best = 1e18;
      V3 bp;
      for (int q = 0; q < s.nf; q++) {
        double e = dot(f[q].n, p) - f[q].d;
        if (e <= 0) continue;
        V3 pr = p - f[q].n * e, cp = pr;
        const V3* v = &verts[f[q].v0];
        bool in = true;
        double eb = 1e18;
        for (int a = 0; a < f[q].nv; a++) {
          V3 A = v[a], ab = v[(a + 1) % f[q].nv] - A;
          if (dot(cross(ab, pr - A), f[q].n) >= 0) continue;
          in = false;
          V3 t = A + ab * clampv(dot(p - A, ab) / std::max(dot(ab, ab), 1e-12), 0.0, 1.0);
          double d2 = dot(p - t, p - t);
          if (d2 < eb) eb = d2, cp = t;
        }
        double d2 = in ? e * e : eb;
        if (d2 < best) best = d2, bp = cp;
      }
      double dist = std::sqrt(best);
      if (dist >= r || dist < 1e-9) continue;
      dep = r - dist;
      ln = (p - bp) * (1 / dist);
    }
    if (dep > depth) {
      depth = dep;
      n = ln;
    }
  }
  return depth > 0;
}

// ---- map files ----
static Color3 rgb(const json& c) { return {c[0], c[1], c[2]}; }
static Color3 mix(Color3 a, Color3 b, double t) {
  auto f = [&](double x, double y) { return (uint8_t)clampv(x + (y - x) * t, 0.0, 255.0); };
  return {f(a.r, b.r), f(a.g, b.g), f(a.b, b.b)};
}
static double lineDist(const std::vector<V3>& l, double x, double y) {
  double best = 1e18;
  for (size_t i = 0; i + 1 < l.size(); i++) {
    double ax = l[i].x, ay = l[i].y, bx = l[i + 1].x - ax, by = l[i + 1].y - ay;
    double t = clampv(((x - ax) * bx + (y - ay) * by) / std::max(bx * bx + by * by, 1e-9), 0.0, 1.0);
    best = std::min(best, std::hypot(x - ax - bx * t, y - ay - by * t));
  }
  return best;
}
std::vector<V3> swing(V3 a, V3 da, V3 b, V3 db, double k) {
  const double L = len(b - a), t = std::acos(clampv(dot(da, db), -1.0, 1.0)),
               h = k * (t < 0.1 ? L / 3 : L * 0.6667 * std::tan(t / 4) / std::sin(t / 2));
  const V3 p = a + da * h, q = b - db * h;
  std::vector<V3> f;
  for (int i = 0; i <= 60; i++) {
    const double x = i / 60.0, y = 1 - x;
    f.push_back(a * (y * y * y) + p * (3 * y * y * x) + q * (3 * y * x * x) + b * (x * x * x));
  }
  return f;
}
static std::vector<V3> curve(const std::vector<V3>& p, bool closed) {  // Catmull-Rom through the points
  std::vector<V3> o;
  int n = (int)p.size(), seg = closed ? n : n - 1;
  auto at = [&](int i) { return closed ? p[(i + n) % n] : p[clampv(i, 0, n - 1)]; };
  for (int i = 0; i < seg; i++)
    for (int k = 0; k < 8; k++) {
      double t = k / 8.0, t2 = t * t, t3 = t2 * t;
      o.push_back((at(i - 1) * (-t3 + 2 * t2 - t) + at(i) * (3 * t3 - 5 * t2 + 2) + at(i + 1) * (-3 * t3 + 4 * t2 + t) +
                   at(i + 2) * (t3 - t2)) *
                  0.5);
    }
  o.push_back(closed ? p[0] : p.back());
  return o;
}
struct Line {
  std::vector<V3> p;
  double width, depth;
  bool river;
};
static std::vector<V3> points(const json& e) {
  std::vector<V3> v;
  for (auto& q : e["points"]) v.push_back({q[0], q[1], 0});
  return curve(v, e.value("closed", false));
}
static void buildTerrain(World& w, const json& j, const std::vector<Line>& lines) {
  Terrain& t = w.terrain;
  uint32_t seed = j.value("seed", 1u);
  t.cell = j.value("cell", 4.0);
  t.half = std::ceil(j.value("extent", w.size * 1.6) / t.cell) * t.cell;
  t.n = (int)std::lround(2 * t.half / t.cell) + 1;
  t.h.resize(size_t(t.n) * t.n);
  double amp = j.value("amplitude", 3.0), scale = j.value("scale", 60.0), edge = j.value("edge_height", 30.0),
         base = j.value("base", 0.0);
  const json feats = j.value("features", json::array());
  for (int b = 0; b < t.n; b++)
    for (int a = 0; a < t.n; a++) {
      double x = a * t.cell - t.half, y = b * t.cell - t.half, h = base + amp * fbm(x / scale, y / scale, seed);
      for (auto& f : feats) {
        double r = f.value("r", 0.0), d = std::hypot(x - f.value("x", 0.0), (y - f.value("y", 0.0)) * f.value("stretch", 1.0));
        std::string ty = f["type"];
        if (ty == "hill" && d < r) {
          double k = 1 - d * d / (r * r);
          h += f["h"].get<double>() * k * k;
        } else if (ty == "pit") {  // rectangle with sloping sides
          const double a = std::max(std::max(f["x0"].get<double>() - x, x - f["x1"].get<double>()), 0.0),
                       c = std::max(std::max(f["y0"].get<double>() - y, y - f["y1"].get<double>()), 0.0);
          const double k = clampv(1 - std::hypot(a, c) / f["blend"].get<double>(), 0.0, 1.0);
          h += (f["z"].get<double>() - h) * k;
        } else if (ty == "flat")
          h += (f["z"].get<double>() - h) * (1 - smooth((d - r) / f.value("blend", 15.0)));
        else if (ty == "mesa")
          h = std::max(h, h + (f["h"].get<double>()) *
                                  (1 - smooth((d + 3 * valueNoise(x / 9, y / 9, seed + 9) - r) / f.value("blend", 5.0))));
      }
      for (auto& l : lines) {
        double d = lineDist(l.p, x, y);
        if (l.river) h += (l.depth - h) * (1 - smooth((d - l.width / 2) / (l.width * 0.9)));
      }
      double e = (std::max(std::fabs(x), std::fabs(y)) * 0.6 + std::hypot(x, y) * 0.4 - w.size * 0.92) / (t.half - w.size * 0.92);
      if (e > 0)
        h += edge * std::pow(std::min(e, 1.3), 1.25) * (edge > 0 ? 0.75 + 0.6 * valueNoise(x / 45, y / 45, seed + 5) : 1);
      t.h[size_t(b) * t.n + a] = (float)(std::round(h * 256) / 256);  // rounded so every platform gets the same ground
    }
  const json pal = j.value("palette", json::object());
  auto pc = [&](const char* k, Color3 d) { return pal.contains(k) ? rgb(pal[k]) : d; };
  Color3 g1 = pc("grass", {104, 148, 72}), g2 = pc("grass2", {132, 166, 84}), rock = pc("rock", {128, 122, 114}),
         sand = pc("sand", {214, 196, 148}), dirt = pc("dirt", {158, 128, 92}), snow = pc("snow", {240, 244, 250});
  for (auto& l : lines) {
    if (l.river) continue;
    Path p;
    p.col = dirt;
    size_t m = l.p.size();
    bool closed = len(l.p[0] - l.p[m - 1]) < 1e-6;
    for (size_t i = 0; i < m; i++) {
      V3 a = l.p[i        ? i - 1
                 : closed ? m - 2
                          : 0],
         b = l.p[i + 1 < m ? i + 1
                 : closed  ? 1
                           : m - 1],
         d = norm(b - a), s{-d.y, d.x, 0};
      uint32_t q = closed && i == m - 1 ? 0 : (uint32_t)i;
      p.p.push_back(l.p[i] + s * (l.width / 2 * (0.82 + 0.36 * hash01(q, 1, seed))));
      p.p.push_back(l.p[i] - s * (l.width / 2 * (0.82 + 0.36 * hash01(q, 2, seed))));
    }
    w.paths.push_back(p);
  }
  double snowZ = j.value("snow_z", 1e9), sandTop = w.waterZ + j.value("sand_above", 0.8);
  t.col.resize(size_t(t.n - 1) * (t.n - 1) * 2);
  for (int b = 0; b < t.n - 1; b++)
    for (int a = 0; a < t.n - 1; a++)
      for (int k = 0; k < 2; k++) {
        double x = (a + (k ? 0.33 : 0.67)) * t.cell - t.half, y = (b + (k ? 0.67 : 0.33)) * t.cell - t.half;
        V3 n;
        double h = t.height(x, y, &n), rnd = hash01(a * 2 + k, b, seed + 77);
        Color3 c = mix(g1, g2, clampv(0.5 + 0.8 * valueNoise(x / 22, y / 22, seed + 3) + 0.25 * (rnd - 0.5), 0.0, 1.0));
        if (n.z < 0.86) c = mix(c, rock, smooth((0.86 - n.z) / 0.08));
        if (h > snowZ + 5 * valueNoise(x / 12, y / 12, seed + 4) && n.z > 0.62) c = snow;
        if (h < sandTop + 0.4 * rnd) c = sand;
        t.col[(size_t(b) * (t.n - 1) + a) * 2 + k] =
            mix(c, rnd > 0.5 ? Color3{255, 255, 255} : Color3{0, 0, 0}, 0.05 * std::fabs(rnd - 0.5) * 2);
      }
}
World World::load(const std::string& path) {
  static std::atomic<uint32_t> counter{1};
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot open map " + path);
  World w;
  w.uid = counter++;
  try {
    json j = json::parse(f);
    w.id = j["id"];
    w.name = j["name"];
    w.size = j["size"];
    w.spawnYaw = j["spawn_yaw_deg"].get<double>() * kPi / 180;
    w.waterZ = j.value("water_z", -1e9);
    if (j.contains("photographs"))
      w.light = path.substr(0, path.find_last_of("/\\") + 1) + "../" + j["photographs"].get<std::string>();
    w.wear = j.value("wear", 1.0), w.soil = j.value("soil_m", 0.0), w.groundLight = j.value("light_m", 100.0),
    w.rocky = j.value("rocky", false), w.hewn = j.value("hewn", false), w.lush = j.value("lush", 0.0),
    w.snowZ = j.at("terrain").value("snow_z", 1e9), w.lightDense = j.value("light_dense", 6.5),
    w.photoTrees = j.value("woods", false), w.dado = j.value("dado", true), w.earth = j.value("earth", false);
    if (j.contains("tile_m"))
      for (int i = 0; i < 13; i++) w.tile[i] = j["tile_m"][i];
    if (j.contains("theme")) {
      auto& t = j["theme"];
      auto c = [&](const char* k, Color3& o) {
        if (t.contains(k)) o = rgb(t[k]);
      };
      c("sky_top", w.theme.skyTop);
      c("sky_low", w.theme.skyLow);
      c("fog", w.theme.fog);
      c("water", w.theme.water);
      c("peak", w.theme.peak);
      if (t.contains("sun")) w.theme.sun = {t["sun"][0], t["sun"][1], t["sun"][2]};
      w.theme.fogDist = t.value("fog_dist", 700.0);
      w.theme.peaks = t.value("peaks", 1.0);
      w.theme.skySun = t.value("sky_sun_deg", 0.0);
      w.theme.night = t.value("night", false);
      if (t.contains("sun_light")) w.theme.sunLight = {t["sun_light"][0], t["sun_light"][1], t["sun_light"][2]};
    }
    w.theme.sun = norm(w.theme.sun);
    std::vector<Line> lines;
    for (auto& e : j.value("lines", json::array()))
      lines.push_back({points(e), e["width"], e.value("depth", 0.0), e["type"] == "river"});
    buildTerrain(w, j["terrain"], lines);
    // A small platform to start from, above the highest ground it covers.
    auto platform = [&](double x, double y, double yaw, double rise, int variant) {
      const double ca = std::cos(yaw), sa = std::sin(yaw);
      double top = std::max(w.ground(x, y), w.waterZ);
      for (double a : {-kPadHalf, 0.0, kPadHalf})
        for (double b : {-kPadHalf, 0.0, kPadHalf}) top = std::max(top, w.ground(x + a * ca - b * sa, y + a * sa + b * ca));
      PropDef pad;
      pad.type = "launch_pad";
      pad.pos = {x, y, top + rise};
      pad.yaw = yaw;
      pad.variant = variant;
      const size_t from = w.faces.size();
      addProp(w, pad);
      for (size_t f = from; f < w.faces.size() && !w.light.empty(); f++) {  // on photographic maps weathered like the rest
        const bool deck = std::fabs(w.faces[f].n.z) > .9;
        w.faces[f].mat = deck ? rWood : rRust, w.faces[f].c = deck ? Color3{122, 106, 86} : Color3{92, 60, 43};
      }
      return pad.pos;
    };
    w.spawn = platform(j["spawn"][0], j["spawn"][1], w.spawnYaw, 0.35, 0);

    struct Keep {
      double x, y, r;
    };
    std::vector<Keep> keep{{w.spawn.x, w.spawn.y, 7}};
    uint32_t seed = 1000;
    auto place = [&](const json& e) {
      PropDef p;
      p.type = e["type"];
      p.yaw = e.value("yaw_deg", 0.0) * kPi / 180;
      p.scale = e.value("scale", 1.0);
      p.w = e.value("width", 0.0);
      p.h = e.value("height", 0.0);
      p.len = e.value("length", 0.0);
      p.variant = e.value("variant", 0);
      p.seed = e.value("seed", ++seed);
      double x = e["at"][0], y = e["at"][1];
      p.pos = {x, y, e.contains("z") ? e["z"].get<double>() : w.ground(x, y) + e.value("lift", 0.0)};
      keep.push_back({x, y, e.value("clear", 5.0 * p.scale)});
      const size_t from = w.faces.size();
      addProp(w, p);
      if (!w.light.empty() && !j.contains("skins") && p.type.find("_gate") != std::string::npos)
        for (size_t f = from; f < w.faces.size(); f++) w.faces[f].mat = rSheet;  // painted metal and cloth
      return p;
    };
    for (auto& e : j.value("props", json::array())) place(e);
    for (auto& e : j.value("things", json::array())) {
      static const char* const names[kThings] = {"car",   "drum",  "drum_blue", "tyre", "desk",
                                                 "chair", "shelf", "barrier",   "trunk"};
      static const V3 sizes[kThings] = {{1.79, 4.38, 1.41}, {.56, .56, .88},  {.63, .64, .93},
                                        {.60, .16, .60},    {2.0, .95, .79},  {.57, .68, 1.01},
                                        {.51, .37, 1.13},   {1.55, .64, .83}, {4.05, 1.06, 1.06}};
      ThingAt t;
      const std::string type = e["type"];
      t.kind = uint8_t(std::find(names, names + kThings, type) - names);
      if (t.kind == kThings) throw std::runtime_error("unknown thing " + type);
      const double x = e["at"][0], y = e["at"][1];
      t.size = sizes[t.kind], t.scale = e.value("scale", 1.0);
      t.q = Quat::axis({0, 0, 1}, e.value("yaw_deg", 0.0) * kPi / 180);
      t.pos = {x, y, e.contains("z") ? e["z"].get<double>() : w.ground(x, y) - .01};
      if (e.value("lie", false)) {  // on its side
        t.pos += t.q.rot({0, t.size.z * t.scale / 2, t.size.y * t.scale / 2});
        t.q = t.q * Quat::axis({1, 0, 0}, kPi / 2);
      }
      auto box = [&](V3 c, V3 s) {  // what a drone hits; nothing draws it as long as the pictures are there
        std::vector<std::vector<V3>> f;
        auto P = [&](int a, int b, int d) { return t.pos + t.q.rot((c + V3{a * s.x / 2, b * s.y / 2, d * s.z / 2}) * t.scale); };
        f.push_back({P(-1, -1, -1), P(-1, 1, -1), P(1, 1, -1), P(1, -1, -1)}),
            f.push_back({P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1)});
        f.push_back({P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1)}),
            f.push_back({P(1, 1, -1), P(-1, 1, -1), P(-1, 1, 1), P(1, 1, 1)});
        f.push_back({P(-1, 1, -1), P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1)}),
            f.push_back({P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1)});
        w.addSolid(f, std::vector<Color3>(6, Color3{88, 80, 70}));
      };
      const V3 z = t.size;
      t.s0 = (uint32_t)w.solids.size();
      if (t.kind == tCar)
        box({0, 0, .47}, {1.70, 4.30, .86}), box({0, .1, 1.12}, {1.35, 2.3, .52});
      else if (t.kind == tChair)
        box({0, 0, .26}, {.46, .46, .52}), box({0, .2, .75}, {.44, .10, .46});
      else
        box({0, 0, z.z / 2}, z * (t.kind == tDrum || t.kind == tDrumBlue ? .88 : .94));
      keep.push_back({x, y, 1.5 * t.scale + 1});
      w.things.push_back(t);
    }
    for (auto& e : j.value("decals", json::array())) {
      const double a = e["yaw_deg"].get<double>() * kPi / 180;
      w.decals.push_back(
          {e["type"].get<uint8_t>(), {e["at"][0], e["at"][1], e["at"][2]}, {std::cos(a), std::sin(a), 0}, e["height"]});
    }
    for (auto& e : j.value("paved", json::array())) w.paved.push_back({e[0], e[1], e[2], e[3]});
    for (auto& e : j.value("built", json::array())) w.built.push_back({e[0], e[1], e[2], e[3]});
    for (auto& e : j.value("weeds", json::array())) w.weeds.push_back({{e[0], e[1], e[2]}, e[3], e[4]});
    std::vector<Gate> open;
    for (auto& e : j.value("gates", json::array())) {  // a gate is a prop with an opening
      PropDef p = place(e);
      Gate g;
      g.w = p.w;
      g.h = p.h;
      g.yaw = p.yaw;
      g.c = p.pos + V3{0, 0, e.value("sill", 0.0) + p.h / 2};
      open.push_back(g);
    }
    for (auto& e : j.value("tracks", json::array())) {
      Track t;
      t.id = e["id"], t.name = e["name"];
      for (auto& q : e["gates"]) {
        Gate g;
        if (q.contains("gate")) {
          g = open.at(q["gate"].get<size_t>());
          if (q.value("reverse", false)) g.yaw += kPi;
        } else {
          double x = q["at"][0], y = q["at"][1];
          const auto on = q.value("ground_at", std::vector<double>{x, y});
          g.c = {x, y, q["up"].get<double>() + w.ground(on.at(0), on.at(1))};
          g.yaw = q.value("yaw_deg", 0.0) * kPi / 180;
          g.pitch = q.value("pitch_deg", 0.0) * kPi / 180;
          g.w = q["width"], g.h = q["height"];
        }
        g.lap = t.gates.empty();
        t.gates.push_back(g);
      }
      // Nothing grows and nobody drops things where the line runs low.
      for (size_t i = 0; i < t.gates.size(); i++) {
        const Gate &a = t.gates[i], &b = t.gates[(i + 1) % t.gates.size()];
        for (auto& p : swing(a.c, a.dir(), b.c, b.dir()))
          if (p.z - w.ground(p.x, p.y) < 9 && len(p - V3{keep.back().x, keep.back().y, p.z}) > 1.5) keep.push_back({p.x, p.y, 3});
      }
      if (e.contains("start")) {
        t.pad = true;
        t.startYaw = e["start"][2].get<double>() * kPi / 180;
        t.start = platform(e["start"][0], e["start"][1], t.startYaw, 0.5, 1);
      }
      w.tracks.push_back(std::move(t));
    }
    uint32_t rs = 5000;
    for (auto& e : j.value("scatter", json::array())) {
      rs++;
      int want = e["count"], done = 0;
      double R = e.value("radius", w.size * 1.2), cx = e.value("x", 0.0), cy = e.value("y", 0.0), gap = e.value("gap", 3.0),
             off = e.value("path_gap", 2.0);
      double cluster = e.value("cluster", 0.0), slope = e.value("min_up", 0.8), hiz = e.value("max_z", 1e9);
      const json types = e["types"];
      bool small = e.value("small", false);
      for (int i = 0; i < want * 12 && done < want; i++) {
        double x = cx + (hash01(i, 1, rs) * 2 - 1) * R, y = cy + (hash01(i, 2, rs) * 2 - 1) * R;
        if (std::max(std::fabs(x), std::fabs(y)) < e.value("min_radius", 0.0)) continue;
        if (std::fabs(x) > w.terrain.half - 4 || std::fabs(y) > w.terrain.half - 4) continue;
        if (cluster && valueNoise(x / 28, y / 28, rs) < cluster - 0.5) continue;
        V3 n;
        double z = w.terrain.height(x, y, &n);
        if (z < w.waterZ + 0.5 || z > hiz || n.z < slope) continue;
        bool ok = true;
        for (auto& l : lines) ok = ok && lineDist(l.p, x, y) > l.width / 2 + off;
        double tilt = e.value("footprint", 0.0);  // buildings need fairly level ground
        for (int q = 0; q < 8 && tilt > 0 && ok; q++) {
          double g = w.ground(x + tilt * std::cos(q * kPi / 4), y + tilt * std::sin(q * kPi / 4));
          ok = std::fabs(g - z) < tilt * 0.22 && g > w.waterZ + 0.4;
        }
        for (auto& k : keep) ok = ok && std::hypot(x - k.x, y - k.y) > (small ? k.r * 0.5 : k.r + gap * 0.5);
        for (auto& t : w.tracks) ok = ok && (!t.pad || std::hypot(x - t.start.x, y - t.start.y) > 2);
        if (!ok) continue;
        PropDef p;
        p.type = types[size_t(hash01(i, 3, rs) * types.size()) % types.size()];
        p.pos = {x, y, z};
        p.yaw = hash01(i, 4, rs) * 2 * kPi;
        p.scale = e.value("scale", 1.0) * (e.contains("footprint") ? 1 : 0.75 + 0.5 * hash01(i, 5, rs));
        p.seed = rs * 1000 + i;
        addProp(w, p);
        if (!small) keep.push_back({x, y, gap * 0.5});
        done++;
      }
    }
    if (j.contains("skins")) {
      static const char* const names[] = {"concrete", "floor", "plaster", "office", "brick", "rust",
                                          "sheet",    "wood",  "tiles",   "roof",   "rubble"};
      const json& q = j["skins"];
      Skins k;
      auto pick = [&](const char* n, Real& o) {
        for (int i = 0; i < rEnd - rConcrete; i++)
          if (q.value(n, "") == names[i]) o = Real(rConcrete + i);
      };
      pick("masonry", k.masonry), pick("tiles", k.tiles), pick("path", k.path);
      k.corrugated = q.value("corrugated", true), k.colour = q.value("colour", k.colour), k.bright = q.value("bright", k.bright);
      for (auto& f : w.faces) w.own.push_back({f.c, f.mat});
      photograph(w, k);
    }
  } catch (json::exception& e) { throw std::runtime_error(path + ": " + e.what()); }
  w.buildGrid();
  for (auto& t : w.tracks)
    for (auto& g : t.gates) fitGate(w, g);
  return w;
}
void fitGate(const World& w, Gate& g) {
  constexpr int N = 128;
  constexpr double kFar = 12;
  const V3 f = g.dir(), s = g.side(), u = g.up();
  auto plain = [&](int k) {  // from the middle to the edge of the rectangle
    const double a = 2 * kPi * k / N;
    return std::min(g.w / 2 / std::max(1e-9, std::fabs(std::cos(a))), g.h / 2 / std::max(1e-9, std::fabs(std::sin(a))));
  };
  std::array<double, N> r;
  auto feel = [&](double deep, int step) {  // how many of the rays end close to where the rectangle does
    int near = 0;
    for (int k = 0; k < N; k += step) {
      const double a = 2 * kPi * k / N;
      V3 n;
      Color3 c;
      if (!w.raycast(g.c + f * deep, s * std::cos(a) + u * std::sin(a), kFar, r[k], n, c)) r[k] = 1e9;
      near += r[k] > plain(k) * 0.45 && r[k] < plain(k) * 1.65 + 0.3;
    }
    return near * step;
  };
  g.rim.clear(), g.deep = 0;
  int near = feel(0, 1);
  if (near < N * 0.9 && !g.lap) {  // in front of a hole or behind it? The lap clock stays where it is
    double best = 0;
    for (double d : {0.3, -0.3, 0.6, -0.6, 0.9, -0.9, 1.2, -1.2, 1.5, -1.5}) {
      V3 n;
      double x;
      Color3 c;
      if (w.raycast(g.c, f * (d > 0 ? 1 : -1), std::fabs(d) + 0.2, x, n, c)) continue;
      if (feel(d, 4) >= N * 0.97) {
        best = d;
        break;
      }
    }
    near = feel(best, 1);
    g.deep = best;
    if (best == 0 && near < N * 0.62) {  // a hole in a sloping roof: its outline as seen along the way through it
      const auto flat = r;
      auto all = r;
      for (double d = -1.5; d < 1.6; d += 0.25) {
        feel(d, 1);
        for (int i = 0; i < N; i++) all[i] = std::min(all[i], r[i] > plain(i) * 0.45 ? r[i] : 1e9);
      }
      int tight = 0;
      for (int i = 0; i < N; i++) tight += all[i] < plain(i) * 1.65 + 0.3;
      r = flat;
      if (tight >= N * 0.97) r = all, near = tight;
    }
  }
  std::array<double, N> k;
  int ends = 0;
  for (int i = 0; i < N; i++) k[i] = r[i] / plain(i), ends += r[i] < 1e8;
  std::sort(k.begin(), k.end());
  bool step = false;  // past the end of a post the view opens at once, the edge of an opening goes on
  for (int i = 0; i < N; i++) {
    const double a = std::min(r[i], kFar), b = std::min(r[(i + 1) % N], kFar);
    step |= std::max(a, b) > 1.6 * std::min(a, b);
  }
  // A whole opening, or a gate that has walls only on some sides: there it keeps its straight edges.
  const bool whole = near >= N * 0.97 || (ends >= N * 0.9 && k[N / 2] < 2.1 && k[N * 4 / 5] < 2.6 && !step);
  if (!whole && near < N * 0.62) return void(g.deep = 0);
  auto loose = [&](int i) { return whole ? r[i] > 1e8 : r[i] > plain(i) * 1.45 + 0.2; };
  bool open = false;
  double most[4];  // right, up, left, down: how far it may go there. No further than the rectangle where nothing is
  for (int q = 0; q < 4; q++) most[q] = loose(q * N / 4) ? plain(q * N / 4) : std::max(r[q * N / 4], plain(q * N / 4));
  for (int i = 0; i < N; i++) open |= loose(i);
  for (int i = 0; i < N && open; i++) {
    const double a = 2 * kPi * i / N, x = std::cos(a), y = std::sin(a);
    r[i] =
        std::min({r[i], most[x > 0 ? 0 : 2] / std::max(1e-9, std::fabs(x)), most[y > 0 ? 1 : 3] / std::max(1e-9, std::fabs(y))});
  }
  // Something thin in the way, a cable or a lamp, is no edge.
  std::array<double, N> hi, lo;
  auto at = [](const std::array<double, N>& v, int i) { return v[(i + N) % N]; };
  for (int i = 0; i < N; i++) hi[i] = std::max({at(r, i - 2), at(r, i - 1), r[i], at(r, i + 1), at(r, i + 2)});
  for (int i = 0; i < N; i++) lo[i] = std::min({at(hi, i - 2), at(hi, i - 1), hi[i], at(hi, i + 1), at(hi, i + 2)});
  for (int i = 0; i < N; i++)
    if (r[i] < lo[i] * 0.85) r[i] = lo[i];
  using P = std::array<double, 2>;
  std::vector<P> p;
  auto dot2 = [&](int i) {
    const double a = 2 * kPi * i / N, q = r[(i + N) % N];
    return P{q * std::cos(a), q * std::sin(a)};
  };
  for (int i = 0; i < N; i++) {
    const P a = dot2(i - 1), b = dot2(i), c = dot2(i + 1), d = dot2(i + 2);
    p.push_back(b);
    // A corner between two rays: where the edges on both sides meet.
    const double ux = b[0] - a[0], uy = b[1] - a[1], vx = c[0] - d[0], vy = c[1] - d[1], det = ux * vy - uy * vx;
    if (std::fabs(det) < 0.2 * std::hypot(ux, uy) * std::hypot(vx, vy)) continue;
    const double t = ((c[0] - b[0]) * vy - (c[1] - b[1]) * vx) / det, e = ((c[0] - b[0]) * uy - (c[1] - b[1]) * ux) / det;
    const double gap = std::hypot(c[0] - b[0], c[1] - b[1]);
    if (t > 0 && e > 0 && t * std::hypot(ux, uy) < gap && e * std::hypot(vx, vy) < gap)
      p.push_back({b[0] + ux * t, b[1] + uy * t});
  }
  for (bool gone = true; gone;) {  // points on a straight edge are not needed
    gone = false;
    for (size_t i = 0; i < p.size() && p.size() > 4; i++) {
      const P &a = p[(i + p.size() - 1) % p.size()], &b = p[i], &c = p[(i + 1) % p.size()];
      const double x = c[0] - a[0], y = c[1] - a[1], l = std::hypot(x, y);
      if (l < 1e-6 || std::fabs((b[0] - a[0]) * y - (b[1] - a[1]) * x) / l < 0.012) p.erase(p.begin() + i), gone = true;
    }
  }
  for (auto& q : p) g.rim.push_back({(float)q[0], (float)q[1]});
}
bool inRim(const Gate& g, double x, double y) {
  bool in = false;
  for (size_t i = 0, j = g.rim.size() - 1; i < g.rim.size(); j = i++) {
    const auto &a = g.rim[i], &b = g.rim[j];
    if ((a[1] > y) != (b[1] > y) && x < (b[0] - a[0]) * (y - a[1]) / (b[1] - a[1]) + a[0]) in = !in;
  }
  return in;
}
bool passes(const Gate& g, V3 a, V3 b) {
  if (!g.rim.empty()) {
    const V3 f = g.dir(), m = g.c + f * g.deep;
    const double da = dot(a - m, f), db = dot(b - m, f);
    if (da < 0 && db >= 0) {
      const V3 p = a + (b - a) * (da / (da - db)) - m;
      if (inRim(g, dot(p, g.side()), dot(p, g.up()))) return true;
    }
  }
  const V3 f = g.dir();
  double da = dot(a - g.c, f), db = dot(b - g.c, f);
  if (!(da < 0 && db >= 0)) return false;
  V3 p = a + (b - a) * (da / (da - db)) - g.c;
  return std::fabs(dot(p, g.side())) <= g.w / 2 && std::fabs(dot(p, g.up())) <= g.h / 2;
}
void updateLap(const std::vector<Gate>& gates, LapState& s, V3 a, V3 b, int64_t tick, int64_t took) {
  if (gates.empty()) return;
  if (took > 1) {
    const V3 f = gates[0].dir();
    const double da = dot(a - gates[0].c, f), db = dot(b - gates[0].c, f);
    if (da < 0 && db >= 0) tick -= std::lround(took * db / (db - da));
  }
  if (s.next && passes(gates[0], a, b)) {
    s.start = tick, s.next = 1 % (int)gates.size();
    return;
  }
  if (!passes(gates[s.next], a, b)) return;
  if (s.next == 0) {
    if (s.start >= 0) {
      s.laps++;
      s.last = tick - s.start;
      if (!s.best || s.last < s.best) s.best = s.last;
    }
    s.start = tick;
  }
  s.next = (s.next + 1) % (int)gates.size();
}
}  // namespace fpv
