#include "clips.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
namespace fpv {
static int16_t q16(double v) { return (int16_t)std::lround(clampv(v, -1.0, 1.0) * 32767); }
static uint8_t q8(double v) { return (uint8_t)std::lround(clampv(v, 0.0, 1.0) * 255); }
static uint16_t u16(double v) { return (uint16_t)std::lround(clampv(std::fabs(v), 0.0, 65535.0)); }
static V3 place(const float p[3]) { return {p[0], p[1], p[2]}; }
static Quat turn(const int16_t q[4]) { return Quat{q[0] / 32767., q[1] / 32767., q[2] / 32767., q[3] / 32767.}.normalized(); }
static Quat between(Quat a, Quat b, double f) {
  const double k = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z < 0 ? -f : f, g = 1 - f;
  return Quat{a.w * g + b.w * k, a.x * g + b.x * k, a.y * g + b.y * k, a.z * g + b.z * k}.normalized();
}
// ---- the recorder ----
void ClipRecorder::clear() { head_ = n_ = 0, clock_ = next_ = 0, pilots_.clear(), slot_.clear(); }
void ClipRecorder::scene(const std::string& map, const std::string& quad, double tilt) {
  tilt_ = tilt;
  if (map == map_ && quad == quad_) return;
  clear(), map_ = map, quad_ = quad;
}
int ClipRecorder::pilot(int id, const std::string& name, const std::string& build, int colour) {
  if (auto it = slot_.find(id); it != slot_.end() && pilots_[it->second].build == build) return it->second;
  if (pilots_.size() >= 255) return -1;
  pilots_.push_back({name, build, colour});
  return slot_[id] = (int)pilots_.size() - 1;
}
void ClipRecorder::add(const ClipView& v, bool cut) {
  if (ring_.empty()) ring_.resize(kMost);
  next_ = std::max(next_ + 1.0 / kHz, clock_ - 0.5 / kHz);
  const auto& s = v.s;
  ClipShot c{};
  c.t = (uint32_t)std::llround(clock_ * 1e5);
  if (n_) {
    const ClipShot& b = ring_[(head_ + kMost - 1) % kMost];
    if (c.t <= b.t) return;
    cut |= len(s.pos - place(b.pos)) > 1 + 70 * (c.t - b.t) * 1e-5;
  }
  for (int i = 0; i < 3; i++) c.pos[i] = (float)s.pos[i];
  const double q[4] = {s.q.w, s.q.x, s.q.y, s.q.z};
  for (int i = 0; i < 4; i++) {
    c.q[i] = q16(q[i]), c.rotor[i] = u16(s.motorW[i]);
    c.prop[i] = q8(s.prop[i]), c.arm[i] = q8(s.arm[i]);
    c.stick[i] = (int8_t)std::lround(clampv((double)v.stick[i], -1.0, 1.0) * 127);
  }
  c.volts = u16(s.vbat * 1000), c.amps = u16(s.amps * 100), c.mah = u16(s.usedAh * 1000), c.hull = q8(s.hull);
  c.fate = s.fate, c.mode = (uint8_t)v.mode;
  c.flags = (cut ? ClipShot::kCut : 0) | (s.crashed ? ClipShot::kCrashed : 0) | (v.armed ? ClipShot::kArmed : 0) |
            (s.onGround ? ClipShot::kGround : 0);
  c.gate = (uint8_t)v.gate, c.gates = (uint8_t)std::min(v.gates, 255), c.laps = (uint8_t)std::min(v.laps, 255);
  c.lapMs = v.lapMs < 0 ? -1 : (int32_t)std::min(v.lapMs, 1e9);
  if (!v.others.empty()) {
    if (others_.empty()) others_.resize((size_t)kMost * kOthers);
    for (auto& o : v.others) {
      if (c.others >= kOthers || o.pilot < 0) continue;
      ClipOther& k = others_[head_ * kOthers + c.others++];
      k = {};
      const double w[4] = {o.q.w, o.q.x, o.q.y, o.q.z};
      for (int i = 0; i < 3; i++) k.pos[i] = (float)o.pos[i];
      for (int i = 0; i < 4; i++) k.q[i] = q16(w[i]);
      k.rotor = u16(o.rotor), k.flags = o.flags, k.blades = o.blades, k.pilot = (uint8_t)o.pilot;
    }
  }
  ring_[head_] = c;
  head_ = (head_ + 1) % kMost;
  n_ = std::min(n_ + 1, (size_t)kMost);
}
double ClipRecorder::seconds() const {
  return n_ < 2 ? 0 : (ring_[(head_ + kMost - 1) % kMost].t - ring_[(head_ + kMost - n_) % kMost].t) * 1e-5;
}
Clip ClipRecorder::last(double sec, int64_t when) const {
  Clip c;
  c.map = map_, c.quad = quad_, c.tilt = tilt_, c.when = when, c.pilots = pilots_;
  if (!n_) return c;
  const uint32_t end = ring_[(head_ + kMost - 1) % kMost].t;
  size_t k = n_;
  while (k > 2 && end - ring_[(head_ + kMost - k) % kMost].t > sec * 1e5) k--;
  for (; k > 0; k--) {
    const size_t at = (head_ + kMost - k) % kMost;
    c.shots.push_back(ring_[at]);
    for (int i = 0; i < ring_[at].others; i++) c.others.push_back(others_[at * kOthers + i]);
  }
  c.shots[0].flags &= ~ClipShot::kCut;
  c.index();
  return c;
}
// ---- a clip ----
void Clip::index() {
  first_.assign(shots.size(), 0);
  for (size_t i = 1; i < shots.size(); i++) first_[i] = first_[i - 1] + shots[i - 1].others;
  length = seconds();
}
size_t Clip::find(uint32_t t) const {  // the last moment that is not after t, never the very last one
  auto it = std::upper_bound(shots.begin(), shots.end(), t, [](uint32_t v, const ClipShot& s) { return v < s.t; });
  const size_t i = it == shots.begin() ? 0 : size_t(it - shots.begin()) - 1;
  return std::min(i, shots.size() - 2);
}
bool Clip::cutBetween(double a, double b) const {
  if (shots.size() < 2) return false;
  const size_t i = find(shots[0].t + (uint32_t)std::llround(std::max(a, 0.0) * 1e5)),
               k = find(shots[0].t + (uint32_t)std::llround(std::max(b, 0.0) * 1e5));
  for (size_t j = i + 1; j <= k; j++)
    if (shots[j].flags & ClipShot::kCut) return true;
  return false;
}
void Clip::at(double sec, ClipView& v) const {
  v.others.clear();
  if (shots.size() < 2) return;
  const double t = clampv(sec, 0.0, seconds()) * 1e5;
  const size_t i = find(shots[0].t + (uint32_t)t);
  const ClipShot &a = shots[i], &b = shots[i + 1];
  const double gap = (b.t - a.t) * 1e-5;
  double f = clampv((shots[0].t + t - a.t) / double(b.t - a.t), 0.0, 1.0);
  const bool cut = b.flags & ClipShot::kCut;
  if (cut) f = f < 1 ? 0 : 1;
  const ClipShot& n = f < .5 ? a : b;
  // Speeds from the neighbours, so that the way bends softly even in slow motion.
  auto speed = [&](size_t k) {
    size_t lo = k, hi = k;
    if (k > 0 && !(shots[k].flags & ClipShot::kCut)) lo = k - 1;
    if (k + 1 < shots.size() && !(shots[k + 1].flags & ClipShot::kCut)) hi = k + 1;
    return hi == lo ? V3{} : (place(shots[hi].pos) - place(shots[lo].pos)) * (1e5 / (shots[hi].t - shots[lo].t));
  };
  const V3 p0 = place(a.pos), p1 = place(b.pos), v0 = speed(i), v1 = speed(i + 1);
  const double g = f * f, h = g * f;
  auto& s = v.s;
  s.pos = cut ? place(n.pos)
              : p0 * (2 * h - 3 * g + 1) + v0 * (gap * (h - 2 * g + f)) + p1 * (3 * g - 2 * h) + v1 * (gap * (h - g));
  s.vel = v0 * (1 - f) + v1 * f;
  s.q = cut ? turn(n.q) : between(turn(a.q), turn(b.q), f);
  auto mix = [&](double x, double y) { return x + (y - x) * f; };
  for (int k = 0; k < 4; k++) {
    s.motorW[k] = mix(a.rotor[k], b.rotor[k]);
    s.prop[k] = n.prop[k] / 255., s.arm[k] = n.arm[k] / 255.;
    v.stick[k] = (float)mix(a.stick[k], b.stick[k]) / 127;
  }
  s.vbat = mix(a.volts, b.volts) / 1000, s.amps = mix(a.amps, b.amps) / 100, s.usedAh = mix(a.mah, b.mah) / 1000;
  s.hull = n.hull / 255., s.fate = n.fate;
  s.crashed = n.flags & ClipShot::kCrashed, s.onGround = n.flags & ClipShot::kGround, v.armed = n.flags & ClipShot::kArmed;
  v.mode = n.mode, v.gate = n.gate, v.gates = n.gates, v.laps = n.laps;
  v.lapMs = a.lapMs < 0 ? -1 : b.lapMs > a.lapMs && !cut ? mix(a.lapMs, b.lapMs) : a.lapMs;
  for (int k = 0; k < a.others; k++) {
    const ClipOther& o = others[first_[i] + k];
    ClipView::Other r{o.pilot, place(o.pos), turn(o.q), (double)o.rotor, o.flags, o.blades};
    for (int m = 0; m < b.others; m++) {
      const ClipOther& e = others[first_[i + 1] + m];
      if (e.pilot != o.pilot || len(place(e.pos) - r.pos) > 1 + 70 * gap) continue;
      r.pos = r.pos * (1 - f) + place(e.pos) * f, r.q = between(r.q, turn(e.q), f);
      break;
    }
    v.others.push_back(r);
  }
}
// ---- the file ----
static const char kMagic[8] = {'A', 'R', 'K', 'C', 'L', 'I', 'P', '1'};
void Clip::save(const std::string& path) const {
  json h = {{"map", map}, {"quad", quad}, {"tilt", tilt}, {"when", when}, {"seconds", seconds()}, {"pilots", json::array()}};
  for (auto& p : pilots) h["pilots"].push_back({{"name", p.name}, {"build", p.build}, {"colour", p.colour}});
  const std::string j = h.dump(-1, ' ', false, json::error_handler_t::replace);
  const uint32_t n[3] = {(uint32_t)j.size(), (uint32_t)shots.size(), (uint32_t)others.size()};
  const std::string part = path + ".part";  // whole or not at all
  {
    std::ofstream f(std::filesystem::u8path(part), std::ios::binary);
    f.write(kMagic, 8), f.write((const char*)n, sizeof n), f.write(j.data(), (std::streamsize)j.size());
    f.write((const char*)shots.data(), std::streamsize(shots.size() * sizeof(ClipShot)));
    f.write((const char*)others.data(), std::streamsize(others.size() * sizeof(ClipOther)));
    f.close();
    if (!f) throw std::runtime_error("The clip could not be written. Is the disk full?");
  }
  std::filesystem::rename(std::filesystem::u8path(part), std::filesystem::u8path(path));
}
// Clips are passed on between pilots, so nothing in the file is taken for granted.
Clip Clip::load(const std::string& path, bool headOnly) {
  const auto bad = [] { return std::runtime_error("This clip is damaged."); };
  const auto file = std::filesystem::u8path(path);
  std::ifstream f(file, std::ios::binary);
  char m[8];
  uint32_t n[3];
  if (!f.read(m, 8) || std::memcmp(m, kMagic, 8) || !f.read((char*)n, sizeof n)) throw bad();
  if (n[0] > 4u << 20 || n[1] < 2 || n[1] > 100000 || n[2] > n[1] * 255u ||
      std::filesystem::file_size(file) != 20 + (uint64_t)n[0] + (uint64_t)n[1] * sizeof(ClipShot) + (uint64_t)n[2] * sizeof(ClipOther))
    throw bad();
  std::string j(n[0], 0);
  f.read(j.data(), n[0]);
  Clip c;
  try {
    const json h = json::parse(j);
    c.map = h.at("map"), c.quad = h.at("quad"), c.tilt = clampv(h.value("tilt", 25.0), 0.0, 90.0), c.when = h.value("when", (int64_t)0);
    c.length = h.value("seconds", 0.0);
    for (auto& p : h.at("pilots")) c.pilots.push_back({p.at("name"), p.at("build"), p.value("colour", 0)});
  } catch (json::exception&) { throw bad(); }
  if (headOnly) return c;
  c.shots.resize(n[1]), c.others.resize(n[2]);
  f.read((char*)c.shots.data(), std::streamsize(n[1] * sizeof(ClipShot)));
  f.read((char*)c.others.data(), std::streamsize(n[2] * sizeof(ClipOther)));
  if (!f) throw bad();
  auto sane = [](const float p[3]) { return std::fabs(p[0]) < 1e5f && std::fabs(p[1]) < 1e5f && std::fabs(p[2]) < 1e5f; };
  uint64_t sum = 0;
  for (size_t i = 0; i < c.shots.size(); i++) {
    if ((i && c.shots[i].t <= c.shots[i - 1].t) || !sane(c.shots[i].pos)) throw bad();
    sum += c.shots[i].others;
  }
  if (sum != n[2]) throw bad();
  for (auto& o : c.others)
    if (o.pilot >= c.pilots.size() || !sane(o.pos)) throw bad();
  c.index();
  return c;
}
// ---- cameras along the way ----
void ClipCams::place(const Clip& c, const World& w, double radius) {
  cams.clear();
  const double all = c.seconds(), step = .1, reach = clampv(radius * 110, 7.0, 26.0);  // small drones are watched from near
  auto way = [&](double t) {
    ClipView v;
    c.at(t, v);
    return v.s.pos;
  };
  auto sees = [&](V3 eye, V3 at) {
    const V3 d = at - eye;
    const double l = len(d);
    double hit;
    V3 n;
    Color3 col;
    return l < .3 || !w.raycast(eye, d * (1 / l), l - .2, hit, n, col);
  };
  for (double t = 0; t < all;) {
    // Where it will be in a moment, a little to the side. The place that keeps it in view longest wins.
    double best = -1;
    V3 pos;
    for (double ahead : {.9, .4, 0.}) {
      const V3 m = way(t + ahead), d = way(t + ahead + .15) - way(t + ahead - .15);
      const double yaw = std::hypot(d.x, d.y) > .05 ? std::atan2(d.y, d.x) : 0;
      for (int k = 0; k < 6; k++) {
        const double side = reach * (k < 2 ? .16 : k < 4 ? .28 : .08), a = yaw + (k & 1 ? -kPi / 2 : kPi / 2);
        V3 e = m + V3{std::cos(a) * side, std::sin(a) * side, reach * (k < 4 ? .02 : .1)}, n;
        double deep;
        e.z = std::max(e.z, std::max(w.ground(e.x, e.y), w.waterZ) + .35);
        if (w.contact(e, .25, n, deep)) continue;
        double last = t;
        int lost = 0;
        for (double u = t; u <= std::min(all, t + 7); u += step) {
          if (u > t && c.cutBetween(u - step, u)) break;
          const V3 p = way(u);
          if (len(p - e) > reach || !sees(e, p)) {
            if (++lost > 2) break;
          } else
            last = u, lost = 0;
        }
        if (last - t > best) best = last - t, pos = e;
      }
      if (best > 2.5) break;
    }
    if (best < 0) pos = way(t) + V3{0, 0, .4};  // no room anywhere: right above it
    cams.push_back({t, pos});
    double end = t + std::max(best, .5);
    for (double u = t; u < end; u += step)  // a reset is a cut in the film as well
      if (c.cutBetween(u, u + step)) {
        end = u + step;
        break;
      }
    t = end;
  }
}
V3 ClipCams::at(double sec) const {
  V3 p;
  for (auto& k : cams)
    if (k.from <= sec + 1e-9) p = k.pos;
  return p;
}
}  // namespace fpv
