// Network client without any graphics: login, the own flight, which never waits for the network, and the other pilots.
#pragma once
#include <array>
#include <deque>
#include <functional>
#include <random>
#include <thread>
#include "config.h"
#include "courses.h"
#include "protocol.h"
namespace fpv {
struct Impair {
  double delayMs = 0, jitterMs = 0, loss = 0;
  double burstMs = 0;  // packets are held back and arrive together, as over a phone hotspot
  double stallMs = 0;  // every 3 s nothing gets through for that long, both ways, then all of it at once
  uint64_t cutFrom = 0, cutTo = 0;  // us: nothing gets through at all in that time
  bool cut() const { return cutTo && nowUs() > cutFrom && nowUs() < cutTo; }
  double clock = 1;                           // of the pilot, for the tests of the referee
  std::function<void(FlightSample&)> lie;  // the same
  uint64_t held(uint64_t at) const {  // when a packet that would arrive at that time does
    const uint64_t every = 3000000, in = at % every, len = uint64_t(stallMs * 1000);
    return in < len ? at - in + len : at;
  }
};  // each direction, for tests
struct LobbyInfo {
  int id = 0, players = 0, max = 0, owner = 0;
  std::string name, map;
  std::string by;  // the pilot it belongs to
  int tracks = 0;
  bool collisions = false, damage = true, tells = false;  // tells: the server is new enough to say all this
};
struct Records {  // of one track on this server, fastest first
  std::vector<std::pair<std::string, uint32_t>> day, week, all;
};
struct Score {  // one line of the leaderboard
  int id = 0, colour = 0, laps = 0;
  uint32_t best = 0;  // ms, 0 = no lap yet
  std::string name;
  bool me = false;
};
struct RemoteQuad {
  int id, colour = 0;
  std::string name;
  const QuadParams* p = nullptr;
  const std::string* build = nullptr;  // as the server sent it
  V3 pos;
  Quat q;
  double rotorW[4];
  bool crashed;
  uint8_t flags, blades;
};
struct LinkStats {
  double rttMs = 0, jitterMs = 0, downLoss = 0, upLoss = 0;
  // jumps: the server did not accept the flight and sent the quad back. bumps: hit by another one.
  uint64_t states = 0, bytes = 0, upBytes = 0, jumps = 0, bumps = 0;
  double lq() const { return 100 - std::min(100.0, std::max(downLoss, upLoss)); }
};
struct ProbeResult {
  double rttMs = 0, mbps = 0;
};
struct UnknownServer : std::runtime_error {
  using std::runtime_error::runtime_error;
};
class NetSession {
 public:
  NetSession(const Database&, std::string dataDir);
  ~NetSession();
  // pinned: expected certificate fingerprint. Empty = throw UnknownServer before the token is sent; "*" = accept any (tests).
  void connect(const std::string& host, int port, const std::string& token, const std::string& pinned,
               std::string& seen);  // throws
  ProbeResult probe();
  json info;
  // Quick join, or with {"lobby": id} or {"create": {"name", "map"}} in the setup.
  void join(const std::string& name, const json& setup, const World* there = nullptr);  // there: a map already loaded
  void askLobbies();  // the answer ends up in lobbies; waits for it before joining, comes later in flight
  // The same without waiting for anything. Call pollLobbies() for every picture.
  void refreshLobbies();
  void pollLobbies();
  enum class News { None, Asking, Fresh, Failed } news = News::None;
  uint64_t newsUs = 0;  // when it became that; with Failed the old list stays
  std::vector<LobbyInfo> lobbies;
  bool moreLobbies = true;  // the server allows another one
  LobbyInfo lobby;          // the one we are in
  bool joined() const { return session_ != 0; }
  bool mayChangeMap() const { return admin || lobby.owner == id_; }
  int colour() const { return colour_; }
  std::vector<Score> scores() const;  // best lap first, all on the track below
  const Records* records() const { return track_ < (int)records_.size() ? &records_[track_] : nullptr; }  // same track
  int boardTrack() const { return track_; }  // index in world.tracks: the one we flew last
  void sendControl(const json&);
  // Call every frame, or faster. track: whose platform a reset leads to, -1 for the one of the map.
  void update(const RcInput&, bool reset, int track = -1);
  const Craft& own() const { return craft_; }
  V3 viewPos() const { return craft_.s.pos + craft_.s.vel * ((tickF_ - tick_) * 1e-3); }
  Quat viewQuat() const { return craft_.s.q * Quat::rotvec(craft_.s.w * ((tickF_ - tick_) * 1e-3)); }
  const LapState& lap() const { return course_.now().lap; }
  uint32_t tick() const { return tick_; }
  int epoch() const { return epoch_; }  // changes with every respawn
  std::vector<RemoteQuad> remotes();
  LinkStats stats;
  World world;
  std::string mapId, lastError, fcName;
  bool updating = false;  // the server said that it will restart with a new version
  bool alive() const { return ctl_ && ctl_->alive(); }
  const QuadParams& params() const { return params_; }
  const QuadConfig& config() const { return params_.config; }
  Impair impair;
  bool admin = false;
  const std::string& ownBuild() const { return ownBuild_; }
  const Rules& rules() const { return opt_.rules; }
  double silentMs() const { return (nowUs() - std::min(nowUs(), heardUs_.load())) / 1000.0; }  // since the server was heard
  bool unstable() const { return silentMs() > 700; }

 private:
  void handleControl(json);
  void readLobbies(const json&);
  void onState(const StatePacket&, uint64_t at);
  void rxLoop();
  void ctlLoop();
  void respawn(int track, int place = -1);  // place: on that platform, -1 = the best one where nobody stands
  void step();
  void send(uint64_t now);
  const Database& db_;
  std::string dataDir_;
  std::shared_ptr<TlsStream> ctl_;
  struct Ask {
    std::atomic<bool> done{false};
    std::string answer;  // empty: none came
  };
  std::shared_ptr<Ask> ask_;  // a thread that waits for the list, before joining
  Addr addr_;
  Sock us_ = kNoSock;
  uint32_t session_ = 0;
  Sealer tx_;
  Opener rx_;
  std::thread rxT_, ctlT_;
  std::atomic<bool> stop_{false};
  std::mutex qMu_;
  std::deque<std::pair<uint64_t, Bytes>> inQ_, outQ_;
  std::deque<std::string> ctlQ_;
  std::mt19937 rng_{12345};
  QuadParams params_;
  Craft craft_;
  SimOptions opt_;
  int id_ = 0, radioMs_ = 0;
  // The own flight. Nothing that comes from the network touches it, except a hit by another quad (Bump) and a new stage.
  uint32_t tick_ = 0;
  double tickF_ = 0;
  static constexpr double kMaxStep = 100;  // ms flown for one picture at most, as offline
  RcInput line_[256];                      // the sticks of the last ticks, for the radio latency
  ArmHelp armHelp_;
  LapBook course_;
  V3 markPos_;  // of the last sample, for the laps
  uint32_t markTick_ = 0;
  bool resetHeld_ = false;
  uint8_t stage_ = 0, epoch_ = 0, fixAck_ = 0, bumpAck_ = 0;
  std::vector<FlightSample> sent_ = std::vector<FlightSample>(kSampleKeep);  // by seq
  uint32_t seq_ = 0, have_ = 0, sentSeq_ = 0;  // newest one, the ones the server has, newest one sent
  uint32_t fill_ = 0;                          // going through the ones it misses
  uint64_t fillUs_ = 0;
  uint64_t lastUpd_ = 0;
  uint32_t lastState_ = 0;
  std::atomic<uint64_t> heardUs_{0};
  uint64_t lossTop_ = 0, lossRx_ = 0, rxN_ = 0, lossT_ = 0;
  double off_ = 0;
  struct Meta {
    std::string name;
    int colour = 0;
    std::string build;  // as sent, to notice a change
    QuadParams p;
  };
  std::map<int, Meta> meta_;
  int colour_ = 0;
  std::vector<Records> records_;
  uint32_t best_ = 0;
  int track_ = 0, laps_ = 0;
  std::string ownBuild_;
  std::atomic<uint64_t> seenUs_{0};  // the game was busy with the link; see ctlLoop
  struct Snap {
    double tick;
    OtherState s;
  };
  // Another pilot, on the clock of that pilot. Shown far enough behind that nearly every state is here in time.
  struct Remote {
    std::deque<Snap> q;
    bool begun = false;
    double offset = 0, delay = 40, play = 0;  // offset: tick - ms of arrival, for the fastest packets
    std::array<float, 256> late{};
    size_t lateN = 0;
    Snap base;  // what was seen last
    bool shown = false, guessed = false;  // guessed: nothing newer was here, so it was flown on from base
    V3 off;
    Quat offQ;
  };
  std::map<int, Remote> remote_;
  uint64_t playUs_ = 0;
};
}  // namespace fpv
