#pragma once
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include "../../third_party/json.hpp"
#include "fc.h"
#include "net.h"
#include "physics.h"
namespace fpv {
using nlohmann::json;
inline json rulesToJson(const Rules& r) {
  return {{"damage", r.damage},     {"god_mode", r.god},    {"battery_drain", r.drain}, {"battery_wear", r.wear},
          {"battery_cold", r.cold}, {"battery_sag", r.sag}, {"wind_ms", r.wind},        {"wind_dir_deg", r.windDir}};
}
inline Rules rulesFromJson(const json& j) {
  Rules r;
  if (!j.is_object()) return r;
  auto n = [&](const char* k, double d, double lo, double hi) {
    double v = j.value(k, d);
    if (!(v >= lo && v <= hi)) throw std::runtime_error(std::string("rule out of range: ") + k);
    return v;
  };
  r.damage = n("damage", 1, 0, 3);
  r.god = j.value("god_mode", false);
  r.drain = n("battery_drain", 1, 0, 10);
  r.wear = n("battery_wear", 0, 0, 1);
  r.cold = j.value("battery_cold", false);
  r.sag = j.value("battery_sag", true);
  r.wind = n("wind_ms", 0, 0, 15);
  r.windDir = n("wind_dir_deg", 0, -360, 360);
  return r;
}
struct ServerConfig {
  std::string file = "server.json", stateDir = ".", dataDir = "data", webDir = "web", bind = "", map = "race", fc = "sitl",
              sitlPath = "betaflight_sitl", workerPath = "fpv_render_worker";
  int port = 7777, stateHz = 60, maxPlayers = 60, lobbySize = 10, maxLobbies = 12, sitlPlayers = 4, simCore = -1,
      radioLatencyMs = 0;
  Rules rules;
  bool collisions = true;  // of the main lobby; whoever opens another one chooses
  bool realtime = true, clientRender = true, hostRender = false;
  int hrWidth = 854, hrHeight = 480, hrFps = 60, hrKbps = 4000, hrMax = 1;
  std::string hrEncoder = "libx264", hrGl = "auto";
  std::string relayHost, relaySecretFile = "relay.secret";
  int relayPort = 7778;
  static json defaults() {
    return json::parse(
        R"({"bind":"","port":7777,"state_hz":60,"max_players":60,"lobby_size":10,"max_lobbies":12,"map":"race","collisions":true,"data_dir":"data","web_dir":"web","state_dir":".",
      "flight_controller":"sitl","sitl_path":"betaflight_sitl","sitl_players":4,"sim_core":-1,"realtime_priority":true,
      "rules":{"damage":1,"god_mode":false,"battery_drain":1,"battery_wear":0,"battery_cold":false,"battery_sag":true,"wind_ms":0,"wind_dir_deg":0},
      "radio_latency_ms":0,
      "modes":{"client_render":true,"host_render":false},
      "host_render":{"worker_path":"fpv_render_worker","width":854,"height":480,"fps":60,"kbps":4000,"encoder":"libx264","gl":"auto","max_viewers":1},
      "relay":{"host":"","port":7778,"secret_file":"relay.secret"}})");
  }
  void load(const std::string& path) {
    file = path;
    json j = defaults();
    std::ifstream f(path);
    if (f) {
      json own = json::parse(f, nullptr, true, true);
      // Files from before there were lobbies hold the old standard of 8 for the whole server.
      if (!own.contains("lobby_size") && own.value("max_players", 0) == 8) own.erase("max_players");
      if (own.value("state_hz", 0) == 200) own.erase("state_hz");  // the standard until the pilots flew at home
      j.merge_patch(own);
    } else {
      std::ofstream o(path);
      o << j.dump(2) << "\n";
    }
    bind = j["bind"];
    port = j["port"];
    stateHz = j["state_hz"];
    maxPlayers = j["max_players"];
    lobbySize = j["lobby_size"];
    maxLobbies = j["max_lobbies"];
    sitlPlayers = j["sitl_players"];
    map = j["map"];
    collisions = j["collisions"];
    dataDir = j["data_dir"];
    webDir = j["web_dir"];
    stateDir = j["state_dir"];
    fc = j["flight_controller"];
    sitlPath = j["sitl_path"];
    simCore = j["sim_core"];
    realtime = j["realtime_priority"];
    radioLatencyMs = j["radio_latency_ms"];
    rules = rulesFromJson(j["rules"]);
    clientRender = j["modes"]["client_render"];
    hostRender = j["modes"]["host_render"];
    auto& h = j["host_render"];
    workerPath = h["worker_path"];
    hrWidth = h["width"];
    hrHeight = h["height"];
    hrFps = h["fps"];
    hrKbps = h["kbps"];
    hrEncoder = h["encoder"];
    hrGl = h["gl"];
    hrMax = h["max_viewers"];
    relayHost = j["relay"]["host"];
    relayPort = j["relay"]["port"];
    relaySecretFile = j["relay"]["secret_file"];
    auto need = [](bool ok, const char* m) {
      if (!ok) throw std::runtime_error(std::string("server.json: ") + m);
    };
    need(port > 0 && port < 65536, "port must be 1-65535");
    need(stateHz >= 30 && stateHz <= 250, "state_hz must be 30-250");
    need(maxPlayers > 0 && maxPlayers <= 200, "max_players must be 1-200");
    need(lobbySize > 0 && lobbySize <= 10, "lobby_size must be 1-10");
    need(maxLobbies > 0 && maxLobbies <= 50, "max_lobbies must be 1-50");
    need(sitlPlayers >= 0, "sitl_players must not be negative");
    need(fc == "sitl" || fc == "builtin", "flight_controller must be sitl or builtin");
    need(radioLatencyMs >= 0 && radioLatencyMs <= 200, "radio_latency_ms must be 0-200");
    need(map.find('/') == std::string::npos && map.find('.') == std::string::npos, "map must be a plain name");
    need(hrWidth % 2 == 0 && hrHeight % 2 == 0 && hrWidth <= 1920 && hrHeight <= 1080,
         "host_render size must be even and at most 1920x1080");
  }
};
// Only token hashes are stored. The plain token exists once, in the file or terminal it was issued to.
class TokenStore {
 public:
  explicit TokenStore(std::string p) : path_(std::move(p)) {
    std::ifstream f(path_);
    if (f)
      j_ = json::parse(f);
    else
      j_ = json::object();
  }
  bool empty() const { return j_.empty(); }
  std::string issue(const std::string& name, bool admin) {
    uint8_t b[32];
    randomBytes(b, 32);
    std::string t = b64url(b, 32);
    j_[name] = {{"sha256", hex(sha256(t.data(), t.size()))}, {"admin", admin}};
    save();
    return t;
  }
  bool revoke(const std::string& n) {
    bool r = j_.erase(n) > 0;
    save();
    return r;
  }
  json list() const { return j_; }
  bool check(const std::string& t, std::string& name, bool& admin) const {
    std::string h = hex(sha256(t.data(), t.size()));
    bool ok = false;
    Bytes a(h.begin(), h.end());
    for (auto& [n, e] : j_.items()) {
      std::string s = e["sha256"];
      if (sameBytes(a, Bytes(s.begin(), s.end()))) {
        ok = true;
        name = n;
        admin = e.value("admin", false);
      }
    }
    return ok;
  }

 private:
  void save() {
    if (!writePrivateFile(path_, j_.dump(1) + "\n")) throw std::runtime_error("cannot write " + path_);
  }
  std::string path_;
  json j_;
};
inline std::string dataHash(const std::string& dir) {
  std::string all;
  std::vector<std::string> names{"/components.json", "/quads.json"};
  for (auto& e : std::filesystem::directory_iterator(dir + "/maps"))
    if (e.path().extension() == ".json") names.push_back("/maps/" + e.path().filename().string());
  std::sort(names.begin() + 2, names.end());  // the order on the disk differs
  for (auto& n : names) {
    std::ifstream f(dir + n, std::ios::binary);
    all += n;
    std::string s{std::istreambuf_iterator<char>(f), {}};
    for (char c : s)
      if (c != '\r') all += c;
  }
  return hex(sha256(all.data(), all.size())).substr(0, 16);
}
inline Rates ratesFromJson(const json& j) {
  Rates r;
  if (!j.is_object()) return r;
  auto g = [&](const char* k, float* o, float lo, float hi) {
    if (j.contains(k) && j[k].is_array() && j[k].size() == 3)
      for (int i = 0; i < 3; i++) {
        float v = j[k][i].get<float>();
        if (!(v >= lo && v <= hi)) throw std::runtime_error(std::string("rate out of range: ") + k);
        o[i] = std::round(v * 100) / 100;
      }
  };
  r.type = j.value("type", 0);
  if (r.type < 0 || r.type >= kRatesTypes) throw std::runtime_error("unknown rates type");
  float rc, su;
  ratesLimits(r.type, rc, su);
  g("rc_rate", r.rcRate, 0.01f, rc);
  g("super", r.super, 0, su);
  g("expo", r.expo, 0, 1.0f);
  g("limit", r.limit, 200, 1998);
  r.thrMid = clampv(j.value("thr_mid", 0.5f), 0.f, 1.f);
  r.thrExpo = clampv(j.value("thr_expo", 0.f), 0.f, 1.f);
  r.thrEnd = clampv(j.value("thr_end", 1.f), 0.25f, 1.f);
  r.thrStart = clampv(j.value("thr_start", 0.f), 0.f, 0.2f);
  r.angleLimit = std::round(clampv(j.value("angle_limit", 60.f), 10.f, 85.f));
  r.angleGain = std::round(clampv(j.value("angle_strength", 50.f), 0.f, 200.f));
  r.horizonLimit = std::round(clampv(j.value("horizon_limit", 135.f), 10.f, 250.f));
  r.horizonGain = std::round(clampv(j.value("horizon_strength", 75.f), 0.f, 100.f));
  r.idle = std::round(clampv(j.value("idle", 0.055f), 0.02f, 0.12f) * 1000) / 1000;
  return r;
}
// Parts of a custom quad, on top of the stock quad it is based on.
inline void buildFromJson(const json& j, QuadConfig& c) {
  c.motor = j.value("motor", c.motor);
  c.prop = j.value("prop", c.prop);
  c.battery = j.value("battery", c.battery);
  c.esc = j.value("esc", c.esc);
  c.frame = j.value("frame", c.frame);
  c.kv = j.value("kv", c.kv);
  c.payload = j.value("payload_g", c.payload * 1000) / 1000;
  c.tune = clampv(j.value("tune", c.tune), 0, std::max((int)c.tunes.size() - 1, 0));
  if (j.contains("paint") && j["paint"].is_array())
    for (size_t i = 0; i < c.paint.size() && i < j["paint"].size(); i++)
      if (j["paint"][i].is_number_integer()) c.paint[i] = clampv(j["paint"][i].get<int>(), 0, 63);
}
inline json buildToJson(const QuadConfig& c) {
  return {{"quad", c.preset}, {"motor", c.motor}, {"prop", c.prop}, {"battery", c.battery},
          {"esc", c.esc},     {"frame", c.frame}, {"kv", c.kv},     {"payload_g", c.payload * 1000},
          {"paint", c.paint}, {"tune", c.tune}};
}
inline json ratesToJson(const Rates& r) {
  return {{"type", r.type},
          {"rc_rate", r.rcRate},
          {"super", r.super},
          {"expo", r.expo},
          {"limit", r.limit},
          {"thr_mid", r.thrMid},
          {"thr_expo", r.thrExpo},
          {"thr_start", r.thrStart},
          {"thr_end", r.thrEnd},
          {"angle_limit", r.angleLimit},
          {"angle_strength", r.angleGain},
          {"horizon_limit", r.horizonLimit},
          {"horizon_strength", r.horizonGain},
          {"idle", r.idle}};
}
}  // namespace fpv
