#include "story.h"
#include <algorithm>
#include <cmath>
#include <utility>
namespace fpv {
static const Color3 kGoldC{255, 196, 70}, kAim{90, 220, 255}, kHome{70, 255, 130}, kDim{120, 130, 140};
static const Color3 kFew[6] = {{255, 90, 80}, {90, 160, 255}, {90, 240, 120}, {255, 210, 70}, {220, 120, 255}, {240, 244, 248}};
static std::vector<V3> places(const json& e, const char* k) {
  std::vector<V3> v;
  if (e.contains(k))
    for (auto& p : e.at(k)) v.push_back({p.at(0).get<double>(), p.at(1).get<double>(), p.at(2).get<double>()});
  return v;
}
static Stage readStage(const json& e) {
  static const char* const names[Stage::kTypes] = {"find", "order", "scan", "carry", "escape", "chase", "land"};
  Stage s;
  const std::string t = e.at("type");
  int k = 0;
  while (k < Stage::kTypes && t != names[k]) k++;
  if (k == Stage::kTypes) throw json::other_error::create(501, "no stage is called " + t, nullptr);
  s.type = Stage::Type(k);
  s.text = e.at("text"), s.hint = e.value("hint", ""), s.item = e.value("item", "PACKAGE"), s.course = e.value("course", "");
  s.at = places(e, "at"), s.to = places(e, "to"), s.from = places(e, "from");
  s.seq = e.value("order", s.seq);
  s.memory = e.value("memory", false), s.any = e.value("any", false), s.fragile = e.value("fragile", false);
  s.r = e.value("r", k == Stage::Scan ? 7.0 : k == Stage::Chase ? 9.0 : k == Stage::Land ? 1.2 : 1.6);
  s.secs = e.value("secs", 0.0), s.hold = e.value("hold", k == Stage::Chase ? 15.0 : 2.0), s.below = e.value("below", 0.0);
  s.speed = e.value("speed", 9.0), s.load = clampv(e.value("load", 0.0), 0.0, 0.5);
  if (s.seq.empty())
    for (int i = 0; i < (int)s.at.size(); i++) s.seq.push_back(i);
  bool ok = k == Stage::Chase ? !s.course.empty() : !s.at.empty();
  for (int i : s.seq) ok = ok && i >= 0 && i < (int)s.at.size();
  if (k == Stage::Carry) ok = ok && (s.to.size() == 1 || s.to.size() == s.at.size());
  if (k == Stage::Scan) ok = ok && s.from.size() == s.at.size();
  if (!ok) throw json::other_error::create(501, "a stage of the kind " + t + " lacks places", nullptr);
  return s;
}
void Tale::load(const json& j) {
  if (!j.is_object()) return;
  auto list = [&](const char* k) { return j.contains(k) && j[k].is_array() ? j[k] : json::array(); };
  for (auto& e : list("contracts")) try {
      Contract c;
      c.id = e.at("id"), c.name = e.at("name"), c.why = e.value("why", ""), c.end = e.value("end", "");
      c.maps = e.at("maps").get<std::vector<std::string>>();
      for (auto& s : e.at("stages")) c.stages.push_back(readStage(s));
      if (!c.stages.empty() && !c.maps.empty()) contracts.push_back(c);
    } catch (json::exception& x) { fprintf(stderr, "contracts.json: %s\n", x.what()); }
  if (j.contains("hidden") && j["hidden"].is_object())
    for (auto& [m, e] : j["hidden"].items()) try {
        hidden[m] = places(json{{"at", e}}, "at");
      } catch (json::exception& x) { fprintf(stderr, "contracts.json: %s\n", x.what()); }
}
const Contract* Tale::find(const std::string& id) const {
  for (auto& c : contracts)
    if (c.id == id) return &c;
  return nullptr;
}
V3 onGround(const World& w, V3 p) { return {p.x, p.y, p.z + std::max(w.ground(p.x, p.y), w.waterZ)}; }
static bool floorBelow(const World& w, V3 p, double far_, V3& out) {
  V3 n;
  double d;
  Color3 c;
  const double g = w.ground(p.x, p.y);
  if (w.raycast(p, {0, 0, -1}, far_, d, n, c) && p.z - d > g + 0.01) {
    out = p - V3{0, 0, d};
    return n.z > 0.94 && out.z > w.waterZ + 0.05;
  }
  out = {p.x, p.y, g};
  return p.z - g < far_ && g > w.waterZ + 0.05;
}
void Story::start(const Contract& c, const World& w, int stage) {
  c_ = c;
  for (auto& s : c_.stages)
    for (auto* v : {&s.at, &s.to, &s.from})
      for (auto& p : *v) p = onGround(w, p);
  cues.clear();
  on_ = true;
  begin(clampv(stage, 0, (int)c.stages.size() - 1));
}
void Story::begin(int k) {
  k_ = k;
  line_.clear();
  age_ = 0, way_ = 0;
  done_.assign(stage().at.size(), 0);
  has_ = inside_ = -1;
  restart();
}
void Story::restart() {
  if (!on_) return;
  const Stage& s = stage();
  next_ = 0, high_ = 0, held_ = 0, clock_ = 0, runs_ = false, bars_ = 0;
  show_ = 0;
  seen_.assign(s.at.size(), 0);
  if (has_ >= 0) cues.push_back({Cue::Unload});
  has_ = -1;
  if (s.type != Stage::Carry || s.secs > 0) done_.assign(s.at.size(), 0);  // parcels that have arrived stay there
}
void Story::fail(const std::string& why) {
  cues.push_back({Cue::Bad, 1, why});
  restart();
}
void Story::finish() {
  if (has_ >= 0) cues.push_back({Cue::Unload}), has_ = -1;
  if (k_ + 1 >= (int)c_.stages.size()) {
    on_ = false;
    cues.push_back({Cue::Done, 1, c_.end});
    return;
  }
  cues.push_back({Cue::Stage});
  begin(k_ + 1);
}
bool Story::sees(const World& w, V3 a, V3 b) const {
  const V3 d = b - a;
  const double l = len(d);
  V3 n;
  double at;
  Color3 c;
  return l < 0.4 || !w.raycast(a, d * (1 / l), l - 0.35, at, n, c);
}
void Story::step(const StoryIn& in, const World& w) {
  if (!on_ || in.dt <= 0) return;
  const Stage& s = stage();
  age_ += in.dt;
  if (runs_ && s.secs > 0 && (clock_ += in.dt) > s.secs) return fail("OUT OF TIME. ONCE MORE");
  if (s.below > 0) {
    const bool counts = s.type == Stage::Carry ? has_ >= 0 : s.type == Stage::Escape ? next_ > 0 : true;
    high_ = counts && in.pos.z - w.ground(in.pos.x, in.pos.y) > s.below ? high_ + in.dt : 0;
    if (high_ > 0.8) return fail("TOO HIGH. YOU WERE SEEN");
  }
  switch (s.type) {
    case Stage::Find: {
      const double d = len(in.pos - s.at[0]);
      const double near = clampv(1 - std::log(std::max(d, s.r) / s.r) / std::log(90 / s.r), 0.0, 1.0);
      bars_ = (int)std::ceil(near * 5 - 0.02);
      if ((beep_ -= in.dt) <= 0 && bars_) beep_ = 1.5 - 1.38 * near, cues.push_back({Cue::Beep, (float)near});
      if (d < s.r && sees(w, in.pos, s.at[0])) finish();
      break;
    }
    case Stage::Order: {
      show_ += in.dt;
      int here = -1;
      for (int i = 0; i < (int)s.at.size(); i++)
        if (len(in.pos - s.at[i]) < s.r && sees(w, in.pos, s.at[i])) here = i;
      const int was = std::exchange(inside_, here);
      if (here >= 0 && here != was && !done_[here]) {  // counts when it is reached, not while the quad stays there
        const int i = here;
        if (!s.any && i != s.seq[next_]) return fail(s.memory ? "WRONG ONE. WATCH AGAIN" : "WRONG ONE. START AGAIN");
        done_[i] = 1;
        cues.push_back({Cue::Good});
        if (++next_ >= (int)s.seq.size()) finish();
        return;
      }
      break;
    }
    case Stage::Scan: {
      size_t have = 0;
      held_ = 0;
      for (size_t i = 0; i < s.at.size(); i++) {
        if (done_[i]) {
          have++;
          continue;
        }
        const V3 d = s.at[i] - in.eye;
        const double l = len(d);
        if (l > s.r || dot(d, in.look) < 0.94 * l || !sees(w, in.eye, s.at[i])) continue;
        seen_[i] += in.dt, held_ = seen_[i];
        if (seen_[i] >= s.hold) done_[i] = 1, have++, held_ = 0, cues.push_back({Cue::Good});
      }
      if (have == s.at.size()) finish();
      break;
    }
    case Stage::Carry: {
      const double v = len(in.vel);
      if (has_ >= 0) {
        if (s.fragile && in.jolt > 2.2) {
          cues.push_back({Cue::Unload}), has_ = -1;
          if (s.secs > 0) return fail("TOO ROUGH. IT IS BACK WHERE IT WAS");
          cues.push_back({Cue::Bad, 1, "TOO ROUGH. IT IS BACK WHERE IT WAS"});
          break;
        }
        const V3 d = in.pos - s.to[s.to.size() > 1 ? has_ : 0];
        if (std::hypot(d.x, d.y) > s.r || std::fabs(d.z) > 1.8 || v > 3.5) break;
        done_[has_] = 1, has_ = -1;
        cues.push_back({Cue::Unload}), cues.push_back({Cue::Good});
        if (std::count(done_.begin(), done_.end(), 1) == (int)done_.size()) finish();
        break;
      }
      for (size_t i = 0; i < s.at.size() && has_ < 0; i++)
        if (!done_[i] && len(in.pos - s.at[i]) < s.r && v < 4.5) {
          has_ = (int)i, runs_ = true;
          cues.push_back({Cue::Load}), cues.push_back({Cue::Good});
        }
      break;
    }
    case Stage::Escape:
      if (len(in.pos - s.at[next_]) > s.r) break;
      runs_ = true;
      cues.push_back({Cue::Good});
      if (++next_ >= (int)s.at.size()) finish();
      break;
    case Stage::Chase: {
      if (line_.size() < 2) break;
      double left = way_;
      size_t i = 0;
      while (i + 2 < line_.size() && left > len(line_[i + 1] - line_[i])) left -= len(line_[i + 1] - line_[i]), i++;
      const double l = std::max(len(line_[i + 1] - line_[i]), 1e-6);
      if (left > l) way_ = left = 0, i = 0;  // round again
      light_ = line_[i] + (line_[i + 1] - line_[i]) * std::min(left / l, 1.0);
      const double d = len(in.pos - light_);
      way_ += in.dt * s.speed * clampv(1.6 - d / (2.5 * s.r), 0.0, 1.15);  // it waits for those who lose it
      held_ = d < s.r ? held_ + in.dt : std::max(0.0, held_ - in.dt * 0.5);
      if (held_ >= s.hold) finish();
      break;
    }
    case Stage::Land: {
      V3 f;
      const bool on = std::hypot(in.pos.x - s.at[0].x, in.pos.y - s.at[0].y) < s.r && floorBelow(w, s.at[0], 6, f) &&
                      std::fabs(in.pos.z - f.z) < 0.5 && len(in.vel) < 0.4 && in.down;
      held_ = on ? held_ + in.dt : 0;
      if (held_ >= s.hold) finish();
      break;
    }
    default:
      break;
  }
}
std::string Story::state() const {
  if (!on_) return "";
  const Stage& s = stage();
  char b[64] = "";
  const int n = (int)s.at.size(), have = (int)std::count(done_.begin(), done_.end(), 1);
  auto part = [&](double k) { snprintf(b, sizeof b, "%d%%", (int)std::floor(clampv(k, 0.0, 1.0) * 100)); };
  switch (s.type) {
    case Stage::Order:
      if (s.memory && !next_) return "REMEMBER THE ORDER";
      snprintf(b, sizeof b, "%d OF %d", next_, n);
      break;
    case Stage::Scan:
      if (held_ > 0)
        part(held_ / s.hold);
      else
        snprintf(b, sizeof b, "%d OF %d", have, n);
      break;
    case Stage::Carry:
      if (has_ >= 0)
        snprintf(b, sizeof b, "%s ON BOARD", s.item.substr(0, 24).c_str());
      else if (n > 1)
        snprintf(b, sizeof b, "%d OF %d", have, n);
      break;
    case Stage::Escape:
      snprintf(b, sizeof b, "%d OF %d", next_, n);
      break;
    case Stage::Chase:
    case Stage::Land:
      if (held_ > 0) part(held_ / s.hold);
      break;
    default:
      break;
  }
  std::string t = b;
  if (s.secs > 0) snprintf(b, sizeof b, "%s%.1f S", t.empty() ? "" : "   ", std::max(0.0, s.secs - clock_)), t += b;
  return t;
}
std::vector<Mark> Story::marks() const {
  std::vector<Mark> v;
  if (!on_) return v;
  const Stage& s = stage();
  switch (s.type) {
    case Stage::Find:
      v.push_back({Mark::Orb, s.at[0], kGoldC, 1, age_ > 120, ""});
      break;
    case Stage::Order: {
      // A sequence to remember blinks again and again until the first one is touched.
      const bool blink = s.memory && !next_;
      const int now = blink ? (int)std::floor(std::fmod(show_, s.seq.size() * 1.1 + 1.8) / 1.1) : -1;
      for (int i = 0; i < (int)s.at.size(); i++) {
        const bool lit = !blink || (now < (int)s.seq.size() && s.seq[now] == i);
        if (s.any && done_[i]) continue;
        v.push_back({s.any ? Mark::Crate : Mark::Stone, s.at[i],
                     done_[i] ? kDim
                     : s.any  ? kGoldC
                              : kFew[i % 6],
                     lit ? 1.f : 0.15f, !done_[i], s.any ? s.item : ""});
      }
      break;
    }
    case Stage::Scan:
      for (size_t i = 0; i < s.at.size(); i++)
        if (!done_[i]) v.push_back({Mark::Lens, s.at[i], kAim, float(0.5 + 0.5 * seen_[i] / s.hold), true, "LOOK HERE"});
      break;
    case Stage::Carry:
      for (size_t i = 0; i < s.at.size() && has_ < 0; i++)
        if (!done_[i]) v.push_back({Mark::Crate, s.at[i], kGoldC, 1, true, s.item});
      for (size_t i = 0; i < s.to.size(); i++)
        if (s.to.size() == 1 || !done_[i])
          v.push_back({Mark::Pad, s.to[i], kHome, has_ < 0 ? 0.3f : 1.f, has_ >= 0 && (s.to.size() == 1 || has_ == (int)i),
                       has_ < 0 ? "" : "DROP HERE"});
      break;
    case Stage::Escape:
      for (int i = next_; i < (int)s.at.size() && i < next_ + 2; i++)
        v.push_back({Mark::Ring, s.at[i], kHome, i == next_ ? 1.f : 0.3f, i == next_, ""});
      break;
    case Stage::Chase:
      if (line_.size() > 1) v.push_back({Mark::Light, light_, kGoldC, 1, true, ""});
      break;
    case Stage::Land:
      v.push_back({Mark::Pad, s.at[0], kHome, 1, true, "LAND HERE"});
      break;
    default:
      break;
  }
  return v;
}
bool Story::spot(const World& w, V3& p, double& yaw) const { return on_ && spot(w, c_, k_, p, yaw); }
bool Story::spot(const World& w, const Contract& c, int k, V3& p, double& yaw) {
  for (int i = k - 1; i >= 0; i--) {
    const Stage& s = c.stages[i];
    std::vector<V3> try_;
    if (s.type == Stage::Scan)
      try_ = s.from;
    else if (s.type == Stage::Carry)
      try_ = s.to;
    else if (s.type == Stage::Order)
      for (int q : s.seq) try_.push_back(s.at[q]);  // the last one, or else one before it
    else if (s.type != Stage::Chase)
      try_ = {s.at.back()};
    std::reverse(try_.begin(), try_.end());
    for (auto& q : try_) {
      V3 f, n;
      double d;
      if (!floorBelow(w, q, 40, f) || w.contact(f + V3{0, 0, 0.45}, 0.34, n, d)) continue;
      bool flat = true;  // the whole quad needs a floor, not only its middle
      for (double x : {-0.22, 0.0, 0.22})
        for (double y : {-0.22, 0.0, 0.22}) {
          V3 g;
          flat = flat && floorBelow(w, {f.x + x, f.y + y, f.z + 0.5}, 40, g) && std::fabs(g.z - f.z) < 0.09;
        }
      if (!flat) continue;
      const Stage& t = c.stages[k];
      const V3 to = (t.type == Stage::Scan ? t.from[0] : t.at.empty() ? f + V3{1, 0, 0} : t.at[t.seq.empty() ? 0 : t.seq[0]]) - f;
      p = f, yaw = std::atan2(to.y, to.x);
      return true;
    }
  }
  return false;
}
}  // namespace fpv
