// Network client without any graphics: login, prediction, reconciliation, interpolation.
#pragma once
#include <array>
#include <deque>
#include <random>
#include <thread>
#include "config.h"
#include "protocol.h"
namespace fpv {
struct Impair {
  double delayMs = 0, jitterMs = 0, loss = 0;
  double burstMs = 0;  // packets are held back and arrive together, as over a phone hotspot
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
  double rttMs = 0, jitterMs = 0, downLoss = 0, upLoss = 0, marginMs = 0, corrMm = 0, corrMaxMm = 0, corrDeg = 0;
  uint64_t states = 0, bytes = 0, jumps = 0, replays = 0, resyncs = 0;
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
  void join(const std::string& name, const json& setup);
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
  V3 viewPos() const;
  Quat viewQuat() const;
  const LapState& lap() const { return lap_; }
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
  uint64_t newestInputUs = 0;

 private:
  void handleControl(const json&);
  void readLobbies(const json&);
  void onState(const StatePacket&, uint64_t at);
  void rxLoop();
  void ctlLoop();
  void simTo(uint32_t);
  void reconcile(const StatePacket&);
  RcInput inputAt(uint32_t tick);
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
  int id_ = 0, radioMs_ = 0, stateHz_ = 200;
  StatePacket pending_;
  bool havePending_ = false;
  uint32_t tick_ = 0;
  double tickF_ = 0;
  static constexpr double kMaxAhead = 1600;  // ms of flight ahead of the newest state, less than hist_ holds
  uint64_t lastUpd_ = 0, clockHold_ = 0, resetUntil_ = 0;
  int resetTrack_ = -1, resetEpoch_ = 0;
  bool started_ = false;
  uint8_t epoch_ = 0;
  LapState lap_;
  V3 errPos_;
  Quat errQ_;
  // Playing back the other pilots: far enough behind that nearly every state is here in time.
  double interpDelay_ = 15, playT_ = 0;
  uint64_t playUs_ = 0;
  std::array<float, 1024> late_{};  // ms that the last states came later than the fastest ones
  size_t lateN_ = 0;
  struct Hist {
    uint32_t tick = 0;
    Craft c;
    uint32_t firstTick = 0;
    V3 firstPos;
    Quat firstQ;
  };
  std::vector<Hist> hist_{2048};
  struct In {
    uint32_t block = 0;
    InputSample s;
  };
  In inputs_[1024];
  uint32_t newestBlock_ = 0;
  uint32_t lastState_ = 0;
  double srvOffset_ = 0;
  bool haveOffset_ = false;
  double jit_ = 0;
  uint64_t lossTop_ = 0, lossRx_ = 0, rxN_ = 0, lossT_ = 0;
  double margin_ = 0;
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
  int track_ = 0;
  int laps_ = 0;
  std::string ownBuild_;
  std::atomic<uint64_t> seenUs_{0};  // the game was busy with the link; see ctlLoop
  struct Snap {
    double tick;
    OtherState s;
  };
  std::map<int, std::deque<Snap>> snaps_;
  struct Shown {  // what the pilot saw of another quad
    Snap base;
    bool guessed = false;  // nothing newer was here, so it was flown on from base
    double t = 0;
    V3 off;
    Quat offQ;
  };
  std::map<int, Shown> shown_;
};
}  // namespace fpv
