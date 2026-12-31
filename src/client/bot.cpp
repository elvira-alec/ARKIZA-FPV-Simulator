// Headless client: flies a scripted pattern and reports link and prediction quality.
#include <cstdio>
#include <fstream>
#include "route.h"
#include "session.h"
using namespace fpv;
// Follows a line in level mode, always heading for a point a little further on.
static void follow(const std::vector<V3>& line, const Craft& c, size_t& at, RcInput& r) {
  while (at + 1 < line.size() && len(line[at] - c.s.pos) < 2) at++;
  V3 v = (line[at] - c.s.pos) * (at + 1 < line.size() ? 2.5 : 0.9);
  const double top = 5;
  if (len(v) > top) v = v * (top / len(v));
  const V3 a = v - c.s.vel;
  V3 nose = c.s.q.rot({1, 0, 0});
  nose = norm(V3{nose.x, nose.y, 0});
  const double ahead = dot(nose, a), left = nose.x * a.y - nose.y * a.x;
  auto stick = [&](int axis, double tilt) {
    const auto& k = c.fc.rates;
    const double want = clampv(std::fabs(tilt), 0.0, 25.0) / k.angleLimit * betaflightRate(k, axis, 1);
    float lo = 0, hi = 1;
    for (int i = 0; i < 12; i++) (betaflightRate(k, axis, (lo + hi) / 2) < want ? lo : hi) = (lo + hi) / 2;
    return tilt < 0 ? -lo : lo;
  };
  r.pitch = stick(1, ahead * 12), r.roll = stick(0, -left * 12), r.yaw = 0;
  r.throttle = (float)clampv(0.24 + 0.12 * a.z, 0.0, 0.6);
}
int main(int argc, char** argv) {
  std::string host = "127.0.0.1", tf, quad = "freestyle5", data = "data", pin = "*", build = "{}", lobby, name = "bot";
  int port = 7777, secs = 10, track = -1, start = -1, lap = 0, meet = 0, takeoffs = 0;
  double frame = 1, stall = 0, stallAt = 5, step = 0, count = 0.12;
  Impair im;
  bool quiet = false, crash = false, list = false;
  for (int i = 1; i + 1 < argc; i += 2) {
    std::string a = argv[i], v = argv[i + 1];
    if (a == "--host")
      host = v;
    else if (a == "--port")
      port = std::stoi(v);
    else if (a == "--token-file")
      tf = v;
    else if (a == "--quad")
      quad = v;
    else if (a == "--data")
      data = v;
    else if (a == "--seconds")
      secs = std::stoi(v);
    else if (a == "--delay")
      im.delayMs = std::stod(v);
    else if (a == "--burst")
      im.burstMs = std::stod(v);
    else if (a == "--frame")  // ms between two pictures
      frame = std::stod(v);
    else if (a == "--stall")  // ms, once after 5 s, like a PC that loads something
      stall = std::stod(v);
    else if (a == "--stall-at")  // s
      stallAt = std::stod(v);
    else if (a == "--step")  // ms more delay each way after 6 s
      step = std::stod(v);
    else if (a == "--jitter")
      im.jitterMs = std::stod(v);
    else if (a == "--loss")
      im.loss = std::stod(v) / 100;
    else if (a == "--build")  // parts of a custom quad, as JSON
      build = v;
    else if (a == "--pin")
      pin = v;
    else if (a == "--lobby")  // a number, or name:map to open one
      lobby = v;
    else if (a == "--name")
      name = v;
    else if (a == "--track")  // flies through the start portal of this track
      track = std::stoi(v);
    else if (a == "--start")  // resets to the platform of this track after 3 s and stays there
      start = std::stoi(v);
    else if (a == "--lap")  // with --track: flies one whole lap
      lap = std::stoi(v);
    else if (a == "--meet")  // flies to a place that is the same for everybody
      meet = std::stoi(v);
    else if (a == "--list")  // print the lobbies and leave
      list = v == "1";
    else if (a == "--crash")  // dives into the ground at full throttle and reports the damage
      crash = v == "1";
    else if (a == "--takeoffs")  // resets that often and starts like the game: throttle up in the very picture that shows armed
      takeoffs = std::stoi(v);
    else if (a == "--count")  // with --takeoffs: seconds from the reset to armed
      count = std::stod(v);
    else if (a == "--quiet")
      quiet = v == "1";
    else {
      fprintf(stderr, "unknown option %s\n", a.c_str());
      return 2;
    }
  }
  try {
    netInit();
    Database db;
    db.load(data);
    std::ifstream f(tf);
    std::string tok, fp;
    f >> tok;
    NetSession s(db, data);
    s.impair = im;
    s.connect(host, port, tok, pin, fp);
    auto p = s.probe();
    if (!quiet) printf("probe: tls rtt %.2f ms, %.0f Mbit/s\n", p.rttMs, p.mbps);
    json q = json::parse(build);
    q["quad"] = quad;
    if (list) {
      s.askLobbies();
      for (auto& l : s.lobbies)
        printf("lobby %d \"%s\" map=%s players=%d/%d\n", l.id, l.name.c_str(), l.map.c_str(), l.players, l.max);
      return 0;
    }
    if (size_t c = lobby.find(':'); c != std::string::npos)
      q["create"] = {{"name", lobby.substr(0, c)}, {"map", lobby.substr(c + 1)}, {"collisions", meet != 2}};
    else if (!lobby.empty())
      q["lobby"] = std::stoi(lobby);
    s.join(name, q);
    printf("in lobby %d \"%s\" on %s, colour %d\n", s.lobby.id, s.lobby.name.c_str(), s.mapId.c_str(), s.colour());
    fflush(stdout);
    std::vector<V3> way;
    size_t wayAt = 0;
    if (track >= 0) {
      const Gate& g = s.world.tracks.at(track).gates.at(0);
      if (lap) start = track;  // from its own platform
      way = planLeg(s.world, (lap ? s.world.tracks[track].start : s.world.spawn) + V3{0, 0, 3}, {}, g.c, g.dir(), 0.9, 0.5, 0.9);
      if (way.empty()) throw std::runtime_error("No way to the start portal.");
      if (lap) {
        const auto& all = s.world.tracks[track].gates;
        for (size_t i = 0; i < all.size(); i++) {
          auto leg = planLeg(s.world, all[i], all[(i + 1) % all.size()], 0.9);
          if (leg.empty()) throw std::runtime_error("No way to checkpoint " + std::to_string(i + 1));
          way.insert(way.end(), leg.begin() + 1, leg.end());
        }
      }
      way.push_back(g.c + g.dir() * 2);
    }
    if (meet) way = {s.world.spawn + V3{0, 0, 6}};
    if (takeoffs) {
      int up = 0, resets = 0;
      double slow = 0, total = 0;
      auto turn = [&](const RcInput& r, bool rst) {
        s.update(r, rst);
        if (!s.alive()) throw std::runtime_error("Connection lost. " + s.lastError);
        sleepUs(uint64_t(frame * 1000));
      };
      for (double t = 0, t0 = nowUs() * 1e-6; t < 2; t = nowUs() * 1e-6 - t0) turn({}, false);
      for (int k = 0; k < takeoffs; k++) {
        const double t0 = nowUs() * 1e-6;
        const int was = s.epoch();
        double t = 0, on = count, off = 0, last = 0, flew = 0;
        turn({}, true);
        while (t < count + 3 && !flew) {
          t = nowUs() * 1e-6 - t0;
          RcInput r;
          r.mode = 1;
          if (t >= on) {
            const bool armed = s.own().out.armed;
            r.arm = true;
            off = armed ? 0 : off + t - last;
            if (armed) r.throttle = 0.45f;
            if (off > 0.5) on = t + 0.12, off = 0, r = {};
          }
          last = t;
          turn(r, false);
          if (t > on && s.epoch() != was && s.own().s.pos.z > s.world.spawn.z + 1.5) flew = t - count;
        }
        resets += s.epoch() != was;
        up += flew > 0;
        slow = std::max(slow, flew), total += flew;
        if (!quiet) printf("takeoff %d: %.2f s\n", k + 1, flew);
      }
      printf("takeoffs=%d of %d resets=%d mean=%.2fs slowest=%.2fs\n", up, takeoffs, resets, total / std::max(up, 1), slow);
      return up == takeoffs && resets == takeoffs ? 0 : 1;
    }
    V3 eye;
    uint64_t eyeUs = 0;
    int eyeId = 0, eyeN = 0, eyeStops = 0;
    double eyeV = 0, eyeSpeed = 0, eyeJolt = 0, eyeRough = 0;
    double closest = 1e9;
    uint64_t t0 = nowUs(), sum = 0, n = 0, worst = 0, lateWorst = 0;
    bool flew = false;
    double maxZ = 0;
    int seen = 0;
    double hoverZ = 0, tryAt = 1, up = 0;  // up: when the motors were seen armed
    int tries = 1;
    while (nowUs() - t0 < secs * 1000000ull) {
      double t = (nowUs() - t0) * 1e-6;
      RcInput r;
      r.arm = t > tryAt;
      r.mode = 1;
      auto& c = s.own().s;
      // Like a pilot: throttle up only once armed, and flip the switch again when that did not work.
      const bool on = s.own().out.armed;
      if (on && !up) up = t;
      if (!on && t < up + 0.3) up = 0;  // only guessed ahead, the server said no
      if (!up && t > tryAt + 1.2) tryAt = t + 0.3, tries++;
      if (up && t > up + 0.3) {
        double z = 14 + s.world.spawn.z;
        r.throttle = (float)clampv(0.13 + 0.05 * (z - c.pos.z) - 0.06 * c.vel.z, 0.0, 0.6);
        if (quad == "air75") r.throttle += 0.09f;
        if (quad == "meteor75") r.throttle += 0.05f;
        r.roll = 0.5f * (float)std::sin(t * 2.1);
        r.pitch = 0.5f * (float)std::sin(t * 1.7 + 1);
        r.yaw = 0.3f * (float)std::sin(t);
        if (!way.empty()) follow(way, s.own(), wayAt, r);
        if (crash && t > 4) r.throttle = 1, r.pitch = 1, r.roll = r.yaw = 0, r.mode = 0;
      }
      uint64_t a = nowUs();
      if (start >= 0 && t > 3 && (!lap || t < 4)) r = {}, up = 0, tryAt = 4.2, wayAt = 0;
      s.update(r, start >= 0 && t > 3 && t < 3.2, start);
      uint64_t d = nowUs() - a;
      sum += d;
      n++;
      worst = std::max(worst, d);
      if (t > secs - 5) lateWorst = std::max(lateWorst, d);
      if (t < 3) s.stats.corrMaxMm = 0;
      maxZ = std::max(maxZ, c.pos.z);
      hoverZ = c.pos.z;
      flew |= c.pos.z > s.world.spawn.z + 2;
      const auto others = s.remotes();
      seen = std::max(seen, (int)others.size());
      if (!others.empty() && t > 6) {  // how the first of the others moves on the screen
        const V3 at = others[0].pos;
        const double sec = (nowUs() - eyeUs) * 1e-6, v = len(at - eye) / std::max(sec, 1e-4);
        if (eyeUs && eyeId == others[0].id && len(at - eye) < 20) {
          eyeN++, eyeSpeed += v;
          eyeStops += v < 0.02;
          eyeJolt = std::max(eyeJolt, std::fabs(v - eyeV) * sec);
          eyeRough += std::fabs(v - eyeV) * sec;
        }
        eye = at, eyeUs = nowUs(), eyeV = v, eyeId = others[0].id;
      }
      if (meet)
        for (auto& o : s.remotes()) {
          const double d = len(o.pos - s.own().s.pos);
          closest = std::min(closest, t > 4 ? d : 1e9);
        }
      if (!s.alive()) throw std::runtime_error("Connection lost. " + s.lastError + (s.updating ? " (update)" : ""));
      sleepUs(uint64_t(frame * 1000));
      if (stall > 0 && t > stallAt) sleepUs(uint64_t(stall * 1000)), stall = 0;
      if (step > 0 && t > 6) s.impair.delayMs += step, step = 0;
      if (getenv("TRACE") && n % 30 == 0)
        printf("t=%.2f upd=%lluus rtt=%.0f margin=%.0f resyncs=%llu jumps=%llu replays=%llu\n", t, (unsigned long long)d,
               s.stats.rttMs, s.stats.marginMs, (unsigned long long)s.stats.resyncs, (unsigned long long)s.stats.jumps,
               (unsigned long long)s.stats.replays);
    }
    if (crash) {
      auto& q = s.own().s;
      printf("crash test: god_mode=%d crashed=%d fate=%d hull=%.2f props=%.2f/%.2f/%.2f/%.2f arms=%.2f/%.2f/%.2f/%.2f\n",
             s.rules().god, q.crashed, (int)q.fate, q.hull, q.prop[0], q.prop[1], q.prop[2], q.prop[3], q.arm[0], q.arm[1],
             q.arm[2], q.arm[3]);
      return 0;
    }
    if (start >= 0 && !lap) {
      const double off = len(s.own().s.pos - s.world.tracks.at(start).start);
      printf("start=%d off=%.2f m\n", start, off);
      return off < 1 ? 0 : 1;
    }
    if (meet) printf("collisions=%d closest=%.3f m hull=%.2f\n", s.lobby.collisions, closest, s.own().s.hull);
    if (const Records* r = s.records(); lap && r)
      for (auto* l : {&r->day, &r->week, &r->all})
        for (auto& [who, ms] : *l) printf("%s %s %u\n", l == &r->day ? "day" : l == &r->week ? "week" : "all", who.c_str(), ms);
    if (eyeN)
      printf("others: stops=%.1f%% jolt_mean=%.1fmm jolt_max=%.0fmm speed=%.1fm/s\n", 100.0 * eyeStops / eyeN,
             1000 * eyeRough / eyeN, 1000 * eyeJolt, eyeSpeed / eyeN);
    if (track >= 0) printf("track=%d next=%d timed=%d\n", s.boardTrack(), s.lap().next, s.lap().start >= 0);
    auto& k = s.stats;
    printf(
        "controller=%s flew=%s alt=%.1f rtt=%.1fms jitter=%.1fms loss_down=%.1f%% loss_up=%.1f%% input_margin=%.1fms "
        "correction_mean=%.2fmm correction_max=%.1fmm attitude_corr=%.3fdeg jumps=%llu down=%.0fkbit/s update_mean=%lluus "
        "update_max=%lluus late_max=%lluus others=%d arm_tries=%d\n",
        s.fcName.c_str(), flew ? "yes" : "no", hoverZ, k.rttMs, k.jitterMs, k.downLoss, k.upLoss, k.marginMs, k.corrMm,
        k.corrMaxMm, k.corrDeg, (unsigned long long)k.jumps, k.bytes * 8.0 / secs / 1000, (unsigned long long)(sum / n),
        (unsigned long long)worst, (unsigned long long)lateWorst, seen, tries);
    return flew ? 0 : 1;
  } catch (std::exception& e) {
    fprintf(stderr, "error: %s\n", e.what());
    return 1;
  }
}
