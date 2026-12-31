// Laps of one pilot on all tracks of a map. Every track counts at the same time, so nobody has to say which one is flown.
#pragma once
#include "world.h"
namespace fpv {
struct Course {
  LapState lap;
  uint32_t best = 0;  // since joining the lobby, a reset does not clear them
  uint16_t laps = 0;
};
class LapBook {
 public:
  void enter(const World& w) {  // a new map or lobby
    all_.assign(clampv<size_t>(w.tracks.size(), 1, 255), {});
    track_ = 0;
  }
  void restart() {  // back at the spawn
    for (auto& c : all_) c.lap = {};
  }
  // The track on which this finished a lap, or -1.
  // was, tick: when it was at from and at to. A portal in between is timed to the millisecond.
  int move(const std::vector<Track>& tracks, V3 from, V3 to, int64_t before, int64_t tick) {
    int now = -1, done = -1;
    for (size_t i = 0; i < all_.size() && i < tracks.size(); i++) {
      Course& c = all_[i];
      const LapState was = c.lap;
      updateLap(tracks[i].gates, c.lap, from, to, tick, tick - before);
      if (c.lap.next == was.next && c.lap.start == was.start) continue;
      if (now != track_) now = (int)i;  // where two tracks share an opening, the present one stays
      if (c.lap.laps == was.laps) continue;
      c.laps++;
      done = (int)i;
      if (!c.best || c.lap.last < c.best) c.best = (uint32_t)c.lap.last;
    }
    if (now >= 0) track_ = (uint8_t)now;
    return done;
  }
  uint8_t track() const { return track_; }  // whose start portal or next checkpoint was passed last
  const Course& now() const { return all_[track_]; }
  Course on(size_t track) const { return track < all_.size() ? all_[track] : Course{}; }

 private:
  std::vector<Course> all_ = std::vector<Course>(1);  // never empty
  uint8_t track_ = 0;
};
}  // namespace fpv
