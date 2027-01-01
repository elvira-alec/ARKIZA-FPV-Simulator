// The referee: pilots simulate their own quads and tell the server where they are. This looks whether a quad of that build
// could have flown there. It costs one look at the walls and one step of the physics for every 16 ms of flight, a small part
// of flying it all again.
#pragma once
#include <array>
#include "protocol.h"
namespace fpv {
// As fast as this quad gets with full throttle and gravity on its side.
inline double topSpeed(const QuadParams& p) {
  World sky;
  sky.size = 1e9;
  SimOptions o;
  o.washStrength = 0, o.rules.damage = 0, o.rules.drain = 0;
  const float full[4] = {1, 1, 1, 1};
  QuadState s;
  s.pos.z = 1e5, s.vbat = p.cells * p.vCellMax, s.q = Quat::axis({1, 0, 0}, kPi);  // straight down
  for (uint64_t t = 0; t < 6000; t++) {
    physicsStep(s, p, sky, full, o, 1, t, 1e-3);
    s.pos = {0, 0, 1e5}, s.w = {}, s.q = Quat::axis({1, 0, 0}, kPi), s.usedAh = 0;
  }
  return len(s.vel);
}
class Judge {
 public:
  static constexpr double kCredit = 1500;  // ms by which packets may come earlier than the first one did
  uint32_t badTick = 0;                    // laps begun before this do not count for the lists
  double share = 0;                        // of the last second, how much did not fit the motors; for the log and tests
  void fit(double top) { top_ = top; }     // a new quad
  void restart() { have_ = false; }        // a new map, lobby or quad: the next sample stands on a platform
  void hold(const FlightSample& s) { last_ = s, held_ = true, haveA_ = false; }  // sent back to there
  const FlightSample& last() const { return last_; }
  double when(uint32_t tick) const { return tick - base_; }  // in ms on the clock of the server
  // Null when all is well, otherwise what is wrong with it.
  const char* look(const World& w, const QuadParams& p, const Rules& ru, const FlightSample& s, double now) {
    if (const char* e = clock(s, now)) return e;
    for (int i = 0; i < 4; i++)
      if (s.rpm[i] > 1.15 * p.cells * p.vCellMax / p.ke + 50) return "motors too fast";
    if (!have_ || s.epoch != last_.epoch) {
      if (!onPlatform(w, p, s)) return "did not start on a platform";
      bits_ = 0, haveA_ = false;
      return take(s);
    }
    const double h = (s.tick - last_.tick) * 1e-3;
    const V3 d = s.pos - last_.pos, dv = s.vel - last_.vel;
    const double v0 = len(last_.vel), v1 = len(s.vel);
    if (held_) {
      if (len(d) > 1 + (v0 + 20) * std::min(h, 0.3)) return "did not go back";
      return take(s);
    }
    const double push = 4 * 1.4 * p.maxThrust / p.mass + kG + 3 * ru.wind;
    if (h > 0.1) {  // the game stood still, or samples are lost for good
      if (len(d) > (std::max(v0, v1) + push * h) * h + 0.5) return "jumped";
      badTick = s.tick, haveA_ = false;
      return take(s);
    }
    if (len(d - (last_.vel + s.vel) * (h / 2)) > (len(dv) + push * h) * h + 0.06) return "jumped";
    const bool bumped = s.bumpAck != last_.bumpAck;
    if (!bumped && v1 > v0 + push * h * 1.1 + 0.3) {
      V3 n;
      double dep;
      if (v1 > v0 + push * h * 1.1 + 5 || !w.contact(s.pos, p.radius + 0.15 + v1 * h, n, dep, true)) return "gained speed from nothing";
    }
    if (v1 > top_ * 1.2 + 2 * ru.wind + 3 && v1 > v0 && !bumped) return "too fast for this drone";
    if (!(s.flags & 1) && (last_.flags & 1)) return "a wreck flew on";
    for (int i = 0; i < 4; i++)
      if ((last_.flags >> (4 + i) & 1) > (s.flags >> (4 + i) & 1) || (last_.blades >> 2 * i & 3) > (s.blades >> 2 * i & 3))
        return "repaired itself";
    if (!(s.flags & 1) && through(w, last_.pos, s.pos)) return "flew through a wall";
    if (!bumped && !fits(w, p, ru, s, dv, h)) return "not flown with its motors";
    return take(s);
  }
  // How much slower than the clock of the server the clock of this pilot ran in between, in ms.
  double slipped(uint32_t from, uint32_t to) const {
    auto least = [&](uint32_t a, uint32_t b) {
      double v = 1e18;
      for (uint32_t k = a; k <= b; k++)
        if (const Lag& l = lag_[k & 1023]; l.sec == k) v = std::min(v, l.ms);
      return v;
    };
    const uint32_t a = from >> 10, b = to >> 10;
    const double x = least(a > 3 ? a - 3 : 0, a + 1), y = least(b > 3 ? b - 3 : 0, b);
    return x > 1e17 || y > 1e17 ? 1e9 : y - x;
  }
  bool lapCounts(int64_t start, int64_t end) const {
    return start >= (int64_t)badTick && slipped((uint32_t)start, (uint32_t)end) < 400 + 0.02 * (end - start);
  }

 private:
  const char* take(const FlightSample& s) {
    last_ = s, have_ = true, held_ = false;
    return nullptr;
  }
  const char* clock(const FlightSample& s, double now) {
    if (!haveBase_) base_ = s.tick - now, haveBase_ = true, now_ = now;
    const double passed = std::max(now - now_, 0.0), lead = s.tick - now - base_;
    now_ = now;
    credit_ = std::min(kCredit, credit_ + passed * 0.002);
    if (have_ && s.tick <= last_.tick) return "clock ran back";
    Lag& l = lag_[(s.tick >> 10) & 1023];
    if (l.sec != s.tick >> 10) l = {s.tick >> 10, 1e18};
    l.ms = std::min(l.ms, now - s.tick);
    if (lead <= 0) {
      base_ += std::max(lead, -0.002 * passed);
      return nullptr;
    }
    base_ += lead;
    if (lead > credit_) {
      credit_ = 300, badTick = s.tick;
      return "clock too fast";
    }
    credit_ -= lead;
    return nullptr;
  }
  static bool onPlatform(const World& w, const QuadParams& p, const FlightSample& s) {
    if (len(s.vel) > 1.5 || s.flags & ~2 || s.blades) return false;
    QuadState q;
    for (int t = -1; t < (int)w.tracks.size(); t++)
      for (int k = 0; k < kLobbySize; k++) {
        resetQuad(q, p, w, k, t);
        if (len(q.pos - s.pos) < 0.2) return true;
      }
    return false;
  }
  // The straight line between two places cuts a little off an edge that was rounded, but it never enters a body on one side
  // and leaves it on the other.
  static bool through(const World& w, V3 a, V3 b) {
    if (b.z < w.ground(b.x, b.y) - 0.1) return true;
    const V3 d = b - a;
    const double l = len(d);
    if (l < 0.005) return false;
    double in, out;
    V3 n, m;
    Color3 c;
    if (!w.raycast(a, d * (1 / l), l, in, n, c)) return false;
    if (!w.raycast(b, d * (-1 / l), l, out, m, c)) return false;
    return l - in - out > 0.1 || (dot(n, m) < -0.8 && l - in - out > 0.003);
  }
  // The turning speeds of the motors, the attitude and the drag say how the speed has to change.
  bool fits(const World& w, const QuadParams& p, const Rules& ru, const FlightSample& s, V3 dv, double h) {
    V3 n;
    double dep;
    if (s.flags & 1 || w.contact(s.pos, p.radius + 0.12, n, dep)) return haveA_ = false, true;
    static const float off[4] = {};
    SimOptions o;
    o.washStrength = 0, o.rules = ru, o.rules.damage = 0;
    // Broken blades pull to the side once per turn: two opposite moments of a turn leave what remains of that on average.
    V3 a;
    const int looks = s.blades ? 2 : 1;
    for (int k = 0; k < looks; k++) {
      QuadState q = stateOf(s, p);
      for (double& f : q.phase) f = k * kPi;
      physicsStep(q, p, w, off, o, 1, s.tick, 1e-3);
      a += (q.vel - s.vel) * (1000.0 / looks);
    }
    if (haveA_) {
      // A broken propeller shakes the whole quad, and one look every 16 ms does not average that out.
      const double miss = len(dv * (1 / h) - (a + a_) * 0.5), room = (s.blades ? 30 : 6) + 0.45 * std::max(len(a + V3{0, 0, kG}), len(a_ + V3{0, 0, kG}));
      bits_ = bits_ << 1 | (miss > room);
    }
    a_ = a, haveA_ = true;
    int bad = 0;
    for (uint64_t b = bits_; b; b &= b - 1) bad++;
    share = bad / 64.0;
    if (bad > 12) badTick = s.tick;
    if (bad <= 32) return true;
    bits_ = 0;
    return false;
  }
  FlightSample last_;
  bool have_ = false, held_ = false, haveBase_ = false, haveA_ = false;
  double base_ = 0, now_ = 0, credit_ = kCredit, top_ = 1e9;
  V3 a_;
  uint64_t bits_ = 0;
  struct Lag {
    uint32_t sec = 0;
    double ms = 1e18;
  };
  std::array<Lag, 1024> lag_{};
};
}  // namespace fpv
