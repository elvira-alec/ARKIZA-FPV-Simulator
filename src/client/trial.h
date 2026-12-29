// Time trial over checkpoints: map gates or a course the pilot recorded. Checkpoints are only
// lines in the air, nothing is added to the map. Laps run on without a stop.
#pragma once
#include <vector>
#include "world.h"
namespace fpv {
struct TrialLap {
  float ms = 0, top = 0;            // lap time, top speed in m/s
  std::vector<float> split, speed;  // per checkpoint: time since the start line, speed through it
};
struct Trial {
  std::vector<Gate> gates;
  LapState lap;
  TrialLap best, cur;
  std::vector<TrialLap> history;  // newest last
  struct Pass {
    float speed = 0, delta = 0, ms = 0, top = 0;
    bool lap = false, hasDelta = false, record = false;
    int gate = 0;
  } pass;
  bool passed = false;  // set by step(), cleared by the reader
  void restart() {      // back to the start line, keeps the best lap
    int64_t b = lap.best;
    lap = {};
    lap.best = b;
    cur = {};
  }
  void set(std::vector<Gate> g, TrialLap b) {
    gates = std::move(g);
    if (b.split.size() != gates.size() || b.speed.size() != gates.size()) b.split.clear(), b.speed.clear();
    best = std::move(b);
    lap = {};
    lap.best = (int64_t)best.ms;
    cur = {};
    history.clear();
  }
  void step(V3 a, V3 b, double speed, int64_t tick, bool records = true) {
    if (gates.empty()) return;
    cur.top = std::max(cur.top, (float)speed);
    LapState was = lap;
    updateLap(gates, lap, a, b, tick);
    if (lap.next == was.next && lap.start == was.start) return;
    pass = {};
    pass.gate = was.next;
    pass.speed = (float)speed;
    passed = true;
    if (was.next == 0) {
      if (was.start >= 0) {
        cur.ms = (float)lap.last;
        pass.lap = true;
        pass.ms = cur.ms;
        pass.top = cur.top;
        pass.hasDelta = best.ms > 0;
        pass.delta = cur.ms - best.ms;
        if (!records) lap.best = was.best;
        if (records && (best.ms <= 0 || cur.ms < best.ms)) best = cur, pass.record = true;
        history.push_back(cur);
        if (history.size() > 20) history.erase(history.begin());
      }
      cur = {};
      cur.top = (float)speed;
    } else {
      pass.ms = float(tick - lap.start);
      if (best.split.size() > (size_t)was.next) pass.hasDelta = true, pass.delta = pass.ms - best.split[was.next];
    }
    cur.split.resize(gates.size());
    cur.speed.resize(gates.size());
    cur.split[was.next] = was.next ? pass.ms : 0;
    cur.speed[was.next] = (float)speed;
  }
};
}  // namespace fpv
