#include "world.h"
#include <fstream>
#include <stdexcept>
#include "../../third_party/json.hpp"
namespace fpv {
using nlohmann::json;
static V3 v3(const json& a) { return {a[0], a[1], a[2]}; }
static Color3 col(const json& e, Color3 d) {
  if (!e.contains("color")) return d;
  auto& c = e["color"];
  return {c[0], c[1], c[2]};
}
static void addBox(World& w, V3 c, V3 size, double yaw, Color3 k) {
  w.boxes.push_back({c, size * 0.5, yaw, k, std::cos(yaw), std::sin(yaw)});
}
World World::load(const std::string& path) {
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot open map " + path);
  World w;
  try {
    json j = json::parse(f);
    w.id = j["id"];
    w.name = j["name"];
    w.size = j["size"];
    w.spawn = v3(j["spawn"]);
    w.spawnYaw = j["spawn_yaw_deg"].get<double>() * kPi / 180;
    if (j.contains("ground")) w.ground = {j["ground"][0], j["ground"][1], j["ground"][2]};
    for (auto& e : j.value("boxes", json::array()))
      addBox(w, v3(e["center"]), v3(e["size"]), e.value("yaw_deg", 0.0) * kPi / 180, col(e, {}));
    for (auto& e : j.value("poles", json::array()))
      w.poles.push_back({v3(e["base"]), e["radius"], e["height"], col(e, {200, 80, 60})});
    for (auto& e : j.value("gates", json::array())) {
      Gate g;
      g.c = v3(e["center"]);
      g.yaw = e["yaw_deg"].get<double>() * kPi / 180;
      g.w = e["width"];
      g.h = e["height"];
      g.t = e.value("thickness", 0.15);
      g.lap = e.value("lap", false);
      Color3 k = col(e, {230, 120, 30});
      V3 side{-std::sin(g.yaw), std::cos(g.yaw), 0};
      double o = g.w / 2 + g.t / 2;
      addBox(w, g.c + side * o, {g.t, g.t, g.h + 2 * g.t}, g.yaw, k);
      addBox(w, g.c - side * o, {g.t, g.t, g.h + 2 * g.t}, g.yaw, k);
      addBox(w, g.c + V3{0, 0, g.h / 2 + g.t / 2}, {g.t, g.w, g.t}, g.yaw, k);
      addBox(w, g.c - V3{0, 0, g.h / 2 + g.t / 2}, {g.t, g.w, g.t}, g.yaw, k);
      double leg = g.c.z - g.h / 2 - g.t;  // legs down to the ground
      if (leg > 0.05)
        for (int s = -1; s <= 1; s += 2) {
          V3 p = g.c + side * (o * s);
          p.z = leg / 2;
          addBox(w, p, {g.t, g.t, leg}, g.yaw, k);
        }
      w.gates.push_back(g);
    }
  } catch (json::exception& e) { throw std::runtime_error(path + ": " + e.what()); }
  return w;
}
bool World::contact(V3 p, double r, V3& n, double& depth) const {
  depth = 0;
  if (p.z < r) {
    depth = r - p.z;
    n = {0, 0, 1};
  }
  for (auto& b : boxes) {
    double dz = p.z - b.c.z;
    if (std::fabs(dz) > b.h.z + r) continue;
    double dx = p.x - b.c.x, dy = p.y - b.c.y, lx = dx * b.cs + dy * b.sn;
    if (std::fabs(lx) > b.h.x + r) continue;
    double ly = -dx * b.sn + dy * b.cs;
    if (std::fabs(ly) > b.h.y + r) continue;
    V3 l{lx, ly, dz}, q{clampv(lx, -b.h.x, b.h.x), clampv(ly, -b.h.y, b.h.y), clampv(dz, -b.h.z, b.h.z)}, d = l - q;
    double dist = len(d), dep;
    V3 ln;
    if (dist > 1e-9) {
      if (dist >= r) continue;
      dep = r - dist;
      ln = d * (1 / dist);
    } else {
      double m[3] = {b.h.x - std::fabs(lx), b.h.y - std::fabs(ly), b.h.z - std::fabs(dz)};
      int k = m[0] < m[1] ? (m[0] < m[2] ? 0 : 2) : (m[1] < m[2] ? 1 : 2);
      ln[k] = l[k] < 0 ? -1 : 1;
      dep = m[k] + r;
    }
    if (dep > depth) {
      depth = dep;
      n = {ln.x * b.cs - ln.y * b.sn, ln.x * b.sn + ln.y * b.cs, ln.z};
    }
  }
  for (auto& c : poles) {
    double dx = p.x - c.base.x, dy = p.y - c.base.y, d = std::hypot(dx, dy), top = c.base.z + c.height;
    if (d > c.r + r || p.z > top + r || p.z < c.base.z - r) continue;
    double dep;
    V3 ln;
    if (p.z <= top) {
      dep = c.r + r - d;
      ln = d > 1e-9 ? V3{dx / d, dy / d, 0} : V3{1, 0, 0};
    } else {
      double k = d > c.r ? c.r / d : 1;
      V3 v{dx - dx * k, dy - dy * k, p.z - top};
      double L = len(v);
      if (L >= r || L < 1e-9) continue;
      dep = r - L;
      ln = v * (1 / L);
    }
    if (dep > depth) {
      depth = dep;
      n = ln;
    }
  }
  return depth > 0;
}
void updateLap(const World& w, LapState& s, V3 a, V3 b, int64_t tick) {
  if (w.gates.empty()) return;
  const Gate& g = w.gates[s.next];
  V3 f{std::cos(g.yaw), std::sin(g.yaw), 0}, side{-f.y, f.x, 0};
  double da = dot(a - g.c, f), db = dot(b - g.c, f);
  if (!(da < 0 && db >= 0)) return;
  V3 p = a + (b - a) * (da / (da - db)) - g.c;
  if (std::fabs(dot(p, side)) > g.w / 2 || std::fabs(p.z) > g.h / 2) return;
  if (s.next == 0) {
    if (s.start >= 0) {
      s.laps++;
      s.last = tick - s.start;
      if (!s.best || s.last < s.best) s.best = s.last;
    }
    s.start = tick;
  }
  s.next = (s.next + 1) % (int)w.gates.size();
}
}  // namespace fpv
