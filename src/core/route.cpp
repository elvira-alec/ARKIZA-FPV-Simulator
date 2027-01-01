#include "route.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <queue>
#include <unordered_map>
namespace fpv {
void calmDown();  // the thread that calls it steps back behind the others
static bool hits(const World& w, V3 p, double r) {
  V3 n;
  double d;
  return p.z < w.waterZ + r || std::max(std::fabs(p.x), std::fabs(p.y)) > w.size || w.contact(p, r, n, d);
}
static bool clearLine(const World& w, V3 a, V3 b, double r) {
  double l = len(b - a);
  int n = std::max(1, (int)std::ceil(l / (r * 0.6)));
  for (int i = 0; i <= n; i++)
    if (hits(w, a + (b - a) * (double(i) / n), r)) return false;
  return true;
}
static std::vector<V3> search(const World& w, V3 a, V3 b, double r, double cell, const std::atomic<bool>* stop) {
  const double margin = 30, hi = std::max(a.z, b.z) + 3;
  V3 lo{std::min(a.x, b.x) - margin, std::min(a.y, b.y) - margin, std::min(a.z, b.z) - margin};
  int nx = int((std::fabs(a.x - b.x) + 2 * margin) / cell) + 2, ny = int((std::fabs(a.y - b.y) + 2 * margin) / cell) + 2,
      nz = int((std::fabs(a.z - b.z) + 2 * margin) / cell) + 2;
  auto at = [&](int i, int j, int k) { return lo + V3{i * cell, j * cell, k * cell}; };
  auto id = [&](V3 p) {
    int i = (int)std::lround((p.x - lo.x) / cell), j = (int)std::lround((p.y - lo.y) / cell),
        k = (int)std::lround((p.z - lo.z) / cell);
    return (int64_t(k) * ny + j) * nx + i;
  };
  struct Node {
    float g = 1e30f;
    int64_t from = -1;
    int8_t state = 0;  // 1 free, 2 blocked, 3 done
  };
  std::unordered_map<int64_t, Node> m;
  using Q = std::pair<float, int64_t>;
  std::priority_queue<Q, std::vector<Q>, std::greater<Q>> q;
  const int64_t s = id(a), t = id(b);
  m[s].g = 0;
  q.push({0, s});
  for (int steps = 0; !q.empty() && steps < 400000; steps++) {
    if (stop && *stop) return {};
    int64_t c = q.top().second;
    q.pop();
    Node& cn = m[c];
    if (cn.state == 3) continue;
    cn.state = 3;
    const float cg = cn.g;
    if (c == t) {
      std::vector<V3> p{b};
      for (int64_t x = m[c].from; x >= 0 && x != s; x = m[x].from)
        p.push_back(at(int(x % nx), int(x / nx % ny), int(x / nx / ny)));
      p.push_back(a);
      std::reverse(p.begin(), p.end());
      return p;
    }
    int ci = int(c % nx), cj = int(c / nx % ny), ck = int(c / nx / ny);
    for (int dk = -1; dk <= 1; dk++)
      for (int dj = -1; dj <= 1; dj++)
        for (int di = -1; di <= 1; di++) {
          int i = ci + di, j = cj + dj, k = ck + dk;
          if ((!di && !dj && !dk) || i < 0 || j < 0 || k < 0 || i >= nx || j >= ny || k >= nz) continue;
          int64_t n = (int64_t(k) * ny + j) * nx + i;
          Node& nn = m[n];
          if (nn.state >= 2) continue;
          V3 p = at(i, j, k);
          if (!nn.state) nn.state = n != t && hits(w, p, r) ? 2 : 1;
          if (nn.state == 2) continue;
          double step = cell * std::sqrt(double(di * di + dj * dj + dk * dk));
          float g = cg + float(step * (1 + 0.06 * std::max(0.0, p.z - hi)));  // over the top only if it pays
          if (g >= nn.g) continue;
          if (hits(w, at(ci, cj, ck) + (p - at(ci, cj, ck)) * 0.5, r) && c != s && n != t) continue;
          nn.g = g;
          nn.from = c;
          q.push({g + float(len(p - b)), n});
        }
  }
  return {};
}
// Distance kept at a point: full room on the way, less where a narrow opening asks for it.
struct Room {
  V3 a, b;
  double ra, rb, r;
  double at(V3 p) const {
    return std::min({r, ra + 0.35 * std::max(0.0, len(p - a) - 1.5), rb + 0.35 * std::max(0.0, len(p - b) - 1.5)});
  }
};
static bool clearPath(const World& w, const std::vector<V3>& f, const Room& m) {
  for (size_t i = 0; i + 1 < f.size(); i++) {
    const int n = std::max(1, (int)std::ceil(len(f[i + 1] - f[i]) / 0.15));
    for (int k = 0; k < n; k++) {
      V3 p = f[i] + (f[i + 1] - f[i]) * (double(k) / n);
      if (hits(w, p, m.at(p))) return false;
    }
  }
  return f.size() > 1;
}
static std::vector<V3> even(const std::vector<V3>& f, double ds) {  // same way, points at equal distances
  double l = 0;
  for (size_t i = 1; i < f.size(); i++) l += len(f[i] - f[i - 1]);
  const int n = std::max(6, (int)std::lround(l / ds));
  std::vector<V3> o{f[0]};
  double s = 0;
  size_t i = 1;
  for (int k = 1; k < n; k++) {
    const double want = l * k / n;
    while (i + 1 < f.size() && s + len(f[i] - f[i - 1]) < want) s += len(f[i] - f[i - 1]), i++;
    const double q = len(f[i] - f[i - 1]);
    o.push_back(f[i - 1] + (f[i] - f[i - 1]) * clampv((want - s) / std::max(q, 1e-9), 0.0, 1.0));
  }
  o.push_back(f.back());
  return o;
}
double tightest(const std::vector<V3>& f) {  // smallest radius of turn, over about 2 m of the way
  double best = 1e9;
  for (size_t i = 1; i + 1 < f.size(); i++) {
    size_t a = i, b = i;
    while (a > 0 && len(f[a] - f[i]) < 1) a--;
    while (b + 1 < f.size() && len(f[b] - f[i]) < 1) b++;
    if (len(f[a] - f[i]) < 0.6 || len(f[b] - f[i]) < 0.6) continue;
    V3 u = f[i] - f[a], v = f[b] - f[i], c = f[b] - f[a];
    double s = len(cross(u, v));
    if (dot(u, v) < 0 && s < 1e-3) return 0;
    if (s > 1e-6) best = std::min(best, len(u) * len(v) * len(c) / (2 * s));
  }
  return best;
}
// Least bending through y: minimises sum (x - y)^2 + k * (second difference)^2. The ends and the points next to
// them stay, which keeps the direction there. Banded elimination, five numbers per row.
static void relax(std::vector<V3>& f, double k, bool freeStart) {
  const int n = (int)f.size(), lo = freeStart ? 1 : 2, hi = n - 3, m = hi - lo + 1;
  if (m < 1) return;
  std::vector<std::array<double, 3>> A(m, {1, 0, 0});  // the matrix is symmetric: diagonal and two above
  std::vector<V3> y(f.begin() + lo, f.begin() + hi + 1);
  static const double w[3] = {1, -2, 1};
  for (int c = 1; c + 1 < n; c++)  // every bend adds to the rows of its three points
    for (int p = 0; p < 3; p++)
      for (int q = 0; q < 3; q++) {
        const int i = c - 1 + p - lo, j = c - 1 + q - lo;
        if (i < 0 || i >= m) continue;
        if (j < 0 || j >= m)
          y[i] = y[i] - f[c - 1 + q] * (k * w[p] * w[q]);
        else if (j >= i)
          A[i][j - i] += k * w[p] * w[q];
      }
  for (int i = 0; i < m; i++)
    for (int e = 1; e <= 2 && i + e < m; e++) {
      const double g = A[i][e] / A[i][0];
      for (int c = e; c <= 2; c++) A[i + e][c - e] -= g * A[i][c];
      y[i + e] = y[i + e] - y[i] * g;
    }
  for (int i = m - 1; i >= 0; i--) {
    for (int e = 1; e <= 2 && i + e < m; e++) y[i] = y[i] - y[i + e] * A[i][e];
    y[i] = y[i] * (1 / A[i][0]);
  }
  std::copy(y.begin(), y.end(), f.begin() + lo);
}
// Bends the line as little as possible while everything keeps its distance. Empty if that did not work out.
static std::vector<V3> smoothWay(const World& w, std::vector<V3> f, V3 da, V3 db, const Room& m, bool soft,
                                 const std::atomic<bool>* stop) {
  double l = 0;
  for (size_t i = 1; i < f.size(); i++) l += len(f[i] - f[i - 1]);
  const double ds = clampv(l / 60, 0.3, 0.6);
  std::vector<V3> best;
  double bestR = -1;
  for (int it = 0; it < 160; it++) {
    if (stop && *stop) return {};
    if (it % 10 == 0) f = even(f, ds);
    const size_t n = f.size();
    const double step = len(f[1] - f[0]), last = len(f[n - 1] - f[n - 2]);
    if (len(da) > 0.1) f[1] = f[0] + da * step;
    f[n - 2] = f[n - 1] - db * last;
    // From a stiff line to one that gives way. A way that was found with some trouble is stiffened slowly instead, so
    // that it stays on its side of the walls.
    const int stage = soft ? 7 - it / 20 : it / 10 % 8;
    relax(f, 3000 / std::pow(ds, 4) * 0.02 * std::pow(0.33, stage), len(da) < 0.1);
    for (int rep = 0; rep < 3; rep++)
      for (size_t i = 1; i + 1 < n; i++) {
        V3 nn;
        double d;
        const double r = m.at(f[i]) + 0.12;
        if (w.contact(f[i], r, nn, d)) f[i] += nn * std::min(d, 0.5);
        f[i].z = std::max(f[i].z, w.waterZ + r);
      }
    std::vector<V3> g = f;
    relax(g, 0.6, len(da) < 0.1);
    const double r = tightest(g);
    if (r > bestR && clearPath(w, g, m)) best = g, bestR = r;
    if (bestR > 6 && it > 20) break;
  }
  return best;
}
std::vector<V3> planLeg(const World& w, V3 a, V3 da, V3 b, V3 db, double want, double atA, double atB,
                        const std::atomic<bool>* stop) {
  const double L = len(b - a);
  const bool free = len(da) < 0.1;
  std::vector<V3> best, loose;
  double score = 1e18;
  for (double r = want; r > want * 0.6; r *= 0.85) {
    const Room m{a, b, std::min(atA, r), std::min(atB, r), r};
    auto take = [&](std::vector<V3> f, double extra) {
      if (f.empty()) return;
      double l = 0;
      for (size_t i = 1; i < f.size(); i++) l += len(f[i] - f[i - 1]);
      const double s = l * extra + 60 / std::max(tightest(f), 0.3);
      if (s < score) score = s, best = std::move(f);
    };
    // First the curve that a pilot would draw between the two openings, tighter or wider.
    const V3 u = norm(b - a), s = free ? norm(u * 2 - db) : da;
    for (double k : {1.0, 0.75, 1.4, 2.0}) {
      const std::vector<V3> f = swing(a, s, b, db, k);
      if (clearPath(w, f, m))
        take(even(f, clampv(L / 60, 0.3, 0.6)), 1);
      else
        take(smoothWay(w, f, da, db, m, false, stop), 1);
      if (stop && *stop) return {};
    }
    // Then the shortest way round whatever is there, bent into shape.
    if (score > L * 1.6 + 20) {
      auto off = [&](V3 c, V3 d) {
        if (len(d) < 0.1) return c;
        for (double x = std::min(5.0, L * 0.3); x > 0.4; x *= 0.75)
          if (clearLine(w, c + d * std::min(0.4, x), c + d * x, m.at(c + d * x) * 0.9)) return c + d * x;
        return c;
      };
      const V3 e = off(a, da), g = off(b, db * -1);
      std::vector<V3> p = clearLine(w, e, g, r) ? std::vector<V3>{e, g} : search(w, e, g, r, clampv(L / 60, 0.7, 2.0), stop);
      if (stop && *stop) return {};
      if (p.empty()) p = search(w, e, g, r, 0.6, stop);
      if (!p.empty()) {
        std::vector<V3> k{a};  // pull tight: skip points that can be seen past
        k.push_back(p[0]);
        for (size_t i = 0; i + 1 < p.size();) {
          size_t j = p.size() - 1;
          while (j > i + 1 && !clearLine(w, p[i], p[j], r)) j--;
          k.push_back(p[j]);
          i = j;
        }
        k.push_back(b);
        take(smoothWay(w, k, da, db, m, true, stop), 1);
        loose = k;
      }
    }
    if (!best.empty()) return best;
  }
  return free ? loose : std::vector<V3>{};
}
static double room(const Gate& a, double r) { return std::min(r, std::min(a.w, a.h) * 0.36); }
std::vector<V3> planLeg(const World& w, const Gate& a, const Gate& b, double r, const std::atomic<bool>* stop) {
  return planLeg(w, a.c, a.dir(), b.c, b.dir(), r, room(a, r), room(b, r), stop);
}
void RoutePlanner::cancel() {
  stop_ = true;
  if (t_.joinable()) t_.join();
  if (d_.joinable()) d_.join();
  stop_ = detouring_ = false;
  legs_.clear();
  own_ = nullptr;
  ownGate_ = -1;
}
void RoutePlanner::start(const World& w, std::vector<std::vector<Gate>> g, double r) {
  cancel();
  g_ = std::move(g);
  r_ = r;
  on_ = 0;
  if (g_.empty()) return;
  if (!w_ || w_->uid != w.uid) w_ = std::make_shared<World>(w);
  for (auto& t : g_) legs_.emplace_back(t.size());
  auto all = [this] {
    for (size_t t = 0; t < g_.size(); t++)
      for (size_t k = 1, n = g_[t].size(); k <= n && !stop_; k++) {
        auto p = std::make_shared<std::vector<V3>>(planLeg(*w_, g_[t][k - 1], g_[t][k % n], r_, &stop_));
        std::lock_guard<std::mutex> l(mu_);
        legs_[t][k % n] = p;
      }
  };
#ifdef __EMSCRIPTEN__
  all();  // no threads there
#else
  t_ = std::thread([all] { calmDown(), all(); });  // flying comes first
#endif
}
void RoutePlanner::use(int track) {
  std::lock_guard<std::mutex> l(mu_);
  on_ = track, own_ = nullptr, ownGate_ = -1;
}
void RoutePlanner::detour(V3 from, int gate) {
#ifdef __EMSCRIPTEN__
  return;
#endif
  if (detouring_ || on_ >= g_.size() || gate < 0 || gate >= (int)g_[on_].size()) return;
  if (d_.joinable()) d_.join();
  detouring_ = true;
  d_ = std::thread([this, from, gate, t = on_] {
    const Gate& g = g_[t][gate];
    auto p = std::make_shared<std::vector<V3>>(planLeg(*w_, from, {}, g.c, g.dir(), r_, r_ * 0.5, room(g, r_), &stop_));
    std::lock_guard<std::mutex> l(mu_);
    if (!p->empty() && t == on_) own_ = p, ownGate_ = gate;
    detouring_ = false;
  });
}
std::shared_ptr<const std::vector<V3>> RoutePlanner::planned(int gate) {
  std::lock_guard<std::mutex> l(mu_);
  return on_ >= legs_.size() || gate < 0 || gate >= (int)legs_[on_].size() ? nullptr : legs_[on_][gate];
}
std::shared_ptr<const std::vector<V3>> RoutePlanner::leg(int gate) {
  {
    std::lock_guard<std::mutex> l(mu_);
    if (own_ && ownGate_ == gate) return own_;
  }
  return planned(gate);
}
}  // namespace fpv
