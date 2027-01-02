#include <condition_variable>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <deque>
#include <set>
#include <thread>
#include "config.h"
#include "courses.h"
#include "judge.h"
#include "protocol.h"
#include "records.h"
#include "tunnel.h"
#include "../render/worker_proto.h"
#ifdef __linux__
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
using namespace fpv;
static std::atomic<bool> g_stop{false}, g_update{false};
static void logf(const char* f, ...) {
  char t[32];
  time_t n = time(nullptr);
  strftime(t, sizeof t, "%Y-%m-%dT%H:%M:%SZ", gmtime(&n));
  char b[900];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b, f, a);
  va_end(a);
  fprintf(stderr, "%s %s\n", t, b);
}
static std::string clean(const std::string& s, size_t mx) {
  std::string o;
  for (unsigned char c : s)
    if (c >= 32 && c < 127 && c != '"' && c != '\\' && o.size() < mx) o += c;
  return o.empty() ? "pilot" : o;
}

struct Hist {  // step-time statistics
  std::vector<uint32_t> v;
  void add(uint32_t x) { v.push_back(x); }
  std::string text() {
    if (v.empty()) return "no data";
    std::sort(v.begin(), v.end());
    double m = 0;
    for (auto x : v) m += x;
    char b[160];
    snprintf(b, sizeof b, "mean %.1f us, p50 %u, p99 %u, p99.9 %u, max %u", m / v.size(), v[v.size() / 2], v[v.size() * 99 / 100],
             v[v.size() * 999 / 1000], v.back());
    v.clear();
    return b;
  }
};
struct Peer {
  bool relay = false;
  uint32_t flow = 0;
  Addr a;
  bool set = false;
};
// Pilots on one map. The first one belongs to the server and always exists, the others end with their last pilot.
struct Lobby {
  int id = 0, owner = 0;  // owner: the player who may change its map, 0 = only an admin
  std::string name, map;
  std::shared_ptr<const World> world;
  bool collide = true;
};
struct Player {
  std::mutex tellMu;
  uint64_t told = 0;  // the newest list of players it was sent, under tellMu
  int id = 0;
  std::shared_ptr<Lobby> lobby;
  LapBook courses;
  uint64_t lobbyUs = 0;
  std::string name, ip, tokenName;
  bool admin = false, host = false;
  uint32_t session = 0;
  Sealer tx;
  Opener rx;
  Peer peer;
  std::shared_ptr<TlsStream> ctl;
  QuadConfig cfg;
  QuadParams params;
  Rates rates;
  Craft craft;
  std::unique_ptr<SitlFc> sitl;
  int slot = 0;
  InputSample held;
  uint64_t lastRxUs = 0;  // a datagram that opened
  uint32_t echoUs = 0;
  RateLimit udpRate{450, 900};
  uint64_t lossTop = 0, lossRx = 0, rxCount = 0, lossT = 0;
  uint8_t loss = 0;
  uint32_t flightTicks = 0;
  bool ghost = true;  // just put on a platform: passes through others until it is clear of them
  // The flight as the pilot tells it. craft holds the newest place that the judge accepted.
  Judge judge;
  uint8_t stage = 0;  // counts up with every new map, lobby or quad; what was flown before that is void
  int place = 0;      // where it starts then
  bool live = false;  // heard something of this stage
  std::vector<FlightSample> wait = std::vector<FlightSample>(kSampleKeep);  // by seq, until all before it are here
  uint32_t have = 0, newest = 0;
  uint64_t gapUs = 0;
  bool fixing = false;  // was sent back and has not confirmed it
  uint8_t fixSeq = 0, bumpSeq = 0, bumpAck = 0;
  FlightSample fix;
  std::vector<Bump> bumps;  // not confirmed yet
  struct At {
    double ms;  // on the clock of the server
    FlightSample s;
  };
  std::deque<At> way;  // the last second, for collisions
  uint64_t toldUs = 0;
  // Only for pilots in a browser, whose quads the server flies.
  bool resetHeld = false;
  ArmHelp armHelp;
  uint32_t hostInputId = 0, appliedInputId = 0;
  InputSample hostSample;
};
using PlayerPtr = std::shared_ptr<Player>;

struct Server {
  ServerConfig cfg;
  Database db;
  std::mutex worldMu;
  std::map<std::string, std::shared_ptr<const World>> worlds;  // read once, shared by all lobbies
  std::map<int, std::shared_ptr<Lobby>> lobbies;
  TokenStore tokens;
  std::unique_ptr<TlsServer> tls;
  SimOptions opt;
  std::string dhash;
  std::mutex mu;
  std::map<uint32_t, PlayerPtr> players;
  uint32_t tick = 1000;
  int nextId = 1;
  std::condition_variable cv;
  uint32_t cvTick = 0;
  std::mutex cvMu;
  Sock udp = kNoSock;
  std::unique_ptr<RelayTunnel> relay;
  std::atomic<int> conns{0}, hostViewers{0};
  std::mutex ipMu;
  struct IpState {
    RateLimit rl{0.5, 20};
    int fails = 0;
    uint64_t lastFail = 0, banUntil = 0;
  };
  std::map<std::string, IpState> ips;
  struct FlownLap {
    std::string map, key, name;
    uint32_t ms;
  };
  std::vector<FlownLap> flown;  // since the records thread looked last
  Records records;              // want mu, like the lobbies
  std::vector<std::thread> threads;
  explicit Server(const ServerConfig& c) : cfg(c), tokens(c.stateDir + "/tokens.json"), records(c.stateDir + "/records.json") {
    db.load(cfg.dataDir);
    dhash = dataHash(cfg.dataDir);
    opt.rules = cfg.rules;
    auto l = std::make_shared<Lobby>();
    l->id = 1, l->name = "Main lobby", l->map = cfg.map, l->world = worldOf(cfg.map), l->collide = cfg.collisions;
    lobbies[1] = l;
  }
  std::shared_ptr<const World> worldOf(const std::string& m) {
    if (m.empty() || m.size() > 32 || m.find_first_of("/.\\") != std::string::npos) throw std::runtime_error("bad map name");
    std::lock_guard<std::mutex> l(worldMu);
    auto& w = worlds[m];
    if (!w) try {
        w = std::make_shared<const World>(World::load(cfg.dataDir + "/maps/" + m + ".json"));
      } catch (std::exception&) {
        worlds.erase(m);
        throw std::runtime_error("There is no map called '" + clean(m, 32) + "'.");
      }
    return w;
  }
  // ---- lobbies; these want mu to be held ----
  int countIn(const Lobby& l) const {
    int n = 0;
    for (auto& [s, p] : players) n += p->lobby.get() == &l;
    return n;
  }
  std::shared_ptr<Lobby> newLobby(std::string name, const std::string& map, std::shared_ptr<const World> w, int owner) {
    if ((int)lobbies.size() >= cfg.maxLobbies) throw std::runtime_error("There are too many lobbies. Join one of them.");
    int id = 1;
    while (lobbies.count(id)) id++;
    auto l = std::make_shared<Lobby>();
    l->id = id, l->owner = owner, l->map = map, l->world = w;
    l->name = name.empty() ? "Lobby " + std::to_string(id) : name;
    lobbies[id] = l;
    logf("lobby %d open name=\"%s\" map=%s", id, l->name.c_str(), map.c_str());
    return l;
  }
  // The lobby that q asks for: "create" {name, map}, "lobby" id, or nothing: the fullest one with a free place, so that
  // people meet, and a new one when all are full.
  std::shared_ptr<Lobby> choose(const Player& p, const json& q, const std::string& map, std::shared_ptr<const World> w) {
    if (q.contains("create")) {
      const std::string n = q["create"].value("name", "");
      auto l = newLobby(n.empty() ? p.name + "'s lobby" : clean(n, 24), map, w, p.id);
      l->collide = q["create"].value("collisions", true);
      return l;
    }
    if (int id = q.value("lobby", 0)) {
      auto it = lobbies.find(id);
      if (it == lobbies.end()) throw std::runtime_error("That lobby has closed.");
      if (it->second != p.lobby && countIn(*it->second) >= cfg.lobbySize) throw std::runtime_error("That lobby is full.");
      return it->second;
    }
    std::shared_ptr<Lobby> best;
    int most = -1;
    for (auto& [id, l] : lobbies)
      if (int n = countIn(*l); n < cfg.lobbySize && n > most) most = n, best = l;
    return best ? best : newLobby("", map, w, 0);
  }
  void enter(Player& p, std::shared_ptr<Lobby> l) {
    p.lobby = l;
    p.lobbyUs = nowUs();
    std::set<int> used;
    for (auto& [s, o] : players)
      if (o.get() != &p && o->lobby == l) used.insert(o->slot);
    p.slot = 0;
    while (used.count(p.slot)) p.slot++;
    p.courses.enter(*l->world);
    newStage(p);
  }
  void tidy(std::shared_ptr<Lobby> l) {  // somebody left l
    if (!l || l->id == 1) return;
    const Player* next = nullptr;
    bool here = false;
    for (auto& [s, o] : players)
      if (o->lobby == l) {
        here |= o->id == l->owner;
        if (!next || o->lobbyUs < next->lobbyUs) next = o.get();
      }
    if (!next) {
      logf("lobby %d closed", l->id);
      lobbies.erase(l->id);
    } else if (l->owner && !here)
      l->owner = next->id;  // whoever is there longest takes over
  }
  json lobbyJson(const Lobby& l) const {
    std::string by;
    for (auto& [s, p] : players)
      if (l.owner && p->id == l.owner) by = p->name;
    return {{"id", l.id},
            {"name", l.name},
            {"map", l.map},
            {"players", countIn(l)},
            {"max", cfg.lobbySize},
            {"owner", l.owner},
            {"by", by},
            {"tracks", l.world->tracks.size()},
            {"collisions", l.collide},
            {"damage", opt.rules.damage > 0 && !opt.rules.god}};
  }
  json lobbyList() {
    std::lock_guard<std::mutex> g(mu);
    json a = json::array();
    for (auto& [id, l] : lobbies) a.push_back(lobbyJson(*l));
    return {{"type", "lobbies"},
            {"lobbies", a},
            {"players", players.size()},
            {"max", cfg.maxPlayers},
            {"more", (int)lobbies.size() < cfg.maxLobbies}};
  }
  void moveTo(PlayerPtr p, const json& q) {
    const std::string map = q.contains("create") ? q["create"].value("map", cfg.map) : cfg.map;
    auto w = worldOf(map);
    std::shared_ptr<Lobby> from, to;
    {
      std::lock_guard<std::mutex> l(mu);
      if (nowUs() - p->lobbyUs < 1000000) throw std::runtime_error("Please wait a moment before changing the lobby again.");
      from = p->lobby;
      to = choose(*p, q, map, w);
      if (to == from) return;
      enter(*p, to);
      tidy(from);
    }
    logf("lobby id=%d from=%d to=%d", p->id, from->id, to->id);
    broadcastRoster(from);
    broadcastRoster(to);
  }
  void setMap(Player& p, const std::string& m) {
    auto w = worldOf(m);
    std::shared_ptr<Lobby> b;
    {
      std::lock_guard<std::mutex> l(mu);
      b = p.lobby;
      if (!p.admin && b->owner != p.id) throw std::runtime_error("Only the pilot who opened this lobby can change its map.");
      b->map = m, b->world = w;
      for (auto& [s, o] : players)
        if (o->lobby == b) {
          o->courses.enter(*w);
          newStage(*o);
        }
    }
    broadcastRoster(b);
  }
  void setCollisions(Player& p, bool on) {
    std::shared_ptr<Lobby> b;
    {
      std::lock_guard<std::mutex> l(mu);
      b = p.lobby;
      if (!p.admin && b->owner != p.id) throw std::runtime_error("Only the pilot who opened this lobby can change that.");
      b->collide = on;
      for (auto& [s, o] : players)
        if (o->lobby == b) o->ghost = true;  // nobody is thrown apart right now
    }
    broadcastRoster(b);
  }
  void respawn(Player& p, int track = -1) {
    uint32_t sd = p.craft.seed;
    Rates r = p.rates;
    if (p.craft.out.armed && p.host) logf("disarm id=%d name=\"%s\" why=reset", p.id, p.name.c_str());
    p.craft = Craft{};
    p.craft.seed = sd;
    p.craft.fc.rates = r;
    // The best place of the platform where nobody stands now, whoever came first.
    for (int k = 0; k < kLobbySize; k++) {
      resetQuad(p.craft.s, p.params, *p.lobby->world, k, track);
      bool free = true;
      for (auto& [s, o] : players)
        if (o.get() != &p && o->lobby == p.lobby) free &= len(o->craft.s.pos - p.craft.s.pos) > 0.35;
      p.place = k;
      if (free) break;
    }
    p.ghost = true;
    p.flightTicks = 0;
    p.courses.restart();
    p.way.clear();
  }
  // Another map, lobby or quad: the pilot hears of it with the roster and begins again on a platform.
  void newStage(Player& p) {
    p.stage++;
    p.live = p.fixing = false;  // hits stay in the list until they are confirmed, the pilot ignores them
    p.judge.restart();
    respawn(p);
  }

  // ---- simulation thread ----
  void simLoop() {
#ifdef __linux__
    if (cfg.simCore >= 0) {
      cpu_set_t s;
      CPU_ZERO(&s);
      CPU_SET(cfg.simCore, &s);
      if (pthread_setaffinity_np(pthread_self(), sizeof s, &s)) logf("warn: cannot pin simulation to core %d", cfg.simCore);
    }
    if (cfg.realtime) {
      sched_param sp{};
      sp.sched_priority = 20;
      if (pthread_setschedparam(pthread_self(), SCHED_FIFO | SCHED_RESET_ON_FORK, &sp))
        logf("note: no real-time priority (needs CAP_SYS_NICE); using normal scheduling");
    }
#endif
    uint64_t next = nowUs(), report = next + 60000000;
    uint64_t late = 0;
    Hist h;
    int div = 0;
    size_t active = 0;
    const int every = std::max(1, 1000 / cfg.stateHz);
    while (!g_stop) {
      const int step = hostViewers > 0 ? 1 : 4;  // pilots with the game fly at home, only those in a browser are flown here
      uint64_t now = nowUs();
      if (now < next) {
        waitUntil(next);
        now = nowUs();
      }
      if (now - next > 100000) {
        late += (now - next) / 1000;
        next = now;
      }  // stalled: drop time rather than spiral
      uint64_t t0 = nowUs();
      {
        std::lock_guard<std::mutex> l(mu);
        stepAll(step);
        active = players.size();
      }
      uint32_t dt = uint32_t(nowUs() - t0);
      next += step * 1000;
      if (active) h.add(dt);
      if ((div += step) >= every) {
        div = 0;
        {
          std::lock_guard<std::mutex> l(cvMu);
          cvTick++;
        }
        cv.notify_all();
      }
      if (now > report) {
        report = now + 60000000;
        if (!h.v.empty()) {
          size_t n = h.v.size();
          std::string s = h.text();
          logf("perf step_time %s, samples %zu, dropped_ms %llu, players %zu", s.c_str(), n, (unsigned long long)late, active);
        }
        late = 0;
      }
    }
  }
  static void waitUntil(uint64_t us) {
#ifdef __linux__
    timespec t{time_t(us / 1000000), long(us % 1000000) * 1000};
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, nullptr);
#else
    uint64_t n = nowUs();
    if (us > n + 2000) sleepUs(us - n - 1500);
    while (nowUs() < us) std::this_thread::yield();
#endif
  }
  static std::string describe(const Player& p) {
    const auto& s = p.craft.s;
    char b[160];
    snprintf(b, sizeof b, "height=%.1f speed=%.1f tilt=%.0f throttle=%.2f broken=%d fate=%d battery=%.1f",
             s.pos.z - p.lobby->world->ground(s.pos.x, s.pos.y), len(s.vel),
             std::acos(clampv(s.q.rot({0, 0, 1}).z, -1.0, 1.0)) * 180 / kPi, p.held.throttle / 65535.0, !canFly(s, p.params),
             (int)s.fate, s.vbat);
    return b;
  }
  RcInput inputFor(Player& p) {
    p.appliedInputId = p.hostInputId;
    p.held = p.hostSample;
    bool rst = p.held.flags & 8;
    if (rst && !p.resetHeld) respawn(p, resetTrack(p.held));
    p.resetHeld = rst;
    RcInput r = unpackRc(p.held);
    if (nowUs() - p.lastRxUs > 1000000) r = RcInput{};
    p.armHelp.apply(r, p.craft.out.armed);
    return r;
  }
  // ---- flights of the pilots, checked ----
  void lapDone(Player& p, int track, bool counts, uint32_t end) {
    const World& w = *p.lobby->world;
    const LapState& l = p.courses.on(track).lap;
    if (!counts) {
      logf("lap refused id=%d name=\"%s\" ms=%lld clock_slip=%.0f doubtful=%.0f%%", p.id, p.name.c_str(), (long long)l.last,
           p.judge.slipped(end - (uint32_t)l.last, end), p.judge.share * 100);
    } else if (flown.size() < 1000)
      flown.push_back({p.lobby->map, Records::key(p.lobby->map, w.tracks[track]), p.name, (uint32_t)l.last});
  }
  void accept(Player& p, const FlightSample& s) {
    if (s.stage != p.stage || (p.fixing && s.fixAck != p.fixSeq)) return;
    const World& w = *p.lobby->world;
    const FlightSample was = p.judge.last();
    const bool first = !p.live || s.epoch != was.epoch, back = p.fixing;
    if (p.live && s.tick > was.tick && s.tick < was.tick + kSampleTicks / 2) return;  // nobody sends that many
    if (const char* why = p.judge.look(w, p.params, opt.rules, s, nowUs() / 1000.0)) {
      const uint64_t now = nowUs();
      if (now - p.toldUs > 1000000) {
        p.toldUs = now;
        logf("flight refused id=%d name=\"%s\" why=\"%s\" at=%.1f,%.1f,%.1f speed=%.1f", p.id, p.name.c_str(), why, s.pos.x, s.pos.y,
             s.pos.z, len(s.vel));
      }
      if (!p.live) {  // not even once on a platform
        p.fix = sampleOf(p.craft, p.params, s.tick);
      } else
        p.fix = was;
      p.fix.stage = p.stage, p.fix.epoch = s.epoch, p.fix.tick = s.tick;
      p.live = true, p.fixing = true, p.fixSeq++;
      p.judge.hold(p.fix);
      p.courses.restart();
      return;
    }
    p.fixing = false;
    const bool armed = s.flags & 2, wasArmed = p.craft.out.armed;
    p.held.throttle = uint16_t((s.pilot & 127) * 516), p.held.flags = s.pilot >> 7;
    if (first) p.ghost = true, p.flightTicks = 0, p.courses.restart(), p.way.clear();
    p.live = true;
    p.craft.s = stateOf(s, p.params), p.craft.out.armed = armed;
    if (wasArmed && !armed)  // pilot: the game stops the motors after a landing, a crash or for a reset
      logf("disarm id=%d name=\"%s\" why=%s %s", p.id, p.name.c_str(), first ? "reset" : s.pilot & 128 ? "flight controller" : "pilot",
           describe(p).c_str());
    if (armed && !first) p.flightTicks += s.tick - was.tick;
    while (!p.bumps.empty() && (int8_t)(p.bumps.front().seq - s.bumpAck) <= 0) p.bumps.erase(p.bumps.begin());
    p.bumpAck = s.bumpAck;
    p.way.push_back({std::max(p.judge.when(s.tick), p.way.empty() ? -1e18 : p.way.back().ms + 1), s});
    while (p.way.size() > 64) p.way.pop_front();
    if (first || back || p.craft.s.crashed) return;
    if (const int k = p.courses.move(w.tracks, was.pos, s.pos, was.tick, s.tick); k >= 0)
      lapDone(p, k, p.judge.lapCounts(s.tick - p.courses.on(k).lap.last, s.tick), s.tick);
  }
  void stepAll(int ticks) {
    tick += ticks;
    static std::vector<FcIn> in;  // only the simulation thread comes here
    static std::vector<Player*> ps, all;
    static std::vector<FcOut> out;
    static std::vector<char> sent;
    if (in.size() < players.size())
      in.resize(players.size()), ps.resize(in.size()), out.resize(in.size()), sent.resize(in.size());
    int n = 0;
    all.clear();
    for (auto& [s, p] : players) {
      all.push_back(p.get());
      if (!p->host || ticks > 1) continue;
      ps[n] = p.get();
      RcInput rc = inputFor(*p);
      in[n] = p->craft.sense(p->params, rc, tick / kBlock, opt, tick);
      n++;
    }
    for (int i = 0; i < n; i++) {
      sent[i] = false;
      if (ps[i]->sitl) try {
          ps[i]->sitl->send(in[i], 1000);
          sent[i] = true;
        } catch (std::exception&) { sitlDied(*ps[i]); }
    }
    for (int i = 0; i < n; i++)
      if (!sent[i]) out[i] = ps[i]->craft.fc.step(in[i], 1e-3);
    for (int i = 0; i < n; i++)
      if (sent[i]) try {
          out[i] = ps[i]->sitl->recv();
        } catch (std::exception&) {
          sitlDied(*ps[i]);
          out[i] = ps[i]->craft.fc.step(in[i], 1e-3);
        }
    for (int i = 0; i < n; i++) {
      Player& p = *ps[i];
      V3 a = p.craft.s.pos;
      const World& w = *p.lobby->world;
      p.craft.apply(p.params, w, out[i], opt, tick);
      if (p.craft.out.armed) p.flightTicks++;
      if (tick % kSampleTicks == 0) {
        p.live = true;
        p.way.push_back({nowUs() / 1000.0, sampleOf(p.craft, p.params, tick)});
        while (p.way.size() > 64) p.way.pop_front();
      }
      if (p.craft.s.crashed) continue;
      if (const int k = p.courses.move(w.tracks, a, p.craft.s.pos, tick - 1, tick); k >= 0) lapDone(p, k, true, tick);
    }
    if (tick % 8 < (uint32_t)ticks) bump(all);
  }
  // ---- drones against drones ----
  // Everybody's way is known a little later than it was flown, so this looks at the last stretch that both have told. Who was
  // hit gets the push once, as an event, and adds it to the own flight; until that is confirmed the two do not meet again.
  struct Pair {
    double ms = 0;
    bool open = false;
    uint8_t a = 0, b = 0;  // the hits that have to be confirmed
  };
  std::map<std::pair<int, int>, Pair> pairs;
  static QuadState placeAt(const Player& p, double ms) {
    size_t i = p.way.size() - 1;
    while (i > 0 && p.way[i - 1].ms > ms) i--;
    if (i == 0) return stateOf(p.way[0].s, p.params);
    const auto &x = p.way[i - 1], &y = p.way[i];
    const double span = y.ms - x.ms, f = clampv((ms - x.ms) / span, 0.0, 1.0), h = span * 1e-3;
    QuadState s = stateOf(y.s, p.params);
    if (h > 0.2) return s;
    s.pos = x.s.pos + x.s.vel * (h * f) + (y.s.pos - x.s.pos - x.s.vel * h) * (f * f);
    s.vel = x.s.vel + (y.s.vel - x.s.vel) * f;
    s.w = x.s.w + (y.s.w - x.s.w) * f;
    const double k = x.s.q.w * y.s.q.w + x.s.q.x * y.s.q.x + x.s.q.y * y.s.q.y + x.s.q.z * y.s.q.z < 0 ? -f : f;
    const Quat &q = x.s.q, &r = y.s.q;
    s.q = Quat{q.w * (1 - f) + r.w * k, q.x * (1 - f) + r.x * k, q.y * (1 - f) + r.y * k, q.z * (1 - f) + r.z * k}.normalized();
    return s;
  }
  static uint8_t hit(Player& p, const QuadState& was, const QuadState& is) {
    Bump b;
    b.dv = is.vel - was.vel, b.dw = is.w - was.w;
    for (int i = 0; i < 4; i++) b.prop[i] = float(was.prop[i] - is.prop[i]), b.arm[i] = float(was.arm[i] - is.arm[i]);
    b.hull = float(was.hull - is.hull);
    if (p.host) {
      QuadState& s = p.craft.s;
      s.vel += b.dv, s.w += b.dw, s.hull -= b.hull, s.still = 0;
      for (int i = 0; i < 4; i++) s.prop[i] = std::max(0.0, s.prop[i] - b.prop[i]), s.arm[i] = std::max(0.0, s.arm[i] - b.arm[i]);
      return p.bumpAck = p.bumpSeq;
    }
    b.seq = ++p.bumpSeq, b.epoch = p.way.back().s.epoch;
    p.bumps.push_back(b);
    return b.seq;
  }
  void bump(const std::vector<Player*>& ps) {
    const double now = nowUs() / 1000.0;
    if (pairs.size() > 5000) pairs.clear();
    static std::vector<char> close;
    close.assign(ps.size(), false);
    for (size_t i = 0; i < ps.size(); i++)
      for (size_t k = i + 1; k < ps.size(); k++) {
        Player &a = *ps[i], &b = *ps[k];
        if (a.lobby != b.lobby || !a.lobby->collide || !a.live || !b.live || a.way.size() < 2 || b.way.size() < 2) continue;
        if ((a.ghost || b.ghost) && closeBy(a.craft.s, a.params, b.craft.s, b.params, 0.1)) close[i] = close[k] = true;
        const double end = std::min(a.way.back().ms, b.way.back().ms);
        auto far_ = [&](double span) {  // cannot have met in that time
          const V3 d = a.way.back().s.pos - b.way.back().s.pos;
          const double r = a.params.radius + b.params.radius + 1 + 2 * (len(a.way.back().s.vel) + len(b.way.back().s.vel) + 5) * span;
          return dot(d, d) > r * r;
        };
        if (far_(0.1) || now - end > 1000) continue;  // who has not been heard for a second is only a picture
        Pair& m = pairs[{std::min(a.id, b.id), std::max(a.id, b.id)}];
        const bool turned = a.id > b.id;
        if (m.open) {
          if ((int8_t)(a.bumpAck - (turned ? m.b : m.a)) < 0 || (int8_t)(b.bumpAck - (turned ? m.a : m.b)) < 0) continue;
          m.open = false, m.ms = end;
        }
        m.ms = std::max(m.ms, std::max(end - 200, std::max(a.way.front().ms, b.way.front().ms)));
        if (a.ghost || b.ghost) m.ms = end;
        for (; m.ms < end; m.ms += 1) {
          QuadState x = placeAt(a, m.ms), y = placeAt(b, m.ms);
          if (!closeBy(x, a.params, y, b.params, 0.02)) {  // skip what the two cannot have closed in that time
            const double gap = len(x.pos - y.pos) - a.params.radius - b.params.radius - 0.02;
            m.ms += std::floor(clampv(gap / (len(x.vel - y.vel) + 10) * 1000 - 1, 0.0, 200.0));
            continue;
          }
          const QuadState x0 = x, y0 = y;
          int still = 0;
          bool touched = false;
          for (int j = 0; j < 15 && still < 3; j++) {  // the touch lasts a few ms
            const bool t = collide(x, a.params, y, b.params, opt.rules, 1e-3);
            touched |= t;
            if (!t && !j) break;
            still = t ? 0 : still + 1;
            for (QuadState* s : {&x, &y}) s->pos += s->vel * 1e-3, s->q = (s->q * Quat::rotvec(s->w * 1e-3)).normalized();
          }
          if (!touched) continue;
          // They must part at walking pace at least, or two that lean on each other would stay inside each other until the
          // next hit can be told.
          const V3 d = x0.pos - y0.pos, n = len(d) > 1e-4 ? norm(d) : V3{0, 0, 1};
          if (const double v = dot(x.vel - y.vel, n); v < 0.8) {
            const double k = (0.8 - v) / (a.params.mass + b.params.mass);
            x.vel += n * (k * b.params.mass), y.vel += n * (-k * a.params.mass);
          }
          m.open = true;
          const uint8_t sa = hit(a, x0, x), sb = hit(b, y0, y);
          m.a = turned ? sb : sa, m.b = turned ? sa : sb;
          logf("hit id=%d and id=%d at %.1f m/s", a.id, b.id, len(x0.vel - y0.vel));
          break;
        }
      }
    for (size_t i = 0; i < ps.size(); i++) ps[i]->ghost &= close[i];
  }
  void tellUpdate() {
    std::vector<std::shared_ptr<TlsStream>> v;
    {
      std::lock_guard<std::mutex> l(mu);
      for (auto& [s, p] : players)
        if (!p->host) v.push_back(p->ctl);
    }
    logf("update announced to %zu pilots", v.size());
    const std::string m =
        json{{"type", "error"}, {"update", true}, {"error", "The server is updating itself. It is back in a moment."}}.dump();
    for (auto& c : v) c->sendMsg(m);  // games before 1.0.14 show it as a plain message
  }
  void recordLoop() {
    int64_t day = Records::dayOf(time(nullptr));
    while (!g_stop) {
      sleepUs(200000);
      if (g_update.exchange(false)) tellUpdate();
      const int64_t today = Records::dayOf(time(nullptr));
      std::set<std::string> news;  // maps whose lists changed
      std::vector<std::shared_ptr<Lobby>> tell;
      std::string file;
      {
        std::lock_guard<std::mutex> l(mu);
        for (auto& f : flown)
          if (records.add(f.key, f.name, f.ms, today)) news.insert(f.map);
        flown.clear();
        for (auto& [id, b] : lobbies)
          if (today != day || news.count(b->map)) tell.push_back(b);
        if (!news.empty()) file = records.text();
      }
      day = today;
      if (!file.empty() && !writePrivateFile(cfg.stateDir + "/records.json", file)) logf("warn: cannot write records.json");
      for (auto& b : tell) broadcastRoster(b);
    }
  }
  void sitlDied(Player& p) {
    p.sitl.reset();
    logf("error: Betaflight SITL for player %d stopped, using the built-in controller", p.id);
  }

  // ---- datagrams ----
  void sendTo(const Peer& p, const Bytes& b) {
    if (!p.set) return;
    if (p.relay) {
      if (relay) relay->sendUdp(p.flow, b.data(), b.size());
    } else
      udpSend(udp, p.a, b.data(), b.size());
  }
  void onDatagram(const uint8_t* d, size_t n, const Peer& from) {
    if (n < kUdpOverhead || d[0] != 'F') return;
    PlayerPtr p;
    {
      std::lock_guard<std::mutex> l(mu);
      auto it = players.find(packetSession(d));
      if (it == players.end()) return;
      p = it->second;
    }
    uint64_t now = nowUs();
    if (!p->udpRate.take(now)) return;
    Bytes pl;
    uint8_t type;
    FlightPacket ip;
    if (!p->rx.open(d, n, pl, type) || type != kInput || !decode(pl, ip)) return;
    std::lock_guard<std::mutex> l(mu);
    p->peer = from;
    p->peer.set = true;
    p->rxCount++;
    if (p->rx.lastSeq < p->rx.top) return;  // late duplicate
    p->echoUs = ip.clientUs;
    p->lastRxUs = now;
    for (auto& s : ip.samples) {
      if (s.seq <= p->have || s.seq > p->have + kSampleKeep * 4) continue;
      if (s.seq > p->have + kSampleKeep - 1) p->have = s.seq - (kSampleKeep - 1);  // the pilot no longer has the ones before
      p->wait[s.seq % kSampleKeep] = s;
      p->newest = std::max(p->newest, s.seq);
    }
    auto next = [&] {
      while (p->have < p->newest && p->wait[(p->have + 1) % kSampleKeep].seq == p->have + 1)
        accept(*p, p->wait[++p->have % kSampleKeep]), p->gapUs = now;
    };
    next();
    if (p->have >= p->newest) p->gapUs = now;
    if (now - p->gapUs > 4000000) {  // lost for good
      while (p->have < p->newest && p->wait[(p->have + 1) % kSampleKeep].seq != p->have + 1) p->have++;
      next();
    }
    if (now - p->lossT > 1000000) {
      uint64_t ex = p->rx.top - p->lossTop, got = p->rxCount - p->lossRx;
      if (p->lossT && ex) p->loss = (uint8_t)std::lround(100.0 * (got >= ex ? 0 : ex - got) / ex);
      p->lossTop = p->rx.top;
      p->lossRx = p->rxCount;
      p->lossT = now;
    }
  }
  void rxLoop() {
    uint8_t b[2048];
    while (!g_stop) {
      Peer p;
      int n = udpRecv(udp, p.a, b, sizeof b, 200);
      if (n > 0) onDatagram(b, n, p);
    }
  }
  static OtherState other(const Player& p) {
    OtherState o;
    o.id = (uint8_t)p.id;
    o.tick = p.way.empty() ? 0 : p.way.back().s.tick;
    o.pos = p.craft.s.pos;
    o.vel = p.craft.s.vel;
    o.q = p.craft.s.q;
    for (int i = 0; i < 4; i++) o.rpm[i] = (uint8_t)clampv(p.craft.s.motorW[i] / 25, 0.0, 255.0);
    o.flags = flagsOf(p.craft.s, p.craft.out.armed);
    o.blades = bladesOf(p.craft.s, p.params.blades);
    return o;  // best and laps depend on who gets the packet, see txLoop
  }
  void txLoop() {
    uint32_t seen = 0;
    struct Out {
      PlayerPtr p;
      StatePacket s;
      Peer to;
    };
    while (!g_stop) {
      {
        std::unique_lock<std::mutex> l(cvMu);
        cv.wait_for(l, std::chrono::milliseconds(200), [&] { return cvTick != seen || g_stop; });
        seen = cvTick;
      }
      std::vector<Out> o;
      {
        std::lock_guard<std::mutex> l(mu);
        uint64_t now = nowUs();
        std::map<const Lobby*, std::vector<std::pair<OtherState, const Player*>>> all;
        for (auto& [s, p] : players)
          if (p->live && !p->way.empty()) all[p->lobby.get()].push_back({other(*p), p.get()});
        for (auto& [s, p] : players) {
          if (!p->peer.set || p->host) continue;
          StatePacket k;
          k.tick = tick;
          k.echoUs = p->echoUs;
          k.echoHoldUs = (uint16_t)std::min<uint64_t>(now - p->lastRxUs, 65535);
          k.have = p->have;
          k.upLoss = p->loss;
          k.stage = p->stage;
          k.fixSeq = p->fixSeq, k.fix = p->fixing;
          if (k.fix) k.fixPos = p->fix.pos, k.fixVel = p->fix.vel, k.fixQ = p->fix.q;
          k.bumps = p->bumps;
          const Course& mine = p->courses.now();
          k.track = p->courses.track(), k.best = mine.best, k.laps = mine.laps;
          // Where the others are, 62 times a second. The clients draw the way between two reports.
          for (auto& [st, who] : all[p->lobby.get()])
            if (who != p.get()) {
              k.others.push_back(st);
              const Course c = who->courses.on(p->courses.track());  // on the track that this pilot flies
              k.others.back().best = c.best, k.others.back().laps = c.laps;
            }
          o.push_back({p, k, p->peer});
        }
      }
      for (auto& x : o) sendTo(x.to, x.p->tx.seal(kState, x.p->session, encode(x.s)));
    }
  }

  // ---- login and control ----
  bool ipAllowed(const std::string& ip) {
    std::lock_guard<std::mutex> l(ipMu);
    if (ips.size() > 20000) ips.clear();
    auto& s = ips[ip];
    uint64_t n = nowUs();
    return s.rl.take(n);
  }
  // Several people can share an address, behind a router or a VPN, so a block never stops a token that is right. Tokens are
  // 256 random bits and connections are limited, guessing leads nowhere with or without it. Returns what to tell the pilot.
  std::string ipResult(const std::string& ip, bool ok) {
    std::lock_guard<std::mutex> l(ipMu);
    auto& s = ips[ip];
    const uint64_t n = nowUs();
    if (ok) {
      s.fails = 0, s.banUntil = 0;
      return "";
    }
    if (n < s.banUntil) return "Too many wrong tokens from this address. The right token still works.";
    if (n - s.lastFail > 600000000ull) s.fails = 0;
    s.lastFail = n;
    if (++s.fails >= 5) {
      s.banUntil = n + 600000000ull;
      s.fails = 0;
      logf("auth block ip=%s minutes=10 (a valid token still gets in)", ip.c_str());
    }
    return "The server does not know this token. Paste it again.";
  }
  void acceptLoop() {
    Sock l = tcpListen(cfg.bind, cfg.port);
    if (l == kNoSock) {
      logf("fatal: cannot listen on tcp %d", cfg.port);
      g_stop = true;
      return;
    }
    while (!g_stop) {
      Addr a;
      Sock s = tcpAccept(l, a, 200);
      if (s != kNoSock) onTcp(s, a.ip());
    }
    closeSock(l);
  }
  void onTcp(Sock s, std::string ip) {
    if (!ipAllowed(ip)) {
      logf("connect ip=%s result=rate_limited", ip.c_str());
      closeSock(s);
      return;
    }
    if (conns >= 64) {
      closeSock(s);
      return;
    }
    conns++;
    std::thread([this, s, ip] {
      try {
        serve(s, ip);
      } catch (std::exception& e) { logf("connection error ip=%s: %s", ip.c_str(), e.what()); }
      conns--;
    }).detach();
  }
  json hello() {
    return {{"proto", kProto},
            {"data_hash", dhash},
            {"modes", {{"client_render", cfg.clientRender}, {"host_render", cfg.hostRender}}}};
  }
  void applySetup(Player& p, const json& q) {
    QuadConfig c = p.cfg;
    std::string preset = q.value("quad", c.preset.empty() ? "freestyle5" : c.preset);
    if (!db.quads.count(preset)) throw std::runtime_error("Unknown quad '" + clean(preset, 32) + "'.");
    if (preset != c.preset) c = db.quads.at(preset);
    buildFromJson(q, c);
    QuadParams np = buildQuad(db, c);
    Rates r = q.contains("rates") ? ratesFromJson(q["rates"]) : p.rates;
    std::unique_ptr<SitlFc> f;
    const double top = topSpeed(np);
    bool real = cfg.fc == "sitl" && p.host;  // everybody else flies at home
    if (real) {  // every one is a process of its own, so only the first pilots get one; the built-in one flies the same
      std::lock_guard<std::mutex> l(mu);
      int n = 0;
      for (auto& [s, o] : players) n += o->sitl && o.get() != &p;
      real = n < cfg.sitlPlayers;
    }
    if (real) f = std::make_unique<SitlFc>(cfg.sitlPath, cfg.dataDir + "/betaflight_base.cli", np.config.cli, r);
    std::lock_guard<std::mutex> l(mu);
    p.cfg = c;
    p.params = np;
    p.rates = r;
    p.sitl.swap(f);
    p.judge.fit(top);
    if (p.lobby) newStage(p);
  }
  uint64_t idleUs(Player& p) {
    std::lock_guard<std::mutex> l(mu);
    return nowUs() - p.lastRxUs;
  }
  json roster(const Lobby& l) {
    json a = json::array();
    for (auto& [s, p] : players) {
      if (p->lobby.get() != &l) continue;
      json e = buildToJson(p->cfg);
      e.update({{"id", p->id},
                {"name", p->name},
                {"colour", p->slot},
                {"stage", p->stage},
                {"place", p->place},
                {"rates", ratesToJson(p->rates)},
                {"fc", p->sitl ? "betaflight" : "builtin"}});
      a.push_back(e);
    }
    json best = json::array();  // one entry for each track of the map
    const int64_t today = Records::dayOf(time(nullptr));
    for (auto& t : l.world->tracks) best.push_back(records.lists(Records::key(l.map, t), today));
    return {{"type", "roster"}, {"map", l.map}, {"lobby", lobbyJson(l)}, {"players", a}, {"records", best}};
  }
  uint64_t rosterRev = 0;  // under mu
  void broadcastRoster(std::shared_ptr<Lobby> b) {
    if (!b) return;
    std::string m;
    uint64_t rev;
    std::vector<PlayerPtr> v;
    {
      std::lock_guard<std::mutex> l(mu);
      m = roster(*b).dump(), rev = ++rosterRev;
      for (auto& [s, p] : players)
        if (!p->host && p->lobby == b) v.push_back(p);
    }
    for (auto& p : v) {  // two pilots can come at once: the older list must not arrive last, or one of them stays unseen
      std::lock_guard<std::mutex> l(p->tellMu);
      if (p->told > rev) continue;
      p->told = rev;
      p->ctl->sendMsg(m);
    }
  }
  PlayerPtr join(const std::string& ip, const std::string& tn, bool admin, const json& q, std::shared_ptr<TlsStream> t,
                 bool host) {
    auto p = std::make_shared<Player>();
    p->ip = ip;
    p->tokenName = tn;
    p->admin = admin;
    p->ctl = t;
    p->host = host;
    p->name = clean(q.value("name", tn), 20);
    const std::string map = q.contains("create") ? q["create"].value("map", cfg.map) : cfg.map;
    auto w = worldOf(map);
    randomBytes(&p->session, 4);
    p->tx.key.resize(32);
    p->rx.key.resize(32);
    randomBytes(p->tx.key.data(), 32);
    randomBytes(p->rx.key.data(), 32);
    randomBytes(&p->craft.seed, 4);
    applySetup(*p, q);
    p->lastRxUs = nowUs();
    {
      std::lock_guard<std::mutex> l(mu);
      if (players.count(p->session) || (int)players.size() >= cfg.maxPlayers) throw std::runtime_error("The server is full.");
      for (bool taken = true; taken;) {
        p->id = nextId++;
        if (nextId > 250) nextId = 1;
        taken = false;
        for (auto& [s, o] : players) taken |= o->id == p->id;
      }
      auto l2 = choose(*p, q, map, w);  // may refuse
      players[p->session] = p;
      enter(*p, l2);
    }
    logf("join id=%d name=\"%s\" token=%s ip=%s quad=%s lobby=%d mode=%s", p->id, p->name.c_str(), tn.c_str(), ip.c_str(),
         p->cfg.preset.c_str(), p->lobby->id, host ? "host_render" : "client_render");
    return p;
  }
  void leave(PlayerPtr p) {
    {
      std::lock_guard<std::mutex> l(mu);
      players.erase(p->session);
      tidy(p->lobby);
    }
    logf("leave id=%d name=\"%s\"", p->id, p->name.c_str());
    broadcastRoster(p->lobby);
  }
  bool login(const std::string& ip, const std::string& token, std::string& name, bool& admin, std::string& why) {
    const bool ok = tokens.check(token, name, admin);
    // The length tells a half or doubled token from a wrong one, without showing any of it.
    if (ok)
      logf("login ip=%s result=ok token=%s", ip.c_str(), name.c_str());
    else
      logf("login ip=%s result=denied token_length=%zu (a whole one has 43)", ip.c_str(), token.size());
    why = ipResult(ip, ok);
    if (!ok) sleepUs(400000);
    return ok;
  }
  void serve(Sock s, const std::string& ip) {
    auto t = tls->accept(s);
    if (!t) {
      logf("connect ip=%s result=tls_failed", ip.c_str());
      return;
    }
    uint8_t h[4];
    if (!t->readFull(h, 4, 5000)) return;
    if (!memcmp(h, "GET ", 4)) {
      http(t, ip);
      return;
    }
    uint32_t n;
    memcpy(&n, h, 4);
    n = ntohl(n);
    if (n > 8192) return;
    std::string m(n, 0);
    if (!t->readFull(&m[0], n, 5000)) return;
    json q = json::parse(m);
    std::string name;
    bool admin = false;
    std::string why = "Access denied.";
    if (q.value("type", "") != "login" || !login(ip, q.value("token", ""), name, admin, why)) {
      t->sendMsg(json{{"ok", false}, {"error", why}}.dump());
      return;
    }
    if (q.value("proto", 0) != kProto) {
      const bool old = q.value("proto", 0) < kProto;
      t->sendMsg(json{{"ok", false},
                      {"error", old ? "Your game is older than this server. Please update it: github.com/elvira-alec/ARKIZA-FPV-Simulator"
                                    : "This server runs an older version than your game. Update it with: sudo arkiza-update"}}
                     .dump());
      logf("refused ip=%s why=\"%s game\"", ip.c_str(), old ? "older" : "newer");
      return;
    }
    json info = hello();
    info["ok"] = true;
    t->sendMsg(info.dump());
    PlayerPtr p;
    uint64_t heard = nowUs();
    while (!g_stop) {  // one loop handles probing, joining and later changes
      if (!t->recvMsg(m, 500, 16384)) {
        if (!t->alive()) break;
        if (p && std::min(idleUs(*p), nowUs() - heard) > 10000000) {
          logf("timeout id=%d", p->id);
          break;
        }
        if (!p && nowUs() - heard > 60000000) break;  // logged in, but not even looking at the lobbies
        continue;
      }
      heard = nowUs();
      try {
        q = json::parse(m);
        std::string ty = q.value("type", "");
        if (ty == "probe") {
          std::string blob(clampv(q.value("bytes", 0), 0, 400000), 'x');
          t->writeAll(&n, 0);
          uint32_t k = htonl((uint32_t)blob.size());
          std::string o((char*)&k, 4);
          t->writeAll((o + blob).data(), 4 + blob.size());
        } else if (ty == "lobbies") {
          t->sendMsg(lobbyList().dump());
        } else if (ty == "lobby" && p) {
          moveTo(p, q);
        } else if (ty == "join" && !p) {
          if (!cfg.clientRender) throw std::runtime_error("This server only offers host rendering.");
          if (q.value("data_hash", "") != dhash)
            throw std::runtime_error("Your data files differ from the server's. Install the same version.");
          p = join(ip, name, admin, q, t, false);
          std::unique_lock<std::mutex> l(mu);
          json o = {{"type", "joined"},
                    {"id", p->id},
                    {"session", p->session},
                    {"key_up", b64url(p->rx.key.data(), 32)},
                    {"key_down", b64url(p->tx.key.data(), 32)},
                    {"seed", p->craft.seed},
                    {"tick", tick},
                    {"state_hz", cfg.stateHz},
                    {"radio_latency_ms", cfg.radioLatencyMs},
                    {"rules", rulesToJson(cfg.rules)},
                    {"map", p->lobby->map},
                    {"colour", p->slot},
                    {"stage", p->stage},
                    {"place", p->place},
                    {"lobby", lobbyJson(*p->lobby)},
                    {"fc", p->sitl ? "betaflight" : "builtin"},
                    {"admin", admin}};
          l.unlock();
          t->sendMsg(o.dump());
          broadcastRoster(p->lobby);
        } else if (ty == "setup" && p) {
          {
            std::lock_guard<std::mutex> l(mu);
            if (p->craft.out.armed) throw std::runtime_error("Disarm before changing the quad or rates.");
          }
          applySetup(*p, q);
          broadcastRoster(p->lobby);
        } else if (ty == "map" && p) {
          setMap(*p, q.value("map", ""));
        } else if (ty == "collisions" && p) {
          setCollisions(*p, q.value("on", true));
        } else if (ty == "busy") {  // loading; it was heard, that is all
        } else if (ty == "bye")
          break;
      } catch (std::exception& e) { t->sendMsg(json{{"type", "error"}, {"error", clean(e.what(), 300)}}.dump()); }
    }
    if (p) leave(p);
  }

  // ---- browser: static page plus WebSocket for HOST_RENDER ----
  static bool wsSend(TlsStream& t, int op, const void* p, size_t n) {
    std::string h;
    h += char(0x80 | op);
    if (n < 126)
      h += char(n);
    else if (n < 65536) {
      h += char(126);
      h += char(n >> 8);
      h += char(n);
    } else {
      h += char(127);
      for (int i = 7; i >= 0; i--) h += char((uint64_t)n >> (8 * i));
    }
    h.append((const char*)p, n);
    return t.writeAll(h.data(), h.size());
  }
  static int wsRecv(TlsStream& t, std::string& o, int ms) {  // opcode, 0 on timeout, -1 on close
    uint8_t h[2];
    int k = t.readSome(h, 1, ms);
    if (k <= 0) return k;
    if (!t.readFull(h + 1, 1, 3000)) return -1;
    uint64_t n = h[1] & 127;
    if (!(h[1] & 128) || !(h[0] & 128)) return -1;
    if (n == 126) {
      uint8_t b[2];
      if (!t.readFull(b, 2, 3000)) return -1;
      n = b[0] << 8 | b[1];
    } else if (n == 127)
      return -1;
    if (n > 4096) return -1;
    uint8_t mask[4];
    if (!t.readFull(mask, 4, 3000)) return -1;
    o.resize(n);
    if (n && !t.readFull(&o[0], n, 3000)) return -1;
    for (size_t i = 0; i < n; i++) o[i] ^= mask[i & 3];
    int op = h[0] & 15;
    return op == 8 ? -1 : op;
  }
  void http(std::shared_ptr<TlsStream> t, const std::string& ip) {
    std::string r = "GET ";
    char c;
    while (r.size() < 8192 && r.find("\r\n\r\n") == std::string::npos) {
      if (!t->readFull(&c, 1, 5000)) return;
      r += c;
    }
    std::string path = r.substr(4, r.find(' ', 4) - 4);
    auto hdr = [&](const std::string& k) {
      std::string low;
      for (char x : r) low += (char)tolower(x);
      size_t p = low.find("\r\n" + k + ":");
      if (p == std::string::npos) return std::string();
      p += k.size() + 3;
      size_t e = r.find("\r\n", p);
      std::string v = r.substr(p, e - p);
      v.erase(0, v.find_first_not_of(' '));
      return v;
    };
    auto reply = [&](const char* st, const char* ct, const std::string& b) {
      std::string o = std::string("HTTP/1.1 ") + st + "\r\nContent-Type: " + ct +
                      "\r\nContent-Length: " + std::to_string(b.size()) +
                      "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: "
                      "DENY\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n" +
                      b;
      t->writeAll(o.data(), o.size());
    };
    if (path == "/" || path == "/index.html") {
      std::ifstream f(cfg.webDir + "/index.html");
      reply(cfg.hostRender ? "200 OK" : "404 Not Found", "text/html; charset=utf-8",
            cfg.hostRender ? std::string{std::istreambuf_iterator<char>(f), {}} : "HOST_RENDER is not enabled on this server.");
      return;
    }
    std::string key = hdr("sec-websocket-key"), origin = hdr("origin"), host = hdr("host");
    if (path != "/ws" || key.empty() || !cfg.hostRender || origin != "https://" + host) {
      reply("404 Not Found", "text/plain", "Not found");
      return;
    }
    std::string a = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    Bytes d = sha1(a.data(), a.size());
    std::string o = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " +
                    b64std(d.data(), 20) + "\r\n\r\n";
    t->writeAll(o.data(), o.size());
    std::string m, name;
    bool admin = false;
    if (wsRecv(*t, m, 10000) != 1) return;
    json q = json::parse(m);
    auto fail = [&](const std::string& e) {
      std::string s = json{{"type", "error"}, {"error", clean(e, 300)}}.dump();
      wsSend(*t, 1, s.data(), s.size());
      t->close();
    };
    std::string why;
    if (!login(ip, q.value("token", ""), name, admin, why)) {
      fail(why.c_str());
      return;
    }
    if (hostViewers >= cfg.hrMax) {
      fail("All host-render slots are in use.");
      return;
    }
    hostViewers++;
    struct Dec {
      std::atomic<int>& n;
      ~Dec() { n--; }
    } dec{hostViewers};
    PlayerPtr p;
    try {
      p = join(ip, name, admin, q, t, true);
    } catch (std::exception& e) {
      fail(e.what());
      return;
    }
    broadcastRoster(p->lobby);
    try {
      hostSession(*t, *p);
    } catch (std::exception& e) {
      logf("host_render error: %s", e.what());
      fail(e.what());
    }
    leave(p);
  }
#ifdef __linux__
  void hostSession(TlsStream& t, Player& p) {
    int in[2], out[2];
    if (pipe2(in, O_CLOEXEC) || pipe2(out, O_CLOEXEC)) throw std::runtime_error("cannot start the renderer");
    std::string w = std::to_string(cfg.hrWidth), h = std::to_string(cfg.hrHeight), f = std::to_string(cfg.hrFps),
                k = std::to_string(cfg.hrKbps);
    pid_t pid = fork();
    if (pid == 0) {
      dup2(in[0], 0);
      dup2(out[1], 1);
      if (nice(5) == -1) {}
      execl(cfg.workerPath.c_str(), cfg.workerPath.c_str(), cfg.dataDir.c_str(), w.c_str(), h.c_str(), f.c_str(), k.c_str(),
            cfg.hrEncoder.c_str(), cfg.hrGl.c_str(), (char*)nullptr);
      _exit(127);
    }
    ::close(in[0]);
    ::close(out[1]);
    fcntl(in[1], F_SETPIPE_SZ, 65536);
    fcntl(in[1], F_SETFL, O_NONBLOCK);
    std::atomic<bool> stop{false};
    std::atomic<uint64_t> bytes{0}, frames{0};
    std::thread feed([&] {
      uint64_t next = nowUs();
      const uint64_t step = 1000000 / cfg.hrFps;
      while (!stop && !g_stop) {
        next += step;
        uint64_t n = nowUs();
        if (n < next)
          sleepUs(next - n);
        else if (n > next + 100000)
          next = n;
        WorkerFrame wf;
        memset((void*)&wf, 0, sizeof wf);
        fill(wf, p);
        ssize_t r = write(in[1], &wf, sizeof wf);
        if (r < 0 && errno != EAGAIN) break;
        if (r > 0 && r != (ssize_t)sizeof wf) break;
      }
    });
    std::thread vid([&] {
      auto rd = [&](void* b, size_t n) {
        size_t o = 0;
        while (o < n) {
          ssize_t r = read(out[0], (char*)b + o, n - o);
          if (r <= 0) return false;
          o += r;
        }
        return true;
      };
      std::string buf;
      while (!stop) {
        WorkerPacket wp;
        if (!rd(&wp, sizeof wp) || wp.magic != kWorkerMagic || wp.size > 4000000) break;
        buf.resize(sizeof wp + wp.size);
        memcpy(&buf[0], &wp, sizeof wp);
        if (!rd(&buf[sizeof wp], wp.size)) break;
        if (!wsSend(t, 2, buf.data(), buf.size())) break;
        bytes += wp.size;
        if (wp.kind == 2) frames++;
      }
      if (!stop) t.close();
    });
    std::string m;
    uint64_t t0 = nowUs();
    for (;;) {
      int op = wsRecv(t, m, 1000);
      if (op < 0 || g_stop) break;
      if (op == 9) wsSend(t, 10, m.data(), m.size());
      if (op == 2 && m.size() == 13) {
        Bytes b(m.begin(), m.end());
        Reader r(b);
        uint32_t id = r.get<uint32_t>();
        InputSample s = getSample(r);
        std::lock_guard<std::mutex> l(mu);
        p.hostInputId = id;
        p.hostSample = s;
        p.lastRxUs = nowUs();
      }
    }
    stop = true;
    ::close(in[1]);
    kill(pid, SIGTERM);
    feed.join();
    vid.join();
    ::close(out[0]);
    waitpid(pid, nullptr, 0);
    double sec = (nowUs() - t0) * 1e-6;
    logf("host_render id=%d frames=%llu fps=%.1f kbps=%.0f", p.id, (unsigned long long)frames, frames / sec,
         bytes * 8 / sec / 1000);
  }
  void fill(WorkerFrame& f, Player& me) {
    std::lock_guard<std::mutex> l(mu);
    f.magic = kWorkerMagic;
    f.inputId = me.appliedInputId;
    f.tick = tick;
    snprintf(f.map, sizeof f.map, "%s#%d", me.lobby->map.c_str(), me.courses.track());  // map#track
    int n = 0;
    auto add = [&](Player& p) {
      auto& q = f.quads[n++];
      auto& s = p.craft.s;
      for (int i = 0; i < 3; i++) q.pos[i] = (float)s.pos[i];
      q.q[0] = (float)s.q.w;
      q.q[1] = (float)s.q.x;
      q.q[2] = (float)s.q.y;
      q.q[3] = (float)s.q.z;
      q.armGone = 0;
      for (int i = 0; i < 4; i++) {
        q.w[i] = (float)s.motorW[i];
        q.blades[i] = (uint8_t)bladesLost(s.prop[i], p.params.blades);
        if (s.arm[i] <= 0) q.armGone |= 1 << i;
      }
      snprintf(q.preset, sizeof q.preset, "%s", p.cfg.preset.c_str());
    };
    add(me);
    for (auto& [s, p] : players)
      if (p.get() != &me && p->lobby == me.lobby && n < kWorkerQuads) add(*p);
    f.count = n;
    auto& s = me.craft.s;
    auto& o = f.osd;
    const World& world = *me.lobby->world;
    o.volts = (float)s.vbat;
    o.cells = me.params.cells;
    o.amps = (float)s.amps;
    o.mah = (float)s.usedAh * 1000;
    o.throttle = unpackRc(me.held).throttle;
    o.armed = me.craft.out.armed;
    o.armSwitch = me.held.flags & 1;
    o.crashed = s.crashed;
    osdDamage(o, s);
    o.noiseT = tick * 1e-3f;
    o.mode = unpackRc(me.held).mode;
    double r, pi, y;
    toEuler(s.q, r, pi, y);
    o.roll = (float)r;
    o.pitch = (float)pi;
    o.alt = float(s.pos.z - world.spawn.z);
    o.edge = std::max(std::fabs(s.pos.x), std::fabs(s.pos.y)) > world.size * 0.92;
    o.speed = (float)len(s.vel);
    o.rtt = -1;
    o.loss = 0;
    o.lq = 100;
    const LapState& lap = me.courses.now().lap;
    o.lap = lap.laps;
    o.lapMs = lap.start >= 0 ? float(tick - lap.start) : -1;
    o.bestMs = (float)lap.best;
    o.gate = lap.next;
    const size_t track = me.courses.track();
    o.gates = track < world.tracks.size() ? (int)world.tracks[track].gates.size() : 0;
    o.flightMs = (float)me.flightTicks;
  }
#else
  void hostSession(TlsStream&, Player&) { throw std::runtime_error("HOST_RENDER needs a Linux server."); }
#endif
  void run() {
    tls = std::make_unique<TlsServer>(cfg.stateDir + "/server.crt", cfg.stateDir + "/server.key");
    if (tokens.empty()) {
      std::string t = tokens.issue("owner", true), f = cfg.stateDir + "/owner.token";
      if (!writePrivateFile(f, t + "\n")) throw std::runtime_error("cannot write " + f);
      logf("first run: owner token written to %s (mode 0600). Move it to your client, then delete the file.", f.c_str());
    }
    if (cfg.fc == "sitl") {
      try {
        SitlFc probe(cfg.sitlPath, cfg.dataDir + "/betaflight_base.cli", {}, Rates{});
      } catch (std::exception& e) {
        logf("warn: %s. Using the built-in controller.", e.what());
        cfg.fc = "builtin";
      }
    }
    udp = udpBind(cfg.bind, cfg.port);
    if (udp == kNoSock) throw std::runtime_error("cannot bind udp " + std::to_string(cfg.port));
    logf("fpv_server port=%d (tcp+udp) map=%s controller=%s state_hz=%d host_render=%s", cfg.port, cfg.map.c_str(),
         cfg.fc.c_str(), cfg.stateHz, cfg.hostRender ? "on (experimental)" : "off");
    logf("certificate fingerprint sha256:%s", tls->fingerprint.c_str());
    if (!cfg.relayHost.empty()) {
      std::ifstream f(cfg.relaySecretFile);
      std::string s;
      f >> s;
      Bytes k = unb64url(s);
      if (k.size() < 32) throw std::runtime_error("relay secret missing or too short: " + cfg.relaySecretFile);
      relay = std::make_unique<RelayTunnel>(
          cfg.relayHost, cfg.relayPort, k, [this](Sock x, std::string ip) { onTcp(x, ip); },
          [this](uint32_t fl, const uint8_t* d, size_t n) {
            Peer p;
            p.relay = true;
            p.flow = fl;
            onDatagram(d, n, p);
          });
    }
    threads.emplace_back([this] { simLoop(); });
    threads.emplace_back([this] { rxLoop(); });
    threads.emplace_back([this] { txLoop(); });
    threads.emplace_back([this] { recordLoop(); });
    acceptLoop();
    for (auto& t : threads) t.join();
    relay.reset();
    for (int i = 0; i < 60 && conns > 0; i++) sleepUs(50000);
    logf("stopped");
    fflush(stderr);
    _exit(0);
  }
};
static int bench(const ServerConfig& c, int players, int seconds) {
  Database db;
  db.load(c.dataDir);
  World w = World::load(c.dataDir + "/maps/" + c.map + ".json");
  SimOptions o;
  o.rules = c.rules;
  std::vector<QuadParams> prm;
  for (auto& [k, q] : db.quads) prm.push_back(buildQuad(db, q));
#ifdef __linux__
  if (c.simCore >= 0) {
    cpu_set_t s;
    CPU_ZERO(&s);
    CPU_SET(c.simCore, &s);
    sched_setaffinity(0, sizeof s, &s);
  }
#endif
  for (int mode = 0; mode < 2; mode++) {
    std::vector<Craft> cr(players);
    std::vector<std::unique_ptr<SitlFc>> f(players);
    for (int i = 0; i < players; i++) {
      cr[i].seed = i + 1;
      resetQuad(cr[i].s, prm[i % prm.size()], w, i);
    }
    if (mode) try {
        for (int i = 0; i < players; i++)
          f[i] =
              std::make_unique<SitlFc>(c.sitlPath, c.dataDir + "/betaflight_base.cli", prm[i % prm.size()].config.cli, Rates{});
      } catch (std::exception& e) {
        printf("sitl: skipped (%s)\n", e.what());
        break;
      }
    Hist h;
    uint64_t t0 = nowUs();
    double sum = 0;
    int n = seconds * 1000;
    for (int t = 1; t <= n; t++) {
      uint64_t a = nowUs();
      std::vector<FcIn> in(players);
      for (int i = 0; i < players; i++) {
        RcInput r;
        r.arm = t > 50;
        r.throttle = t > 100 ? .3f + .1f * std::sin(t * .002f + i) : 0;
        r.roll = .4f * std::sin(t * .004f + i);
        r.pitch = .2f * std::cos(t * .003f);
        auto& q = prm[i % prm.size()];
        if (cr[i].s.crashed || t % 4000 == 0) {
          uint32_t sd = cr[i].seed;
          bool sw = cr[i].fc.sawDisarm;
          cr[i] = Craft{};
          cr[i].seed = sd;
          cr[i].fc.sawDisarm = sw;
          resetQuad(cr[i].s, q, w, i);
        }
        in[i] = cr[i].sense(q, r, t / 4, o, t);
        if (mode) f[i]->send(in[i], 1000);
      }
      for (int i = 0; i < players; i++)
        cr[i].apply(prm[i % prm.size()], w, mode ? f[i]->recv() : cr[i].fc.step(in[i], 1e-3), o, t);
      uint32_t d = uint32_t(nowUs() - a);
      h.add(d);
      sum += d;
    }
    double real = (nowUs() - t0) * 1e-6;
    printf("%-10s players=%d steps=%d  %s  budget_used=%.1f%%  speed=%.0fx real time\n", mode ? "sitl" : "builtin", players, n,
           h.text().c_str(), sum / n / 10, seconds / real);
    fflush(stdout);
  }
  return 0;
}
int main(int argc, char** argv) {
  std::string conf = "server.json", add, rev;
  int nb = 0, sec = 10;
  bool list = false, fp = false, admin = false;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto v = [&] {
      if (i + 1 >= argc) {
        fprintf(stderr, "missing value for %s\n", a.c_str());
        exit(2);
      }
      return std::string(argv[++i]);
    };
    if (a == "--config")
      conf = v();
    else if (a == "--add-token")
      add = v();
    else if (a == "--admin")
      admin = true;
    else if (a == "--revoke-token")
      rev = v();
    else if (a == "--list-tokens")
      list = true;
    else if (a == "--fingerprint")
      fp = true;
    else if (a == "--bench")
      nb = std::stoi(v());
    else if (a == "--bench-seconds")
      sec = std::stoi(v());
    else {
      fprintf(stderr,
              "usage: fpv_server [--config server.json] [--add-token NAME [--admin]] [--revoke-token NAME] [--list-tokens] "
              "[--fingerprint] [--bench PLAYERS [--bench-seconds N]]\n");
      return 2;
    }
  }
  try {
    netInit();
    ServerConfig c;
    c.load(conf);
    if (nb) return bench(c, nb, sec);
    TokenStore ts(c.stateDir + "/tokens.json");
    if (!add.empty()) {
      printf("%s\n", ts.issue(clean(add, 32), admin).c_str());
      fprintf(stderr, "Shown once. Restart the server to use it.\n");
      return 0;
    }
    if (!rev.empty()) {
      puts(ts.revoke(rev) ? "revoked; restart the server to apply" : "no such token");
      return 0;
    }
    if (list) {
      for (auto& [n, e] : ts.list().items()) printf("%s%s\n", n.c_str(), e.value("admin", false) ? " (admin)" : "");
      return 0;
    }
    if (fp) {
      printf("%s\n", TlsServer(c.stateDir + "/server.crt", c.stateDir + "/server.key").fingerprint.c_str());
      return 0;
    }
    signal(SIGINT, [](int) { g_stop = true; });
    signal(SIGTERM, [](int) { g_stop = true; });
#ifdef SIGUSR1
    signal(SIGUSR1, [](int) { g_update = true; });  // from the installer, a few seconds before it stops the server
#endif
#ifdef __linux__
    mlockall(MCL_CURRENT);
#endif
    Server(c).run();
  } catch (std::exception& e) {
    fprintf(stderr, "fatal: %s\n", e.what());
    return 1;
  }
}
