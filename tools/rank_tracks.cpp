// How hard is every course, and which lap times deserve a medal? A bot with human limits (it sees late, aims badly, turns the
// quad only so fast, slows down for what it cannot see) flies every course with the real physics and flight controller, with
// each drone, at four levels of skill and with several seeds. Writes data/medals.json and docs/tracks.md.
//   rank_tracks [data] [docs/tracks.md] [only this map: prints, writes nothing]
// Runs by hand after a map, drone or physics change, never in the game. Same input, same output. Two threads, fifteen to thirty minutes.
#include <atomic>
#include <cstdio>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <thread>
#include "physics.h"
#include "route.h"
using namespace fpv;
static const char* const kMaps[] = {"race", "park", "open", "site", "town", "bando", "site2", "town2", "park2", "race2", "open2", "neon"};
struct Drone {
  const char* id;
  double room;   // kept from walls by the planned line
  double speed;  // share of the speed of a pilot with the 5-inch: people fly small quads slower
};
static const Drone kDrones[] = {{"air75", .6, .62}, {"meteor75", .6, .66}, {"light3", .75, .85}, {"freestyle5", .9, 1}, {"pavo20", .62, .74}};
constexpr int kD = 5, kRated = 4;  // only the first four decide how hard a course is, so that a new drone moves no stars
struct Skill {
  double top, g;       // m/s, and thrust used in multiples of the weight
  double turn, gain;   // degrees per second the pilot asks for at most, and how briskly he corrects the attitude
  double see, narrow;  // seconds of visible way ahead he wants, seconds of flight for each metre of free room to the side
  double delay, aim, timing;  // s until he reacts to a mistake; m he misjudges his place; s he turns in early or late
};
static const Skill kSkills[] = {{9, 1.7, 200, 6, 1.1, .100, .24, .24, .060},    // first clean laps
                                {13, 2.2, 320, 7, .75, .060, .22, .17, .045},   // practised
                                {19, 3.2, 480, 9, .45, .032, .20, .11, .030},   // good
                                {29, 4.6, 640, 11, .20, .016, .17, .06, .018}};  // the best there are
// Somebody who flies as well as the practised pilot, but knows the course from one lap only and is in a hurry. His mistakes
// say more about a course than those of people who fly it every day.
static const Skill kGuest = {14, 2.4, 320, 7, .65, .052, .23, .30, .075};
constexpr int kSeeds = 8, kGuests = 16, kHunt = 60;
static const int kPractice[] = {2, 4, 8, 12};  // laps before it counts
static double rnd(uint64_t& s) {  // about normal
  double v = 0;
  for (int i = 0; i < 6; i++) s += 0x9e3779b97f4a7c15ull, v += double(hash64(s) >> 11) / 9007199254740992.0 - .5;
  return v * 1.414;
}
// One closed lap. Point 0 is the start portal.
struct Line {
  std::vector<V3> p, t, bend;
  std::vector<double> s, room, sight;
  std::vector<int> gate;  // where on the line each checkpoint is
  std::vector<int> odd;  // legs whose planned line had to be replaced
  double length = 0;
  int n() const { return (int)p.size(); }
  int wrap(int i) const { return ((i % n()) + n()) % n(); }
  double ds(int i) const { return (i + 1 < n() ? s[i + 1] : length) - s[i]; }
};
// Smallest radius on a leg including both its ends, where it meets the next ones.
static double kink(std::vector<V3> l, const Gate& a, const Gate& b) {
  l.insert(l.begin(), {a.c - a.dir() * 1.5, a.c - a.dir()}), l.push_back(b.c + b.dir()), l.push_back(b.c + b.dir() * 1.5);
  return tightest(l);
}
static bool makeLine(const World& w, const Track& t, const Drone& d, const QuadParams& q, Line& y) {
  const int gates = (int)t.gates.size();
  for (int k = 1; k <= gates; k++) {
    std::vector<V3> l;
    const Gate &a = t.gates[k - 1], &b = t.gates[k % gates];
    for (double r = d.room; l.empty() && r > .4; r *= .8) l = planLeg(w, a, b, r);
    // Where the next checkpoint is right behind, the planned line turns round on the spot. People fly a wide turn there.
    if (!l.empty() && kink(l, a, b) < 1.2) {
      std::vector<V3> best;
      for (double R : {8.0, 5.0})
        for (double sd : {-1.0, 1.0}) {
          if (!best.empty() && R < 8) break;
          const V3 on = norm(V3{a.dir().x, a.dir().y, 0}), sideways = a.side() * sd, mid = a.c + (on + sideways) * R;
          auto m = planLeg(w, a.c, a.dir(), mid, sideways, d.room, .5, d.room);
          auto l2 = planLeg(w, mid, sideways, b.c, b.dir(), d.room, d.room, std::min(d.room, std::min(b.w, b.h) * .36));
          if (m.empty() || l2.empty()) continue;
          m.insert(m.end(), l2.begin() + 1, l2.end());
          if (kink(m, a, b) >= 1.2 && (best.empty() || m.size() < best.size())) best = m;
        }
      if (!best.empty()) y.odd.push_back(k % gates + 1), l = best;
      else y.odd.push_back(-(k % gates + 1));
    }
    if (l.empty()) return false;
    y.gate.push_back(y.n());
    y.p.insert(y.p.end(), l.begin(), l.end() - 1);
  }
  const int n = y.n();
  for (int i = 0; i < n; i++) y.s.push_back(y.length), y.length += len(y.p[(i + 1) % n] - y.p[i]);
  auto near = [&](int i, double at) {
    int j = i;
    for (double go = 0; go < std::fabs(at);) {
      const int k = y.wrap(j + (at > 0 ? 1 : -1));
      go += len(y.p[k] - y.p[j]), j = k;
    }
    return y.p[j];
  };
  for (int i = 0; i < n; i++) {
    y.t.push_back(norm(near(i, .6) - near(i, -.6)));
    const V3 a = near(i, -1.1), b = near(i, 1.1), u = y.p[i] - a, v = b - y.p[i];
    y.bend.push_back((norm(v) - norm(u)) * (2 / std::max(len(u) + len(v), .1)));
    V3 nn;
    double depth, r = 2.5;
    if (w.contact(y.p[i], r, nn, depth)) r -= depth;
    y.room.push_back(r - q.radius);
  }
  for (int k = 0; k < gates; k++) {
    double& r = y.room[y.gate[k]];
    r = std::min(r, std::min(t.gates[k].w, t.gates[k].h) / 2 - q.radius);
  }
  for (int i = 0; i < n; i++) {  // how far along the line the pilot sees: nothing in between, and in the picture
    double far = 0;
    for (int j = i + 1; far < 40 && j < i + n; j++) {
      const V3 to = y.p[y.wrap(j)] - y.p[i];
      const double l = len(to);
      far += y.ds(y.wrap(j - 1));
      if (l < 1.5) continue;
      double at;
      V3 nn;
      Color3 c;
      if (dot(to, y.t[i]) < .45 * l || w.raycast(y.p[i], to * (1 / l), l - .05, at, nn, c)) break;
    }
    y.sight.push_back(far);
  }
  return true;
}
// Fastest speeds on the line for this skill. push scales speed and thrust, for pilots who risk more.
static std::vector<double> speeds(const Line& y, const Drone& d, const QuadParams& p, const Skill& k, double most, double push,
                                  const std::vector<double>& care = {}) {
  const int n = y.n();
  const double T = std::min(k.g * push, .75 * most) * kG;
  std::vector<double> cap(n), v;
  for (int i = 0; i < n; i++) {
    const V3 side = V3{0, 0, kG} - y.t[i] * (kG * y.t[i].z);  // thrust that holds the quad up, across the line
    const double a = dot(y.bend[i], y.bend[i]), b = 2 * dot(y.bend[i], side), c = dot(side, side) - T * T * .85;
    double u = std::sqrt((-b + std::sqrt(std::max(b * b - 4 * a * c, 0.0))) / std::max(2 * a, 1e-9));
    u = std::min({u, k.top * push * d.speed, (y.sight[i] + 2) / k.see * d.speed,
                  std::max(y.room[i], .15) / k.narrow * (.5 + .5 * d.speed)});
    if (!care.empty()) u *= care[i];
    cap[i] = std::max(u, 2.5);
  }
  auto along = [&](int i, double speed, bool brake) {
    const V3 across = y.bend[i] * (speed * speed) + V3{0, 0, kG} - y.t[i] * (kG * y.t[i].z);
    const double pull = std::sqrt(std::max(T * T - dot(across, across), .04 * T * T)) * .8;
    const double drag = .5 * kRho * p.cda.x * speed * speed / p.mass + .25 * speed;
    return std::max(.5, brake ? pull + kG * y.t[i].z + drag * .5 : pull - kG * y.t[i].z - drag);
  };
  for (int pass = 0; pass < 14; pass++) {
    v = cap;
    for (int i = 0; i < 2 * n; i++) {
      const int a = i % n, b = (i + 1) % n;
      v[b] = std::min(v[b], std::sqrt(v[a] * v[a] + 2 * along(a, v[a], false) * y.ds(a)));
    }
    for (int i = 2 * n; i > 0; i--) {
      const int a = (i - 1) % n, b = i % n;
      v[a] = std::min(v[a], std::sqrt(v[b] * v[b] + 2 * along(b, v[b], true) * y.ds(a)));
    }
    // Nobody goes from full thrust to full braking at once.
    std::vector<double> lo(n), so(n);
    auto around = [&](int i, double secs, auto&& f) {
      for (int dir : {-1, 1})
        for (double go = 0, reach = secs * v[i]; go < reach;) {
          i = y.wrap(i + dir), go += y.ds(i), f(i);
          if (go > y.length / 2) break;
        }
    };
    for (int i = 0; i < n; i++) lo[i] = v[i], around(i, .1, [&](int j) { lo[i] = std::min(lo[i], v[j]); });
    for (int i = 0; i < n; i++) {
      double sum = lo[i], c = 1;
      around(i, .1, [&](int j) { sum += lo[j], c++; });
      so[i] = sum / c;
    }
    v = so;
    // The thrust has to turn with the line. Slower where it would have to turn faster than the pilot turns the quad.
    std::vector<V3> up(n);
    for (int i = 0; i < n; i++) {
      const int a = y.wrap(i - 1), b = y.wrap(i + 1);
      up[i] = norm(y.bend[i] * (v[i] * v[i]) + y.t[i] * ((v[b] * v[b] - v[a] * v[a]) / (2 * (y.ds(a) + y.ds(i)))) + V3{0, 0, kG * 1.15});
    }
    bool fine = true;
    const double limit = k.turn * .55 * kPi / 180;
    for (int i = 0; i < n; i++) {
      int a = i, b = i;
      double l = 0;
      while (l < std::max(1.2, .15 * v[i])) l += y.ds(b), b = y.wrap(b + 1), a = y.wrap(a - 1), l += y.ds(a);
      const double ang = std::acos(clampv(dot(up[a], up[b]), -1.0, 1.0)), rate = ang * v[i] / l;
      if (rate > limit) {
        fine = false;
        const double slower = std::max(v[i] * std::max(.88, std::sqrt(limit / rate)), 2.5);
        for (int j = a; j != b; j = y.wrap(j + 1)) cap[j] = std::min(cap[j], std::max(slower, cap[j] * .8));
      }
    }
    if (fine) break;
  }
  return v;
}
static float stickFor(const Rates& r, int axis, double degs) {
  float a = 0, b = 1;
  for (int i = 0; i < 12; i++) {
    float m = (a + b) / 2;
    (betaflightRate(r, axis, m) < std::fabs(degs) ? a : b) = m;
  }
  return degs < 0 ? -a : a;
}
static Quat facing(V3 up, V3 ahead) {
  V3 x = ahead - up * dot(ahead, up);
  if (len(x) < .05) x = cross({0, 1, 0}, up);
  x = norm(x);
  const V3 z0{0, 0, 1}, c = cross(z0, up);
  const Quat tilt = len(c) < 1e-6 ? (up.z > 0 ? Quat{} : Quat{0, 1, 0, 0}) : Quat::axis(c, std::atan2(len(c), up.z));
  const V3 x1 = tilt.rot({1, 0, 0});
  return Quat::axis(up, std::atan2(dot(cross(x1, x), up), dot(x1, x))) * tilt;
}
struct Thrust {  // what the pilot knows about his throttle
  std::vector<double> duty, force;
  explicit Thrust(const QuadParams& p) {
    QuadParams air = p;
    air.rBench = p.rEff;
    for (int i = 0; i <= 40; i++)
      duty.push_back(i / 40.0),
          force.push_back(4 * p.installed * thrustBench(air, escDuty(p, i / 40.0), 3.75 * p.cells).thrustG * kG / 1000);
  }
  float stick(double F, double idle) const {
    size_t k = 1;
    while (k + 1 < force.size() && force[k] < F) k++;
    const double u = duty[k - 1] + (duty[k] - duty[k - 1]) *
                                       clampv((F - force[k - 1]) / std::max(force[k] - force[k - 1], 1e-9), 0.0, 1.0);
    return (float)clampv((u - idle) / (1 - idle), 0.0, 1.0);
  }
};
// What a pilot learns by flying the same lap again: where the quad drifts off, he leans against it a little earlier.
struct Habit {
  std::vector<V3> lean;
  explicit Habit(const Line& y) : lean(y.n()) {}
  void learn(const Line& y, const std::vector<double>& v, const std::vector<V3>& off, const std::vector<V3>& drift) {
    const int n = y.n();
    std::vector<V3> add(n);
    for (int i = 0; i < n; i++) {
      int j = i;
      for (double go = 0; go < .22 * v[i]; j = y.wrap(j + 1)) go += y.ds(j);
      add[i] = off[j] * 2.0 + drift[j] * 1.2;
    }
    for (int i = 0; i < n; i++) {
      V3 sum;
      int c = 0;
      for (int k = -3; k <= 3; k++, c++) sum += lean[y.wrap(i + k)] * .9 + lean[i] * .1 + add[y.wrap(i + k)];
      sum = sum * (1.0 / c);
      add[i] = {}, next.resize(n), next[i] = sum * std::min(1.0, 12 / std::max(len(sum), 1e-9));
    }
    lean = next;
  }

 private:
  std::vector<V3> next;
};
struct Lap {
  double secs = 0, top = 0;
  int errors = 0;
  std::vector<int> at;  // checkpoints he failed to reach
};
static Lap flyLap(const World& w, const Track& t, const Line& y, const std::vector<double>& v, const QuadParams& p,
                  const Thrust& th, const Skill& k, uint64_t seed, Habit& habit, bool learns = false) {
  Lap out;
  const int gates = (int)t.gates.size();
  SimOptions o;
  o.rules.damage = 0;  // a touch counts as a mistake anyway, and he goes on with a whole quad
  Craft c;
  c.seed = uint32_t(seed);
  resetQuad(c.s, p, w);
  RcInput r;
  uint64_t tick = 0, dice = seed * 7919 + 17;
  int at = 0;
  V3 aim, lean;
  double early = 0;
  constexpr int kPast = 128;
  std::vector<V3> pastE(kPast), pastV(kPast);
  int beat = 0;
  std::vector<V3> off_(y.n()), drift(y.n());
  auto place = [&](int i, double most, int hold) {  // on the line, flying, motors running
    const double speed = std::min(most, v[i]);
    const V3 up = norm(y.bend[i] * (speed * speed) + V3{0, 0, kG});
    c.s.pos = y.p[i], c.s.vel = y.t[i] * speed, c.s.w = {}, c.s.q = facing(up, y.t[i]);
    const QuadState keep = c.s;
    for (int h = 0; h < hold; h++, tick++) {
      r.arm = tick > 50, r.roll = r.pitch = r.yaw = 0, r.throttle = tick > 150 ? .3f : 0;
      c.step(p, w, r, uint32_t(tick / 4 + 1), o, tick);
      c.s.pos = keep.pos, c.s.vel = keep.vel, c.s.q = keep.q, c.s.w = {}, c.s.fate = 0, c.s.crashed = false;
    }
    at = i, aim = lean = {}, early = 0;
    for (auto& e : pastE) e = {};
    for (auto& e : pastV) e = {};
  };
  int from = 0;
  for (double back = 0; back < std::min(35.0, y.length * .4);) from = y.wrap(from - 1), back += y.ds(from);
  place(from, 99, 500);
  LapState lap;
  bool slow = false;
  double F = 0;
  const double step = .002, sq = std::sqrt(2 * step / .45);  // his misjudgements last about half a second
  for (int i = 0; i < 400000; i++, tick++) {
    while (dot(y.p[y.wrap(at + 1)] - c.s.pos, y.t[y.wrap(at + 1)]) < 0 && len(y.p[y.wrap(at + 1)] - c.s.pos) < 9) at = y.wrap(at + 1);
    if (i % 2 == 0) {
      for (int a = 0; a < 3; a++) aim[a] += -aim[a] * step / .45 + k.aim * sq * rnd(dice);
      early += -early * step / .45 + k.timing * sq * rnd(dice);
      const double speed = std::max(len(c.s.vel), 1.0);
      const double lead = std::max(0.0, speed * (.7 / k.gain + .03 + early));
      int f = at;
      for (double go = 0; go < lead; f = y.wrap(f + 1)) go += y.ds(f);
      const V3 T = y.t[at], off = y.p[at] - c.s.pos;
      const V3 dv0 = T * v[at] - c.s.vel;
      off_[at] = off - T * dot(off, T), drift[at] = dv0 - T * dot(dv0, T);
      pastE[beat % kPast] = off - T * dot(off, T) + aim;
      pastV[beat % kPast] = T * v[at] - c.s.vel;
      const int then = std::max(0, beat - int(k.delay / step));
      const V3 e = pastE[then % kPast], dv = pastV[then % kPast];
      beat++;
      const int g = y.wrap(f + 1), h = y.wrap(f - 1);
      const double push = (v[g] * v[g] - v[h] * v[h]) / (2 * (y.ds(h) + y.ds(f)));
      const V3 up = c.s.q.rot({0, 0, 1});
      // What he feels: air drag, and thrust that is not what he expected.
      const V3 felt = c.s.q.rot(c.s.acc) - up * (F / p.mass);
      lean += (felt - lean) * (step / .12);
      const double u = std::min(speed, 1.15 * v[f]);
      auto cut = [](V3 a, double most) { return a * std::min(1.0, most / std::max(len(a), 1e-9)); };
      V3 a = y.bend[f] * (u * u) + y.t[f] * push + cut(e, 2.5) * 2.4 + cut(dv, 5) * 2.6 + habit.lean[f] - cut(lean, 25) + V3{0, 0, kG};
      if (len(a) < 2.5) a += up * 2.5;
      const V3 want = c.s.q.inv(norm(a));
      V3 turn = cross({0, 0, 1}, want);
      const double sn = len(turn), ang = std::atan2(sn, want.z);
      turn = sn > 1e-6 ? turn * (ang / sn) : V3{want.z < 0 ? kPi : 0, 0, 0};
      const V3 ahead = c.s.q.inv(y.t[f]);
      const double yaw = std::hypot(ahead.x, ahead.y) > .5 ? std::atan2(ahead.y, ahead.x) : 0;
      turn = cut(turn * k.gain, k.turn * kPi / 180) * (180 / kPi);
      const float soft = float(step / (.025 + step));  // thumbs do not jump
      r.roll += (stickFor(c.fc.rates, 0, turn.x) - r.roll) * soft;
      r.pitch += (stickFor(c.fc.rates, 1, turn.y) - r.pitch) * soft;
      r.yaw += (-stickFor(c.fc.rates, 2, clampv(yaw * 4, -5.0, 5.0) * 180 / kPi) - r.yaw) * soft;
      F = clampv(p.mass * dot(a, up), 0.0, .95 * th.force.back());
      r.throttle += (th.stick(F, c.fc.rates.idle) - r.throttle) * soft;
    }
    const V3 was = c.s.pos;
    c.step(p, w, r, uint32_t(tick / 4 + 1), o, tick);
    const int next = lap.next;
    updateLap(t.gates, lap, was, c.s.pos, int64_t(tick));
    out.top = std::max(out.top, len(c.s.vel));
    if (lap.laps) break;
    V3 nn;
    double depth;
    const double gone = next == lap.next ? [&] {  // past the checkpoint without going through it
      const Gate& g = t.gates[next];
      const V3 x = c.s.pos - g.c;
      const int left = y.wrap(at - y.gate[next]);
      return left < 12 && dot(x, g.dir()) > .6 ? 1.0 : 0.0;
    }() : 0;
    if (gone > 0 || c.s.crashed || len(y.p[at] - c.s.pos) > 6 || w.contact(c.s.pos, p.radius * .9, nn, depth)) {
      if (next == 0 && lap.start < 0) {  // on the way in: that is not part of the lap, but its time no longer counts
        slow = true, lap.start = int64_t(tick), lap.next = 1 % gates;
        place(y.wrap(y.gate[0] + 1), 5, 60);
        continue;
      }
      out.errors++, out.at.push_back(next);
      if (next == 0) break;  // the last checkpoint of the lap
      if (out.errors > 3 * gates) break;
      lap.next = (next + 1) % gates;
      place(y.wrap(y.gate[next] + 1), 5, 60);  // put back on the line at the checkpoint he missed
    }
  }
  if (learns) habit.learn(y, v, off_, drift);
  if (!out.errors && lap.laps && !slow) out.secs = lap.last / 1000.0;
  return out;
}
struct Result {
  std::string map, mapName, id, name;
  int gates = 0;
  bool line[kD] = {};
  double length = 0, errors[kD][4] = {}, clean[kD][4] = {}, secs[kD][4] = {}, plan[kD][4] = {}, best[kD] = {}, guest[kD] = {}, top[kD] = {};
  std::vector<int> fails;  // of the guest at each checkpoint
  std::vector<int> odd;
  int tries = 0, dives = 0, climbs = 0, blind = 0;
  double unseen = 0, gap = 9, radius = 9, turning = 0, up = 0, tight = 0, part[6] = {}, score = 0;
  int rank = 0, stars = 0;
  std::string why;
  double medal[kD][4] = {};
};
static double median(std::vector<double> a) {
  if (a.empty()) return 0;
  std::sort(a.begin(), a.end());
  return a[a.size() / 2];
}
static void run(const World& w, const Track& t, const QuadParams* quads, const std::vector<Thrust>& th, Result& r) {
  r.map = w.id, r.mapName = w.name, r.id = t.id, r.name = t.name, r.gates = (int)t.gates.size();
  r.fails.assign(r.gates, 0);
  for (int d = 0; d < kD; d++) {
    const QuadParams& p = quads[d];
    Line y;
    if (!(r.line[d] = makeLine(w, t, kDrones[d], p, y))) continue;
    const double most = th[d].force.back() / (p.mass * kG);
    {
      Habit habit(y);
      const auto v = speeds(y, kDrones[d], p, kGuest, most, 1);
      flyLap(w, t, y, v, p, th[d], kGuest, 900, habit, true);
      for (int s = 0; s < kGuests; s++, r.tries++) {
        const Lap l = flyLap(w, t, y, v, p, th[d], kGuest, 1 + s, habit);
        r.guest[d] += double(l.errors) / kGuests;
        for (int g : l.at) r.fails[g]++;
      }
    }
    for (int k = 0; k < 4; k++) {
      std::vector<double> times;
      int clean = 0, errors = 0, laps = 0;
      auto best = [&](const Lap& l) {
        if (l.secs > 0 && (!r.best[d] || l.secs < r.best[d])) r.best[d] = l.secs, r.top[d] = l.top;
      };
      Habit habit(y);
      auto v = speeds(y, kDrones[d], p, kSkills[k], most, 1);
      for (int i = 0; i < y.n(); i++) r.plan[d][k] += y.ds(i) / v[i];
      for (int s = 0; s < kPractice[k]; s++) flyLap(w, t, y, v, p, th[d], kSkills[k], 900 + s, habit, true);
      for (int s = 0; s < kSeeds; s++, laps++) {
        const Lap l = flyLap(w, t, y, v, p, th[d], kSkills[k], 1 + s, habit);
        errors += l.errors;
        if (l.secs > 0) clean++, times.push_back(l.secs);
        if (k == 3) best(l);
      }
      r.errors[d][k] = double(errors) / laps, r.clean[d][k] = double(clean) / laps, r.secs[d][k] = median(times);
      if (k < 3) continue;
      // The ace goes on: slower where he failed, faster everywhere else, until the time is up. The fastest clean lap counts.
      std::vector<double> care(r.gates, .72), way(y.n());
      for (int s = 0; s < kHunt; s++) {
        for (int i = 0, g = 0; i < y.n(); i++) {
          while (g + 1 < r.gates && i >= y.gate[g + 1]) g++;
          way[i] = care[g];
        }
        v = speeds(y, kDrones[d], p, kSkills[3], most, 1.4, way);
        const Lap l = flyLap(w, t, y, v, p, th[d], kSkills[3], 1000 + s, habit, true);
        best(l);
        for (auto& c : care) c = std::min(1.0, c * 1.02);
        for (int g : l.at) care[(g + r.gates - 1) % r.gates] *= .88, care[(g + 2 * r.gates - 2) % r.gates] *= .985;
      }
    }
    if (d != 2) continue;
    r.odd = y.odd;
    // What the course looks like from the seat of the 5-inch.
    r.length = y.length;
    for (int i = 0; i < y.n(); i++) {
      const double b = len(y.bend[i]);
      r.turning += b * y.ds(i), r.up += std::fabs(y.t[i].z) * y.ds(i);
      r.radius = std::min(r.radius, 1 / std::max(b, .01));
      r.tight += clampv((1.6 - y.room[i]) / 1.2, 0.0, 1.0) * y.ds(i) / y.length;
    }
    for (int k = 0; k < r.gates; k++) {
      const Gate &g = t.gates[k], &e = t.gates[(k + 1) % r.gates];
      r.gap = std::min(r.gap, 2 * (y.room[y.gate[k]] + p.radius));
      if (g.pitch < -.8) r.dives++;
      if (g.pitch > .8) r.climbs++;
      const V3 to = e.c - g.c;
      // Out of sight matters where there is no time left to look for it.
      const double way = (k + 1 < r.gates ? y.s[y.gate[k + 1]] : y.length) - y.s[y.gate[k]], soon = clampv((45 - way) / 25, .1, 1.0);
      double at;
      V3 nn;
      Color3 c;
      if (dot(norm(to), g.dir()) < .45 || w.raycast(g.c, norm(to), len(to) - .3, at, nn, c)) r.unseen += soon, r.blind += soon > .5;
    }
  }
}
// Six parts, each from 0 to 1. What happened to the bots weighs most, because all the rest is in there as well. The others
// are what people complain about but a bot, which knows its course by heart, does not feel.
static const double kWeight[6] = {.34, .14, .18, .16, .12, .06};
static void judge(std::vector<Result>& all) {
  for (auto& r : all) {
    double e = 0;
    for (int d = 0; d < kRated; d++) e += (.6 * r.guest[d] + .4 * (r.errors[d][1] + r.errors[d][2])) / kRated;
    r.part[0] = 1 - std::exp(-e / 1.5);                              // mistakes per lap
    r.part[1] = clampv(.5 * r.tight / .6 + .5 * (2.6 - r.gap) / 1.4, 0.0, 1.0);        // room next to the quad
    r.part[2] = clampv(r.turning / r.length / .25, 0.0, 1.0);                          // radians per metre of course
    r.part[3] = clampv(.6 * (r.dives + r.climbs) / 3.0 + .4 * r.up / r.length / .4, 0.0, 1.0);  // up and down
    r.part[4] = clampv(r.unseen / r.gates / .7, 0.0, 1.0);                      // next checkpoint out of sight
    r.part[5] = clampv((r.gates - 5) / 13.0, 0.0, 1.0);                                // concentration
    r.score = 0;
    for (int i = 0; i < 6; i++) r.score += kWeight[i] * r.part[i];
  }
  std::sort(all.begin(), all.end(), [](auto& a, auto& b) {
    return a.score != b.score ? a.score < b.score : a.map + a.id < b.map + b.id;
  });
  const int n = (int)all.size();
  for (int i = 0; i < n; i++) {
    Result& r = all[i];
    const double q = (i + .5) / n;
    r.rank = i + 1, r.stars = q < .16 ? 1 : q < .40 ? 2 : q < .66 ? 3 : q < .87 ? 4 : 5;
    std::vector<std::pair<double, std::string>> say;
    char b[120];
    auto add = [&](double weight, const char* f, auto... a) { snprintf(b, sizeof b, f, a...), say.push_back({weight, b}); };
    if (r.dives) add(.5 + .5 * r.dives, r.dives > 1 ? "%d dives" : "a dive", r.dives);
    if (r.climbs) add(.4 + .4 * r.climbs, r.climbs > 1 ? "%d vertical climbs" : "a vertical climb", r.climbs);
    if (r.gap < 2.3) add(1.2 * (2.6 - r.gap), "openings down to %.1f m", r.gap);
    if (r.blind) add(1.3 * r.part[4], r.blind > 1 ? "%d blind exits" : "a blind exit", r.blind);
    if (r.radius < 4) add(1.2 * r.part[2], "turns down to %.1f m radius", r.radius);
    if (r.gates > 13) add(.6 * r.part[5], "%d checkpoints", r.gates);
    if (r.up / r.length > .18) add(1.2 * r.up / r.length, "%.0f m up and down", r.up);
    std::stable_sort(say.begin(), say.end(), [](auto& a, auto& b) { return a.first > b.first; });
    if (q < .3 && say.size() > 1) say.resize(1);
    for (size_t k = 0; k < say.size() && k < 3; k++) r.why += (k ? ", " : "") + say[k].second;
    if (q < .3) r.why = r.why.empty() ? "wide and flowing" : "mostly easy, " + r.why;
    if (r.why.empty()) r.why = "speed";
    for (int d = 0; d < kD; d++) {
      // Ace: 4 % behind the fastest clean lap. The others are what the pilots of that level flew, with time for the mistakes
      // of a person, kept within sensible distance of the ace. A level that never finished clean gets its planned time.
      const double ace = r.best[d] * 1.04;
      auto level = [&](int k) { return r.secs[d][k] > 0 ? r.secs[d][k] : r.plan[d][k]; };
      const double gold = clampv(level(2) * 1.06, ace * 1.12, ace * 1.35), silver = clampv(level(1) * 1.10, gold * 1.15, gold * 1.5),
                   bronze = clampv(level(0) * 1.20, silver * 1.25, silver * 1.7);
      const double m[4] = {bronze, silver, gold, ace};
      for (int k = 0; k < 4; k++) r.medal[d][k] = std::ceil(m[k] * 10 - 1e-9) / 10;
    }
  }
}
static bool write(const std::vector<Result>& all, const std::string& data, const std::string& doc) {
  std::ofstream j(data + "/medals.json", std::ios::binary);
  char b[600];
  j << "{\"version\":1,\"tracks\":{\n";
  for (size_t i = 0; i < all.size(); i++) {
    const Result& r = all[i];
    snprintf(b, sizeof b, "\"%s/%s\":{\"rank\":%d,\"stars\":%d,\"score\":%.2f,\"why\":\"%s\",\"times\":{", r.map.c_str(),
             r.id.c_str(), r.rank, r.stars, r.score, r.why.c_str());
    j << b;
    for (int d = 0; d < kD; d++) {
      const double* m = r.medal[d];
      snprintf(b, sizeof b, "%s\"%s\":[%.1f,%.1f,%.1f,%.1f]", d ? "," : "", kDrones[d].id, m[0], m[1], m[2], m[3]);
      j << b;
    }
    j << (i + 1 < all.size() ? "}},\n" : "}}\n");
  }
  j << "}}\n";
  std::ofstream m(doc, std::ios::binary);
  m << "# Courses from easy to hard\n\n"
       "Written by `tools/rank_tracks.cpp`; do not edit by hand. Times are flying laps in seconds with the 5-inch.\n"
       "`data/medals.json` also has those for the other four drones.\n\n"
       "| Rank | Map | Course | Stars | Length | Bronze | Silver | Gold | Ace | What makes it hard |\n"
       "|---:|---|---|---|---:|---:|---:|---:|---:|---|\n";
  for (auto& r : all) {
    const double* t = r.medal[2];
    snprintf(b, sizeof b, "| %d | %s | %s | %d | %.0f m | %.1f | %.1f | %.1f | %.1f | %s |\n", r.rank, r.mapName.c_str(),
             r.name.c_str(), r.stars, r.length, t[0], t[1], t[2], t[3], r.why.c_str());
    m << b;
  }
  m << "\n## Where the numbers come from\n\n"
       "A bot flies every course with the real physics and flight controller: each drone, four levels of skill, "
    << kSeeds << " attempts\neach, and " << kHunt << " more for the ace: faster and faster, and slower again where it failed. "
    << "It has human limits: it reacts to\n"
       "its mistakes 0.17 to 0.24 s late, misjudges its place and its turn-in, turns the quad only so fast, and slows down for\n"
       "what it cannot see and for narrow openings. It learns where it drifts off in 2 to 12 laps before it counts. A touch or a\n"
       "missed checkpoint is a mistake; the bot is then put back on the line and goes on, so every checkpoint gets its share.\n\n"
       "Difficulty is a sum of six parts, each from 0 to 1:\n\n"
       "| Share | Part |\n|---:|---|\n"
       "| 34 % | mistakes per lap, all three drones: mostly those of a bot in a hurry that has seen the course once |\n"
       "| 18 % | turning per metre |\n| 16 % | dives, climbs and height flown |\n| 14 % | room next to the quad |\n"
       "| 12 % | checkpoints from which the next one cannot be seen |\n| 6 % | number of checkpoints |\n\n"
       "The mistakes count most because they are measured and contain a little of everything. The others are what is hard for a\n"
       "person but not for a bot that knows the way. Stars follow the rank: the easiest 16 % get one, the hardest 13 % five.\n\n"
       "- **Ace**: 4 % slower than the fastest clean lap of the best bot, so it can be flown.\n"
       "- **Gold, silver, bronze**: the usual clean lap of the good, practised and careful bot plus 6, 10 and 20 % for what goes\n"
       "  wrong in a person's lap, kept within a fixed distance of each other.\n\n"
       "## Not checked against people\n\n"
       "There were no lap times of people to compare with, so the skill of the bots is an estimate. The bot also follows the line\n"
       "of the arrows, which keeps its distance from everything; a person who cuts corners can be faster, above all on wide\n"
       "courses. With real times from the leaderboard: compare each medal with them (about 80 % of the pilots who finish should\n"
       "get bronze, 40 % silver, 12 % gold, 2 % ace), change `kSkills` or the factors in `judge()` in the tool, and run it again.\n";
  m << "\n## Where laps end\n\n"
       "Checkpoints that the bot in a hurry did not reach in a third of its laps or more, all drones together:\n\n";
  for (auto& r : all)
    for (int g = 0; g < r.gates; g++)
      if (r.fails[g] * 3 >= r.tries)
        m << "- " << r.mapName << ", " << r.name << ": checkpoint " << g + 1 << ", " << 100 * r.fails[g] / r.tries << " %\n";
  return j.good() && m.good();
}
int main(int argc, char** argv) {
  const std::string data = argc > 1 ? argv[1] : "data", doc = argc > 2 ? argv[2] : "docs/tracks.md", only = argc > 3 ? argv[3] : "";
  Database db;
  db.load(data);
  QuadParams quads[kD];
  std::vector<Thrust> th;
  for (int d = 0; d < kD; d++) quads[d] = buildQuad(db, db.quads.at(kDrones[d].id)), th.emplace_back(quads[d]);
  std::vector<World> worlds;
  for (auto m : kMaps)
    if (only.empty() || only == m) worlds.push_back(World::load(data + "/maps/" + m + ".json"));
  std::vector<std::pair<const World*, const Track*>> jobs;
  for (auto& w : worlds)
    for (auto& t : w.tracks) jobs.push_back({&w, &t});
  std::vector<Result> all(jobs.size());
  std::atomic<size_t> next{0};
  auto work = [&] {
    for (size_t i; (i = next++) < jobs.size();) run(*jobs[i].first, *jobs[i].second, quads, th, all[i]);
  };
  std::thread other(work);
  work(), other.join();
  judge(all);
  bool ok = true;
  for (auto& r : all) {
    printf("%2d %d* %.2f %-15s %4.0f m %2d gates |", r.rank, r.stars, r.score, (r.map + "/" + r.id).c_str(), r.length, r.gates);
    for (double x : r.part) printf(" %.2f", x);
    printf(" | %s\n", r.why.c_str());
    for (int d = 0; d < kD; d++) {
      printf("      %-10s guest %.1f err", kDrones[d].id, r.guest[d]);
      for (int k = 0; k < 4; k++) printf("  %5.1f s (plan %5.1f) %3.0f%% %.1f err", r.secs[d][k], r.plan[d][k], 100 * r.clean[d][k], r.errors[d][k]);
      printf(" | best %.1f, %.0f km/h | %.1f %.1f %.1f %.1f%s\n", r.best[d], r.top[d] * 3.6, r.medal[d][0], r.medal[d][1],
             r.medal[d][2], r.medal[d][3], !r.line[d] ? " NO LINE" : r.best[d] <= 0 ? " NEVER CLEAN" : "");
      ok &= r.best[d] > 0;
    }
    for (int g : r.odd) printf("      line to checkpoint %d turns round on the spot%s\n", std::abs(g), g < 0 ? ", no other way found" : "");
    for (int g = 0; g < r.gates; g++)
      if (r.fails[g] * 3 >= r.tries) printf("      checkpoint %d: missed in %d of %d laps\n", g + 1, r.fails[g], r.tries);
  }
  if (!ok) return printf("a course without a clean lap: nothing written\n"), 1;
  if (only.empty() && !write(all, data, doc)) return printf("cannot write\n"), 1;
  return 0;
}
