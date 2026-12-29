#include "route.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_map>
namespace fpv {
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
std::vector<V3> planLeg(const World& w, V3 a, V3 da, V3 b, V3 db, double want, const std::atomic<bool>* stop) {
  const double L = len(b - a);
  for (double r = want; r > want * 0.45; r *= 0.8) {
    auto off = [&](V3 c, V3 d) {  // a straight bit before and after each opening
      if (len(d) < 0.1) return c;
      for (double s = std::min(4.0, L * 0.25); s > 0.4; s *= 0.75)
        if (clearLine(w, c + d * std::min(0.4, s), c + d * s, r)) return c + d * s;
      return c;
    };
    V3 s = off(a, da), e = off(b, db * -1);
    std::vector<V3> p;
    if (clearLine(w, s, e, r))
      p = {s, e};
    else
      p = search(w, s, e, r, clampv(L / 60, 0.7, 2.0), stop);
    if (stop && *stop) return {};
    if (p.empty()) p = search(w, s, e, r, 0.6, stop);
    if (p.empty()) continue;
    std::vector<V3> k{p[0]};  // pull tight: skip points that can be seen past
    for (size_t i = 0; i + 1 < p.size();) {
      size_t j = p.size() - 1;
      while (j > i + 1 && !clearLine(w, p[i], p[j], r)) j--;
      k.push_back(p[j]);
      i = j;
    }
    k.insert(k.begin(), a);
    k.push_back(b);
    std::vector<V3> f{a};  // even points, about one per metre
    std::vector<char> pin{1};
    const double ds = clampv(L / 40, 0.4, 1.0);
    for (size_t i = 1; i < k.size(); i++) {
      double l = len(k[i] - k[i - 1]);
      int n = std::max(1, (int)std::ceil(l / ds));
      if (l < 1e-6) continue;
      for (int j = 1; j <= n; j++) {
        f.push_back(k[i - 1] + (k[i] - k[i - 1]) * (double(j) / n));
        pin.push_back(i == 1 || i + 1 == k.size() || (i + 2 == k.size() && j == n));
      }
    }
    for (int it = 0; it < 80; it++)  // round the corners as far as there is room
      for (size_t i = 1; i + 1 < f.size(); i++) {
        if (pin[i]) continue;
        V3 c = f[i] + ((f[i - 1] + f[i + 1]) * 0.5 - f[i]) * 0.6;
        if (!hits(w, c, r)) f[i] = c;
      }
    return f;
  }
  return {};
}
static V3 dirOf(const Gate& g) { return {std::cos(g.yaw), std::sin(g.yaw), 0}; }
static double room(const Gate& a, double r) { return std::min(r, std::min(a.w, a.h) * 0.36); }
void RoutePlanner::cancel() {
  stop_ = true;
  if (t_.joinable()) t_.join();
  if (d_.joinable()) d_.join();
  stop_ = detouring_ = false;
  legs_.clear();
  own_ = nullptr;
  ownGate_ = -1;
}
void RoutePlanner::start(const World& w, std::vector<Gate> g, double r) {
  cancel();
  g_ = std::move(g);
  r_ = r;
  if (g_.empty()) return;
  if (!w_ || w_->uid != w.uid) w_ = std::make_shared<World>(w);
  legs_.resize(g_.size() + 1);
  auto all = [this] {
    const size_t n = g_.size();
    for (size_t k = 0; k <= n && !stop_; k++) {
      size_t i = k ? k % n : 0, slot = k ? i : n;  // first the way to the start line, then lap order
      const Gate &b = g_[i], &a = g_[(i + n - 1) % n];
      V3 from = k ? a.c : w_->spawn + V3{0, 0, r_ + 0.8};
      auto p = std::make_shared<std::vector<V3>>(
          planLeg(*w_, from, k ? dirOf(a) : V3{}, b.c, dirOf(b), k ? std::min(room(a, r_), room(b, r_)) : room(b, r_), &stop_));
      std::lock_guard<std::mutex> l(mu_);
      legs_[slot] = p;
    }
  };
#ifdef __EMSCRIPTEN__
  all();  // no threads there; it takes well under a second
#else
  t_ = std::thread(all);
#endif
}
void RoutePlanner::detour(V3 from, int gate) {
#ifdef __EMSCRIPTEN__
  return;
#endif
  if (detouring_ || gate < 0 || gate >= (int)g_.size()) return;
  if (d_.joinable()) d_.join();
  detouring_ = true;
  d_ = std::thread([this, from, gate] {
    auto p = std::make_shared<std::vector<V3>>(planLeg(*w_, from, {}, g_[gate].c, dirOf(g_[gate]), room(g_[gate], r_), &stop_));
    std::lock_guard<std::mutex> l(mu_);
    if (!p->empty()) own_ = p, ownGate_ = gate;
    detouring_ = false;
  });
}
std::shared_ptr<const std::vector<V3>> RoutePlanner::planned(int gate) {
  std::lock_guard<std::mutex> l(mu_);
  return gate < 0 || gate + 1 >= (int)legs_.size() ? nullptr : legs_[gate];
}
std::shared_ptr<const std::vector<V3>> RoutePlanner::leg(int gate, bool firstLap) {
  std::lock_guard<std::mutex> l(mu_);
  if (gate < 0 || gate + 1 >= (int)legs_.size()) return nullptr;
  if (own_ && ownGate_ == gate) return own_;
  return legs_[gate == 0 && firstLap ? legs_.size() - 1 : gate];
}
}  // namespace fpv
