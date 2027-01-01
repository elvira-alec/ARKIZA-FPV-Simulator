#include "session.h"
#include <stdexcept>
namespace fpv {
NetSession::NetSession(const Database& d, std::string dir) : db_(d), dataDir_(std::move(dir)) {}
NetSession::~NetSession() {
  if (ctl_) ctl_->sendMsg("{\"type\":\"bye\"}");
  stop_ = true;
  if (rxT_.joinable()) rxT_.join();
  if (ctlT_.joinable()) ctlT_.join();
  if (ctl_ && !ask_) ctl_->close();  // otherwise the thread that still listens has it, and closes it as the last one
  closeSock(us_);
}
void NetSession::connect(const std::string& host, int port, const std::string& token, const std::string& pinned,
                         std::string& seen) {
  if (!resolve(host, port, false, addr_)) throw std::runtime_error("Cannot find server '" + host + "'.");
  Sock s = tcpConnect(addr_, 6000);
  if (s == kNoSock) throw std::runtime_error("Cannot reach " + host + ":" + std::to_string(port) + ".");
  ctl_ = tlsConnect(s);
  if (!ctl_) throw std::runtime_error("The server answered but closed the connection. After many tries in a row, wait a minute.");
  seen = ctl_->peerFingerprint;
  if (pinned.empty()) {
    ctl_->close();
    throw UnknownServer("New server.");
  }
  if (pinned != "*" && pinned != seen) {
    ctl_->close();
    throw std::runtime_error("The server's identity changed. Expected " + pinned.substr(0, 16) + "..., got " +
                             seen.substr(0, 16) + "... The token was not sent.");
  }
  ctl_->sendMsg(json{{"type", "login"}, {"proto", kProto}, {"token", token}}.dump());
  std::string m;
  if (!ctl_->recvMsg(m, 8000)) throw std::runtime_error("The server closed the connection.");
  info = json::parse(m);
  if (!info.value("ok", false)) {
    const std::string e = info.value("error", "Login failed.");
    // What servers before protocol 8 say.
    throw std::runtime_error(e == "Client and server versions differ."
                                 ? "This server runs an older version than your game. Update it with: sudo arkiza-update"
                                 : e);
  }
}
ProbeResult NetSession::probe() {
  ProbeResult r;
  std::string m;
  double best = 1e9;
  for (int i = 0; i < 5; i++) {
    uint64_t t = nowUs();
    ctl_->sendMsg("{\"type\":\"probe\",\"bytes\":1}");
    if (!ctl_->recvMsg(m, 5000, 500000)) return r;
    best = std::min(best, (nowUs() - t) / 1000.0);
  }
  r.rttMs = best;
  uint64_t t = nowUs();
  ctl_->sendMsg("{\"type\":\"probe\",\"bytes\":400000}");
  if (ctl_->recvMsg(m, 10000, 500000)) {
    double ms = std::max((nowUs() - t) / 1000.0 - best, 0.5);
    r.mbps = m.size() * 8 / ms / 1000;
  }
  return r;
}
static LobbyInfo lobbyFrom(const json& j) {
  LobbyInfo l;
  l.id = j.value("id", 0), l.players = j.value("players", 0), l.max = j.value("max", 0), l.owner = j.value("owner", 0);
  l.name = j.value("name", ""), l.map = j.value("map", "");
  l.tells = j.contains("collisions"), l.collisions = j.value("collisions", false);
  l.by = j.value("by", ""), l.tracks = j.value("tracks", 0), l.damage = j.value("damage", true);
  return l;
}
void NetSession::readLobbies(const json& j) {
  lobbies.clear();
  for (auto& l : j.at("lobbies")) lobbies.push_back(lobbyFrom(l));
  moreLobbies = j.value("more", true);
  news = News::Fresh, newsUs = nowUs();
}
void NetSession::refreshLobbies() {
  if (news == News::Asking) return;
  news = News::Asking, newsUs = nowUs();
  if (joined()) return void(ctl_->sendMsg("{\"type\":\"lobbies\"}"));  // the answer comes in like everything else
  ask_ = std::make_shared<Ask>();
  std::thread([a = ask_, c = ctl_] {
    std::string m;
    if (c->sendMsg("{\"type\":\"lobbies\"}") && c->recvMsg(m, 5000, 65536)) a->answer = m;
    a->done = true;
  }).detach();
}
void NetSession::pollLobbies() {
  if (news != News::Asking) return;
  if (ask_ && ask_->done) {
    const auto a = std::move(ask_);
    ask_ = nullptr;
    try {
      if (!a->answer.empty()) return readLobbies(json::parse(a->answer));
    } catch (std::exception&) {}
    news = News::Failed, newsUs = nowUs();
    if (a->answer.empty()) ctl_->close();  // a late answer would be taken for the one to the next question
  } else if (!ask_ && nowUs() > newsUs + 5000000)
    news = News::Failed, newsUs = nowUs();
}
void NetSession::askLobbies() {
  ctl_->sendMsg("{\"type\":\"lobbies\"}");
  if (joined()) return;
  std::string m;
  if (!ctl_->recvMsg(m, 5000, 65536)) throw std::runtime_error("The server did not answer.");
  readLobbies(json::parse(m));
}
std::vector<Score> NetSession::scores() const {
  std::vector<Score> v;
  for (auto& [id, m] : meta_) {
    Score s;
    s.id = id, s.name = m.name, s.colour = m.colour, s.me = id == id_;
    if (s.me)
      s.best = best_, s.laps = laps_;
    else if (auto it = remote_.find(id); it != remote_.end() && !it->second.q.empty())
      s.best = it->second.q.back().s.best, s.laps = it->second.q.back().s.laps;
    v.push_back(s);
  }
  std::stable_sort(v.begin(), v.end(), [](const Score& a, const Score& b) {
    if (!a.best != !b.best) return a.best > 0;
    return a.best != b.best ? a.best < b.best : a.laps > b.laps;
  });
  return v;
}
void NetSession::join(const std::string& name, const json& setup, const World* there) {
  while (ask_ && !ask_->done) sleepUs(1000);  // only one may listen; at most five seconds
  if (ask_ && ask_->answer.empty()) throw std::runtime_error("The server did not answer.");
  ask_ = nullptr;
  json q = setup;
  q["type"] = "join";
  q["name"] = name;
  q["data_hash"] = dataHash(dataDir_);
  ctl_->sendMsg(q.dump());
  std::string m;
  json j;
  do {  // news about the others can overtake the answer
    if (!ctl_->recvMsg(m, 15000)) throw std::runtime_error("The server did not answer.");
    j = json::parse(m);
  } while (j.value("type", "") == "roster" || j.value("type", "") == "lobbies");
  if (j.value("type", "") != "joined") throw std::runtime_error(j.value("error", "Joining failed."));
  id_ = j["id"];
  session_ = j["session"];
  tx_.key = unb64url(j["key_up"]);
  rx_.key = unb64url(j["key_down"]);
  craft_.seed = j["seed"];
  tick_ = j["tick"];
  tickF_ = tick_;
  radioMs_ = j["radio_latency_ms"];
  opt_.rules = rulesFromJson(j["rules"]);
  admin = j["admin"];
  fcName = j["fc"];
  mapId = j["map"];
  if (j.contains("lobby")) lobby = lobbyFrom(j["lobby"]);
  colour_ = j.value("colour", 0);
  world = there && there->id == mapId ? *there : World::load(dataDir_ + "/maps/" + mapId + ".json");
  QuadConfig c = db_.quads.at(setup.value("quad", "freestyle5"));
  buildFromJson(setup, c);
  params_ = buildQuad(db_, c);
  craft_.fc.rates = setup.contains("rates") ? ratesFromJson(setup["rates"]) : Rates{};
  stage_ = j.value("stage", 0);
  course_.enter(world);
  respawn(-1, j.value("place", 0));
  heardUs_ = nowUs();
  us_ = udpFor(addr_);
  lastUpd_ = nowUs();
  rxT_ = std::thread([this] { rxLoop(); });
  seenUs_ = nowUs();
  ctlT_ = std::thread([this] { ctlLoop(); });
}
void NetSession::sendControl(const json& j) { ctl_->sendMsg(j.dump()); }
void NetSession::ctlLoop() {
  std::string m;
  uint64_t told = 0;
  while (!stop_ && ctl_->alive()) {
    // Painting a new map can hold up the game for longer than the server waits. This thread says that somebody is there.
    const uint64_t now = nowUs(), seen = seenUs_;
    if (seen && now > seen + 2000000 && now < seen + 180000000 && now > told + 2000000)
      told = now, ctl_->sendMsg("{\"type\":\"busy\"}");
    if (ctl_->recvMsg(m, 100)) {
      std::lock_guard<std::mutex> l(qMu_);
      ctlQ_.push_back(m);
    }
  }
}
void NetSession::rxLoop() {
  uint8_t b[2048];
  std::mt19937 rng(777);
  std::uniform_real_distribution<double> u(0, 1);
  uint64_t gate = 0;
  while (!stop_) {
    Addr a;
    int n = udpRecv(us_, a, b, sizeof b, 20);
    if (n <= 0) {
      if (n < 0) sleepUs(200);
      continue;
    }
    if (u(rng) < impair.loss || impair.cut()) continue;
    if (impair.delayMs + impair.stallMs + impair.burstMs == 0) heardUs_ = nowUs();
    uint64_t at = nowUs() + uint64_t((impair.delayMs + u(rng) * impair.jitterMs) * 1000);
    if (impair.burstMs > 0) {  // a new gate time after each burst
      if (at > gate) gate = at + uint64_t(u(rng) * u(rng) * 2 * impair.burstMs * 1000);
      at = gate;
    }
    at = impair.held(at);
    std::lock_guard<std::mutex> l(qMu_);
    inQ_.emplace_back(at, Bytes(b, b + n));
  }
}
void NetSession::handleControl(json j) {
  std::string t = j.value("type", "");
  if (t == "error") {
    lastError = j.value("error", "");
    updating |= j.value("update", false);
    return;
  }
  if (t == "lobbies") return readLobbies(j);
  if (t != "roster") return;
  if (j.contains("lobby")) {
    LobbyInfo l = lobbyFrom(j["lobby"]);
    if (l.id != lobby.id || l.map != lobby.map) remote_.clear();
    lobby = l;
  }
  if (j["map"] != mapId) {
    mapId = j["map"];
    world = World::load(dataDir_ + "/maps/" + mapId + ".json");
  }
  records_.clear();
  if (j.contains("records"))
    for (auto& t : j["records"]) {
      auto list = [&](const char* k) {
        std::vector<std::pair<std::string, uint32_t>> v;
        for (auto& r : t.at(k)) v.emplace_back(r.at(0).get<std::string>(), r.at(1).get<uint32_t>());
        return v;
      };
      records_.push_back({list("day"), list("week"), list("all")});
    }
  std::map<int, Meta> was;
  was.swap(meta_);
  for (auto& p : j["players"]) {
    int id = p["id"];
    Meta& m = meta_[id];
    const int stage = p.value("stage", 0), place = p.value("place", 0);
    p.erase("stage"), p.erase("place");
    const std::string build = p.dump();
    if (auto it = was.find(id); it != was.end() && it->second.build == build)
      m = std::move(it->second);
    else {
      m.name = p["name"], m.colour = p.value("colour", 0), m.build = build;
      QuadConfig c = db_.quads.at(p["quad"]);
      buildFromJson(p, c);
      // Everybody flies in the colours of the leaderboard, with the frame as they painted it.
      c.paint[1] = c.paint[3] = kPilotPaint[m.colour % kLobbySize];
      m.p = buildQuad(db_, c);
    }
    if (id == id_) colour_ = m.colour;
    if (id == id_ && build != ownBuild_) {  // otherwise somebody else came or went
      ownBuild_ = build;
      fcName = p["fc"];
      QuadConfig c = db_.quads.at(p["quad"]);
      buildFromJson(p, c);
      params_ = buildQuad(db_, c);
      craft_.fc.rates = ratesFromJson(p["rates"]);
    }
    if (id == id_ && stage != stage_) {  // another map, lobby or quad: starts on a platform there
      stage_ = (uint8_t)stage;
      course_.enter(world);
      respawn(-1, place);
    }
  }
  for (auto it = remote_.begin(); it != remote_.end();) it = meta_.count(it->first) ? std::next(it) : remote_.erase(it);
}
void NetSession::respawn(int track, int place) {
  Craft c;
  c.seed = craft_.seed;
  c.fc.rates = craft_.fc.rates;
  c.fc.sawDisarm = craft_.fc.sawDisarm;
  craft_ = c;
  for (int k = 0; k < kLobbySize; k++) {
    resetQuad(craft_.s, params_, world, place >= 0 ? place : k, track);
    bool free = true;
    for (auto& [id, r] : remote_) free &= r.q.empty() || len(r.q.back().s.pos - craft_.s.pos) > 0.35;
    if (free || place >= 0) break;
  }
  epoch_++;
  markTick_ = 0;
  course_.restart();
}
void NetSession::step() {
  tick_++;
  RcInput rc = line_[(tick_ - radioMs_) & 255];
  armHelp_.apply(rc, craft_.out.armed);
  craft_.step(params_, world, rc, tick_ / kBlock, opt_, tick_);
  if (tick_ % kSampleTicks) return;
  FlightSample f = sampleOf(craft_, params_, tick_);
  f.seq = ++seq_, f.stage = stage_, f.epoch = epoch_, f.fixAck = fixAck_, f.bumpAck = bumpAck_;
  f.pilot = (uint8_t)((rc.arm ? 128 : 0) | std::lround(clampv(rc.throttle, 0.f, 1.f) * 127));
  if (impair.lie) impair.lie(f);
  sent_[seq_ % kSampleKeep] = f;
  // The laps are counted from the same places and with the same code as on the server.
  if (markTick_ && !craft_.s.crashed) course_.move(world.tracks, markPos_, f.pos, markTick_, tick_);
  markPos_ = f.pos, markTick_ = tick_;
}
void NetSession::send(uint64_t now) {
  if (seq_ == sentSeq_) return;
  FlightPacket p;
  p.clientUs = (uint32_t)nowUs();  // not the time before the work above, that is no delay of the link
  if (!p.clientUs) p.clientUs = 1;
  // Every sample goes out three times, so a lost packet costs nothing.
  const uint32_t fresh = std::min(std::max(seq_ - sentSeq_ + 2, 3u), std::min(seq_, 8u));
  for (uint32_t i = 0; i < fresh; i++) p.samples.push_back(sent_[(seq_ - i) % kSampleKeep]);
  sentSeq_ = seq_;
  // What it has not confirmed for longer than the way there and back takes got lost: again, a part with each packet.
  const uint32_t under = uint32_t((stats.rttMs + 60) / kSampleTicks) + 4, end = seq_ > under ? seq_ - under : 0;
  if (have_ < end) {
    if (fill_ <= have_ || (fill_ > end && now > fillUs_)) {
      fill_ = std::max(have_ + 1, seq_ > kSampleKeep - 2 ? seq_ - (kSampleKeep - 2) : 1);
      fillUs_ = now + uint64_t((stats.rttMs + 60) * 1000);
    }
    for (int i = 0; i < 16 && fill_ <= end; i++) p.samples.push_back(sent_[fill_++ % kSampleKeep]);
  } else
    fill_ = 0;
  const Bytes b = tx_.seal(kInput, session_, encode(p));
  std::uniform_real_distribution<double> u(0, 1);
  if (u(rng_) >= impair.loss && !impair.cut())
    outQ_.emplace_back(impair.held(now + uint64_t((impair.delayMs + u(rng_) * impair.jitterMs) * 1000)), b);
}
void NetSession::onState(const StatePacket& p, uint64_t at) {
  const double rtt = (uint32_t(at) - p.echoUs - p.echoHoldUs) / 1000.0;
  // A full hold counter means that the server waited longer for our next packet than it can say, that is no delay of the link.
  if (p.echoUs && p.echoHoldUs < 65535 && rtt >= 0 && rtt < 5000)
    stats.rttMs = stats.rttMs == 0 ? rtt : stats.rttMs + (rtt - stats.rttMs) * 0.1;
  const double d = p.tick - at / 1000.0 - off_;
  off_ += stats.states ? d * (d > 0 ? 0.1 : 0.01) : d;
  if (stats.states) stats.jitterMs += (std::fabs(d) - stats.jitterMs) * 0.05;
  stats.upLoss = p.upLoss;
  stats.states++;
  for (auto& o : p.others) {
    Remote& r = remote_[o.id];
    if (!r.q.empty() && r.q.back().tick >= o.tick) continue;
    r.q.push_back({(double)o.tick, o});
    while (r.q.size() > 100) r.q.pop_front();
    const double x = o.tick - at / 1000.0;
    if (!r.begun) r.begun = true, r.offset = x;
    const double e = x - r.offset;
    r.offset += e * (e > 0 ? 0.2 : 0.01);
    r.late[r.lateN++ % r.late.size()] = (float)std::max(0.0, -e);
    if (r.lateN % 16 == 0) {  // an average would be right most of the time, but bursts are what makes others stutter
      std::array<float, 256> y = r.late;
      const size_t n = std::min(r.lateN, y.size()), k = n * 98 / 100;
      std::nth_element(y.begin(), y.begin() + k, y.begin() + n);
      r.delay = 1.6 * kSampleTicks + std::min(y[k] * 1.1, 300.0);
    }
  }
  if (p.tick <= lastState_ && lastState_) return;
  lastState_ = p.tick;
  have_ = std::max(have_, std::min(p.have, seq_));
  if (p.stage != stage_) return;  // about the map before, or the next one
  best_ = p.best, laps_ = p.laps;
  track_ = p.track < world.tracks.size() ? p.track : 0;
  if (p.fix && p.fixSeq != fixAck_) {
    fixAck_ = p.fixSeq;
    craft_.s.pos = p.fixPos, craft_.s.vel = p.fixVel, craft_.s.q = p.fixQ, craft_.s.w = {};
    course_.restart(), markTick_ = 0;
    stats.jumps++;
  }
  for (auto& b : p.bumps) {
    if ((int8_t)(b.seq - bumpAck_) <= 0) continue;
    bumpAck_ = b.seq;
    if (b.epoch != epoch_ || craft_.s.fate) continue;  // was hit before the reset
    QuadState& s = craft_.s;
    s.vel += b.dv, s.w += b.dw;
    for (int i = 0; i < 3; i++) s.w[i] = clampv(s.w[i], -60.0, 60.0);
    for (int i = 0; i < 4; i++) s.prop[i] = std::max(0.0, s.prop[i] - b.prop[i]), s.arm[i] = std::max(0.0, s.arm[i] - b.arm[i]);
    s.hull -= b.hull, s.still = 0;
    stats.bumps++;
  }
}
void NetSession::update(const RcInput& rc, bool reset, int track) {
  uint64_t now = nowUs();
  seenUs_ = now;
  {
    std::deque<std::string> q;
    {
      std::lock_guard<std::mutex> l(qMu_);
      q.swap(ctlQ_);
    }
    for (auto& m : q) try {
        handleControl(json::parse(m));
      } catch (std::exception& e) { lastError = e.what(); }
  }
  for (;;) {
    std::pair<uint64_t, Bytes> x;
    {
      std::lock_guard<std::mutex> l(qMu_);
      if (inQ_.empty() || inQ_.front().first > now) break;
      x = std::move(inQ_.front());
      inQ_.pop_front();
    }
    Bytes pl;
    uint8_t ty;
    StatePacket s;
    if (packetSession(x.second.data()) != session_ || !rx_.open(x.second.data(), x.second.size(), pl, ty) || ty != kState ||
        !decode(pl, s))
      continue;
    if (x.first > heardUs_) heardUs_ = x.first;
    rxN_++;
    stats.bytes += x.second.size() + 28;
    onState(s, x.first);
  }
  if (now - lossT_ > 1000000) {
    uint64_t ex = rx_.top - lossTop_, got = rxN_ - lossRx_;
    if (lossT_ && ex) stats.downLoss = 100.0 * (got >= ex ? 0 : ex - got) / ex;
    lossTop_ = rx_.top;
    lossRx_ = rxN_;
    lossT_ = now;
  }
  if (silentMs() > 15000 && ctl_->alive()) lastError = "No answer from the server for 15 seconds.", ctl_->close();
  if (reset && !resetHeld_) respawn(track);
  resetHeld_ = reset;
  // As offline: the time that passed is flown now, with the sticks of now, whatever the network does. After a long pause
  // of the game the clock goes on, but the quad waits.
  const double dt = (now - lastUpd_) / 1000.0 * impair.clock, pause = std::floor(std::max(dt - kMaxStep, 0.0));
  lastUpd_ = now;
  tick_ += (uint32_t)pause;
  tickF_ += dt;
  for (auto& r : line_)
    if (pause > 0) r = rc;
  while (tick_ < (uint32_t)tickF_) line_[(tick_ + 1) & 255] = rc, step();
  send(now);
  while (!outQ_.empty() && outQ_.front().first <= now) {
    stats.upBytes += outQ_.front().second.size() + 28;
    udpSend(us_, addr_, outQ_.front().second.data(), outQ_.front().second.size());
    outQ_.pop_front();
  }
}
static Quat mix(const Quat& x, const Quat& y, double f) {
  const double s = x.w * y.w + x.x * y.x + x.y * y.y + x.z * y.z < 0 ? -1 : 1;
  return Quat{x.w * (1 - f) + y.w * f * s, x.x * (1 - f) + y.x * f * s, x.y * (1 - f) + y.y * f * s, x.z * (1 - f) + y.z * f * s}
      .normalized();
}
std::vector<RemoteQuad> NetSession::remotes() {
  std::vector<RemoteQuad> v;
  const uint64_t now = nowUs();
  const double dt = playUs_ ? (now - playUs_) / 1000.0 : 0, fade = std::exp(-dt / 90);
  playUs_ = now;
  for (auto& [id, w] : remote_) {
    auto& q = w.q;
    if (q.empty() || !meta_.count(id)) continue;
    // The delay may change, but nobody should see time run visibly slower or faster for it.
    const double aim = now / 1000.0 + w.offset - w.delay;
    w.play += dt;
    const double err = aim - w.play;
    if (std::fabs(err) > 500 || !w.shown)
      w.play = aim;
    else
      w.play += clampv(err * 0.004, -0.12, 0.2) * dt;
    const double t = w.play;
    while (q.size() > 2 && q[1].tick <= t) q.pop_front();
    const Snap &a = q[0], &b = q.size() > 1 ? q[1] : q[0];
    RemoteQuad r;
    r.id = id;
    const Meta& m = meta_[id];
    r.name = m.name, r.colour = m.colour, r.p = &m.p, r.build = &m.build;
    double f = b.tick > a.tick ? clampv((t - a.tick) / (b.tick - a.tick), 0.0, 1.0) : 0, h = (b.tick - a.tick) * 1e-3;
    const bool moved = len(b.s.pos - a.s.pos) > 3 + 60 * h;  // put back on a platform
    if (moved || h > 1) f = f < 1 ? 0 : 1, h = 0;
    double f2 = f * f, f3 = f2 * f;
    r.pos = a.s.pos * (2 * f3 - 3 * f2 + 1) + a.s.vel * (h * (f3 - 2 * f2 + f)) + b.s.pos * (3 * f2 - 2 * f3) +
            b.s.vel * (h * (f3 - f2));
    r.q = mix(a.s.q, b.s.q, f);
    const bool guess = &a == &b || f >= 1;
    auto on = [&](const Snap& s) {
      V3 p = s.s.pos + s.s.vel * (0.12 * (1 - std::exp(-std::max(t - s.tick, 0.0) / 120)));
      p.z = std::max(p.z, std::min(s.s.pos.z, world.ground(p.x, p.y) + 0.02));
      return p;
    };
    if (guess) r.pos = on(b), r.q = b.s.q;
    if (w.shown && w.guessed && w.base.tick != b.tick) {  // news after a gap: from where it was seen, not in one jump
      w.off = on(w.base) + w.off - r.pos;
      w.offQ = (w.offQ * w.base.s.q * r.q.conj()).normalized();
      if (len(w.off) > 8) w.off = {}, w.offQ = {};
    }
    w.off = w.off * fade;
    w.offQ = mix({}, w.offQ, fade);
    w.shown = true, w.guessed = guess, w.base = b;
    r.pos = r.pos + w.off;
    r.q = (w.offQ * r.q).normalized();
    for (int i = 0; i < 4; i++) r.rotorW[i] = b.s.rpm[i] * 25.0;
    r.crashed = b.s.flags & 1;
    r.flags = b.s.flags;
    r.blades = b.s.blades;
    v.push_back(r);
  }
  return v;
}
}  // namespace fpv
