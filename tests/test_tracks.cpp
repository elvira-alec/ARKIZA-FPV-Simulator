// Every track of every map: the line exists, keeps its distance from everything, turns no tighter than a quad can,
// and an autopilot flies the whole lap along it with the real physics and flight controller without touching anything.
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <set>
#include <thread>
#include "../third_party/json.hpp"
#include "backwards.h"
#include "physics.h"
#include "route.h"
using namespace fpv;
struct Way {
  std::vector<V3> p, t;
  std::vector<double> s, k, v;
  std::vector<size_t> gate;  // index of each checkpoint on the way
};
static Way whole(const std::vector<std::vector<V3>>& legs, double vmax, double side, double along) {
  Way w;
  for (auto& l : legs) {
    w.p.insert(w.p.end(), l.begin() + (w.p.empty() ? 0 : 1), l.end());
    w.gate.push_back(w.p.size() - 1);
  }
  const int n = (int)w.p.size();
  w.s.assign(n, 0), w.t.resize(n), w.k.assign(n, 0), w.v.assign(n, vmax);
  for (int i = 1; i < n; i++) w.s[i] = w.s[i - 1] + len(w.p[i] - w.p[i - 1]);
  auto near = [&](int i, double d) {  // point d metres further on
    int j = i;
    while (d > 0 ? j + 1 < n && w.s[j] - w.s[i] < d : j > 0 && w.s[j] - w.s[i] > d) j += d > 0 ? 1 : -1;
    return w.p[j];
  };
  for (int i = 0; i < n; i++) {
    w.t[i] = norm(near(i, .6) - near(i, -.6));
    V3 u = w.p[i] - near(i, -1.2), v = near(i, 1.2) - w.p[i], c = near(i, 1.2) - near(i, -1.2);
    double a = len(u) * len(v) * len(c);
    w.k[i] = a > 1e-6 ? 2 * len(cross(u, v)) / a : 0;
    w.v[i] = std::min(vmax, std::sqrt(side / std::max(w.k[i], 1e-3)));
  }
  w.v[0] = std::min(w.v[0], 4.0);  // from a slow start
  for (int i = 1; i < n; i++) w.v[i] = std::min(w.v[i], std::sqrt(w.v[i - 1] * w.v[i - 1] + 2 * along * (w.s[i] - w.s[i - 1])));
  for (int i = n - 2; i >= 0; i--)
    w.v[i] = std::min(w.v[i], std::sqrt(w.v[i + 1] * w.v[i + 1] + 2 * along * (w.s[i + 1] - w.s[i])));
  return w;
}
static float stickFor(const Rates& r, int axis, double degs) {
  float a = 0, b = 1;
  for (int i = 0; i < 14; i++) {
    float m = (a + b) / 2;
    (betaflightRate(r, axis, m) < std::fabs(degs) ? a : b) = m;
  }
  return degs < 0 ? -a : a;
}
struct Flown {
  bool ok = false;
  double secs = 0, off = 0, top = 0;
  std::string why;
};
static Flown fly(const World& w, const Track& t, const Way& y, const QuadParams& p) {
  Flown out;
  SimOptions o;
  Craft c;
  resetQuad(c.s, p, w);
  const V3 z0{0, 0, 1};
  c.s.pos = y.p[0] - y.t[0] * .3;
  c.s.vel = y.t[0] * y.v[0];
  c.s.q = Quat::axis(z0, t.gates[0].yaw);
  std::vector<double> duty, thrust;
  QuadParams air = p;
  air.rBench = p.rEff;  // the pilot knows his motors as they are in flight
  for (int i = 0; i <= 40; i++)
    duty.push_back(i / 40.0),
        thrust.push_back(4 * p.installed * thrustBench(air, escDuty(p, i / 40.0), 3.75 * p.cells).thrustG * kG / 1000);
  RcInput r;
  uint64_t tick = 0;
  LapState lap;
  size_t at = 0;
  // The motors need a moment, so the quad is held until they run.
  for (int i = 0; i < 400; i++, tick++) {
    QuadState keep = c.s;
    r.arm = i > 50, r.throttle = i > 150 ? .25f : 0;
    c.step(p, w, r, uint32_t(tick / 4 + 1), o, tick);
    c.s.pos = keep.pos, c.s.vel = keep.vel, c.s.q = keep.q, c.s.w = {};
  }
  const double limit = 3 * y.s.back() / 3 + 20;
  V3 sum;
  for (int i = 0; i < limit * 1000; i++, tick++) {
    while (at + 1 < y.p.size() && dot(y.p[at + 1] - c.s.pos, y.t[at + 1]) < 0) at++;
    if (i % 2 == 0) {
      size_t f = at;  // where the quad will be when it has turned
      const double speed = std::max(len(c.s.vel), 1.0);
      while (f + 1 < y.p.size() && y.s[f] - y.s[at] < speed * .05) f++;
      const V3 T = y.t[at], off = y.p[at] - c.s.pos, e = off - T * dot(off, T);
      out.off = std::max(out.off, len(e));
      size_t g = std::min(f + 2, y.p.size() - 1), h = f >= 2 ? f - 2 : 0;
      const V3 bend = (y.t[g] - y.t[h]) * (1 / std::max(y.s[g] - y.s[h], .1));
      const double dv = (y.v[g] * y.v[g] - y.v[h] * y.v[h]) / (2 * std::max(y.s[g] - y.s[h], .1));
      V3 dv0 = y.t[f] * y.v[f] - c.s.vel;
      dv0 = dv0 * std::min(1.0, 2.5 / std::max(len(dv0), 1e-9));
      sum = sum + e * .002;
      V3 a = bend * (y.v[f] * y.v[f]) + y.t[f] * dv + e * 22 + sum * 8 + dv0 * 6.5 + V3{0, 0, kG};
      const V3 up = c.s.q.rot(z0), want = c.s.q.inv(norm(a));
      V3 turn = cross(z0, want);
      const double sn = len(turn), ang = std::atan2(sn, want.z);
      turn = sn > 1e-6 ? turn * (ang / sn) : V3{want.z < 0 ? kPi : 0, 0, 0};
      const V3 ahead = c.s.q.inv(y.t[f]);
      const double yaw = std::hypot(ahead.x, ahead.y) > .5 ? std::atan2(ahead.y, ahead.x) : 0;
      auto deg = [](double x) { return clampv(x * 180 / kPi, -640.0, 640.0); };
      r.roll = stickFor(c.fc.rates, 0, deg(turn.x * 13));
      r.pitch = stickFor(c.fc.rates, 1, deg(turn.y * 13));
      r.yaw = -stickFor(c.fc.rates, 2, deg(clampv(yaw * 4, -5.0, 5.0)));
      const double F = std::max(0.0, p.mass * dot(a, up));
      size_t k = 1;
      while (k + 1 < thrust.size() && thrust[k] < F) k++;
      const double u = duty[k - 1] + (duty[k] - duty[k - 1]) *
                                         clampv((F - thrust[k - 1]) / std::max(thrust[k] - thrust[k - 1], 1e-9), 0.0, 1.0);
      r.throttle = (float)clampv((u - c.fc.rates.idle) / (1 - c.fc.rates.idle), 0.0, 1.0);
    }
    const V3 from = c.s.pos;
    c.step(p, w, r, uint32_t(tick / 4 + 1), o, tick);
    out.top = std::max(out.top, len(c.s.vel));
    updateLap(t.gates, lap, from, c.s.pos, tick);
    V3 n;
    double d;
    char b[160];
    if (w.contact(c.s.pos, p.radius * .9, n, d) || c.s.crashed) {
      snprintf(b, sizeof b, "touched something at %.1f %.1f %.1f on the way to checkpoint %d", c.s.pos.x, c.s.pos.y, c.s.pos.z,
               lap.next + 1);
      out.why = b;
      return out;
    }
    if (len(y.p[at] - c.s.pos) > 6) {
      snprintf(b, sizeof b, "lost the line at %.1f %.1f %.1f on the way to checkpoint %d", c.s.pos.x, c.s.pos.y, c.s.pos.z,
               lap.next + 1);
      out.why = b;
      return out;
    }
    if (lap.laps) {
      out.ok = true, out.secs = lap.last / 1000.0;
      return out;
    }
    // The line ends in the plane of the portal, so half a metre more before the lap counts as missed.
    if (at + 1 >= y.p.size() && dot(c.s.pos - y.p.back(), y.t.back()) > .5) {
      snprintf(b, sizeof b, "reached the end but missed checkpoint %d", lap.next + 1);
      out.why = b;
      return out;
    }
  }
  out.why = "too slow";
  return out;
}
int main(int argc, char** argv) {
  const std::string data = argc > 1 ? argv[1] : "data", only = argc > 2 ? argv[2] : "";
  Database db;
  db.load(data);
  int checks = 0, fails = 0;
  std::mutex mu;
  auto check = [&](bool ok, const std::string& what) {
    checks++;
    if (!ok) fails++, printf("FAIL %s\n", what.c_str());
  };
  // Rank, stars and medal times of every course, see tools/rank_tracks.cpp.
  nlohmann::json medals = nlohmann::json::object();
  try {
    std::ifstream f(data + "/medals.json");
    medals = nlohmann::json::parse(f)["tracks"];
  } catch (const std::exception& e) { check(false, std::string("medals.json: ") + e.what()); }
  std::set<std::string> known;
  std::set<int> ranks;
  for (auto& m : medals) ranks.insert(m.value("rank", 0));
  check(ranks.size() == medals.size() && !ranks.empty() && *ranks.begin() == 1 && *ranks.rbegin() == (int)ranks.size(),
        "medals.json: ranks are not 1, 2, 3 ...");
  for (const char* id : {"race", "park", "open", "site", "town", "bando", "site2", "town2", "park2", "race2", "open2", "neon"}) {
    if (!only.empty() && only != id) continue;
    const World whole_ = World::load(data + "/maps/" + id + ".json");
    std::vector<World> worlds{whole_};  // then every course that can be flown backwards, alone
    for (auto& b : backwards()) {
      Track r;
      if (id != std::string(b.map)) continue;
      check(turnRound(whole_, b.map, b.track, r), std::string(id) + " has no course " + b.track);
      worlds.push_back(whole_), worlds.back().tracks = {r};
    }
    for (const World& w : worlds) {
      const bool back = &w != &worlds[0];
      for (size_t i = 0; i < w.tracks.size(); i++)
        for (size_t k = 0; k < i; k++)
          check(len(w.tracks[i].gates[0].c - w.tracks[k].gates[0].c) > 14,
                std::string(id) + ": start portals of " + w.tracks[i].id + " and " + w.tracks[k].id + " are too close");
      for (auto& t : w.tracks) {
        if (back) break;  // borrows the times of the way forward
        const std::string key = std::string(id) + "/" + t.id, say = "medals.json: " + key + " (run rank_tracks) ";
        known.insert(key);
        check(medals.contains(key), say + "is missing");
        if (!medals.contains(key)) continue;
        const auto& m = medals[key];
        check(m.value("stars", 0) >= 1 && m.value("stars", 0) <= 5 && !m.value("why", "").empty(),
              say + "needs stars and a reason");
        double way = 0;  // no lap is shorter than straight from checkpoint to checkpoint
        for (size_t k = 0; k < t.gates.size(); k++) way += len(t.gates[(k + 1) % t.gates.size()].c - t.gates[k].c);
        for (auto& q : db.quads) {
          const auto times = m.value("times", nlohmann::json::object()).value(q.first, std::vector<double>{});
          bool fine = times.size() == 4;  // bronze, silver, gold, ace
          for (size_t k = 1; fine && k < 4; k++) fine = times[k] < times[k - 1] * .95;
          check(fine && way / times[3] < 45 && way / times[0] > 1.5, say + "has no sane times for " + q.first);
        }
      }
      std::vector<std::thread> pool;
      check(!w.tracks.empty(), std::string(id) + " has tracks");
      for (auto& t : w.tracks)
        pool.emplace_back([&] {
          std::string log;
          char b[400];
          std::vector<std::pair<bool, std::string>> res;
          const std::string name = std::string(id) + "/" + t.id;
          for (const char* quad : {"freestyle5", "air75", "meteor75", "pavo20"}) {
            const QuadParams p = buildQuad(db, db.quads.at(quad));
            const bool small = p.frame.ducted;
            const double want = small ? .6 : .9;
            std::vector<std::vector<V3>> legs;
            bool all = true;
            const size_t n = t.gates.size();
            double room = 9, turn = 1e9, way = 0;
            int nr = 0, nt = 0;
            double plan = 0;
            std::string narrow;
            for (size_t k = 1; k <= n; k++) {
              const Gate &A = t.gates[k - 1], &B = t.gates[k % n];
              const auto t0 = std::chrono::steady_clock::now();
              auto l = planLeg(w, A, B, want);
              plan += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
              snprintf(b, sizeof b, "%s: no line for %s from checkpoint %zu to %zu", name.c_str(), quad, k, k % n + 1);
              res.push_back({!l.empty(), b});
              if (l.empty()) {
                all = false;
                continue;
              }
              for (size_t i = 1; i < l.size(); i++)
                for (double q = 0; q < 1; q += .1) {
                  V3 nn, x = l[i - 1] + (l[i] - l[i - 1]) * q;
                  double d;
                  if (w.contact(x, 1.4, nn, d) && 1.4 - d < room) room = 1.4 - d, nr = int(k % n) + 1;
                  if (k > 1 && k < n && q == 0 && passes(t.gates[0], l[i - 1], l[i]))
                    res.push_back({false, name + ": line runs through the start portal again"});
                  if (q == 0)  // would switch to the other track
                    for (auto& o : w.tracks) {
                      if (o.id == t.id) continue;
                      Gate g = o.gates[0];
                      g.w += 1, g.h += 1;
                      if (passes(g, l[i - 1], l[i]))
                        res.push_back({false, name + ": line runs through the start portal of " + o.id});
                    }
                }
              for (size_t i = 1; i < l.size(); i++) way += len(l[i] - l[i - 1]);
              if (double q = tightest(l); q < turn) turn = q, nt = int(k % n) + 1;
              if (double q = tightest(l); q < 2) snprintf(b, sizeof b, " [%d: %.1f m]", int(k % n) + 1, q), narrow += b;
              legs.push_back(l);
            }
            snprintf(b, sizeof b, "%s: only %.2f m of room for %s towards checkpoint %d", name.c_str(), room, quad, nr);
            res.push_back({room >= (small ? .35 : .55), b});
            snprintf(b, sizeof b, "%s: turn of %.1f m radius for %s towards checkpoint %d", name.c_str(), turn, quad, nt);
            res.push_back({turn >= 1.3, b});
            // The start platforms, of all tracks and of the map, are never in the way, and this track's leads into it.
            for (size_t o = 0; o <= w.tracks.size(); o++) {
              const bool map = o == w.tracks.size();
              if (!map && (back || !w.tracks[o].pad)) continue;  // backwards begins on bare ground, nothing stands there
              const V3 pad = (map ? w.spawn : w.tracks[o].start) + V3{0, 0, .3};
              double gap = 1e9;
              for (auto& l : legs)
                for (size_t i = 1; i < l.size(); i++) gap = std::min(gap, len((l[i] + l[i - 1]) * .5 - pad));
              snprintf(b, sizeof b, "%s: platform of %s is %.1f m from the line", name.c_str(),
                       map ? "the map" : w.tracks[o].id.c_str(), gap);
              res.push_back({gap >= 2.9, b});
            }
            for (int slot = 0; slot < (back ? 1 : 10); slot++) {  // backwards is flown offline only
              QuadState q;
              resetQuad(q, p, w, slot, int(&t - w.tracks.data()));
              V3 nn;
              double d;
              res.push_back({!w.contact(q.pos + V3{0, 0, .35}, .3, nn, d), name + ": no room on the platform"});
            }
            {
              const V3 at = t.pad ? t.start : w.spawn, to = t.gates[0].c - at;
              const double yaw = t.pad ? t.startYaw : w.spawnYaw;
              auto l = planLeg(w, at + V3{0, 0, 1.3}, {}, t.gates[0].c, t.gates[0].dir(), want, .6, want);
              snprintf(b, sizeof b, "%s: bad way from the platform to the start portal", name.c_str());
              res.push_back({!l.empty() && tightest(l) >= 2 && std::hypot(to.x, to.y) < 20 &&
                                 std::cos(yaw) * to.x + std::sin(yaw) * to.y > .95 * std::hypot(to.x, to.y),
                             b});
            }
            if (!all) continue;
            Flown f = fly(w, t, whole(legs, small ? 9 : 13, small ? 9 : 14, small ? 5 : 8), p);
            res.push_back({f.ok, name + ": " + quad + " " + f.why});
            snprintf(
                b, sizeof b,
                "%-13s %-10s %2zu gates %4.0f m, room %.2f (%d), turn %.1f m (%d), %s %.1f s, off %.2f m, %.0f km/h, planned "
                "%.2f s%s\n",
                name.c_str(), quad, n, way, room, nr, turn, nt, f.ok ? "flown" : "FAILED", f.secs, f.off, f.top * 3.6, plan,
                narrow.c_str());
            log += b;
          }
          std::lock_guard<std::mutex> l(mu);
          fputs(log.c_str(), stdout);
          for (auto& r : res) check(r.first, r.second);
        });
      for (auto& t : pool) t.join();
    }
  }
  if (only.empty())
    for (auto& m : medals.items())
      check(known.count(m.key()), "medals.json: there is no course " + m.key() + " (run rank_tracks)");
  printf("%d checks, %d failures\n", checks, fails);
  return fails != 0;
}
