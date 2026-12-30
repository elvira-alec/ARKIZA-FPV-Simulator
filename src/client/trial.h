// Time trial over checkpoints: map gates or a course the pilot recorded. Checkpoints are only
// lines in the air, nothing is added to the map. Laps run on without a stop.
#pragma once
#include <vector>
#include "world.h"
namespace fpv {
struct TrialLap {
  float ms = 0, top = 0;            // lap time, top speed in m/s
  std::vector<float> trace;         // x, y, z every 0.1 s
  std::vector<float> split, speed;  // per checkpoint: time since the start line, speed through it
};
// There is no arm switch, so somebody has to stop the motors: once the quad has flown and now lies or hangs somewhere
// with the throttle all the way down, step() says so.
struct RestWatch {
  V3 from, at, last;
  bool flew = false;
  double still = 0, sink = 0;
  // The motors, still trying to level the quad, can push it along the ground, so touching something counts as well as
  // not moving. Falling past a wall, down a chimney for example, is flying.
  bool step(const World& w, V3 p, const Quat& q, float throttle, bool on, double dt) {
    const bool tipped = q.rot({0, 0, 1}).z < 0.8;
    if (!on || len(p - last) > 3) flew = false, from = p, still = sink = 0;  // put back on a platform is not flown there
    if (dt > 0) sink += ((last.z - p.z) / dt - sink) * std::min(1.0, dt / 0.1);
    last = p;
    flew |= tipped || len(p - from) > 0.6;
    V3 n;
    double d;
    const bool touching = p.z - w.ground(p.x, p.y) < 0.2 || w.contact(p, 0.2, n, d);
    if (throttle > 0.05f || sink > 0.7 || (len(p - at) > 0.25 && !touching)) at = p, still = 0;
    if (!on || !flew || (still += dt) <= (tipped ? 0.8 : 1.5)) return false;
    still = 0;
    return true;
  }
};
// The own quad as an online session reports it: true when there is a new piece of flight, from a to b. The clock of the
// session may step back a little. Far back means another server, or the same one started again.
struct FlownPath {
  int64_t tick = 0;
  V3 at;
  bool step(int64_t t, V3 p, V3& a) {
    if (t + 5000 < tick) tick = 0;
    if (t <= tick) return false;
    const bool piece = tick && len(p - at) < 5;
    a = at, at = p, tick = t;
    return piece;
  }
};
// Nobody has to choose between racing and freestyle: the start gate begins the laps, and flying
// somewhere else ends them.
struct LeaveWatch {
  static constexpr double kGrace = 5;  // seconds to come back once the track counts as left
  double away = 0, since = 0, left = 0;
  bool slow = false;  // still near the line, but not getting anywhere
  void reset() { away = since = left = 0; }
  int count() const { return left > 0 ? std::max(1, (int)std::ceil(kGrace - left)) : 0; }  // 5, 4, 3, 2, 1 or 0
  static double toLine(V3 p, const std::vector<V3>& l) {
    double best = 1e18;
    for (size_t i = 0; i + 1 < l.size(); i++) {
      V3 d = l[i + 1] - l[i], a = p - l[i];
      best = std::min(best, len(a - d * clampv(dot(a, d) / std::max(dot(d, d), 1e-9), 0.0, 1.0)));
    }
    return best;
  }
  // line: way to the next checkpoint, room: how far beside it still counts as racing, usual: seconds this
  // part takes normally (0 = not known). True once the pilot has clearly left the track and has not come back in time.
  bool step(V3 p, const std::vector<V3>& line, double room, double usual, double dt) {
    since += dt;
    if (line.size() < 2) return false;
    double d = toLine(p, line), length = 0;
    for (size_t i = 1; i < line.size(); i++) length += len(line[i] - line[i - 1]);
    away = d > room ? std::min(away + dt * (d > 2.5 * room ? 2 : 1), 4.2) : std::max(0.0, away - 2 * dt);
    slow = away <= 4;
    left = away > 4 || since > std::max({20.0, 3 * usual, length / 2.0}) ? left + dt : 0;
    return left > kGrace;
  }
};
struct Trial {
  bool racing() const { return lap.start >= 0; }

  std::vector<Gate> gates;
  LapState lap;
  TrialLap best, cur;
  std::vector<TrialLap> history;  // newest last
  struct Pass {
    float speed = 0, delta = 0, ms = 0, top = 0;
    bool lap = false, hasDelta = false, record = false, fair = true;
    int gate = 0;
  } pass;
  bool fair = true;     // so far all of this lap was allowed to count
  bool vsLast = false;  // compare with the lap before instead of the best one
  const TrialLap& ref() const { return vsLast && !history.empty() ? history.back() : best; }
  size_t at_ = 0;
  int64_t lastCmp_ = 0;
  float live = 0;  // ms ahead (-) or behind (+) at this very place
  bool hasLive = false;
  void compare(V3 p, float ms) {
    const auto& t = ref().trace;
    size_t n = t.size() / 3;
    if (n < 3) return void(hasLive = false);
    auto P = [&](size_t i) { return V3{t[3 * i], t[3 * i + 1], t[3 * i + 2]}; };
    size_t from = at_ > 5 ? at_ - 5 : 0, to = std::min(n - 1, at_ + 40);
    double bd = 1e18, when = 0;
    for (size_t i = from; i < to; i++) {
      V3 a = P(i), d = P(i + 1) - a;
      double k = clampv(dot(p - a, d) / std::max(dot(d, d), 1e-9), 0.0, 1.0);
      V3 q = p - (a + d * k);
      if (dot(q, q) < bd) bd = dot(q, q), when = i + k, at_ = i;
    }
    live = ms - float(when * 100);
    hasLive = true;
  }
  bool passed = false;  // set by step(), cleared by the reader
  void restart() {      // back to the start line, keeps the best lap
    int64_t b = lap.best;
    lap = {};
    lap.best = b;
    cur = {};
    fair = true;
    at_ = 0;
    hasLive = false;
  }
  void set(std::vector<Gate> g, TrialLap b) {
    gates = std::move(g);
    if (b.split.size() != gates.size() || b.speed.size() != gates.size()) b.split.clear(), b.speed.clear();
    best = std::move(b);
    lap = {};
    lap.best = (int64_t)best.ms;
    cur = {};
    history.clear();
    at_ = 0;
    hasLive = false;
  }
  void step(V3 a, V3 b, double speed, int64_t tick, bool records = true) {
    if (gates.empty()) return;
    fair = fair && records;
    cur.top = std::max(cur.top, (float)speed);
    LapState was = lap;
    updateLap(gates, lap, a, b, tick);
    if (was.start >= 0 && lap.start == was.start) {
      float ms = float(tick - lap.start);
      if (ms >= cur.trace.size() / 3 * 100 && cur.trace.size() < 18000)
        cur.trace.insert(cur.trace.end(), {(float)b.x, (float)b.y, (float)b.z});
      if (tick / 20 != lastCmp_) lastCmp_ = tick / 20, compare(b, ms);
    }
    if (lap.next == was.next && lap.start == was.start) return;
    pass = {};
    const bool again = was.next && lap.start != was.start;  // began anew at the start portal
    if (again) was.next = 0, was.start = -1;
    pass.fair = fair;
    pass.gate = was.next;
    pass.speed = (float)speed;
    passed = true;
    if (was.next == 0) {
      if (was.start >= 0) {
        cur.ms = (float)lap.last;
        pass.lap = true;
        pass.ms = cur.ms;
        pass.top = cur.top;
        pass.hasDelta = ref().ms > 0;
        pass.delta = cur.ms - ref().ms;
        if (!fair) lap.best = was.best;
        if (fair && (best.ms <= 0 || cur.ms < best.ms)) best = cur, pass.record = true;
        history.push_back(cur);
        if (history.size() > 20) history.erase(history.begin());
      }
      cur = {};
      fair = records;
      cur.top = (float)speed;
      at_ = 0;
      hasLive = false;
    } else {
      pass.ms = float(tick - lap.start);
      if (ref().split.size() > (size_t)was.next) pass.hasDelta = true, pass.delta = pass.ms - ref().split[was.next];
    }
    cur.split.resize(gates.size());
    cur.speed.resize(gates.size());
    cur.split[was.next] = was.next ? pass.ms : 0;
    cur.speed[was.next] = (float)speed;
  }
};
}  // namespace fpv
