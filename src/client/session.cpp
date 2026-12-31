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
  if (!info.value("ok", false)) throw std::runtime_error(info.value("error", "Login failed."));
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
    else if (auto it = snaps_.find(id); it != snaps_.end() && !it->second.empty())
      s.best = it->second.back().s.best, s.laps = it->second.back().s.laps;
    v.push_back(s);
  }
  std::stable_sort(v.begin(), v.end(), [](const Score& a, const Score& b) {
    if (!a.best != !b.best) return a.best > 0;
    return a.best != b.best ? a.best < b.best : a.laps > b.laps;
  });
  return v;
}
void NetSession::join(const std::string& name, const json& setup) {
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
  stateHz_ = j["state_hz"];
  admin = j["admin"];
  fcName = j["fc"];
  mapId = j["map"];
  if (j.contains("lobby")) lobby = lobbyFrom(j["lobby"]);
  colour_ = j.value("colour", 0);
  world = World::load(dataDir_ + "/maps/" + mapId + ".json");
  QuadConfig c = db_.quads.at(setup.value("quad", "freestyle5"));
  buildFromJson(setup, c);
  params_ = buildQuad(db_, c);
  craft_.fc.rates = setup.contains("rates") ? ratesFromJson(setup["rates"]) : Rates{};
  resetQuad(craft_.s, params_, world);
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
    if (u(rng) < impair.loss) continue;
    uint64_t at = nowUs() + uint64_t((impair.delayMs + u(rng) * impair.jitterMs) * 1000);
    if (impair.burstMs > 0) {  // a new gate time after each burst
      if (at > gate) gate = at + uint64_t(u(rng) * u(rng) * 2 * impair.burstMs * 1000);
      at = gate;
    }
    std::lock_guard<std::mutex> l(qMu_);
    inQ_.emplace_back(at, Bytes(b, b + n));
  }
}
void NetSession::handleControl(const json& j) {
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
    if (l.id != lobby.id || l.map != lobby.map) snaps_.clear();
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
      for (auto& h : hist_) h.tick = 0;
    }
  }
  for (auto it = snaps_.begin(); it != snaps_.end();) it = meta_.count(it->first) ? std::next(it) : snaps_.erase(it);
}
RcInput NetSession::inputAt(uint32_t t) {
  uint32_t b = (t - radioMs_) / kBlock;
  for (int k = 0; k < 20; k++, b--) {
    auto& e = inputs_[b & 1023];
    if (e.block == b) return unpackRc(e.s);
  }
  return {};
}
void NetSession::simTo(uint32_t target) {
  while (tick_ < target) {
    tick_++;
    RcInput rc = inputAt(tick_);
    if (rc.arm && !craft_.fc.armed) rc.throttle = 0;  // as ArmHelp on the server
    craft_.step(params_, world, rc, tick_ / kBlock, opt_, tick_);
    auto& h = hist_[tick_ & 2047];
    h.tick = tick_;
    h.c = craft_;
    if (h.firstTick != tick_) {
      h.firstTick = tick_;
      h.firstPos = craft_.s.pos;
      h.firstQ = craft_.s.q;
    }
  }
}
void NetSession::reconcile(const StatePacket& p) {
  lap_ = p.own.lap;
  best_ = p.own.best, laps_ = p.own.laps;
  track_ = p.own.track < world.tracks.size() ? p.own.track : 0;
  auto adopt = [&](Craft& c) {
    QuadState k = c.s;
    c.s = p.own.s;
    c.s.gyroLp = k.gyroLp;
    c.s.acc = k.acc;
    for (int i = 0; i < 3; i++) c.fc.I[i] = p.own.iterm[i];
    for (int i = 0; i < 2; i++) c.fc.attErr[i] = p.own.attErr[i];
    if (c.fc.armed != p.own.armed) {
      c.fc.armed = p.own.armed;
      c.fc.sawDisarm = true;
    }
  };
  bool fresh = !started_ || p.own.epoch != epoch_;
  if (fresh || p.tick > tick_ || hist_[p.tick & 2047].tick != p.tick) {
    if (fresh) {
      Craft c;
      c.seed = craft_.seed;
      c.fc.rates = craft_.fc.rates;
      c.fc.sawDisarm = c.fc.airmode = true;  // may be in the air already
      craft_ = c;
      craft_.s.acc = {0, 0, kG};
    }
    adopt(craft_);
    uint32_t want = std::min(std::max(tick_, p.tick), p.tick + (uint32_t)kMaxAhead);
    tick_ = p.tick;
    epoch_ = p.own.epoch;
    errPos_ = {};
    errQ_ = {};
    if (!started_) {
      tickF_ = tick_ + 20 + stats.rttMs;
      started_ = true;
    } else {
      stats.jumps++;
      tickF_ = std::max(tickF_, (double)p.tick);
      simTo(want);
    }
    return;
  }
  Craft& h = hist_[p.tick & 2047].c;
  const V3 fp = hist_[p.tick & 2047].firstPos;
  const Quat fq = hist_[p.tick & 2047].firstQ;  // error is measured against the first prediction, i.e. what the pilot saw
  V3 dp = p.own.s.pos - fp;
  double e = len(dp), qd = std::fabs(p.own.s.q.w * fq.w + p.own.s.q.x * fq.x + p.own.s.q.y * fq.y + p.own.s.q.z * fq.z),
         deg = 2 * std::acos(std::min(1.0, qd)) * 180 / kPi;
  stats.corrMm += (e * 1000 - stats.corrMm) * 0.02;
  stats.corrMaxMm = std::max(stats.corrMaxMm, e * 1000);
  stats.corrDeg += (deg - stats.corrDeg) * 0.02;
  // Always rebase on the server state, then replay stored inputs. The visible jump is blended out.
  V3 vp = craft_.s.pos + errPos_;
  Quat vq = errQ_ * craft_.s.q;
  uint32_t now = tick_;
  Craft c = h;
  adopt(c);
  craft_ = c;
  tick_ = p.tick;
  simTo(now);
  stats.replays += now - p.tick;
  errPos_ = vp - craft_.s.pos;
  errQ_ = (vq * craft_.s.q.conj()).normalized();
  if (len(errPos_) > 2) {
    errPos_ = {};
    errQ_ = {};
    stats.jumps++;
  }
}
void NetSession::onState(const StatePacket& p, uint64_t at) {
  double rtt = (uint32_t(at) - p.echoUs - p.echoHoldUs) / 1000.0;
  // A full hold counter means that the server waited longer for our next packet than it can say, that is no delay of the link.
  if (p.echoUs && p.echoHoldUs < 65535 && rtt >= 0 && rtt < 5000)
    stats.rttMs = stats.rttMs == 0 ? rtt : stats.rttMs + (rtt - stats.rttMs) * 0.05;
  double off = p.tick - at / 1000.0;
  if (!haveOffset_) {
    srvOffset_ = off;
    haveOffset_ = true;
  }
  double d = off - srvOffset_;
  srvOffset_ += d * (d > 0 ? 0.1 : 0.01);
  jit_ += (std::fabs(d) - jit_) * 0.05;
  stats.jitterMs = jit_;
  late_[lateN_++ % late_.size()] = (float)std::max(0.0, -d);
  if (lateN_ % 25 == 0) {  // an average would be right most of the time, but bursts are what makes others stutter
    std::array<float, 1024> x = late_;
    const size_t n = std::min(lateN_, x.size()), k = n * 98 / 100;
    std::nth_element(x.begin(), x.begin() + k, x.begin() + n);
    interpDelay_ = 2000.0 / stateHz_ + 2 + std::min(x[k] * 1.1, 300.0);
  }
  stats.upLoss = p.upLoss;
  stats.states++;
  for (auto& o : p.others) {
    auto& q = snaps_[o.id];
    if (!q.empty() && q.back().tick >= p.tick) continue;
    q.push_back({(double)p.tick, o});
    while (q.size() > 200) q.pop_front();
  }
  if (p.tick <= lastState_ && started_) return;
  lastState_ = p.tick;
  if (p.lastBlock && at >= clockHold_) {
    margin_ = p.margin;
    stats.marginMs += (margin_ - stats.marginMs) * 0.05;
  }
  pending_ = p;
  havePending_ = true;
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
    rxN_++;
    stats.bytes += x.second.size() + 28;
    onState(s, x.first);
  }
  if (havePending_) reconcile(pending_);  // only the newest state is replayed, so a slow computer cannot fall behind
  havePending_ = false;
  if (now - lossT_ > 1000000) {
    uint64_t ex = rx_.top - lossTop_, got = rxN_ - lossRx_;
    if (lossT_ && ex) stats.downLoss = 100.0 * (got >= ex ? 0 : ex - got) / ex;
    lossTop_ = rx_.top;
    lossRx_ = rxN_;
    lossT_ = now;
  }
  double dt = (now - lastUpd_) / 1000.0;
  lastUpd_ = now;
  // Run far enough ahead that inputs arrive just before the server needs them.
  double want = 6 + 3 * std::min(jit_, 20.0), err = want - margin_;
  if (started_ && stats.states > 20) { dt = std::min(dt, 1000.0) * (1 + clampv(err * 0.002, -0.03, 0.03)); }
  tickF_ += std::min(dt, 1000.0);
  if (started_) {
    // Far off after a pause: go to the place that the arrival times ask for. Never add up what the reports say, over a slow
    // link they describe an older clock, and every correction on top of another one drives it further away.
    const double heard = now / 1000.0 + srvOffset_, right = heard + std::min(stats.rttMs, 1200.0) + want;
    if (stats.states > 20 && std::fabs(tickF_ - right) > 150 && (std::fabs(err) > 150 || std::fabs(tickF_ - right) > 400)) {
      tickF_ = right;
      margin_ = want;
      clockHold_ = now + uint64_t((stats.rttMs * 1.5 + 100) * 1000);
      stats.resyncs++;
    }
    // All this has to be flown again with every state that arrives, so it must stay short whatever happens.
    tickF_ = std::min(tickF_, (double)lastState_ + kMaxAhead);
    if (tickF_ + 1 < tick_) {  // went back: what was flown ahead of that is void
      tick_ = std::max((uint32_t)tickF_, lastState_);
      if (hist_[tick_ & 2047].tick == tick_) {
        const V3 seen = craft_.s.pos + errPos_;
        const Quat turned = errQ_ * craft_.s.q;
        craft_ = hist_[tick_ & 2047].c;
        errPos_ = seen - craft_.s.pos, errQ_ = (turned * craft_.s.q.conj()).normalized();  // blend, do not jump
        if (len(errPos_) > 2) errPos_ = {}, errQ_ = {};
      }
      newestBlock_ = std::min(newestBlock_, tick_ / kBlock);
    }
  }
  // A press lasts one picture, which may be too short to be sent at all, or gets lost. So it is told until it has happened.
  if (reset) resetUntil_ = now + 700000, resetTrack_ = track, resetEpoch_ = epoch_;
  if (resetUntil_ && (now > resetUntil_ || epoch_ != resetEpoch_)) resetUntil_ = 0;
  uint32_t target = (uint32_t)tickF_, blk = target / kBlock;
  if (blk > newestBlock_) {
    InputSample s = packRc(rc, resetUntil_ != 0, resetUntil_ ? resetTrack_ : track);
    for (uint32_t b = std::max(newestBlock_ + 1, blk > 60 ? blk - 60 : 1); b <= blk; b++) inputs_[b & 1023] = {b, s};
    newestBlock_ = blk;
    newestInputUs = now;
    InputPacket p;
    p.clientUs = (uint32_t)nowUs();  // not the time before the work above, that is no delay of the link
    if (!p.clientUs) p.clientUs = 1;
    p.ackTick = lastState_;
    p.newestBlock = blk;
    for (int i = 0; i < 12; i++) {
      auto& e = inputs_[(blk - i) & 1023];
      if (e.block != blk - i) break;
      p.samples.push_back(e.s);
    }
    Bytes b = tx_.seal(kInput, session_, encode(p));
    std::uniform_real_distribution<double> u(0, 1);
    if (u(rng_) >= impair.loss) outQ_.emplace_back(now + uint64_t((impair.delayMs + u(rng_) * impair.jitterMs) * 1000), b);
  }
  while (!outQ_.empty() && outQ_.front().first <= now) {
    udpSend(us_, addr_, outQ_.front().second.data(), outQ_.front().second.size());
    outQ_.pop_front();
  }
  if (started_) simTo(target);
  double k = std::exp(-dt / 60);
  errPos_ = errPos_ * k;
  errQ_ = Quat{errQ_.w * k + (1 - k), errQ_.x * k, errQ_.y * k, errQ_.z * k}.normalized();
}
V3 NetSession::viewPos() const { return craft_.s.pos + errPos_ + craft_.s.vel * ((tickF_ - tick_) * 1e-3); }
Quat NetSession::viewQuat() const { return errQ_ * craft_.s.q * Quat::rotvec(craft_.s.w * ((tickF_ - tick_) * 1e-3)); }
static Quat mix(const Quat& x, const Quat& y, double f) {
  const double s = x.w * y.w + x.x * y.x + x.y * y.y + x.z * y.z < 0 ? -1 : 1;
  return Quat{x.w * (1 - f) + y.w * f * s, x.x * (1 - f) + y.x * f * s, x.y * (1 - f) + y.y * f * s, x.z * (1 - f) + y.z * f * s}
      .normalized();
}
std::vector<RemoteQuad> NetSession::remotes() {
  std::vector<RemoteQuad> v;
  const uint64_t now = nowUs();
  const double dt = playUs_ ? (now - playUs_) / 1000.0 : 0, aim = now / 1000.0 + srvOffset_ - interpDelay_;
  playUs_ = now;
  // The delay may change, but nobody should see time run visibly slower or faster for it.
  playT_ += dt;
  const double err = aim - playT_;
  if (std::fabs(err) > 500)
    playT_ = aim;
  else
    playT_ += clampv(err * 0.004, -0.12, 0.2) * dt;
  const double t = playT_, fade = std::exp(-dt / 90);
  for (auto it = shown_.begin(); it != shown_.end();) it = snaps_.count(it->first) ? std::next(it) : shown_.erase(it);
  for (auto& [id, q] : snaps_) {
    if (q.empty() || !meta_.count(id)) continue;
    while (q.size() > 2 && q[1].tick <= t) q.pop_front();
    const Snap &a = q[0], &b = q.size() > 1 ? q[1] : q[0];
    RemoteQuad r;
    r.id = id;
    const Meta& m = meta_[id];
    r.name = m.name, r.colour = m.colour, r.p = &m.p, r.build = &m.build;
    double f = b.tick > a.tick ? clampv((t - a.tick) / (b.tick - a.tick), 0.0, 1.0) : 0, h = (b.tick - a.tick) * 1e-3;
    const bool moved = len(b.s.pos - a.s.pos) > 3 + 60 * h;  // put back on a platform
    if (moved) f = f < 1 ? 0 : 1, h = 0;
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
    Shown& w = shown_[id];
    if (w.guessed && w.base.tick != b.tick) {  // news after a gap: from where it was seen, not in one jump
      w.off = on(w.base) + w.off - r.pos;
      w.offQ = (w.offQ * w.base.s.q * r.q.conj()).normalized();
      if (len(w.off) > 8) w.off = {}, w.offQ = {};
    }
    w.off = w.off * fade;
    w.offQ = mix({}, w.offQ, fade);
    w.guessed = guess, w.base = b;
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
