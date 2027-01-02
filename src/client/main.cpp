#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <future>
#include <fstream>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include "input.h"
#include "look.h"
#include "effects.h"
#include "trial.h"
#include "clips.h"
#include "film.h"
#include "crash.h"
#include "missions.h"
#include "story.h"
#include "video_link.h"
#include "chase.h"
#include "route.h"
#include "backwards.h"
#include "update.h"
#include "session.h"
#include "scene.h"
#include "hd.h"
#include "real.h"
#include "raylib.h"
#include "rlgl.h"
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
static constexpr bool kWeb = true;
static bool mouseLocked() {
  return EM_ASM_INT({ return document.pointerLockElement ? 1 : 0; });
}
#else
static constexpr bool kWeb = false;
static bool mouseLocked() { return true; }
#endif
namespace fs = std::filesystem;
using fpv::json;
static std::string configPath() {
  if (kWeb) return "/settings.json";
  if (const char* e = getenv("FPVSIM_CONFIG")) return e;
#ifdef _WIN32
  const char* b = getenv("APPDATA");
  fs::path p = b ? b : ".";
  p /= "fpvsim";
#elif defined(__APPLE__)
  const char* b = getenv("HOME");
  fs::path p = fs::path(b ? b : ".") / "Library/Application Support/fpvsim";
#else
  const char *x = getenv("XDG_CONFIG_HOME"), *b = getenv("HOME");
  fs::path p = x && *x ? fs::path(x) : fs::path(b ? b : ".") / ".config";
  p /= "fpvsim";
#endif
  std::error_code ec;
  fs::create_directories(p, ec);
  return (p / "client.json").string();
}
static std::string findData() {
  for (std::string d :
       {std::string("data"), std::string(GetApplicationDirectory()) + "data", std::string(GetApplicationDirectory()) + "../data",
        std::string(GetApplicationDirectory()) + "../../data", std::string("/usr/share/fpvsim/data")})
    if (fs::exists(d + "/components.json")) return d;
  throw std::runtime_error("The data folder is missing. Keep it next to the program.");
}

struct Settings : fpv::Look {
  std::string path, host, token, name = "pilot", mode = "auto", quad = "freestyle5", map = "race", fc = "auto";
  int port = 7777, radioMs = 0;
  struct Saved {
    std::string host, token;
    int port = 7777;
  };
  std::vector<Saved> servers;  // those that let the pilot in before
  void remember() {            // the server just used
    for (auto& v : servers)
      if (v.host == host && v.port == port) return void(v.token = token);
    if (servers.size() >= 5) servers.erase(servers.begin());
    servers.push_back({host, token, port});
  }
  std::map<std::string, fpv::QuadConfig> builds;     // custom quads by name
  std::map<std::string, std::vector<int>> paintFor;  // colours of each quad
  std::map<std::string, int> tiltFor;                // camera tilt the pilot chose for each quad
  std::map<std::string, int> tuneFor;                // and which of its PID tunes
  int arrows = 1, versus = 0;
  std::map<std::string, fpv::Rates> profiles;
  std::map<std::string, std::string> rateFor;             // quad -> rate profile
  std::map<std::string, fpv::TrialLap> laps;              // "map/track/quad" -> best lap with its splits
  fpv::Progress prog;                                     // medals, missions, colourways
  bool medalLine = true;                                  // the next medal in flight
  std::map<std::string, std::vector<fpv::Gate>> courses;  // map -> checkpoints the pilot recorded
  int updates = 0;                                        // 0 ask, 1 by itself, 2 off
  std::string skipVersion, lastVersion;
  std::vector<std::string> news;  // what the version being installed brings
  int keys = kWeb ? 1 : 0;        // flying without a controller: 0 off, 1 WASD and mouse, 2 arrow keys and WASD, 3 WASD, space and arrows
  std::string ignorePad;          // keyboard flying was chosen although this one was plugged in
  bool mouseSink = false;
  bool handArm = false;  // start and stop the motors with the sticks or a key
  int mouseMode = 0;  // the flight mode used last, acro at first
  int mouseSpeed = 100;
  int lastCourse = 0;
  int course = 0;          // 0 map gates, 1 own checkpoints, 2 none
  bool skipCount = false;  // no countdown after a reset
  int osdStyle = 0, pointer = 0, horizon = 0, osdColor = 0;
  static std::map<std::string, fpv::Rates> stockProfiles() {
    // Air75 II Freestyle: type, super rate and expo as published for the stock tune; RC rate and yaw
    // are those of its 65 mm sister (ESTIMATE, docs/decisions.md).
    fpv::Rates w;
    for (int i = 0; i < 3; i++) w.rcRate[i] = i == 2 ? 1.2f : 1.1f, w.super[i] = i == 2 ? 0.64f : 0.75f, w.expo[i] = 0.10f;
    fpv::Rates l;  // Betaflight 1.20 / 0.72 / 0.30, 857 deg/s, idle 4 %
    for (int i = 0; i < 3; i++) l.rcRate[i] = 1.2f, l.super[i] = 0.72f, l.expo[i] = 0.30f;
    l.idle = 0.04f;
    fpv::Rates o = fpv::betaflightDefaultRates();  // the files of the maker: a throttle curve that is flat around hover
    o.thrMid = 0.34f, o.thrExpo = 0.40f, o.idle = 0.095f;
    return {{"betaflight default", fpv::betaflightDefaultRates()}, {"air75 ii stock", w}, {"freestyle 857", l}, {"pavo20 pro ii stock", o}};
  }
  std::string& prof() {  // the profile of the chosen quad
    if (profiles.empty()) profiles = stockProfiles();
    std::string& p = rateFor[quad];
    if (p.empty() && quad == "pavo20") p = "pavo20 pro ii stock", profiles.insert({p, stockProfiles()[p]});
    if (!profiles.count(p))
      p = quad == "air75" && profiles.count("air75 ii stock") ? "air75 ii stock"
          : profiles.count("betaflight default")              ? "betaflight default"
                                                              : profiles.begin()->first;
    return p;
  }
  std::map<std::string, std::string> pins;
  json binds = json::object();
  // Video
  int screen = 0;  // which monitor or pair of goggles, from 1; 0: wherever the window is
  bool fullscreen = !kWeb, vsync = true, showFps = false;
  int fpsLimit = 0;
  Settings() { level(kWeb ? fpv::kLow : fpv::kMedium); }
  // Camera and OSD
  int fov = 95, shake = 100, osdHide = fpv::kHideHorizon, noise = 0, shape = 0, osdSize = 100, osdArea = 100;
  bool imperial = false, sticks = false;
  double warnCell = 3.5;
  // Sound, percent
  int volMaster = 70, volMotor = 80, volWind = 60, volFx = 80;
  // Offline flight
  fpv::Rules rules;
  int simSpeed = 100, autoReset = 0;
  int countSound = 0, gateSound = 0;  // chimes.h
  int ghost = 1;              // the lap to beat flies along
  int filmSize = 1, filmFps = 60, filmQuality = 1;  // clips as videos, film_ui.h
  bool filmOsd = true, filmSound = true;
  int clipSec = 30;           // how much of the flight a clip keeps
  bool collide = true;        // in a lobby that we open
  int board = 2, trails = 2;  // online: list of the pilots off, on (1 or 2); trails off, short, long
  bool tags = true;
  int edges = 1;  // online: an edge in the colour of the pilot around every drone
  template <class F>
  void prefs(F f) {  // one list for loading and saving
    f("keyboard_flying", keys), f("ignored_controller", ignorePad), f("mouse_speed", mouseSpeed), f("mouse_soft_sink", mouseSink),
        f("arm_by_hand", handArm),
        f("mouse_mode", mouseMode), f("updates", updates), f("borderless", fullscreen), f("screen", screen), f("vsync", vsync), f("show_fps", showFps);
    f("fps_limit", fpsLimit), f("fov_deg", fov);
    f("camera_shake", shake), f("osd_hide", osdHide), f("video_static", noise), f("picture_shape", shape),
        f("osd_text_size", osdSize), f("osd_area", osdArea), f("osd_style", osdStyle), f("osd_pointer", pointer),
        f("osd_horizon", horizon), f("osd_color", osdColor), f("course", course), f("course_before_off", lastCourse),
        f("course_arrows", arrows), f("compare_with", versus), f("ghost", ghost), f("no_countdown_after_reset", skipCount), f("imperial", imperial),
        f("osd_sticks", sticks), f("cell_warning_v", warnCell), f("medal_in_flight", medalLine);
    Look::prefs(f);
    f("volume_master", volMaster), f("volume_motors", volMotor), f("volume_wind", volWind), f("volume_effects", volFx), f("countdown_sound", countSound), f("gate_sound", gateSound);
    f("sim_speed", simSpeed), f("auto_reset_s", autoReset), f("clip_seconds", clipSec), f("video_size", filmSize), f("video_fps", filmFps), f("video_quality", filmQuality), f("video_osd", filmOsd), f("video_sound", filmSound);
    f("leaderboard", board), f("pilot_trails", trails), f("pilot_names", tags), f("pilot_outlines", edges), f("lobby_collisions", collide);
  }
  void clampAll() {
    keys = fpv::clampv(keys, 0, 3);
    auto c = [](int& v, int lo, int hi) { v = fpv::clampv(v, lo, hi); };
    c(mouseMode, 0, 2), c(mouseSpeed, 10, 500), c(updates, 0, 2), c(fpsLimit, 0, 1000), c(fov, 50, 130), c(shake, 0, 200),
        c(noise, 0, 2), c(shape, 0, 2), c(osdSize, 50, 200), c(osdStyle, 0, 3), c(pointer, 0, 7), c(horizon, 0, 2),
        c(osdColor, 0, 3), c(course, 0, 2), c(lastCourse, 0, 1), c(arrows, 0, 3), c(versus, 0, 1), c(ghost, 0, 1), c(countSound, 0, fpv::kChimeSets), c(gateSound, 0, fpv::kChimeSets), c(osdArea, 60, 100),
        c(simSpeed, 10, 100), c(autoReset, 0, 10), c(board, 0, 2), c(trails, 0, 2), c(edges, 0, 1), c(clipSec, 10, fpv::ClipRecorder::kSeconds), c(filmSize, 0, 3), c(filmQuality, 0, 2);
    filmFps = filmFps < 45 ? 30 : 60;
    gfx = fpv::clampv(gfx, 0, (int)fpv::kFrozen);
    clamp();
    for (int* v : {&volMaster, &volMotor, &volWind, &volFx}) c(*v, 0, 100);
    warnCell = fpv::clampv(warnCell, 3.0, 4.0);
  }
  bool shadow = false;
  void load(const std::string& p) {
    path = p;
    std::ifstream f(p);
    if (!f) return;
    try {
      json j = json::parse(f);
      if (j.contains("missions")) prog.load(j["missions"]);  // first, so that nothing damaged further on costs any of it
      skipVersion = j.value("skip_version", ""), lastVersion = j.value("last_version", "");
      news = j.value("version_news", news);
      host = j.value("host", "");
      port = j.value("port", 7777);
      radioMs = fpv::clampv(j.value("radio_latency_ms", 0), 0, 200);
      token = j.value("token", "");
      if (j.contains("servers")) {
        for (auto& v : j["servers"])
          if (servers.size() < 5) servers.push_back({v.value("host", ""), v.value("token", ""), v.value("port", 7777)});
      } else if (!host.empty() && !token.empty())
        remember();  // from a version that knew only one
      name = j.value("name", name);
      mode = j.value("mode", mode);
      quad = j.value("quad", quad);
      map = j.value("map", map);
      fc = j.value("controller", fc);
      if (j.contains("custom_quads"))
        for (auto& [k, v] : j["custom_quads"].items()) {
          fpv::QuadConfig c;
          c.preset = v.value("quad", "");
          fpv::buildFromJson(v, c);
          builds[k] = c;
        }
      tiltFor = j.value("camera_tilt_for_quad", tiltFor);
      paintFor = j.value("colours_for_quad", paintFor);
      tuneFor = j.value("tune_for_quad", tuneFor);
      if (j.contains("rate_profiles")) {
        profiles.clear();
        for (auto& [k, v] : j["rate_profiles"].items()) profiles[k] = fpv::ratesFromJson(v);
      }
      if (j.value("profiles_version", 1) < 2)  // older files had one profile for everything
        for (auto& [k, v] : stockProfiles()) profiles[k] = v;
      else if (j.value("profiles_version", 1) < 3 && !profiles.count("freestyle 857"))
        profiles["freestyle 857"] = stockProfiles()["freestyle 857"];
      rateFor = j.value("rates_for_quad", rateFor);
      if (j.contains("pins"))
        for (auto& [k, v] : j["pins"].items()) pins[k] = v;
      binds = j.value("bindings", json::object());
      const json o = j.value("settings", json::object());
      prefs([&](const char* k, auto& v) { v = o.value(k, v); });
      loaded(!o.contains("graphics_classic"));
      clampAll();
      rules = fpv::rulesFromJson(j.value("offline_rules", json::object()));
      if (j.contains("lap_records"))
        for (auto& [k, v] : j["lap_records"].items()) {
          fpv::TrialLap& l = laps[k];
          l.ms = v.value("ms", 0.f), l.top = v.value("top_ms", 0.f);
          l.split = v.value("splits_ms", l.split), l.speed = v.value("speeds_ms", l.speed);
          for (int q : v.value("trace_dm", std::vector<int>{})) l.trace.push_back(q * 0.1f);
          l.trace.resize(l.trace.size() / 3 * 3);
          for (int q : v.value("turn_pm", std::vector<int>{})) l.turn.push_back(q * 0.001f);
        }
      if (j.contains("courses"))
        for (auto& [k, v] : j["courses"].items())
          for (auto& g : v) {
            fpv::Gate q;
            q.c = {g.at(0), g.at(1), g.at(2)};
            q.yaw = g.at(3), q.w = g.at(4), q.h = g.at(5);
            q.lap = courses[k].empty();
            courses[k].push_back(q);
          }
    } catch (std::exception& e) { fprintf(stderr, "ignoring damaged settings file: %s\n", e.what()); }
  }
  void save() {
    json j = {{"host", host},
              {"skip_version", skipVersion},
              {"last_version", lastVersion},
              {"version_news", news},
              {"port", port},
              {"radio_latency_ms", radioMs},
              {"token", token},
              {"name", name},
              {"mode", mode},
              {"quad", quad},
              {"map", map},
              {"controller", fc},
              {"camera_tilt_for_quad", tiltFor},
              {"colours_for_quad", paintFor},
              {"tune_for_quad", tuneFor},
              {"profiles_version", 3},
              {"rates_for_quad", rateFor},
              {"pins", pins},
              {"offline_rules", fpv::rulesToJson(rules)},
              {"bindings", binds}};
    j["missions"] = prog.save();
    j["servers"] = json::array();
    for (auto& v : servers) j["servers"].push_back({{"host", v.host}, {"token", v.token}, {"port", v.port}});
    prefs([&](const char* k, auto& v) { j["settings"][k] = v; });
    for (auto& [k, l] : laps) {
      std::vector<int> tr;
      for (float v : l.trace) tr.push_back((int)std::lround(v * 10));
      j["lap_records"][k] = {{"ms", l.ms}, {"top_ms", l.top}, {"splits_ms", l.split}, {"speeds_ms", l.speed}, {"trace_dm", tr}};
      tr.clear();
      for (float v : l.turn) tr.push_back((int)std::lround(v * 1000));
      if (!tr.empty()) j["lap_records"][k]["turn_pm"] = tr;
    }
    for (auto& [k, v] : builds) j["custom_quads"][k] = fpv::buildToJson(v);
    for (auto& [k, v] : courses)
      for (auto& g : v) j["courses"][k].push_back({g.c.x, g.c.y, g.c.z, g.yaw, g.w, g.h});
    for (auto& [k, v] : profiles) j["rate_profiles"][k] = fpv::ratesToJson(v);
    if (!fpv::writePrivateFile(path, j.dump(1) + "\n")) fprintf(stderr, "cannot save %s\n", path.c_str());
  }
};
enum class Screen {
  Menu,
  Quad,
  Paint,
  Rates,
  Controls,
  Calibrate,
  Assign,
  Keys,
  Server,
  Lobby,
  Settings,
  Updates,
  Graphics,
  Light,
  Surface,
  Picture,
  View,
  Osd,
  Sound,
  Flight,
  Track,
  Missions,
  Medals,
  Contracts,
  Rewards,
  Clips,
  Replay,
  Film,
  Pause,
  Fly
};
static fpv::PadMenu gPadMenu;
// Arrows, Enter and Esc in the menus, from the keyboard or a gamepad. The arrows repeat while held.
extern "C" const char* glfwGetKeyName(int key, int scancode);  // the letter on the key of this keyboard
static bool menuKey(int k) {
  using P = fpv::PadMenu;
  switch (k) {
    case KEY_UP:
      return IsKeyPressed(k) || IsKeyPressedRepeat(k) || gPadMenu.hit(P::kUp);
    case KEY_DOWN:
      return IsKeyPressed(k) || IsKeyPressedRepeat(k) || gPadMenu.hit(P::kDown);
    case KEY_LEFT:
      return IsKeyPressed(k) || IsKeyPressedRepeat(k) || gPadMenu.hit(P::kLeft);
    case KEY_RIGHT:
      return IsKeyPressed(k) || IsKeyPressedRepeat(k) || gPadMenu.hit(P::kRight);
    case KEY_ENTER:
      return IsKeyPressed(k) || gPadMenu.hit(P::kOk);
    default:
      return IsKeyPressed(k) || gPadMenu.hit(P::kBack);
  }
}
// Defined in missions_ui.h.
static std::string upper(std::string t);
static std::vector<std::string> wrapped(std::string t, size_t per);
static void medalDot(float x, float y, float s, int medal);
static void starRow(float x, float y, float s, int n);
struct App {
  fpv::Database db;
  std::string data;
  Settings st;
  Screen scr = Screen::Menu;
  int sel = 0, bindCh = -1, wizard = -1, editField = -1;
  double bindT = 0;
  std::string edit, msg;
  bool good = false;
  fpv::PadState pad, padBase;
  fpv::Pilot pilot;
  fpv::Bindings binds;
  std::string bindKey;
  int W = 0, H = 0;
  bool quit = false;
  std::unique_ptr<fpv::NetSession> net, lounge;  // lounge: logged in and choosing a lobby
  fpv::Craft craft;
  std::unique_ptr<fpv::SitlFc> sitl;
  fpv::QuadParams prm;
  fpv::World world;
  double acc = 0;
  uint32_t tick = 1000;
  fpv::RcInput rc, rcLine[256];  // delay line for the simulated radio link
  bool resetHeld = false, chase = false;
  double rot[4] = {};
  std::map<int, std::array<double, 4>> rrot;
  double flight = 0;
  std::string fcName;
  double lastFrame = 0;
  std::map<std::string, fpv::QuadParams> presets;
  std::vector<double> lat;
  double menuFps = 0;
  std::string trustKey, trustFp;
  bool trustNew = false;
  int demo = 0, frameNo = 0;
  bool flying = false;  // a flight is running, maybe paused
  Screen from = Screen::Settings;
  fpv::Calibrator calib;
  int calStep = 0;
  fpv::Effects fx;
  RenderTexture2D rt{};
  fpv::VideoLink video;
  fpv::LeaveWatch leaving;
  int leaveCount = 0;
  fpv::RestWatch rest;
  double slowT = -3, rayT = -4, brokenT = 0, wallT = 0, fps = 0, errT = 0, beepT = 0, battT = 0, goT = -9;
  bool wasArmed = false, wasOk = true;
  int lastGate = 0, lastLaps = 0;
  std::vector<fpv::Track> tracks;  // what can be flown now
  int onTrack = 0;
  fpv::V3 lastVel, eyeHold;
  bool holding = false, askReset = false, recording = false;
  int home_ = -1;           // see chooseHome
  bool homePicked = false;  // chosen in the menu, the next reset goes there
  fpv::Trial trial;
  fpv::RoutePlanner route;
  fpv::Gate ghost;  // the checkpoint just passed, fading
  double lostT = 0, tiltT = 0;
  bool tiltDirty = false;
  uint32_t courseUid = 0;
  std::vector<fpv::Gate> draft;
  bool wantMenu = false;
  double passT = -10, toastT = 0;
  std::string toast, trialKey;
  fpv::FlownPath flownPath;
  std::string shot;
  fpv::Updater upd;
  bool updSeen = false, updFresh = false;  // offered in this session, just updated
  double updT = 0, updShown = 0;
  std::vector<double> photo;
  double demoT = 0;
  // Test: game after game by itself, FPV_SOAK="map:level:lobby or alone:seconds,..." again and again, flown like mad.
  struct Soak {
    std::vector<std::string> v;
    size_t at = 0;
    double t = 0;
    int games = 0;
  } soak;
  bool demoChase = false;

  fpv::QuadConfig cfg() {
    fpv::QuadConfig c = parts();
    if (auto it = st.paintFor.find(st.quad); it != st.paintFor.end())
      for (size_t i = 0; i < c.paint.size() && i < it->second.size(); i++)
        c.paint[i] = fpv::clampv(it->second[i], 0, fpv::kPaints - 1);
    if (auto it = st.tuneFor.find(st.quad); it != st.tuneFor.end())
      c.tune = fpv::clampv(it->second, 0, std::max((int)c.tunes.size() - 1, 0));
    return c;
  }
  fpv::QuadConfig parts() {  // the chosen quad: a stock one, or one of the pilot's own
    auto b = st.builds.find(st.quad);
    if (b == st.builds.end() || !db.quads.count(b->second.preset))
      return db.quads.count(st.quad) ? db.quads.at(st.quad) : db.quads.at("freestyle5");
    fpv::QuadConfig c = db.quads.at(b->second.preset);
    const auto& o = b->second;
    if (db.motors.count(o.motor)) c.motor = o.motor;
    if (db.props.count(o.prop)) c.prop = o.prop;
    if (db.batteries.count(o.battery)) c.battery = o.battery;
    if (db.escs.count(o.esc)) c.esc = o.esc;
    if (db.frames.count(o.frame)) c.frame = o.frame;
    c.kv = o.kv;
    c.payload = o.payload;
    c.name = st.quad;
    return c;
  }
  int tilt() { return st.tiltFor.count(st.quad) ? st.tiltFor[st.quad] : (int)std::lround(cfg().cameraTilt); }
  json setup() {
    json j = fpv::buildToJson(cfg());
    j["rates"] = fpv::ratesToJson(st.profiles[st.prof()]);
    return j;
  }
  std::string bfPath() {
    for (std::string p : {std::string(GetApplicationDirectory()) + "betaflight_sitl", std::string("build/betaflight_sitl"),
                          std::string(GetApplicationDirectory()) + "../betaflight_sitl"})
      if (fs::exists(p)) return p;
    return "";
  }
  bool mouse() const { return st.keys == 1 && !pad.present; }  // a controller always goes first
  bool spring() const { return mouse() || (st.keys == 3 && !pad.present); }  // the throttle is a key that is held or not
  bool canSteer() const { return pad.present || st.keys; }
  fpv::Bindings stockBinds() {
    if (mouse()) return fpv::mouseBindings();
    if (spring()) return fpv::spaceBindings();
    fpv::Bindings b = fpv::defaultBindings(fpv::kindOf(pad));
    if (pad.present || !st.keys)  // no key flies the quad unless the pilot asks for it
      for (int c = 0; c < (pad.present ? (int)fpv::kArm : (int)fpv::kReset); c++) b.ch[c].keyPos = b.ch[c].keyNeg = 0;
    return b;
  }
  void loadBinds() {
    std::string k = pad.present ? pad.name : st.keys == 1 ? "wasd and mouse" : st.keys == 3 ? "space and arrows" : st.keys ? "keyboard" : "no controller";
    if (k == bindKey) return;
    bindKey = k;
    binds = stockBinds();
    if (st.binds.contains(k)) binds = fpv::bindingsFromJson(st.binds[k], binds);
    if (spring() && flying) hover = fpv::hoverThrottle(net ? net->params() : prm), pilot.setMode(st.mouseMode);
  }
  // Looks for the controller in every frame, so plugging one in is enough.
  std::vector<float> asideAxes;  // where the sticks of a controller that was put aside rested
  bool padListed = false, padRadio = false;  // Windows has one; the one that flies is a radio
  std::string padSeen, padAside, bannerTop, bannerSub;  // padAside: plugged in, but the pilot chose the keyboard
  double bannerT = 0;
  bool bannerGood = true;
  void banner(const std::string& a, const std::string& b, bool ok) { bannerTop = a, bannerSub = b, bannerGood = ok, bannerT = 4; }
  void findPad() {
    padListed = fpv::lookForPads(GetTime(), scr != Screen::Fly, !padSeen.empty(), padRadio);
    pad = fpv::readPad(scr != Screen::Fly);
    const std::string raw = pad.present ? pad.name : "";
    fpv::PadState known = pad;
    known.mapped = true;  // something unknown that calls itself a joystick must not end the search for the real one
    padRadio = pad.present && fpv::kindOf(known) != fpv::PadKind::Gamepad;
    // Before it is put aside: a gamepad that does not fly still works the menus.
    gPadMenu.step(pad, scr != Screen::Fly && bindCh < 0 && wizard < 0, !net, GetFrameTime());
    // Plugging it in again says clearly enough that it should fly.
    if (!raw.empty() && padSeen.empty() && raw == st.ignorePad && scr != Screen::Fly && GetTime() > 8) st.ignorePad.clear();
    bool ignored = pad.present && st.keys && raw == st.ignorePad;
    // Whoever moves the sticks of a radio wants to fly with it. A gamepad works the menus as well, there FLY has to be pressed.
    if (!ignored || scr == Screen::Fly || asideAxes.size() != pad.axes.size())
      asideAxes = pad.axes;
    else if (padRadio)
      for (size_t i = 0; i < pad.axes.size() && ignored; i++)
        if (std::fabs(pad.axes[i] - asideAxes[i]) > 0.7f) {
          st.ignorePad.clear(), ignored = false;
          banner("CONTROLLER", "You moved the sticks, so it flies now", true);
        }
    padAside = ignored ? raw : "";
    if (ignored) pad = {};
    if (raw != padSeen) {
      if (frameNo > 30) {
        if (ignored)
          banner("CONTROLLER FOUND", "Change \"Fly with\" to use it", true);
        else if (!raw.empty())
          banner("CONTROLLER FOUND", raw.substr(0, 40), true);
        else {
          banner("CONTROLLER UNPLUGGED", st.keys ? "The keyboard flies now" : "Plug it in again to go on", false);
          if (scr == Screen::Fly && !demo && !st.keys) wantMenu = true;  // pause, nobody holds the sticks
        }
      }
      padSeen = raw;
    }
    loadBinds();
  }
  bool xbox() const { return fpv::kindOf(pad) == fpv::PadKind::Gamepad; }
  // The ways to fly. A controller that is plugged in goes first until the pilot chooses otherwise.
  std::string flyWith() const {
    static const char* const k[4] = {"controller", "WASD and mouse", "arrows and WASD", "WASD, space, arrows"};
    return k[pad.present ? 0 : st.keys];
  }
  void switchControl(int d, bool keysOnly = false) {
    static const int order[4] = {0, 1, 3, 2};
    const int at = int(std::find(order, order + 4, pad.present ? 0 : st.keys) - order);
    st.keys = order[keysOnly ? 1 + around(std::max(at, 1) - 1, at ? d : 0, 3) : around(at, d, 4)];
    if (!st.keys)
      st.ignorePad.clear();
    else if (pad.present)
      st.ignorePad = pad.name;
    msg.clear();
    findPad();
    st.save();
  }
  // ---- medals, missions and contracts: missions_ui.h ----
  fpv::Courses courses;
  fpv::Tale tale;
  fpv::Story story;
  std::map<std::string, std::string> courseName;  // "map/course"
  std::deque<fpv::News> news;                     // waiting to be shown
  std::string reverseWant;                        // course to be flown backwards, it then has the map to itself
  std::string contractWant, panelTop, panelText;
  int contractStage = 0, goal_ = -1, goalMedal = 0, loaded = -1;
  float goalMs = 0;  // the next medal on this course
  double panelT = 0, hintAt = 60;
  bool touched = false, wrecked = false, wasRace = false;
  std::vector<int> tracksOfStory;                        // checkpoints of the course that a light follows
  fpv::QuadParams heavy;                                 // the quad with a parcel
  std::deque<fpv::TrailPoint> mine;                      // the own trail
  std::map<double, std::pair<double, double>> ringTurn;  // yaw and pitch
  std::map<std::string, int> pick;                       // stage chosen for each contract
  std::set<std::string> back_;                           // courses shown the other way round
  void loadGoals();
  void learnCourses();
  std::string stockDrone(const std::string& quad) const;
  fpv::Progress::Records bests() const;
  void tell(const std::vector<fpv::News>&);
  void nextNews();
  void aimMedal();
  void lapNews();
  void watchLap(const fpv::QuadState&, const fpv::QuadParams&, const fpv::World&, double dt);
  void flyCourse(const std::string& map, const std::string& track, const std::string& drone);
  void startContract(const fpv::Contract&, int stage);
  void beginStory();
  void showStage();
  void storyHome();
  const fpv::QuadParams& flownQuad();
  void stepStory(const fpv::QuadState&, const fpv::V3& pos, const fpv::Camera&, double dt);
  void seekGold(const fpv::V3& pos);
  void drawGoals(const fpv::V3& pos, const fpv::Quat&, const fpv::QuadParams&, const fpv::Camera&, int h);
  void drawGoalText(const fpv::Camera&, double lapMs, double dt);
  void drawTask(const fpv::Camera&, float& y);
  std::string missionText(const fpv::Mission&);
  int card(int i, float y, float h);
  void missionsScreen();
  void medalsScreen();
  void contractsScreen();
  void wear(const fpv::Way&);
  const fpv::Way* worn();
  void rewardsScreen();
  void drawBanner(double dt) {
    nextNews();
    if (bannerT <= 0) return;
    bannerT -= dt;
    const float s = u(), k = (float)fpv::clampv(std::min(bannerT / 0.4, (4 - bannerT) / 0.25), 0.0, 1.0);
    const float w = s * 4 + std::max(fpv::textWidth(bannerTop, s), fpv::textWidth(bannerSub, s * 0.8f)), x = W - (w + s * 2) * k;
    const float top = scr == Screen::Fly ? s * 9 : s * 2;  // in flight below the lap times
    fpv::drawRect(x, top, w, s * 4.4f, {22, 29, 35}, 0.9f);
    fpv::drawRect(x, top, s * 0.4f, s * 4.4f, bannerGood ? fpv::Color3{110, 210, 120} : fpv::Color3{255, 130, 70});
    fpv::drawText(x + s * 2, top + s * 0.9f, s, bannerTop, {245, 248, 250}, false);
    fpv::drawText(x + s * 2, top + s * 2.6f, s * 0.8f, bannerSub, {170, 205, 222}, false);
  }
  int screens = 0;
  // Goggles with an HDMI input are one more monitor for the computer. The picture goes there by itself when they are plugged in.
  std::string screenName(int k) const {
    if (k < 1) return "the one with the window";
    if (k > screens) return "screen " + std::to_string(k) + ", not connected";
    const int hz = GetMonitorRefreshRate(k - 1);
    return std::to_string(k) + ": " + std::to_string(GetMonitorWidth(k - 1)) + " x " + std::to_string(GetMonitorHeight(k - 1)) +
           (hz > 0 ? ", " + std::to_string(hz) + " Hz" : "") + "  " + GetMonitorName(k - 1);
  }
  Screen home() { return flying ? Screen::Pause : Screen::Menu; }
  void applyWindow() {
    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) != st.fullscreen) {
      ToggleBorderlessWindowed();
      // raylib keeps it above all other windows, so that Alt+Tab seems to do nothing
      if (IsWindowState(FLAG_WINDOW_TOPMOST)) ClearWindowState(FLAG_WINDOW_TOPMOST);
      if (!st.fullscreen && !kWeb) {  // a window that is whole on the screen, with its title bar
        const int m = GetCurrentMonitor(), mw = GetMonitorWidth(m), mh = GetMonitorHeight(m);
        const int w = std::min(1280, mw * 8 / 10), h = std::min(720, mh * 8 / 10);
        const Vector2 at = GetMonitorPosition(m);
        SetWindowSize(w, h);
        SetWindowPosition((int)at.x + (mw - w) / 2, (int)at.y + (mh - h) / 2);
      }
    }
    const int had = std::exchange(screens, kWeb ? 1 : GetMonitorCount());
    const int here = GetCurrentMonitor(), m = st.screen > 0 && st.screen <= screens ? st.screen - 1 : here;
    if (st.fullscreen && !kWeb && (m != here || (had && had != screens))) {  // chosen, plugged in or pulled out
      const Vector2 at = GetMonitorPosition(m);
      SetWindowPosition((int)at.x, (int)at.y);
      SetWindowSize(GetMonitorWidth(m), GetMonitorHeight(m));
    }
    if (IsWindowState(FLAG_VSYNC_HINT) != st.vsync)
      st.vsync ? SetWindowState(FLAG_VSYNC_HINT) : ClearWindowState(FLAG_VSYNC_HINT);
    SetTargetFPS(st.fpsLimit);
  }
  bool gfxWant = false;  // changed in the menu and not applied yet
  int pixels = 100;      // percent of the resolution
  void videoLater() { applyWindow(), gfxWant = true; }
  void applyVideo(bool later = false) {  // later: the start screen goes on while the programs of the graphics card are made
    applyWindow();
    gfxWant = false, pixels = st.resolution();
    fpv::RenderOptions o;
    o.range = st.range / 100.0;
    o.shadows = st.shadows;
    o.detail = st.detail;
    o.textures = st.textures;
    o.game = st.game;
    fpv::setRenderOptions(o);
    if (st.enhanced() && !later)
      if (const char* why = fpv::hdStart()) {
        say(std::string("Only the low graphics level works here: ") + std::string(why).substr(0, 60), true);
        st.level(fpv::kLow);
        o.range = st.range / 100.0;
        fpv::setRenderOptions(o);
      }
    fpv::HdOptions h = st.hd;
    h.range = o.range;
    fpv::hdSet(h, st.enhanced());
  }
  // For the log: what a stutter, a lost link or a missing controller looked like. Costs nothing between the lines.
  struct {
    double t = 0, worst = 0;
    int n = 0;
    std::string pad;
    uint64_t jumps = 0;
    double stuck = 5;
    bool gpu = false, told = false;
    int card = 0;  // pictures of this flight
  } lg;
  void logWork() {
    if (kWeb) return;
    if (!lg.gpu)
      lg.gpu = true, fpv::logLine("graphics card: " + fpv::hdGpu() + ", window " + std::to_string(W) + "x" + std::to_string(H));
    if (!lg.told && landT > 1) {
      lg.told = true;
      if (fpv::crashedBefore()) say("The game crashed last time. Settings, \"Report a problem\" makes the file to send.");
    }
    const std::string p = pad.present ? pad.name : padAside.empty() ? "none" : padAside + " (not used)";
    if (p != lg.pad) lg.pad = p, fpv::logLine("controller: " + p + ", fly with " + flyWith() + "; all: " + fpv::padList());
    if (padListed && !pad.present && padAside.empty() && GetTime() > lg.stuck)
      lg.stuck = GetTime() + 30, fpv::logLine("Windows lists a controller that cannot be opened; open: " + fpv::padList());
    if (scr == Screen::Menu) lg.card = 0;
    if (scr == Screen::Fly && ++lg.card == 20)  // the drone still stands there
      fpv::logLine("graphics card holds " + fpv::hdMemory() + ", program " + std::to_string(fpv::memoryMB()) + " MB");
    const double dt = GetFrameTime();
    lg.t += dt, lg.worst = std::max(lg.worst, dt), lg.n++;
    const bool link = net && net->stats.jumps != lg.jumps;
    if (lg.t < (net ? 10 : 30) && !(link && lg.t > 1)) return;
    std::string s = TextFormat("%.0f fps, slowest picture %.0f ms", lg.n / lg.t, lg.worst * 1000);
    if (net) {
      const auto& k = net->stats;
      s += TextFormat(", ping %.0f ms, jitter %.0f, loss %.0f%% down %.0f%% up, sent back by the server %llu times, hit %llu times", k.rttMs,
                      k.jitterMs, k.downLoss, k.upLoss, (unsigned long long)k.jumps, (unsigned long long)k.bumps);
      lg.jumps = k.jumps;
    }
    fpv::logLine(s + ", memory " + std::to_string(fpv::memoryMB()) + " MB" + (fpv::hdFree() ? ", free on the card " + std::to_string(fpv::hdFree()) + " MB" : ""));
    lg.t = lg.worst = 0, lg.n = 0;
  }
  void autoGfx(double dt) {  // too slow for this computer: one level down
    if (gfxWant || wait.id || (scr == Screen::Menu && !fpv::hdPainted(world))) return;  // nothing is traced behind the menu, so nothing can be said about it
    if (const char* why = st.enhanced() && st.hd.traced() ? fpv::hdTraceProblem() : nullptr) {
      say(std::string("No ray tracing on this computer: ") + std::string(why).substr(0, 60), true);
      return noRays();
    }
    // Rays far too heavy for the card: nobody can fly like that, so do not wait for the pilot to find the setting.
    if (!demo && photo.empty() && st.enhanced() && st.hd.traced()) {
      rayT = fps < 12 ? rayT + std::min(dt, 0.5) : std::min(rayT, 0.0);
      if (rayT > 3) {
        say("Ray tracing is too slow for this graphics card. Graphics set to ultra.", true);
        return noRays();
      }
    }
    if (demo || (st.enhanced() && !st.gfxAuto) || (!st.enhanced() && st.relief <= 50)) return;
    slowT = fps < 40 ? slowT + std::min(dt, 0.5) : std::min(slowT, 0.0);
    if (slowT <= 4) return;
    slowT = -4;            // let the change settle
    if (!st.enhanced()) {  // already the lowest level: draw fewer pixels
      st.relief = st.relief > 80 ? 80 : st.relief > 65 ? 65 : 50;
      pixels = st.resolution();
      st.save();
      say("Picture drawn at " + std::to_string(st.resolution()) + "% resolution for smooth flying.", true);
      return;
    }
    st.level(st.lower(fps < 15));
    applyVideo();
    st.save();
    say(std::string("Graphics set to ") + kGfx[st.gfx] + " for smooth flying. Settings, Graphics changes it back.", true);
  }
  void noRays() {
    rayT = -4;
    if (st.gfx == fpv::kExtremePlus)
      st.level(fpv::kExtreme);
    else
      st.hd.rayShadows = st.hd.rayLight = false, st.hd.rayMirrors = 0;
    applyVideo(), st.save();
  }
  void applySound() {
    fpv::gSynth.master = st.volMaster / 100.f;
    fpv::gSynth.motor = st.volMotor / 100.f;
    fpv::gSynth.wind = st.volWind / 100.f;
    fpv::gSynth.effects = st.volFx / 100.f;
  }
  void quiet() {
    for (auto& w : fpv::gSynth.w) w = 0;
    fpv::gSynth.speed = 0;
  }
  void saveBinds() {
    st.binds[bindKey] = fpv::bindingsToJson(binds);
    st.save();
  }
  void say(const std::string& m, bool ok = false) {
    if (!kWeb && m != msg) fpv::logLine("message: " + m);
    msg = m;
    good = ok;
  }
  void respawn() {
    uint32_t sd = 7;
    bool saw = craft.fc.sawDisarm;
    craft = {};
    craft.seed = sd;
    craft.fc.sawDisarm = saw;
    craft.fc.rates = st.profiles[st.prof()];
    fpv::resetQuad(craft.s, prm, world, 0, home_);
    if (story.on()) storyHome();
    trial.restart();
    lastLaps = lastGate = 0;
    flight = 0;
    brokenT = 0;
    holding = false;
  }
  const std::string& mapId() { return net ? net->mapId : st.map; }
  std::string bestKey() { return lapKey(onTrack < (int)tracks.size() ? tracks[onTrack].id : "own"); }
  void note(const std::string& t) { toast = t, toastT = 3; }
  const fpv::World& map() { return net ? net->world : world; }
  bool many() const { return st.course == 0 && tracks.size() > 0; }  // the portals of the map are open
  std::string lapKey(const std::string& track) { return mapId() + "/" + track + "/" + st.quad; }
  void setCourse() {  // the checkpoints that count now
    tracks.clear();
    if (st.course == 0 && !story.on()) tracks = map().tracks;  // a contract has the map to itself
    if (st.course == 1 && !story.on() && st.courses.count(mapId())) tracks.push_back({"own", "", st.courses[mapId()]});
    recording = false;
    home_ = goal_ = -1, homePicked = false;
    draft.clear();
    const auto& pr = net ? net->params() : prm;
    std::vector<std::vector<fpv::Gate>> g;
    for (auto& t : tracks) g.push_back(t.gates);
    tracksOfStory.clear();
    if (story.on())
      for (auto& c : story.contract().stages)
        for (auto& t : world.tracks)
          if (c.type == fpv::Stage::Chase && t.id == c.course) g = {t.gates}, tracksOfStory = {(int)t.gates.size()};
    if (!g.empty())
      route.start(map(), g, pr.frame.ducted ? 0.6 : 0.9);
    else
      route.cancel();
    useTrack(0);
  }
  void useTrack(int k) {
    onTrack = k;
    trialKey = bestKey();
    trial.set(k < (int)tracks.size() ? tracks[k].gates : std::vector<fpv::Gate>{},
              st.laps.count(trialKey) ? st.laps[trialKey] : fpv::TrialLap{});
    trial.vsLast = st.versus == 1;
    route.use(k);
    leaving.reset();
    aimMedal();
  }
  // Where a reset leads: the platform of the track being flown, or the one of the map (-1).
  void chooseHome(int k) { home_ = st.course == 0 && k >= 0 && k < (int)tracks.size() && tracks[k].pad ? k : -1; }
  void watchHome(fpv::V3 pos, bool flies) {  // after flying away somewhere else, a reset leads to the map's again
    if (trial.racing()) chooseHome(onTrack), homePicked = false;
    if (home_ >= 0 && !homePicked && !trial.racing() && flies && fpv::len(pos - tracks[home_].start) > 45) home_ = goal_;
  }
  // One step of the flight for the timer. In free flight every start portal is open, and the one flown through decides.
  void timeIt(fpv::V3 a, fpv::V3 b, double speed, int64_t at, bool records, const fpv::Quat& q) {
    if (!trial.racing() && !recording)
      for (int k = 0; k < (int)tracks.size(); k++)
        if (k != onTrack && fpv::passes(tracks[k].gates[0], a, b)) {
          useTrack(k);
          break;
        }
    trial.step(a, b, speed, at, records, q);
    record(a, b);
  }
  void toggleTrack() {  // off: no gates, no arrows, no timer, and nothing can start by accident
    if (st.course != 2)
      st.lastCourse = st.course, st.course = 2;
    else
      st.course = st.lastCourse == 1 && st.courses.count(mapId()) ? 1 : 0;
    setCourse();
    st.save();
    note(st.course == 2 ? "TRACKS OFF. FREE FLIGHT" : "TRACKS ON. A WHITE DOT MARKS EVERY START");
  }
  // The checkpoint key records a course: first press is the start line, flying through it again closes the loop.
  void mark(fpv::V3 pos, fpv::V3 vel, fpv::Quat q, bool whoop) {
    if (!recording) {
      recording = true;
      draft.clear();
    }
    fpv::V3 f = std::hypot(vel.x, vel.y) > 1.5 ? vel : q.rot({1, 0, 0});
    fpv::Gate g;
    g.c = pos;
    g.yaw = std::atan2(f.y, f.x);
    g.w = g.h = whoop ? 2.0 : 5.0;
    g.lap = draft.empty();
    draft.push_back(g);
    note(draft.size() == 1 ? "START LINE SET. ADD CHECKPOINTS, THEN FLY THROUGH THE START AGAIN"
                           : "CHECKPOINT " + std::to_string(draft.size()));
    chime(fpv::Chime::Gate, (int)draft.size() - 1);
  }
  void record(fpv::V3 a, fpv::V3 b) {
    if (!recording || draft.size() < 2) return;
    fpv::LapState l;
    fpv::updateLap(draft, l, a, b, 1);
    if (!l.next) return;
    st.courses[mapId()] = draft;
    st.course = 1;
    st.laps.erase(bestKey());
    st.save();
    setCourse();
    trial.step(a, b, 0, net ? net->tick() : tick);
    note("COURSE SAVED. LAPS ARE RUNNING");
    chime(fpv::Chime::Lap);
  }
  void chime(fpv::Chime c, int step = 0, float strength = 1) {
    const bool count = c == fpv::Chime::Count || c == fpv::Chime::Go;
    fpv::gSynth.chime(count ? st.countSound : st.gateSound, c, step, strength);
  }
  void startFc() {
    sitl.reset();
    fcName = "built-in controller";
    std::string b = bfPath();
    if (st.fc != "builtin" && !b.empty()) try {
        sitl = std::make_unique<fpv::SitlFc>(b, data + "/betaflight_base.cli", prm.config.cli, st.profiles[st.prof()]);
        fcName = "Betaflight SITL";
      } catch (std::exception& x) { say(x.what()); }
  }
  void startLocal() {
    auto e = fpv::validate(db, cfg());
    if (!e.empty()) return say(e[0]);
    prm = fpv::buildQuad(db, cfg());
    loadMap();
    startFc();
    net.reset();
    if (fpv::Track r; !reverseWant.empty() && fpv::turnRound(world, st.map, reverseWant, r)) world.tracks = {r}, worldCut = true;
    reverseWant.clear();
    beginStory();
    enterFly();
    respawn();
  }
  void enterFly() {
    scr = Screen::Fly;
    if (!fpv::hdPainted(map())) beginLoad();
    fpv::hdSoft(false);
    leave(coming), leave(ahead), turned = 0;
    flying = true;
    flown = nullptr;
    flownBuild = setup().dump();
    setCourse();
    fx.clear();
    holding = false;
    lastLaps = lastGate = 0;
    brokenT = wallT = 0;
    pilot = {};
    acc = 0;
    flight = 0;
    msg.clear();
    rrot.clear();
    if (spring()) hover = fpv::hoverThrottle(net ? net->params() : prm), pilot.setMode(st.mouseMode);
    mouseSkip = 2;
  }
  double hover = 0.2;
  int lastCount = 0;
  int mouseSkip = 0;  // taking the mouse over reports a jump that nobody made
  bool mouseHeld = false, wasLocked = false;
  void holdMouse(bool on) {
    if (on == mouseHeld) return;
    mouseHeld = on, wasLocked = false;
    on ? DisableCursor() : EnableCursor();
    mouseSkip = 2;
  }
  void startOnline(bool quick) {
    if (kWeb || st.host.empty() || st.token.empty()) {
      if (!kWeb) go(Screen::Server), sel = 0;
      return say(kWeb ? "The browser version flies offline only. Install the game to fly online."
                      : "Enter the server address and your access token first.");
    }
    if (st.token.size() != 43)  // a wrong one counts as a failed try on the server, so do not even send it
      return say(TextFormat("This token has %d characters, a whole one has 43. Paste it again.", (int)st.token.size()));
    // As people paste it: with spaces, https:// or the port behind it.
    fpv::splitAddress(st.host, st.port);
    if (!kWeb) fpv::logHide(st.host), fpv::logHide(st.token), fpv::logHide(st.name);
    if (!st.port) st.port = 7777;
    try {
      auto e = fpv::validate(db, cfg());
      if (!e.empty()) return say(e[0]);
      auto n = std::make_unique<fpv::NetSession>(db, data);
      std::string key = st.host + ":" + std::to_string(st.port), seen;
      try {
        n->connect(st.host, st.port, st.token, st.pins.count(key) ? st.pins[key] : "", seen);
      } catch (fpv::UnknownServer&) {
        if (!trustNew && !(trustKey == key && trustFp == seen)) {
          trustKey = key;
          trustFp = seen;
          return say("New server. Compare its fingerprint with the output of fpv_server --fingerprint: " + seen +
                     ". If it matches, connect once more to trust it. Your token was not sent.");
        }
        st.pins[key] = seen;
        st.save();
        n = std::make_unique<fpv::NetSession>(db, data);
        n->connect(st.host, st.port, st.token, seen, seen);
      }

      st.remember(), st.save();
      newHost.clear(), newToken.clear();
      bool cr = n->info["modes"]["client_render"], hr = n->info["modes"]["host_render"], host = st.mode == "host";
      if (st.mode == "auto") {
        auto p = n->probe();
        host = !cr || (hr && menuFps > 0 && menuFps < 30 && p.rttMs < 40 && p.mbps > 6);
        printf("auto mode: rtt %.1f ms, %.0f Mbit/s, local rendering %.0f fps -> %s\n", p.rttMs, p.mbps, menuFps,
               host ? "HOST_RENDER" : "CLIENT_RENDER");
      }
      if (host) {
        if (!hr) return say("This server does not offer host rendering.");
        n.reset();
        OpenURL(("https://" + key + "/").c_str());
        return say("Opened the browser client. Check that the certificate fingerprint starts with " + seen.substr(0, 16) + ".",
                   true);
      }
      if (quick) return enterLobby(std::move(n), json::object());
      go(Screen::Lobby);
      lounge = std::move(n);
      fpv::logLine("logged in to the server");
      loungeT = kLobbyNews, lobbyAsked = -10, cardId = 0;
    } catch (std::exception& e) {
      if (scr == Screen::Menu) go(Screen::Server);
      if (strstr(e.what(), "does not know this token") && newHost.empty())  // only the new token is missing
        newHost = st.host + (st.port == 7777 ? "" : ":" + std::to_string(st.port));
      say(e.what());
    }
  }
  static constexpr double kLobbyNews = 10;  // seconds between two looks at the open lobbies
  double loungeT = 0, lobbyAsked = -10;
  int cardId = 0;  // the lobby whose card is chosen, wherever the next list has it
  void enterLobby(std::unique_ptr<fpv::NetSession> n, const json& which) {
    json q = setup();
    q.update(which);
    if (!kWeb) fpv::logLine("joining a lobby: " + which.dump());
    n->join(st.name, q, worldCut ? nullptr : &world);
    net = std::move(n);
    flownPath = {};
    sitl.reset();
    trails.clear();
    lobbyId = net->lobby.id;
    enterFly();
  }
  int lobbyId = 0;
  std::map<int, std::deque<fpv::TrailPoint>> trails;  // by player, 0 is our own
  static fpv::Color3 pilotColour(int slot) { return fpv::kPaint[fpv::kPilotPaint[slot % fpv::kLobbySize]].c; }
  static const std::map<std::string, std::string>& mapNames() {
    static const std::map<std::string, std::string> m{
        {"open", "Lighthouse Island"}, {"open2", "Lighthouse Island 2"}, {"park", "Castle Ruins"},
        {"park2", "Castle Ruins 2"},   {"race", "Alpine Valley"},        {"race2", "Alpine Valley 2"},
        {"site", "Construction Site"}, {"site2", "Construction Site 2"}, {"town", "Old Town"},
        {"town2", "Old Town 2"},       {"bando", "Abandoned Factory"},
        {"neon", "Neon District"}};
    return m;
  }
  static std::string mapName(const std::string& id) { return mapNames().count(id) ? mapNames().at(id) : id; }
  std::map<std::string, Texture2D> previews;  // pictures of the maps, loaded when they are first shown
  int cardLine = 0;                           // first line of cards on the screen
  void preview(const std::string& id, float x, float y, float w, float h, unsigned char light = 255) {
    fpv::drawRect(x, y, w, h, {34, 46, 55});
    if (!mapNames().count(id)) return fpv::drawText(x + u(), y + h / 2 - u() / 2, u(), id.substr(0, 14), {120, 130, 138}, false);
    if (!previews.count(id)) {
      Texture2D t = LoadTexture((data + "/previews/" + id + ".png").c_str());
      if (t.id) GenTextureMipmaps(&t), SetTextureFilter(t, TEXTURE_FILTER_TRILINEAR);
      previews[id] = t;
    }
    const Texture2D& t = previews[id];
    if (!t.id) return;
    const float k = std::min(t.width / w, t.height / h);  // fills the frame, the rest is cut off
    DrawTexturePro(t, {(t.width - w * k) / 2, (t.height - h * k) / 2, w * k, h * k}, {x, y, w, h}, {0, 0}, 0,
                   {light, light, light, 255});
  }
  bool renewButton(int i, const fpv::NetSession& n) {
    using News = fpv::NetSession::News;
    const float s = u(), a = s * 3, x = W - s * 3 - a, y = s * 3, cx = x + a / 2, cy = y + a / 2;
    const Vector2 m = GetMousePosition(), d = GetMouseDelta();
    const bool over = m.x >= x && m.x < x + a && m.y >= y && m.y < y + a, asks = n.news == News::Asking || n.news == News::None;
    if (over && frameNo > 5 && (d.x || d.y)) sel = i;
    const bool cur = sel == i;
    fpv::drawRect(x, y, a, a, cur ? fpv::Color3{62, 80, 92} : fpv::Color3{34, 46, 55});
    // Two thirds of a ring and an arrow head at its end; it turns while the server is asked.
    const float turn = asks ? std::fmod((float)GetTime() * 360, 360.f) : 0, r1 = a * 0.30f, r0 = a * 0.21f, end = turn - 50;
    const Color c = cur ? Color{255, 196, 128, 255} : Color{214, 226, 232, 255};
    DrawRing({cx, cy}, r0, r1, turn - 340, end, 32, c);
    const float e = end * DEG2RAD, mid = (r0 + r1) / 2, h = a * 0.15f;
    const Vector2 o{cx + mid * std::cos(e), cy + mid * std::sin(e)}, out{std::cos(e) * h, std::sin(e) * h}, go{-std::sin(e) * h * 1.5f, std::cos(e) * h * 1.5f};
    DrawTriangle({o.x + go.x, o.y + go.y}, {o.x + out.x, o.y + out.y}, {o.x - out.x, o.y - out.y}, c);
    const std::string age = std::to_string((fpv::nowUs() - n.newsUs) / 1000000) + " s ago";
    const std::string t = asks ? "Refreshing..." : n.news == News::Failed ? "No answer " + age : "Updated " + age;
    fpv::drawText(x - s - fpv::textWidth(t, s * 0.8f), cy - s * 0.4f, s * 0.8f, t,
                  n.news == News::Failed ? fpv::Color3{255, 150, 120} : fpv::Color3{150, 176, 190}, false);
    return cur && (menuKey(KEY_ENTER) || (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)));
  }
  bool lobbyCard(int i, const fpv::LobbyInfo& l, float x, float y, float w, float h) {
    const float s = u(), pic = h - s * 6.4f, in = s * 0.9f;
    const bool here = net && net->lobby.id == l.id, full = l.players >= l.max, open = !here && !full;
    const Vector2 m = GetMousePosition(), d = GetMouseDelta();
    const bool over = m.x >= x && m.x < x + w && m.y >= y && m.y < y + h;
    if (over && frameNo > 5 && (d.x || d.y)) sel = i;
    const bool cur = sel == i;
    if (cur) fpv::drawRect(x - s * 0.25f, y - s * 0.25f, w + s * 0.5f, h + s * 0.5f, {224, 123, 40});
    fpv::drawRect(x, y, w, h, cur ? fpv::Color3{44, 58, 68} : fpv::Color3{32, 43, 51});
    preview(l.map, x, y, w, pic, full && !here ? 110 : 255);
    auto cut = [&](std::string t, float size, float room) {
      while (t.size() > 3 && fpv::textWidth(t, size) > room) t = t.substr(0, t.size() - 3) + "..";
      return t;
    };
    auto badge = [&](const std::string& t, float right, fpv::Color3 c, float down = 0) {
      const float bw = fpv::textWidth(t, s * 0.8f) + s * 0.8f;
      fpv::drawRect(right - bw, y + down + s * 0.4f, bw, s * 1.5f, {16, 23, 28}, 0.8f);
      fpv::drawText(right - bw + s * 0.4f, y + down + s * 0.75f, s * 0.8f, t, c, false);
    };
    badge(std::to_string(l.players) + "/" + std::to_string(l.max), x + w - s * 0.4f,
          full ? fpv::Color3{255, 130, 110} : fpv::Color3{240, 244, 246});
    if (here || full) {
      const std::string t = here ? "YOU ARE HERE" : "FULL";
      badge(t, x + s * 1.2f + fpv::textWidth(t, s * 0.8f), here ? fpv::Color3{150, 225, 150} : fpv::Color3{255, 130, 110});
    }
    if (l.tracks) badge(TextFormat("%d tracks", l.tracks), x + w - s * 0.4f, {160, 205, 225}, pic - s * 2.3f);
    float ty = y + pic + s * 0.8f;
    fpv::drawText(x + in, ty, s, cut(l.name, s, w - 2 * in), {255, 255, 255}, false);
    fpv::drawText(x + in, ty += s * 1.6f, s * 0.8f, cut(mapName(l.map), s * 0.8f, w - 2 * in), {160, 205, 225}, false);
    if (!l.tells) return cur && open && chosen(over);
    fpv::drawText(x + in, ty += s * 1.35f, s * 0.8f,
                  cut(std::string("Collisions ") + onoff(l.collisions) + (l.damage ? "" : ", no damage"), s * 0.8f, w - 2 * in),
                  l.collisions ? fpv::Color3{255, 190, 120} : fpv::Color3{160, 172, 180}, false);
    fpv::drawText(x + in, ty += s * 1.35f, s * 0.8f,
                  cut(l.by.empty() ? "Always open" : "Opened by " + l.by, s * 0.8f, w - 2 * in), {120, 130, 138}, false);
    return cur && open && chosen(over);
  }
  bool chosen(bool over) { return menuKey(KEY_ENTER) || (over && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)); }
  void lobbyScreen() {
    const float s = u();
    fpv::NetSession* n = net ? net.get() : lounge.get();
    if (!n) return back();
    if (!n->alive()) {
      lounge.reset();
      go(Screen::Server);
      return say("Connection to the server was lost.");
    }
    n->pollLobbies();
    if (((loungeT += GetFrameTime()) > kLobbyNews || IsKeyPressed(KEY_F5)) && GetTime() - lobbyAsked > 1)
      loungeT = 0, lobbyAsked = GetTime(), n->refreshLobbies();
    title("LOBBIES");
    fpv::drawText(s * 24, s * 3.5f, s, net ? "you are in: " + net->lobby.name : st.host, {160, 205, 225}, false);
    // On the left what to do, on the right a card for every open lobby.
    const float left = s * 30, d = s * 2.3f;
    float y = s * 8;
    int i = 0;
    json want;  // set once a lobby was chosen
    const float keepW = rowW, keepV = rowValue;
    rowW = 30, rowValue = 17;
    bool toGame = false;
    if (net)
      toGame = row(i++, y, "Back to flying", "", false) == 2;
    else if (row(i++, y, "Quick join", "", false) == 2)
      want = json::object();
    y += d * 1.35f;
    fpv::drawText(s * 4, y, s * 0.9f, "YOUR OWN LOBBY", {224, 123, 40}, false);
    y += s * 1.8f;
    preview(st.map, s * 3.4f, y, left, s * 9);
    y += s * 10.2f;
    rowValue = 6;
    if (int k = row(i++, y, "Map", mapName(st.map), true)) st.map = other(mapNames(), st.map, k);
    rowValue = 17;
    if (row(i++, y += d, "Drones collide", onoff(st.collide), true)) st.collide = !st.collide, st.save();
    if (row(i++, y += d, n->moreLobbies ? "Start this lobby" : "No room for another", "", false, n->moreLobbies) == 2)
      want = {{"create", {{"name", ""}, {"map", st.map}, {"collisions", st.collide}}}};
    json change;
    if (net && net->mayChangeMap()) {
      if (net->lobby.tells && net->lobby.collisions != st.collide &&
          row(i++, y += d, st.collide ? "Collisions on where I am" : "Collisions off where I am", "", false) == 2)
        change = {{"type", "collisions"}, {"on", st.collide}};
      if (net->mapId != st.map && row(i++, y += d, "Take my lobby to this map", "", false) == 2)
        change = {{"type", "map"}, {"map", st.map}};
    }
    y = std::max(y + d * 1.35f, s * (net ? 35.7f : 33.4f));
    const bool other = !net && row(i++, y, "Server and name", "", false) == 2;
    const bool leave = row(i++, y += net ? 0 : d, "Back", "", false) == 2;
    rowW = keepW, rowValue = keepV;
    const int renew = i++;  // the round arrow, top right
    if (renewButton(renew, *n)) loungeT = kLobbyNews;
    if (toGame) return void(scr = Screen::Fly);
    if (other) return go(Screen::Server);
    if (leave) return back();
    if (!change.is_null()) {
      net->sendControl(change);
      scr = Screen::Fly;
      return;
    }
    const float x0 = s * 37, gap = s * 1.2f, wide = W - x0 - s * 3;
    const int total = (int)n->lobbies.size(), cols = std::max(1, int((wide + gap) / (s * 18 + gap)));
    const float cw = std::min((wide - gap * (cols - 1)) / cols, s * 24), top = s * 10.2f, high = H - s * 3.5f - top,
                ch = std::min(cw * 0.45f, std::max((high - gap) / 2 - s * 6.4f, s * 6)) + s * 6.4f;
    const int fits = std::max(1, int((high + gap) / (ch + gap) + 0.01f)), lines = (total + cols - 1) / cols;
    if (cardId && sel >= i)
      for (int k = 0; k < total; k++)
        if (n->lobbies[k].id == cardId) sel = i + k;
    if (sel >= i + total) sel = std::max(0, total ? i + total - 1 : i - 1);
    const int at = sel >= i ? (sel - i) / cols : 0;
    if (sel >= i) cardLine = fpv::clampv(cardLine, at - fits + 1, at);
    cardLine -= (int)GetMouseWheelMove();
    cardLine = fpv::clampv(cardLine, 0, std::max(0, lines - fits));
    fpv::drawText(x0, s * 8, s * 0.9f, total == 1 ? "1 OPEN LOBBY" : TextFormat("%d OPEN LOBBIES", total), {224, 123, 40}, false);
    if (lines > fits)
      fpv::drawText(x0 + s * 17, s * 8, s * 0.8f, TextFormat("rows %d to %d of %d", cardLine + 1, cardLine + fits, lines),
                    {120, 130, 138}, false);
    for (int k = cardLine * cols; k < std::min(total, (cardLine + fits) * cols); k++)
      if (lobbyCard(i + k, n->lobbies[k], x0 + (k % cols) * (cw + gap), top + (k / cols - cardLine) * (ch + gap), cw, ch))
        want = {{"lobby", n->lobbies[k].id}};
    if (sel >= i && total) {
      int c = std::min(sel - i, total - 1);
      if (menuKey(KEY_ESCAPE)) return back();
      if (menuKey(KEY_DOWN)) c = c + cols < total ? c + cols : c / cols < lines - 1 ? total - 1 : c;
      const bool top_ = c < cols && menuKey(KEY_UP);
      if (menuKey(KEY_UP)) c = c >= cols ? c - cols : c;
      const bool out = menuKey(KEY_LEFT);
      if (menuKey(KEY_RIGHT)) c = std::min(c + 1, total - 1);
      sel = top_ ? renew : out && c % cols == 0 ? 0 : i + c - (out ? 1 : 0);
    } else {
      const bool choice = sel == 1 || sel == 2;  // left and right turn these
      if (total && !choice && menuKey(KEY_RIGHT))
        sel = i + cardLine * cols;
      else
        nav(i + total);
    }
    cardId = sel >= i && sel < i + total ? n->lobbies[sel - i].id : 0;
    footer(sel == renew ? "Looks for lobbies again. F5 does the same."
           : n->news == fpv::NetSession::News::Failed ? "The server did not answer. This is the list from before."
           : sel >= i              ? "Enter joins. Left leads back to your own lobby." : "Right leads to the open lobbies.");
    if (want.is_null()) return;
    if (!canSteer()) return say(kNoPad);
    if (net) {
      json q = want;
      q["type"] = "lobby";
      net->sendControl(q);
      pilot.restart();
      scr = Screen::Fly;
      return;
    }
    try {
      enterLobby(std::move(lounge), want);
    } catch (std::exception& e) {  // for example full by now; the login ended with it
      const std::string why = e.what();
      lounge.reset();
      startOnline(false);
      say(why);
    }
  }
  // Where everybody flew in the last seconds, their names, and who has the best lap.
  void remember(const fpv::V3& pos, const std::vector<fpv::RemoteQuad>& rem) {
    if (net->lobby.id != lobbyId) {
      lobbyId = net->lobby.id;
      trails.clear(), fx.clear(), rrot.clear();
      trial.restart();
      note(net->lobby.name);
    }
    const float now = (float)wallT, life = st.trails == 2 ? 6.f : 2.5f;
    auto add = [&](int id, const fpv::V3& p) {
      auto& v = trails[id];
      if (!v.empty() && fpv::len(v.back().p - p) > 12) v.clear();  // a new quad at the start
      if (v.size() < 2 || now - v[v.size() - 2].t > 0.05f)
        v.push_back({p, now});
      else
        v.back() = {p, now};  // the newest point follows the quad
    };
    if (st.trails) {
      add(0, pos);
      for (auto& r : rem) add(r.id, r.pos);
    }
    for (auto it = trails.begin(); it != trails.end();) {
      auto& v = it->second;
      while (!v.empty() && (now - v.front().t > life || !st.trails)) v.pop_front();
      it = v.empty() ? trails.erase(it) : std::next(it);
    }
  }
  void drawTrails(const std::vector<fpv::RemoteQuad>& rem) {
    const float life = st.trails == 2 ? 6.f : 2.5f;
    for (auto& [id, v] : trails) {
      int c = net->colour();
      for (auto& r : rem)
        if (r.id == id) c = r.colour;
      fpv::drawTrail(v, (float)wallT, life, 0.035, pilotColour(c));
    }
  }
  void drawTags(const fpv::Camera& cam, const std::vector<fpv::RemoteQuad>& rem) {
    if (!st.tags) return;
    for (auto& r : rem) {
      float x, y;
      const double away = fpv::len(r.pos - cam.pos);
      if (away > 250 || !fpv::toScreen(cam, r.pos + fpv::V3{0, 0, 0.25}, W, H, x, y)) continue;
      fpv::hdLens(x, y, W, H);
      const float z = u() * (away < 25 ? 0.8f : 0.65f);
      fpv::drawText(x - fpv::textWidth(r.name, z) / 2, y - z * 2.2f, z, r.name, pilotColour(r.colour));
    }
  }
  void drawPortalName(const fpv::Camera& cam) {  // of the portal the pilot is looking at
    if (!many() || trial.racing() || recording) return;
    double best = W * 0.09;
    const fpv::Track* t = nullptr;
    float bx = 0, by = 0;
    for (auto& k : tracks) {
      float x, y;
      if (!fpv::toScreen(cam, k.gates[0].c, W, H, x, y)) continue;
      fpv::hdLens(x, y, W, H);
      if (const double d = std::hypot(x - W / 2.0, y - H / 2.0); d < best) best = d, t = &k, bx = x, by = y;
    }
    if (!t) return;
    const float z = u() * 0.75f;
    const double m = fpv::len(t->gates[0].c - cam.pos);
    fpv::drawText(bx - fpv::textWidth(t->name, z) / 2, by + z * 1.1f, z, t->name, {240, 244, 246});
    const std::string dist = st.imperial ? TextFormat("%.0f ft", m * 3.28084) : TextFormat("%.0f m", m);
    fpv::drawText(bx - fpv::textWidth(dist, z * .85f) / 2, by + z * 2.4f, z * .85f, dist, {190, 200, 206});
    if (const auto* c = courses.find(mapId() + "/" + t->id); c && c->stars)
      starRow(bx - fpv::textWidth("*****", z * .85f) / 2, by + z * 3.6f, z * .85f, c->stars);
  }
  bool freeTab() const {
    for (auto& c : binds.ch)
      if (c.keyPos == KEY_TAB || c.keyNeg == KEY_TAB) return false;
    return true;
  }
  void drawRecords() {  // the three fastest pilots of today, this week and all time on this track
    const fpv::Records* r = net->records();
    if (!r || r->all.empty()) return;
    const float s = std::max(8.f, u() * 0.66f), x = u() * 0.6f, line = s * 1.45f;
    float w = 0;
    for (auto* l : {&r->day, &r->week, &r->all})
      for (auto& [name, ms] : *l)
        w = std::max(w, fpv::textWidth("1 " + name.substr(0, 9), s) + fpv::textWidth(lapText(ms), s) + s * 2.2f);
    w = std::max(w, fpv::textWidth("THIS WEEK", s) + s * 1.2f);
    float y = H * 0.20f;
    const std::pair<const char*, const std::vector<std::pair<std::string, uint32_t>>*> lists[] = {
        {"TODAY", &r->day}, {"THIS WEEK", &r->week}, {"ALL TIME", &r->all}};
    size_t rows = 0;
    for (auto& [n, l] : lists) rows += l->empty() ? 0 : l->size() + 1;
    fpv::drawRect(x, y, w, rows * line + s * 1.0f, {10, 16, 22}, 0.55f);
    y += s * 0.7f;
    for (auto& [n, l] : lists) {
      if (l->empty()) continue;
      fpv::drawText(x + s * 0.6f, y, s, n, {224, 150, 80}, false);
      y += line;
      for (size_t i = 0; i < l->size(); i++, y += line) {
        const auto& [name, ms] = (*l)[i];
        const fpv::Color3 c = name == st.name ? fpv::Color3{255, 255, 255} : fpv::Color3{205, 214, 220};
        fpv::drawText(x + s * 0.6f, y, s, std::to_string(i + 1) + " " + name.substr(0, 9), c, false);
        const std::string t = lapText(ms);
        fpv::drawText(x + w - s * 0.6f - fpv::textWidth(t, s), y, s, t, c, false);
      }
    }
  }
  // Everybody in the lobby, always there and only as wide as the names. On a track the best laps on it stand beside them.
  void drawBoard() {
    if (!st.board) return;
    auto v = net->scores();
    if (v.empty()) return;
    const bool race = trial.racing() || atTrack();  // after a reset to its platform as well, until the pilot flies away
    if (race)
      drawRecords();
    else
      std::sort(v.begin(), v.end(), [](const fpv::Score& a, const fpv::Score& b) { return a.id < b.id; });
    const float s = std::max(8.f, u() * 0.66f), line = s * 1.45f, pad = s * 0.5f, bar = s * 0.9f;
    float names = 0, times = 0;
    for (auto& p : v) {
      names = std::max(names, fpv::textWidth(p.name.substr(0, 14), s));
      if (race) times = std::max(times, fpv::textWidth(p.best ? lapText(p.best) : "-", s));
    }
    const float w = pad * 2 + bar + names + (race ? s + times : 0), x = W - w - u() * 0.6f;
    float y = H * 0.20f;
    fpv::drawRect(x, y, w, pad * 2 + line * v.size() - (line - s), {10, 16, 22}, 0.5f);
    y += pad;
    for (auto& p : v) {
      const fpv::Color3 c = p.me ? fpv::Color3{255, 255, 255} : fpv::Color3{205, 214, 220};
      if (p.me) fpv::drawRect(x, y - (line - s) / 2, w, line, {255, 255, 255}, 0.12f);
      fpv::drawRect(x + pad, y, s * 0.4f, s, pilotColour(p.colour));
      fpv::drawText(x + pad + bar, y, s, p.name.substr(0, 14), c, false);
      if (race) {
        const std::string t = p.best ? lapText(p.best) : "-";
        fpv::drawText(x + w - pad - fpv::textWidth(t, s), y, s, t, c, false);
      }
      y += line;
    }
  }
  // ---- widgets ----
  float u() { return std::max(8.0f, std::floor(std::min(W / 80.0f, H / 45.0f) / 1.0f)); }
  void title(const char* t) {
    fpv::drawText(u() * 4, u() * 3, u() * 2, t, {240, 244, 246}, false);
    fpv::drawRect(u() * 4, u() * 5.6f, u() * 6, u() * 0.25f, {224, 123, 40});
  }
  // Returns -1/1 for left/right or 2 when activated.
  float rowW = 72, rowValue = 24;
  int row(int i, float y, const std::string& l, const std::string& val, bool choice, bool on = true, bool opens = false) {
    float s = u(), x = s * 4, w = std::min(W - 8 * s, s * rowW);
    Vector2 m = GetMousePosition();
    bool hov = on && m.x >= x && m.x < x + w && m.y >= y - s * 0.6f && m.y < y + s * 1.7f;
    Vector2 d = GetMouseDelta();
    if (hov && frameNo > 5 && (d.x || d.y)) sel = i;  // the first frames report a jump that nobody made
    bool cur = sel == i;
    if (cur) fpv::drawRect(x - s * 0.6f, y - s * 0.6f, w, s * 2.2f, {44, 58, 68});
    const size_t most = size_t((rowW - rowValue - 3) / 1.09f);  // letters that fit
    const std::string v = val.size() > most ? val.substr(0, most - 2) + ".." : val;
    fpv::Color3 c = on ? (cur ? fpv::Color3{255, 255, 255} : fpv::Color3{205, 214, 220}) : fpv::Color3{120, 130, 138};
    fpv::drawText(x, y, s, l, c, false);
    if (!v.empty())
      fpv::drawText(x + s * rowValue, y, s, choice && cur ? "< " + v + " >" : v,
                    cur ? fpv::Color3{255, 190, 120} : fpv::Color3{160, 205, 225}, false);
    if (!cur || !on || editField >= 0 || bindCh >= 0 || wizard >= 0) return 0;
    if (choice && (menuKey(KEY_LEFT))) return -1;
    if (choice && (menuKey(KEY_RIGHT))) return 1;
    if (menuKey(KEY_ENTER)) return choice && !opens ? 1 : 2;
    if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
      return choice && !(opens && m.x < x + s * (rowValue - 1)) ? (m.x < x + s * (rowValue + 3) && m.x > x + s * (rowValue - 1) ? -1 : 1) : 2;
    if (hov && choice && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) return -1;
    return 0;
  }
  // What a page does, apart from what it sets: boxes in a line at the bottom. They come after the rows, call nav() next.
  // Returns the one that was pressed, or -1.
  struct Button {
    std::string label;
    bool on = true, harm = false;
  };
  std::vector<bool> bar;  // which of them work
  int buttons(int& i, const std::vector<Button>& all) {
    const float s = u(), y = H - s * 8.4f, h = s * 2.2f, e = std::max(1.f, s * 0.12f);
    const Vector2 m = GetMousePosition(), md = GetMouseDelta();
    const bool free = editField < 0 && bindCh < 0 && wizard < 0;
    float x = s * 4;
    int hit = -1;
    bar.clear();
    fpv::drawRect(x, y - s * 0.9f, W - 8 * s, e, {52, 64, 73});
    for (int k = 0; k < (int)all.size(); k++, i++) {
      const Button& b = all[k];
      const float w = std::max(s * 7, fpv::textWidth(b.label, s) + s * 2);
      const bool hov = b.on && m.x >= x && m.x < x + w && m.y >= y && m.y < y + h;
      if (hov && free && frameNo > 5 && (md.x || md.y)) sel = i;
      const bool cur = sel == i && b.on;
      fpv::drawRect(x, y, w, h, cur ? fpv::Color3{255, 150, 70} : b.on ? fpv::Color3{78, 94, 106} : fpv::Color3{44, 54, 62});
      fpv::drawRect(x + e, y + e, w - 2 * e, h - 2 * e,
                    !b.on    ? fpv::Color3{26, 33, 39}
                    : b.harm ? fpv::Color3{84, 40, 38}
                             : fpv::Color3{44, 58, 68});
      fpv::drawText(x + (w - fpv::textWidth(b.label, s)) / 2, y + s * 0.6f, s, b.label,
                    !b.on ? fpv::Color3{96, 106, 114}
                    : cur ? fpv::Color3{255, 255, 255}
                          : fpv::Color3{205, 214, 220},
                    false);
      if (cur && free && (menuKey(KEY_ENTER) || (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)))) hit = k;
      bar.push_back(b.on);
      x += w + s;
    }
    return hit;
  }
  bool backButton(int& i) { return buttons(i, {{"Back"}}) == 0; }
  void nav(int n) {
    const std::vector<bool> b = std::move(bar);
    bar.clear();
    if (editField >= 0 || bindCh >= 0 || wizard >= 0) return;
    if (b.empty()) {
      if (menuKey(KEY_DOWN)) sel = (sel + 1) % n;
      if (menuKey(KEY_UP)) sel = (sel + n - 1) % n;
    } else {  // up and down go through the rows and to the buttons, left and right along the buttons
      const int first = n - (int)b.size();
      const bool in = sel >= first;
      if (in)
        for (int q = menuKey(KEY_RIGHT) - menuKey(KEY_LEFT), k = sel + q; q && k >= first && k < n; k += q)
          if (b[k - first]) {
            sel = k;
            break;
          }
      if (menuKey(KEY_DOWN))
        sel = in ? 0 : sel + 1;
      else if (menuKey(KEY_UP))
        sel = in ? std::max(first - 1, 0) : sel ? sel - 1 : first;
    }
    sel = std::min(sel, n - 1);
    if (menuKey(KEY_ESCAPE)) {
      if (scr == Screen::Menu)
        sel = n - 1;  // the Quit row
      else if (scr == Screen::Pause)
        scr = Screen::Fly;
      else
        back();
    }
  }
  void back() {
    const Screen s = scr;
    Screen to = home();
    switch (s) {
      case Screen::Light:
      case Screen::Surface:
      case Screen::Picture:
        to = Screen::Graphics;
        break;
      case Screen::Osd:
        to = Screen::View;
        break;
      case Screen::Graphics:
      case Screen::View:
      case Screen::Sound:
      case Screen::Flight:
      case Screen::Controls:
        to = Screen::Settings;
        break;
      case Screen::Calibrate:
      case Screen::Assign:
      case Screen::Keys:
        keyPick = 0;
        to = Screen::Controls;
        break;
      case Screen::Paint:
        to = Screen::Quad;
        break;
      case Screen::Medals:
      case Screen::Contracts:
        to = Screen::Missions;
        break;
      case Screen::Replay:
        to = Screen::Clips;
        break;
      case Screen::Film:
        to = Screen::Replay;
        break;
      case Screen::Rewards:
      case Screen::Updates:
      case Screen::Rates:
      case Screen::Server:
        if (cameFrom.count(s)) to = cameFrom[s];
        break;
      default:
        break;
    }
    if (s == Screen::Lobby) lounge.reset();
    if (to == Screen::Lobby && !net && !lounge) to = home();
    go(to);
    if (seen.count(to)) sel = seen[to].first, expand = seen[to].second;  // back on the line it was opened from
    if (s == Screen::Rates && flying && to != Screen::Quad) {                                  // the flight controller reads its rates when it starts
      if (net)
        net->sendControl({{"type", "setup"}, {"rates", fpv::ratesToJson(st.profiles[st.prof()])}});
      else {
        startFc();
        respawn();
        pilot.restart();
      }
    }
  }
  std::map<Screen, std::pair<int, bool>> seen;
  std::map<Screen, Screen> cameFrom;
  bool expand = false;  // "More options" is open
  void go(Screen s) {
    st.save();
    seen[scr] = {sel, expand};
    if (scr == Screen::Settings || scr == Screen::Lobby || scr == Screen::Quad || scr == Screen::Paint ||
        scr == Screen::Missions || scr == home())
      cameFrom[s] = scr;
    expand = false;
    if (scr == Screen::Menu) quiet();
    if (s == Screen::Lobby) loungeT = kLobbyNews;
    scr = s;
    sel = 0;
    landFresh = true;
    msg.clear();
  }
  void footer(const std::string& t) {
    float s = u();
    if (!msg.empty()) {
      size_t per = (size_t)((W - 8 * s) / s);
      std::vector<std::string> ln;
      std::string m = msg;
      while (m.size() > per) {
        size_t k = m.rfind(' ', per);
        if (k == std::string::npos || !k) k = per;
        ln.push_back(m.substr(0, k));
        m = m.substr(k + 1);
      }
      ln.push_back(m);
      for (size_t i = 0; i < ln.size(); i++)
        fpv::drawText(s * 4, H - s * (3.5f + 1.5f * (ln.size() - i)), s, ln[i],
                      good ? fpv::Color3{140, 220, 150} : fpv::Color3{255, 150, 120}, false);
    }
    fpv::drawText(s * 4, H - s * 2.6f, s, t, {130, 145, 155}, false);
  }
  // Levels, sizes and percentages end at their first and last value.
  static int held(int at, int d, int n) { return std::max(0, std::min(at + d, n - 1)); }
  // Lists of things without an order, such as maps and drones, start again from the other side.
  static int around(int at, int d, int n) { return ((at + d) % n + n) % n; }
  template <class M>
  static std::string other(const M& m, const std::string& cur, int d) {
    std::vector<std::string> k;
    int at = 0;
    for (auto& [id, v] : m) {
      if (id == cur) at = (int)k.size();
      k.push_back(id);
    }
    return k[around(at, d, (int)k.size())];
  }
  bool textField(int f, std::string& v, size_t mx) {
    if (editField != f) {
      undo.erase(200 + f);
      return false;
    }
    const std::string was = edit;
    for (int c = GetCharPressed(); c; c = GetCharPressed())
      if (c >= (f == 0 || f == 4 || f == 50 ? 32 : 33) && c < 127 && edit.size() < mx) edit += (char)c;
    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !edit.empty()) edit.pop_back();
    if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER)) && IsKeyPressed(KEY_V))
      if (const char* c = GetClipboardText())
        for (; *c; c++)
          if (*c > 32 && *c < 127 && edit.size() < mx) edit += *c;
    if (edit != was) {
      changing(200 + f, was, edit.size() < was.size() + 2);
    } else if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER))
      undoKeys(200 + f, edit);
    if (menuKey(KEY_ENTER) || IsKeyPressed(KEY_TAB)) {
      v = edit;
      editField = -1;
      st.save();
      return true;
    }
    if (menuKey(KEY_ESCAPE)) editField = -1;
    return false;
  }

  // ---- landing screen: the chosen quad flies over the chosen map, the menu lies on top ----
  static constexpr const char* kNoPad = "Plug in a controller first, or change \"Fly with\" on the first screen.";
  std::string landMap;
  bool worldCut = false;  // tracks were taken out of it
  double landT = 0, nagT = 0;  // landT: seconds since the first map is there, the first four are the intro
  static constexpr double kIntro = 3.4;
  double landA = 0, titleT = 0;  // titleT: since the name appeared
  bool landFresh = true;  // look at the quad's parts again
  fpv::QuadParams landQuad;
  RenderTexture2D wait{};  // what is shown while something long loads
  int waited = 0;
  void beginLoad() {
    if (wait.id || kWeb) return;
    wait = LoadRenderTexture(W, H), waited = 0;
    rlDrawRenderBatchActive();
    rlEnableFramebuffer(wait.id);
    rlViewport(0, 0, W, H);
    rlClearColor(14, 19, 24, 255);
    rlClearScreenBuffers();
    fpv::beginOverlay(W, H);
    if (const Texture2D& t = widePicture(mapId()); t.id) {
      const float fit = std::min(t.height / (float)H, t.width / (float)W), w = W * fit, h = H * fit;
      DrawTexturePro(t, {(t.width - w) / 2, (t.height - h) * 0.6f, w, h}, {0, 0, (float)W, (float)H}, {0, 0}, 0, WHITE);
    }
    const std::string t = upper(mapName(mapId()));
    fpv::drawRect(0, H * 0.84f, (float)W, H * 0.16f, {14, 19, 24}, 0.55f);
    fpv::drawText((W - fpv::textWidth(t, u())) / 2, H * 0.865f, u(), t, {240, 244, 246});
    fpv::endOverlay();
    rlDisableFramebuffer();
    rlSetTexture(0);
    fpv::hdLoading(wait.id, W, H);
  }
  void endLoad() {  // after every picture
    if (!wait.id || (!fpv::hdLoaded() && ++waited < 6)) return;
    fpv::hdLoading(0, 0, 0);
    UnloadRenderTexture(wait), wait = {};
  }
  // The circle on which the quad flies behind the menu, high enough for everything below it.
  struct LandPath {
    fpv::V3 c;
    double r = 50;
    std::vector<float> z = std::vector<float>(240, 0.f);
    LandPath() = default;
    explicit LandPath(const fpv::World& w) {
      constexpr int n = 240;
      for (auto& g : w.tracks.at(0).gates) c = c + g.c * (1.0 / w.tracks[0].gates.size());
      r = fpv::clampv(w.size * 0.4, 25.0, 70.0);
      std::vector<float> top(n), m(n);
      for (int i = 0; i < n; i++) {
        double h = -1e9;
        for (double rr : {-4.0, -1.5, 1.5, 4.0}) {
          const double a = 2 * fpv::kPi * i / n, x = c.x + (r + rr) * std::cos(a), y = c.y + (r + rr) * std::sin(a);
          const double g = std::max(w.ground(x, y), w.waterZ);
          double dist;
          fpv::V3 nn;
          fpv::Color3 k;
          h = std::max(h, g);
          if (w.raycast({x, y, g + 80}, {0, 0, -1}, 80, dist, nn, k)) h = std::max(h, g + 80 - dist);
        }
        top[i] = (float)h;
      }
      const int k = std::max(3, int(12 / (2 * fpv::kPi * r / n)));  // highest thing within 12 m, then rounded off
      for (int i = 0; i < n; i++) {
        m[i] = -1e9f;
        for (int o = -2 * k; o <= 2 * k; o++) m[i] = std::max(m[i], top[(i + o + 4 * n) % n]);
      }
      for (int i = 0; i < n; i++)
        for (int o = -k; o <= k; o++) z[i] += m[(i + o + 4 * n) % n] / (2 * k + 1);
    }
    fpv::V3 at(double a) const {
      const double n = (double)z.size(), t = std::fmod(a / (2 * fpv::kPi) * n + n * 8, n);
      const int i = (int)t % (int)n;
      const double h = z[i] + (z[(i + 1) % (int)n] - z[i]) * (t - std::floor(t));
      return {c.x + r * std::cos(a), c.y + r * std::sin(a), h + 3.5};
    }
  } land;
  // The next map gets ready on a thread of its own while the menu goes on.
  struct Coming {
    std::string map, error, with;  // with: the looks() it is made for
    bool there = false;            // all of it is on the graphics card
    fpv::World world;
    LandPath path;
    std::shared_ptr<fpv::ScenePrep> prep;
    std::atomic<bool> done{false};
    std::thread t;
    ~Coming() {
      prep->stop = true;
      if (t.joinable()) t.join();
    }
  };
  std::unique_ptr<Coming> coming;
  std::unique_ptr<Coming> ahead;  // the one after it in the direction in which the pilot turns the pages, to show it at once
  int turned = 0;                 // that direction
  std::vector<std::unique_ptr<Coming>> gone;  // not wanted any more, their threads are about to end
  std::string wantMap, builtWith;
  double wantT = 0, coverK = 1;  // coverK: how much of the picture lies over the live view
  int shown = 0;                 // pictures of the map since it is there
  std::string looks() const {    // what the meshes and textures of a map depend on
    std::string r;
    const auto& h = st.hd;
    for (int v : {(int)st.enhanced(), (int)st.game, h.texSize, h.fine, h.trees, h.grass, (int)h.masks, h.gi, h.frozen, (int)h.traced(), (int)st.textures}) r += std::to_string(v) + ",";
    return r;
  }
  void leave(std::unique_ptr<Coming>& c) {
    if (!c) return;
    c->prep->stop = true;
    gone.push_back(std::move(c));
  }
  std::unique_ptr<Coming> sendFor(const std::string& map) {
    auto n = std::make_unique<Coming>();
    Coming* c = n.get();
    c->map = map, c->with = looks(), c->prep = fpv::newScene();
    c->t = std::thread([c, quiet = landT > 0, file = data + "/maps/" + map + ".json"] {
      if (quiet) fpv::calmDown();  // behind the name at the start nothing moves
      try {
        c->world = fpv::World::load(file);
        c->path = LandPath(c->world);
        if (!c->prep->stop) c->prep->work(*c->prep, c->world);
      } catch (std::exception& e) {
        c->error = e.what();
      }
      c->done = true;
    });
    return n;
  }
  bool takeComing(double ms) {  // true: it is the map on the screen now
    if (coming->t.joinable()) coming->t.join();
    try {
      if (!coming->error.empty()) throw std::runtime_error(coming->error);
      if (!fpv::uploadScene(*coming->prep, ms)) return false;
    } catch (std::exception& e) {
      const std::string why = e.what();
      fprintf(stderr, "%s\n", why.c_str());
      leave(coming);
      if (!st.enhanced()) throw std::runtime_error(why);
      say("Only the low graphics level works here: " + why.substr(0, 60), true);
      st.level(fpv::kLow), applyVideo();
      return false;
    }
    fpv::hdSoft(fpv::hdHeavy());
    world = std::move(coming->world), land = std::move(coming->path), landMap = coming->map;
    builtWith = coming->with, worldCut = false, shown = 0;
    coming.reset();
    return true;
  }
  // Maps got ready and not wanted hold a lot of memory on the graphics card: away with them, in flight as well.
  void sweep() {
    gone.erase(std::remove_if(gone.begin(), gone.end(), [](auto& c) {
      if (c->done) fpv::dropScene(*c->prep);
      return c->done.load();
    }), gone.end());
  }
  void soakStep(double dt) {
    if (soak.v.empty()) return;
    soak.t -= dt;
    if (soak.t > 0) return;
    if (scr == Screen::Fly) return leave(), void(soak.t = std::getenv("FPV_SOAK_MENU") ? std::atof(std::getenv("FPV_SOAK_MENU")) : 2);
    if (scr != Screen::Menu) return leave(), void(soak.t = 1);
    char m[40], how[10];
    int level = 0;
    double secs = 10;
    if (std::sscanf(soak.v[soak.at++ % soak.v.size()].c_str(), "%39[^:]:%d:%9[^:]:%lf", m, &level, how, &secs) != 4) throw std::runtime_error("FPV_SOAK");
    turned = 1, st.map = m, soak.t = secs;
    if (st.gfx != level) st.level(level), st.gfxAuto = false, applyVideo();
    printf("soak %d: %s level %d %s, %d MB\n", ++soak.games, m, level, how, fpv::memoryMB()), fflush(stdout);
    if (std::string(how) == "alone") return startLocal();
    auto n = std::make_unique<fpv::NetSession>(db, data);
    fpv::splitAddress(st.host, st.port);
    std::string seen;
    try {
      n->connect(st.host, st.port, st.token, "", seen);
    } catch (fpv::UnknownServer&) {
      n = std::make_unique<fpv::NetSession>(db, data), n->connect(st.host, st.port, st.token, seen, seen);
    }
    enterLobby(std::move(n), {{"create", {{"name", ""}, {"map", st.map}, {"collisions", true}}}});
  }
  void landWork(double dt) {  // called for every picture outside of the flight
    if (kWeb) {
      if (landMap.empty()) loadMap();
      return;
    }
    sweep();
    wantT = wantMap == st.map ? wantT + dt : 0, wantMap = st.map;
    if (!landMap.empty() && (builtWith != looks() || !fpv::sceneHas(world))) landMap.clear();
    if (coming && (coming->map != st.map || coming->with != looks() || landMap == st.map)) leave(coming);
    if (ahead && (ahead->with != looks() || (ahead->map != st.map && landMap != st.map))) leave(ahead);
    if (landMap == st.map) {
      const std::string next = turned ? other(mapNames(), st.map, turned) : st.map;
      if (ahead && ahead->map != next) leave(ahead);
      if (next != st.map && !ahead && gone.empty() && wantT > 0.7 && coverK <= 0) ahead = sendFor(next);
      if (ahead && ahead->done && ahead->error.empty()) try {
          ahead->there = fpv::uploadScene(*ahead->prep, 1.5, false);
        } catch (std::exception& e) { ahead->error = e.what(); }
      return;
    }
    if (ahead) {
      leave(coming), coming = std::move(ahead);
      if (coming->there && takeComing(6)) return void(coverK = 0);
    }
    // Whoever runs through the list has not chosen yet.
    if (!coming && gone.empty() && (wantT > 0.15 || shown == 0)) coming = sendFor(st.map);
    if (coming && coming->done) takeComing(4);
  }
  void loadMap() {  // for the flight, now
    const bool here = landMap == st.map && !worldCut;
    turned = 0, leave(ahead);
    if (here && (kWeb || fpv::hdPainted(world))) return;  // it is on the screen already, no need to build it again
    beginLoad();
    if (!here && coming && coming->map == st.map) {
      for (int i = 0; !coming->done; i++) fpv::hdLoadStep(std::min(0.4, i * 0.002)), std::this_thread::sleep_for(std::chrono::milliseconds(8));
      if (takeComing(1e9)) return fpv::hdSoft(false);
    }
    leave(coming), leave(ahead);
    fpv::hdSoft(false);
    if (here) return;
    worldCut = false;
    world = fpv::World::load(data + "/maps/" + st.map + ".json");
    land = LandPath(world), landMap = st.map, builtWith = looks();
  }
  static double ease(double t) { return t = fpv::clampv(t, 0.0, 1.0), t * t * (3 - 2 * t); }
  std::map<std::string, Texture2D> wide;  // the maps from above, for the first screen
  const Texture2D& widePicture(const std::string& id) {
    if (!wide.count(id)) {
      Texture2D t{};
      const fpv::Picture p = fpv::loadPicture(data + "/previews/" + id + "_wide.jpg", 1);
      if (p.w) {
        t = LoadTextureFromImage({(void*)p.px.data(), p.w, p.h, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8});
        SetTextureFilter(t, TEXTURE_FILTER_BILINEAR);
      }
      wide[id] = t;
    }
    return wide[id];
  }
  RenderTexture2D cover{};
  double driftT = 0;
  // Until the map is there, the quad flies on in front of a picture of it that moves along.
  void landCover(const fpv::DrawQuad& d, const fpv::Camera& cam) {
    const Texture2D& t = widePicture(st.map);
    rlClearColor(22, 29, 35, 255);
    rlClearScreenBuffers();
    fpv::beginOverlay(W, H);
    if (t.id) {
      const float fit = std::min(t.height / (float)H, t.width / (float)W) * (0.88f - 0.05f * (float)std::cos(driftT * 0.3)),
                  w = W * fit, h = H * fit, go = 0.5f - 0.5f * (float)std::cos(driftT * 0.28 + 0.5);
      DrawTexturePro(t, {(t.width - w) * go, (t.height - h) * 0.6f, w, h}, {0, 0, (float)W, (float)H}, {0, 0}, 0, WHITE);
    }
    fpv::endOverlay();
    fpv::drawQuadPreview(d, cam, world, 0, 0, W, H, H, {0, 0, 0}, true);
  }
  void landScene(double dt) {
    if (landFresh) {
      landFresh = false;
      landQuad = presets.count(st.quad) ? presets.at(st.quad) : presets.at("freestyle5");
      if (fpv::validate(db, cfg()).empty()) landQuad = fpv::buildQuad(db, cfg());
    }
    const auto& p = landQuad;
    dt = std::min(dt, 0.05);
    const bool live = landMap == st.map;
    driftT += dt;
    if (!live) coverK = 1;
    const double v = 11;
    landA += v * dt / land.r;
    const fpv::V3 pos = land.at(landA), ahead = land.at(landA + 0.02);
    const double yaw = landA + fpv::kPi / 2, climb = std::atan2(ahead.z - pos.z, 0.02 * land.r),
                 sway = 0.05 * std::sin(landT * 1.3);
    using Q = fpv::Quat;
    fpv::DrawQuad d;
    d.pos = pos;
    d.q = Q::axis({0, 0, 1}, yaw) * Q::axis({1, 0, 0}, -std::atan2(v * v / land.r, fpv::kG) + sway) *
          Q::axis({0, 1, 0}, 0.32 - climb * 0.3);
    d.p = &p;
    for (int i = 0; i < 4; i++) d.rotorAngle[i] = rot[i] = std::fmod(rot[i] + 900 * dt, 2 * fpv::kPi), d.rotorW[i] = 900;
    // The intro meets the quad from the front and swings round behind it.
    const double in = 1 - ease(landT / kIntro), side = 0.55 + 0.4 * std::sin(landT * 0.13) + 2.3 * in,
                 L = (p.radius * .5 + .095) * (12 + 34 * in);
    fpv::Camera cam;
    cam.pos = pos + fpv::V3{-std::cos(yaw + side) * L, -std::sin(yaw + side) * L, L * (0.24 + 0.05 * std::sin(landT * 0.21))};
    if (live) cam.pos.z = std::max(cam.pos.z, std::max(world.ground(cam.pos.x, cam.pos.y), world.waterZ) + 0.4);
    const fpv::V3 l = pos - cam.pos;
    const double left =
        0.30 * (1 - in) * std::min(1.0, double(W) / H / 1.6);  // the quad flies on the right, the menu is on the left
    cam.q = Q::axis({0, 0, 1}, std::atan2(l.y, l.x) + left) * Q::axis({0, 1, 0}, -std::atan2(l.z, std::hypot(l.x, l.y)) - 0.05);
    cam.fovY = 52;
    if (live) {
      fpv::hdDrones({{d.pos, d.q, p.frame.wheelbase / 2, p.propD / 2, p.frame.wheelbase * .08, 0}});
      fpv::beginScene(cam, W, H, world);
      fpv::drawWorld(nullptr);
      if (!fpv::hdTraced()) fpv::drawGroundShadow(pos, p.radius * 0.8);
      fpv::drawQuadModel(d);
      fpv::endScene();
      if (++shown > 3) coverK -= dt / 0.5;  // the first pictures are the slow ones
    }
    if (coverK >= 1)
      landCover(d, cam);
    else if (coverK > 0) {
      if (cover.texture.width != W || cover.texture.height != H) UnloadRenderTexture(cover), cover = LoadRenderTexture(W, H);
      rlDrawRenderBatchActive();
      rlEnableFramebuffer(cover.id);
      landCover(d, cam);
      rlDrawRenderBatchActive();
      rlDisableFramebuffer();
      fpv::beginOverlay(W, H);
      DrawTexturePro(cover.texture, {0, 0, (float)W, -(float)H}, {0, 0, (float)W, (float)H}, {0, 0}, 0, Fade(WHITE, (float)ease(coverK)));
      fpv::endOverlay();
    } else if (cover.id)
      UnloadRenderTexture(cover), cover = {};
    auto& y = fpv::gSynth;  // the quad is heard in the intro only
    const float hum = float(0.55 * ease(landT / 0.8) * (1 - ease((landT - 2.2) / 1.6)));
    y.blades = (float)p.blades;
    y.wRef = float(p.vCellMax * p.cells / p.ke * 0.7);
    for (int i = 0; i < 4; i++) y.w[i] = hum * y.wRef * float(1 + 0.02 * i), y.imbalance[i] = 0;
    y.speed = hum * 14;
  }
  // One line of the landing menu, larger than in the other lists.
  // With opens the label and Enter lead to a screen (2), the arrows and the value still choose.
  int item(int i, float y, const std::string& l, const std::string& v, bool choice, bool first = false, bool opens = false) {
    const float s = u(), x = s * 5, h = s * (first ? 2 : 1.3f), w = s * 34;
    const Vector2 m = GetMousePosition(), d = GetMouseDelta();
    const bool hov = m.x >= x - s && m.x < x + w && m.y >= y - s * 0.8f && m.y < y + h + s * 0.8f;
    if (hov && frameNo > 5 && (d.x || d.y)) sel = i;
    const bool cur = sel == i;
    if (first)
      fpv::drawRect(x - s, y - s * 0.9f, s * 14, h + s * 1.8f, cur ? fpv::Color3{255, 122, 26} : fpv::Color3{176, 88, 26});
    else if (cur)
      fpv::drawRect(x - s, y - s * 0.35f, s * 0.35f, h + s * 0.7f, {255, 122, 26});
    fpv::drawText(x + (first ? s * 3 : 0), y, h, l,
                  first && cur ? fpv::Color3{26, 18, 8}
                  : cur        ? fpv::Color3{255, 255, 255}
                               : fpv::Color3{214, 222, 228},
                  !first);
    if (!v.empty())
      fpv::drawText(x + s * 13, y + s * 0.2f, s, choice && cur ? "< " + v + " >" : v,
                    cur ? fpv::Color3{255, 196, 128} : fpv::Color3{176, 214, 232});
    if (!cur) return 0;
    if (choice && (menuKey(KEY_LEFT))) return -1;
    if (choice && (menuKey(KEY_RIGHT))) return 1;
    if (menuKey(KEY_ENTER)) return choice && !opens ? 1 : 2;
    if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
      if (!choice || (opens && m.x < x + s * 12)) return 2;
      return m.x > x + s * 12 && m.x < x + s * 15 ? -1 : 1;  // on the left arrow
    }
    return hov && choice && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) ? -1 : 0;
  }
  void padStatus() {  // beside the last rows, which have no values: what flies the quad, with the live sticks
    const float s = u(), x = s * 17, y = H - s * (msg.empty() ? 9.6f : 11.4f);
    const float blink = nagT > 0 ? 0.5f + 0.5f * (float)std::sin(nagT * 14) : 0;
    const bool ok = canSteer();
    const fpv::Color3 c =
        ok ? fpv::Color3{110, 210, 120} : fpv::Color3{255, uint8_t(150 + 90 * blink), uint8_t(70 + 150 * blink)};
    fpv::drawRect(x, y + s * 0.1f, s * 0.8f, s * 0.8f, c);
    const std::string top = pad.present    ? pad.name.substr(0, 34)
                            : st.keys == 1 ? "WASD AND MOUSE"
                            : st.keys == 3 ? "WASD, SPACE AND ARROWS"
                            : st.keys      ? "ARROWS AND WASD"
                                           : "NO CONTROLLER YET";
    const std::string arm = !padAside.empty() ? padAside.substr(0, 34) + " is plugged in. \"Fly with\" switches to it."
                            : !pad.present ? "Ready."
                            : st.handArm ? "Ready. You arm by hand."
                                         : "Ready. Throttle down starts the countdown.";
    fpv::drawText(x + s * 1.8f, y, s, top, ok ? fpv::Color3{240, 246, 248} : c);
    fpv::drawText(x + s * 1.8f, y + s * 1.7f, s * 0.8f,
                  ok          ? arm
                  : padListed ? "Windows has found one. Opening it..."
                              : "Plug one in, it is found by itself.",
                  {190, 212, 222});
    if (!ok) fpv::drawText(x + s * 1.8f, y + s * 2.9f, s * 0.8f, "No controller? Change \"Fly with\".", {190, 212, 222});
    if (!pad.present) return;
    const float a = s * 4.4f, sx = x + s * 1.8f + std::max(fpv::textWidth(top, s), fpv::textWidth(arm, s * 0.8f)) + s * 2;
    const float v[2][2] = {{rc.yaw, rc.throttle * 2 - 1}, {rc.roll, rc.pitch}};
    for (int k = 0; k < 2; k++) {
      const float bx = sx + k * (a + s), by = y - s * 0.9f;
      fpv::drawRect(bx, by, a, a, {18, 24, 30}, 0.72f);
      fpv::drawRect(bx + a / 2 - 1, by, 2, a, {90, 108, 120});
      fpv::drawRect(bx, by + a / 2 - 1, a, 2, {90, 108, 120});
      fpv::drawRect(bx + (v[k][0] + 1) / 2 * (a - s * 0.8f), by + (1 - v[k][1]) / 2 * (a - s * 0.8f), s * 0.8f, s * 0.8f,
                    {255, 122, 26});
    }
  }
  void menu(double dt) {
    const float s = u();
    const bool intro = landT < kIntro;
    if (intro && titleT > 0.3 && (GetKeyPressed() || IsMouseButtonPressed(MOUSE_BUTTON_LEFT))) {
      landT = kIntro;  // any key skips it, and does nothing else
      return;
    }
    titleT += std::min(dt, 0.1);
    if (!intro || shown > 3) landT += std::min(dt, 0.2);
    nagT -= dt;
    const float in = (float)ease((landT - 2.1) / 1.0), show = (float)ease((landT - 2.7) / 0.7);
    if (landT < 0.9) fpv::drawRect(0, 0, (float)W, (float)H, {8, 12, 16}, float(1 - ease(landT / 0.9)));
    for (int i = 0; i < 48; i++) {  // dark on the left, clear on the right
      const float k = 1 - i / 48.f, w = std::min(W * 0.66f, s * 56) / 48, x0 = std::round(i * w), x1 = std::round((i + 1) * w);
      fpv::drawRect(x0, 0, x1 - x0, (float)H, {10, 16, 22}, in * 0.80f * k * k * (3 - 2 * k));
    }
    // The name starts large in the middle and moves to its place above the menu.
    const float big = s * 9, small = s * 4.4f, size = big + (small - big) * in, tw = fpv::textWidth("ARKIZA", size);
    const float tx = (W - tw) / 2 * (1 - in) + s * 4 * in, ty = H * 0.36f * (1 - in) + s * 3.4f * in;
    if (titleT > 0.25) {
      const float grow = (float)ease((titleT - 0.25) / 0.9);
      fpv::drawText(tx + size * 0.035f, ty + size * 0.035f, size, "ARKIZA", {8, 12, 16}, false);
      fpv::drawText(tx, ty, size, "ARKIZA", {250, 252, 253}, false);
      fpv::drawRect(tx, ty + size * 1.12f, tw * grow, size * 0.07f, {255, 122, 26});
      if (titleT > 0.6) fpv::drawText(tx, ty + size * 1.32f, size * 0.30f, "FPV FLIGHT SIMULATOR", {255, 196, 128});
    }
    if (show < 0.5f) return;
    float y = s * 12.6f, d = s * 2.2f;
    int i = 0, r;
    if (item(i++, y, "FLY", "", false, true) == 2) {
      if (!padAside.empty() && gPadMenu.hit(fpv::PadMenu::kOk)) st.ignorePad.clear(), st.save(), findPad();
      if (!canSteer()) {
        nagT = 1.4;
        return;
      }
      return startLocal();
    }
    y += s * 4.4f;
    if ((r = item(i++, y, "Map", mapName(st.map), true))) st.map = other(mapNames(), st.map, r), turned = r, msg.clear();
    if ((r = item(i++, y += d, "Fly with", flyWith(), true))) switchControl(r);
    if ((r = item(i++, y += d, "Quad", cfg().name, true, false, true))) {
      if (r == 2) return go(Screen::Quad);
      nextQuad(r);
      landFresh = true;
    }
    const bool onQuad = sel == i - 1;
    if (item(i++, y += d, "Missions", "level " + std::to_string(st.prog.level()), false) == 2) return go(Screen::Missions);
    if (!kWeb && item(i++, y += d, "Online", "", false) == 2) return go(Screen::Server);
    if (!kWeb && item(i++, y += d, "Clips", "", false) == 2) return go(Screen::Clips);
    if (item(i++, y += d, "Settings", "", false) == 2) return go(Screen::Settings);
    if (!kWeb && item(i++, y += d, "Quit", "", false) == 2) quit = true;
    nav(i);
    padStatus();
    footer(onQuad          ? "Left and right: another quad.   Enter: its parts and details."
           : kWeb          ? ""
           : st.fullscreen ? "F11: window"
                           : "F11: whole screen");
    const std::string ver = std::string("version ") + fpv::kVersion;
    fpv::drawText(W - fpv::textWidth(ver, s * 0.8f) - s * 2, H - s * 2.2f, s * 0.8f, ver, {225, 232, 236});
    autoGfx(dt);
    const auto us = upd.state();
    if (us == fpv::Updater::Found && !updSeen && upd.info().version != st.skipVersion) {
      updSeen = true;
      go(Screen::Updates);
      if (st.updates == 1 && fpv::Updater::canInstall()) upd.download();
    } else if (us == fpv::Updater::Ready && updT == 0)
      go(Screen::Updates);
  }
  // Streaks that rush by and a quad on its way through the gates, driven by the download.
  void updateArt(float y, float k, bool moving) {
    const float s = u(), x0 = s * 5, x1 = std::min((float)W - s * 5, s * 75), t = (float)wallT;
    const float speed = moving ? 0.35f + k * 1.1f : 0.06f;
    updPhase = std::fmod(updPhase + speed * GetFrameTime(), 1000.f);
    for (int i = 0; i < 70; i++) {
      float a = std::fmod(i * 0.61803f, 1.f), b = std::fmod(i * 0.41421f + 0.13f, 1.f),
            z = 0.35f + 0.65f * std::fmod(i * 0.7321f, 1.f);
      float px = 1 - std::fmod(a + updPhase * z, 1.f), len = s * (0.4f + 9 * speed * z);
      fpv::drawRect(px * (W + len) - len, b * H, len, std::max(1.f, s * 0.09f * z),
                    i % 5 ? fpv::Color3{90, 150, 190} : fpv::Color3{224, 123, 40}, 0.10f + 0.22f * z);
    }
    rlDrawRenderBatchActive();
    rlDisableBackfaceCulling();
    auto line = [&](float ax, float ay, float bx, float by, float w, fpv::Color3 c, float al) {
      float dx = bx - ax, dy = by - ay, l = std::max(1e-3f, std::hypot(dx, dy)), nx = -dy / l * w / 2, ny = dx / l * w / 2;
      rlCheckRenderBatchLimit(6);
      rlBegin(RL_TRIANGLES);
      rlColor4ub(c.r, c.g, c.b, (unsigned char)(255 * al));
      rlVertex2f(ax + nx, ay + ny), rlVertex2f(ax - nx, ay - ny), rlVertex2f(bx + nx, by + ny);
      rlVertex2f(bx + nx, by + ny), rlVertex2f(ax - nx, ay - ny), rlVertex2f(bx - nx, by - ny);
      rlEnd();
    };
    const fpv::Color3 grey{70, 88, 100}, green{70, 235, 120}, orange{255, 160, 70}, white{240, 244, 246};
    line(x0, y, x1, y, s * 0.25f, grey, 1);
    const float qx = x0 + (x1 - x0) * k;
    if (k > 0) line(x0, y, qx, y, s * 0.35f, green, 1), line(x0, y, qx, y, s * 1.1f, green, 0.18f);
    for (int g = 1; g <= 4; g++) {
      float gx = x0 + (x1 - x0) * g / 4, h = s * 2.6f, w = s * 0.7f;
      bool done = k >= g / 4.f - 1e-3f;
      float pop = done ? 1 : 0.55f + 0.15f * std::sin(t * 3 - g);
      const fpv::Color3 c = done ? green : grey;
      for (float gl : {2.4f, 1.f}) {  // glow, then the frame
        float al = gl > 1 ? 0.16f * pop : pop;
        line(gx - w, y - h, gx + w, y - h * 0.8f, s * 0.3f * gl, c, al),
            line(gx + w, y - h * 0.8f, gx + w, y + h * 0.8f, s * 0.3f * gl, c, al);
        line(gx + w, y + h * 0.8f, gx - w, y + h, s * 0.3f * gl, c, al), line(gx - w, y + h, gx - w, y - h, s * 0.3f * gl, c, al);
      }
    }
    const float bob = std::sin(t * 2.3f) * s * 0.25f, tilt = (moving ? 0.22f : 0.05f) + 0.04f * std::sin(t * 1.7f), qy = y + bob;
    auto P = [&](float a, float b) {
      return Vector2{qx + s * (a * std::cos(tilt) - b * std::sin(tilt)), qy + s * (a * std::sin(tilt) + b * std::cos(tilt))};
    };
    auto seg = [&](Vector2 a, Vector2 b, float w, fpv::Color3 c, float al) { line(a.x, a.y, b.x, b.y, w * s, c, al); };
    seg(P(-1.9f, 0), P(1.9f, 0), 0.42f, {38, 46, 54}, 1);  // arms and body from the side
    seg(P(-0.95f, -0.45f), P(0.9f, -0.45f), 0.75f, orange, 1), seg(P(0.75f, -0.5f), P(1.35f, -0.75f), 0.5f, {38, 46, 54}, 1);
    seg(P(-1.f, -0.6f), P(-1.7f, -1.5f), 0.16f, white, 0.9f);  // antenna
    for (int i = -1; i <= 1; i += 2) {
      seg(P(1.8f * i, 0.1f), P(1.8f * i, -0.6f), 0.45f, {150, 160, 168}, 1);
      float r = 1.35f * std::fabs(std::cos(t * 31 + i));  // the blades seen edge-on, and their blur
      seg(P(1.8f * i - 1.4f, -0.72f), P(1.8f * i + 1.4f, -0.72f), 0.28f, white, 0.25f);
      seg(P(1.8f * i - r, -0.72f), P(1.8f * i + r, -0.72f), 0.16f, white, 0.95f);
    }
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
  }
  float updPhase = 0;
  void updatesScreen() {
    using U = fpv::Updater;
    const float s = u(), d = s * 2.35f;
    const auto us = upd.state();
    const bool moving = us == U::Loading || us == U::Ready, can = U::canInstall();
    const double dt = std::min(0.1f, GetFrameTime());
    wallT += dt;
    updShown += ((us == U::Ready ? 1.0 : us == U::Loading ? upd.progress() : 0.0) - updShown) * std::min(1.0, dt * 5);
    const bool offer = us == U::Found || moving, fresh = updFresh && !offer && us != U::Checking;
    if (offer || fresh || us == U::Failed) updateArt(s * 25.5f, fresh ? 1.f : (float)updShown, moving);
    title(us == U::Loading ? "UPDATING"
          : us == U::Ready ? "READY TO INSTALL"
          : offer          ? "NEW VERSION"
          : fresh          ? "UPDATED"
                           : "UPDATES");
    const auto in = upd.info();
    float y = s * 8;
    if (offer) {
      std::string a = fpv::kVersion, b = in.version;
      fpv::drawText(s * 4, y, s * 2.4f, a, {130, 145, 155}, false);
      float x = s * 4 + (a.size() + 1) * s * 2.4f, p = (float)std::fmod(wallT * 1.5, 1.0);
      for (int i = 0; i < 3; i++)
        fpv::drawText(x + i * s * 1.7f, y, s * 2.4f, ">",
                      std::fabs(p * 3 - i - 0.5f) < 0.7f ? fpv::Color3{255, 190, 120} : fpv::Color3{95, 80, 66}, false);
      fpv::drawText(x + s * 7.4f, y, s * 2.4f, b, {120, 255, 150}, false);
    } else {
      fpv::drawText(s * 4, y, s * 2.4f, fpv::kVersion, fresh ? fpv::Color3{120, 255, 150} : fpv::Color3{240, 244, 246}, false);
      fpv::drawText(s * 24, y + s * 0.8f, s,
                    us == U::Checking  ? "looking for a new version..."
                    : us == U::Current ? "This is the newest version."
                    : us == U::Failed  ? ""
                                       : "",
                    {160, 205, 225}, false);
    }
    const auto& notes = offer ? in.notes : st.news;
    y = s * 12;
    if (offer || fresh)
      for (size_t i = 0; i < notes.size() && i < 6; i++, y += s * 1.6f) {
        fpv::drawRect(s * 4, y + s * 0.3f, s * 0.4f, s * 0.4f, {224, 123, 40});
        fpv::drawText(s * 5.4f, y, s, notes[i].substr(0, 70), {205, 214, 220}, false);
      }
    if (moving) {
      std::string t =
          us == U::Ready ? "Checked. The game restarts by itself."
                         : TextFormat("%3.0f%%   %.1f of %.1f MB", updShown * 100, upd.progress() * in.size / 1e6, in.size / 1e6);
      fpv::drawText(s * 5, s * 29.4f, s, t, {160, 205, 225}, false);
    }
    y = offer || fresh || us == U::Failed ? s * 32 : s * 13;
    static const char* kMode[3] = {"ask me first", "install by themselves", "off"};
    int i = 0;
    auto mode = [&](float at) {
      if (int r = row(i++, at, "New versions", kMode[st.updates], true)) st.updates = held(st.updates, r, 3), st.save();
    };
    if (us == U::Found) {
      if (row(i++, y, can ? "Update now" : "Open the download page", "", false) == 2) {
        if (can)
          upd.download();
        else
          OpenURL(U::page().c_str());
        sel = 0;
        return;
      }
      if (row(i++, y += d, "Later", "", false) == 2) return go(home());
      if (row(i++, y += d, "Skip this version", "", false) == 2) {
        st.skipVersion = in.version;
        return go(home());
      }
      mode(y += d);
    } else if (us == U::Loading) {
      if (row(i++, y, "Continue in the background", "", false) == 2) return go(home());
    } else if (us == U::Ready) {
      if (!flying) updT += dt;
      bool now = row(i++, y, "Install now", flying ? "ends this flight" : TextFormat("%.0f", std::max(1.0, std::ceil(4 - updT))),
                     false) == 2;
      if (row(i++, y += d, "Later", "", false) == 2) {
        updT = 1e-6;  // no countdown again in this session until the pilot comes back here
        return go(home());
      }
      if (now || (!flying && updT > 4 && updShown > 0.97)) {
        std::string why;
        st.news = in.notes;
        st.save();
        if (upd.install(why))
          quit = true;
        else
          updT = -1e9, say(why);
      }
    } else {
      if (us == U::Failed) {
        if (msg.empty()) say(upd.error());
        if (row(i++, y, "Try again", "", false) == 2) {
          msg.clear();
          upd.check();
          sel = 0;
          return;
        }
        if (row(i++, y += d, "Open the download page", "", false) == 2) OpenURL(U::page().c_str());
        y += d;
      } else if (fresh) {
        if (row(i++, y, "Go flying", "", false) == 2) {
          updFresh = false;
          return go(home());
        }
        y += d;
      } else {
        if (row(i++, y, "Look for a new version now", "", false, us != U::Checking) == 2) upd.check();
        y += d;
      }
      mode(y);
      if (backButton(i)) {
        updFresh = false;
        return back();
      }
    }
    nav(i);
    footer(us == U::Ready ? "Settings, controls and lap times are kept."
                          : "Looking for new versions asks GitHub only. Nothing about you is sent.");
  }
  // Changing a stock quad starts a custom one, so the stock quads stay as they are.
  fpv::QuadConfig& own() {
    if (!st.builds.count(st.quad)) saveQuadAs("my " + cfg().name.substr(0, 16));
    return st.builds[st.quad];
  }
  void saveQuadAs(std::string n) {
    while (!n.empty() && n.back() == ' ') n.pop_back();
    if (n.empty()) return;
    std::string base = n;
    for (int k = 2; st.builds.count(n) || db.quads.count(n); k++) n = base + " " + std::to_string(k);
    fpv::QuadConfig c = cfg();
    std::string rates = st.prof(), from = st.quad;
    int t = tilt();
    st.builds[n] = c;
    st.quad = n;
    st.rateFor[n] = rates;
    st.tiltFor[n] = t;
    if (st.paintFor.count(from)) st.paintFor[n] = st.paintFor[from];
    if (st.tuneFor.count(from)) st.tuneFor[n] = st.tuneFor[from];
    st.save();
  }
  void nextQuad(int r) { st.quad = quadAfter(st.quad, r); }
  std::string quadName(const std::string& id) {
    const std::string now = st.quad;
    st.quad = id;
    const std::string n = cfg().name;
    st.quad = now;
    return n;
  }
  std::string quadAfter(const std::string& id, int r) {
    std::vector<std::string> all;
    for (auto& [k, v] : db.quads) all.push_back(k);
    for (auto& [k, v] : st.builds)
      if (!db.quads.count(k)) all.push_back(k);
    const int at = int(std::find(all.begin(), all.end(), id) - all.begin()), n = (int)all.size();
    return all[at < n ? around(at, r, n) : 0];
  }
  // Distance of the outside camera. It comes closer to a small quad, but only so far that it still looks small.
  static double chaseAway(const fpv::QuadParams& p) { return 0.40 + p.radius * 2.1; }
  double showA = 0.6;  // the model turns
  // close: fills the picture. Otherwise all quads are seen from the same distance and can be compared.
  void showQuad(const fpv::QuadParams& p, bool close) {
    if (world.tracks.empty() && !flying) world = fpv::World::load(data + "/maps/" + st.map + ".json");  // the light comes from the map
    showA += std::min(GetFrameTime(), 0.05f) * 0.7;
    const float s = u();
    const int x = int(s * 54), y = int(s * 7), w = int(W - s * 58), h = int(s * 19);
    if (w < s * 8) return;
    using Q = fpv::Quat;
    fpv::DrawQuad d;
    d.p = &p;
    d.q = Q::axis({0, 0, 1}, showA);
    for (int i = 0; i < 4; i++) d.rotorAngle[i] = 0.5 + i;
    fpv::Camera cam;
    const double down = 0.5, dist = (close ? p.radius * 4.3 : 0.64) * std::max(1.0, double(h) / w);
    cam.pos = {-std::cos(down) * dist, 0, std::sin(down) * dist};
    cam.q = Q::axis({0, 1, 0}, down);
    cam.fovY = 32;
    fpv::drawQuadPreview(d, cam, world, x, y, w, h, H, {32, 42, 50});
    fpv::beginOverlay(W, H);
  }
  void paintScreen() {
    const float s = u(), d = s * 2.4f;
    float y = s * 7.4f;
    title("COLOURS");
    fpv::drawText(s * 24, s * 3.5f, s, cfg().name, {160, 205, 225}, false);
    rowW = 49, rowValue = 18;
    static fpv::QuadParams p;
    static std::string key;
    const auto q = cfg();
    if (const std::string k = fpv::buildToJson(q).dump(); k != key && fpv::validate(db, q).empty())
      key = k, p = fpv::buildQuad(db, q);
    const bool whoop = db.frames.at(q.frame).ducted;
    const char* part[6] = {
        whoop ? "Frame and ducts" : "Frame", whoop ? "Canopy" : "Standoffs", "Motors", "Propellers", "Camera", "Antenna"};
    int i = 0;
    if (const auto* now = worn(); row(i++, y, "Colourway", now ? now->name : "my own mix", false) == 2)
      return go(Screen::Rewards);
    y += d;
    for (int k = 0; k < 6; k++, y += d) {
      const int at = q.paint[k];
      if (int r = row(i++, y, part[k], fpv::kPaint[at].name, true)) {
        auto& own = st.paintFor[st.quad];
        own.resize(q.paint.size());
        int to = around(own[k], r, fpv::kPaints);
        while (to != own[k] && !st.prog.paintOpen(to)) to = around(to, r, fpv::kPaints);
        own[k] = to;
        st.save();
      }
      if (at) {
        fpv::drawRect(s * 40.9f, y - s * 0.3f, s * 5.2f, s * 1.6f, {110, 122, 132});
        fpv::drawRect(s * 41, y - s * 0.2f, s * 5, s * 1.4f, fpv::kPaint[at].c);
      }
    }
    const int act = buttons(i, {{"Back"}, {"As sold"}});
    if (p.radius > 0) showQuad(p, true);
    nav(i);
    rowW = 72, rowValue = 24;
    footer("Left and right change the colour.");
    if (act == 1) st.paintFor.erase(st.quad), st.save();
    if (act == 0) back();
  }
  void quadScreen() {
    float s = u(), y = s * 7.4f, d = s * 2.0f;
    struct Narrow {  // the model stands to the right of the list
      App& a;
      ~Narrow() { a.rowW = 72, a.rowValue = 24; }
    } narrow{*this};
    rowW = 49, rowValue = 18;
    title("QUAD AND PARTS");
    auto c = cfg();
    const bool custom = st.builds.count(st.quad);
    int r, i = 0;
    if (editField == 50)
      row(i++, y, "Name", edit + "_", false);
    else if ((r = row(i++, y, "Quad", c.name, true))) {
      nextQuad(r);
      return;
    }
    // Only parts that fit this drone are offered. A part that clashes with another one brings a matching one along.
    auto choose = [&](const char* name, const auto& all, fpv::Part part, const std::string& now) {
      if (!(r = row(i++, y += d, name, all.at(now).name, true))) return;
      fpv::QuadConfig t = c;
      for (std::string id = other(all, now, r); id != now; id = other(all, id, r))
        if (fpv::fitPart(db, t, part, id)) {
          auto& o = own();
          o.frame = t.frame, o.motor = t.motor, o.prop = t.prop, o.battery = t.battery, o.esc = t.esc, o.kv = 0;
          return;
        }
    };
    const int first = i;
    choose("Frame", db.frames, fpv::Part::Frame, c.frame);
    choose("Motor", db.motors, fpv::Part::Motor, c.motor);
    choose("Propeller", db.props, fpv::Part::Prop, c.prop);
    choose("Battery", db.batteries, fpv::Part::Battery, c.battery);
    choose("ESC", db.escs, fpv::Part::Esc, c.esc);
    const double most = db.frames.at(c.frame).maxBattery * 0.6, step = most > 0.05 ? 0.005 : 0.0005;
    if ((r = row(i++, y += d, "Extra weight", c.payload > 0 ? TextFormat("%.1f g", c.payload * 1000) : "none", true)))
      own().payload = fpv::clampv(c.payload + r * step, 0.0, std::floor(most / step) * step);
    if ((r = row(i++, y += d, "Camera tilt", std::to_string(tilt()) + " deg", true)))
      st.tiltFor[st.quad] = fpv::clampv(tilt() + r, 0, 80);
    if ((r = row(i++, y += d, "Rates", st.prof(), true, true, true))) {
      if (r == 2) return go(Screen::Rates);
      st.prof() = other(st.profiles, st.prof(), r);
    }
    if (c.tunes.size() > 1 && (r = row(i++, y += d, "PID tune", c.tunes[c.tune].name, true)))
      st.tuneFor[st.quad] = around(c.tune, r, (int)c.tunes.size()), st.save();
    const int coloured = (int)c.paint.size() - (int)std::count(c.paint.begin(), c.paint.end(), 0);
    if (row(i++, y += d, "Colours", coloured ? std::to_string(coloured) + " changed" : "as sold", false) == 2)
      return go(Screen::Paint);
    const bool naming = editField == 50;
    const int act = buttons(i, {{"Back"}, {custom ? "Rename" : "Save as my own"}, {"Copy"}, {"Delete", custom, true}});
    if (act == 0) return back();
    if (act == 1) {
      editField = 50;
      edit = custom ? st.quad : "";
      while (GetCharPressed()) {}
    } else {
      std::string t;
      if (textField(50, t, 20) && t.find_first_not_of(' ') != std::string::npos && t != st.quad) {
        std::string old = st.quad;
        saveQuadAs(t);
        if (custom) {
          for (auto it = st.laps.begin(); it != st.laps.end();) {  // records move along
            size_t e = it->first.size(), o = old.size();
            if (e > o && it->first.compare(e - o, o, old) == 0 && it->first[e - o - 1] == '/') {
              st.laps[it->first.substr(0, e - o) + st.quad] = it->second;
              it = st.laps.erase(it);
            } else
              ++it;
          }
          st.builds.erase(old), st.rateFor.erase(old), st.tiltFor.erase(old), st.paintFor.erase(old), st.tuneFor.erase(old);
          st.save();
        }
      }
    }
    if (act == 2) saveQuadAs(c.name.substr(0, 17));
    if (act == 3) {
      std::string old = st.quad;
      st.quad = c.preset;
      st.builds.erase(old), st.rateFor.erase(old), st.tiltFor.erase(old), st.paintFor.erase(old), st.tuneFor.erase(old);
      st.save();
      sel = 0;
      return;
    }
    y += d * 1.15f;
    auto errs = fpv::validate(db, cfg());
    static fpv::QuadParams p;
    if (errs.empty()) {
      static std::string key;
      static fpv::BenchPoint b;
      auto q = cfg();
      std::string k = fpv::buildToJson(q).dump();
      if (k != key) {
        key = k;
        p = fpv::buildQuad(db, q);
        b = fpv::thrustBench(p, 1, fpv::openCircuitCell(1, p) * p.cells * 0.93);
      }
      fpv::drawText(s * 4, y, s,
                    TextFormat("Weight %.0f g   Thrust to weight %.1f   %.0f A per motor at %.0f rpm", p.mass * 1000,
                               4 * b.thrustG / (p.mass * 1000), b.amps, b.rpm),
                    {160, 205, 225}, false);
      if (b.amps > p.escAmp || b.amps > p.iMax * 1.15)
        fpv::drawText(s * 4, y + s * 1.6f, s, "Full throttle exceeds the motor or ESC rating.", {255, 190, 90}, false);
    } else {
      size_t per = (size_t)((W - 8 * s) / s);
      std::string m = errs[0];
      while (!m.empty()) {
        size_t k = m.size() <= per ? m.size() : m.rfind(' ', per);
        if (k == std::string::npos || !k) k = per;
        fpv::drawText(s * 4, y, s, m.substr(0, k), {255, 150, 120}, false);
        y += s * 1.5f;
        m = k < m.size() ? m.substr(k + 1) : "";
      }
    }
    if (errs.empty()) {
      showQuad(p, false);
      const std::string size = TextFormat("%.0f mm   %.0f g   true scale", p.frame.wheelbase * 1000, p.mass * 1000);
      fpv::drawText(s * 55, s * 24.4f, s * 0.7f, size, {150, 175, 190}, false);
    }
    if (!naming) nav(i);
    bar.clear();
    std::string about;  // the figures of the part under the cursor
    if (sel == first) {
      auto& f = db.frames.at(c.frame);
      about = TextFormat("%.0f mm, %.0f g. Propellers %.0f to %.0f mm, stators up to %.0fx%.0f, battery up to %.0f g.",
                         f.wheelbase * 1000, f.mass * 1000, f.minProp * 1000, f.maxProp * 1000, f.maxStatorD, f.maxStatorH,
                         f.maxBattery * 1000);
    } else if (sel == first + 1) {
      auto& m = db.motors.at(c.motor);
      about = TextFormat("%.0f KV, stator %.0fx%.1f mm, %.1f g, up to %.0f A, %dS to %dS, shaft %.1f mm.", m.kv, m.statorD,
                         m.statorH, m.mass * 1000, m.iMax, m.cellsMin, m.cellsMax, m.shaft);
      if (m.cellsMin == m.cellsMax) about.replace(about.find(TextFormat("%dS to ", m.cellsMin)), 6, "");
    } else if (sel == first + 2) {
      auto& p = db.props.at(c.prop);
      about = TextFormat("%.1f inch, pitch %.1f inch, %d blades, %.2f g.", p.diameter / .0254, p.pitch / .0254, p.blades,
                         p.mass * 1000);
    } else if (sel == first + 3) {
      auto& b = db.batteries.at(c.battery);
      about = TextFormat("%dS, %.0f mAh, %.0fC, %.1f g, %.1f mOhm per cell, %.2f V full.", b.cells, b.mah, b.c, b.mass * 1000,
                         b.rCell * 1000, b.vMax);
    } else if (sel == first + 4) {
      auto& e = db.escs.at(c.esc);
      about = TextFormat("%.0f A per motor, %dS to %dS, %.1f g.", e.ampPerMotor, e.cellsMin, e.cellsMax, e.mass * 1000);
    }
    if (sel == first + 7) about = "Enter opens the rates. Left and right take another set.";
    footer(editField == 50 ? "Type a name. Enter saves it, Esc cancels."
           : !about.empty() ? about
           : flying         ? "Flown when you resume. A changed stock quad becomes your own copy."
                            : "Changing a stock quad makes a copy of your own.");
  }
  static std::string ratesDir() { return (fs::path(configPath()).parent_path() / "rates").string(); }
  void importRates(const std::string& text, const std::string& from) {
    fpv::Rates r;
    std::string info;
    if (!fpv::ratesFromCli(text, r, info)) return say(info + " Copy the text of \"diff\" or \"dump\" from the Betaflight CLI.");
    std::string n = info.empty() ? "imported" : info.substr(0, 16), base = n;
    for (int k = 2; st.profiles.count(n); k++) n = base + " " + std::to_string(k);
    st.profiles[n] = r;
    st.prof() = n;
    st.save();
    say("Rates read from " + from + ", saved as \"" + n + "\".", true);
  }
  void rates() {
    const float s = u();
    title("RATES");
    fpv::drawText(s * 24, s * 3.5f, s, "for " + cfg().name, {160, 205, 225}, false);
    if (IsFileDropped()) {
      FilePathList l = LoadDroppedFiles();
      if (l.count) {
        std::ifstream f(l.paths[0], std::ios::binary);
        std::string t(2 << 20, 0);
        f.read(t.data(), (std::streamsize)t.size());
        t.resize((size_t)f.gcount());
        importRates(t, GetFileName(l.paths[0]));
      }
      UnloadDroppedFiles(l);
    }
    if (ratesWas.empty()) ratesWas = st.profiles;
    auto& r = st.profiles[st.prof()];
    // Every number has its own box: click it and type, or change it in small steps.
    struct Cell {
      float x, y, w;
      std::string text;
      bool number, on;
      std::function<void(int)> step;    // number: up and down; choice: left and right; button: press
      std::function<void(double)> put;  // a typed number
    };
    std::vector<Cell> cells;
    auto label = [&](float x, float y0, const std::string& t, fpv::Color3 c = {150, 166, 176}, float k = 0.8f) {
      fpv::drawText(x * s, y0 * s, s * k, t, c, false);
    };
    // un: what the box shows for a stored 1; the smallest step is 0.01 stored, as in Betaflight
    auto num = [&](float x, float y0, float& v, float lo, float hi, float un, float st1 = 0.01f) {
      const int dec = st1 * un >= 0.99f ? 0 : st1 * un > 0.05f ? 1 : 2;
      cells.push_back({x, y0, 8.6f, TextFormat("%.*f", dec, v * un), true, true,
                       [&v, lo, hi, st1](int q) { v = fpv::clampv(std::round((v + q * st1) / st1) * st1, lo, hi); },
                       [&v, lo, hi, un, st1](double t) { v = fpv::clampv((float)(std::round(t / un / st1) * st1), lo, hi); }});
    };
    const fpv::Color3 axc[3] = {{255, 100, 84}, {120, 230, 130}, {110, 170, 255}};
    const char* ax[3] = {"Roll", "Pitch", "Yaw"};
    label(4, 7.7f, "Profile", {205, 214, 220}, 1);
    cells.push_back({13, 7.2f, 28, st.prof(), false, true, [&](int q) { st.prof() = other(st.profiles, st.prof(), q); }, {}});
    label(4, 10.3f, "Model", {205, 214, 220}, 1);
    cells.push_back({13,
                     9.8f,
                     28,
                     fpv::kRatesTypeName[r.type],
                     false,
                     true,
                     [&](int q) {
                       static const float start[fpv::kRatesTypes][3] = {
                           {1, .7f, 0}, {.37f, .8f, .5f}, {1, .7f, 0}, {.07f, .67f, 0}, {1, .67f, 0}};  // similar speeds for all
                       const int to = around(r.type, q, fpv::kRatesTypes);
                       if (to == r.type) return;
                       r.type = to;
                       for (int a = 0; a < 3; a++)
                         r.rcRate[a] = start[r.type][0], r.super[a] = start[r.type][1], r.expo[a] = start[r.type][2];
                     },
                     {}});
    static const char* names[fpv::kRatesTypes][3] = {{"RC RATE", "RATE", "RC EXPO"},
                                                     {"RATE", "ACRO+", "EXPO"},
                                                     {"RC RATE", "RATE", "RC CURVE"},
                                                     {"CENTRE", "MAX RATE", "EXPO"},
                                                     {"RC RATE", "MAX RATE", "EXPO"}};
    static const float unit[fpv::kRatesTypes][2] = {{1, 1}, {1000, 100}, {1, 1}, {1000, 1000}, {1, 1000}};
    const float col[4] = {13, 22.4f, 31.8f, 41.2f}, gx = 52.5f;
    float maxRc, maxS;
    fpv::ratesLimits(r.type, maxRc, maxS);
    for (int c = 0; c < 3; c++) label(col[c], 13.1f, names[r.type][c]);
    label(col[3], 13.1f, "MAX DEG/S");
    for (int a = 0; a < 3; a++) {
      const float cy = 14.3f + 2.6f * a;
      fpv::drawRect(s * 4, s * (cy + 0.65f), s * 0.8f, s * 0.8f, axc[a]);
      label(5.6f, cy + 0.6f, ax[a], {205, 214, 220}, 1);
      num(col[0], cy, r.rcRate[a], 0.01f, maxRc, unit[r.type][0]);
      num(col[1], cy, r.super[a], 0, maxS, unit[r.type][1]);
      num(col[2], cy, r.expo[a], 0, 1, 1);
      label(col[3] + 0.5f, cy + 0.6f, TextFormat("%.1f", fpv::betaflightRate(r, a, 1)), axc[a], 1);
    }
    static const char* thr[4] = {"START %", "MID %", "EXPO %", "END %"};
    label(4, 24.1f, "Throttle", {205, 214, 220}, 1);
    for (int c = 0; c < 4; c++) label(col[c], 22.4f, thr[c]);
    num(col[0], 23.5f, r.thrStart, 0, 0.2f, 100);
    num(col[1], 23.5f, r.thrMid, 0, 1, 100);
    num(col[2], 23.5f, r.thrExpo, 0, 1, 100);
    num(col[3], 23.5f, r.thrEnd, 0.25f, 1, 100);
    label(col[0], 27, "MAX ANGLE"), label(col[1], 27, "STRENGTH");
    label(4, 28.7f, "Angle", {205, 214, 220}, 1);
    num(col[0], 28.1f, r.angleLimit, 10, 85, 1, 1);
    num(col[1], 28.1f, r.angleGain, 0, 200, 1, 1);
    label(col[2], 27, "END ANGLE"), label(col[3], 27, "STRENGTH");
    label(col[2] - 0.f, 30.6f, "Horizon mode", {150, 166, 176});
    label(col[0], 30.6f, "Angle mode", {150, 166, 176});
    num(col[2], 28.1f, r.horizonLimit, 10, 250, 1, 1);
    num(col[3], 28.1f, r.horizonGain, 0, 100, 1, 1);
    label(4, 33.1f, "Motor idle %", {205, 214, 220}, 1);
    num(col[1], 32.5f, r.idle, 0.02f, 0.12f, 100, 0.001f);
    const int buttons = (int)cells.size();
    int act = 0;
    static const char* const bt[7] = {"Back", "Undo", "Default", "Save as", "Import", "Export", "Delete"};
    for (int b = 0; b < 7; b++)
      cells.push_back(
          {4 + 10.4f * b, 36.6f, 9.8f, bt[b], false, b != 6 || st.profiles.size() > 1, [&act, b](int) { act = b + 1; }, {}});

    // ---- the boxes ----
    const int n = (int)cells.size();
    sel = std::min(sel, n - 1);
    const bool naming = editField == 0;
    const Vector2 m = GetMousePosition(), md = GetMouseDelta();
    const bool click = IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    std::function<void()> todo;  // carried out after drawing, because it may change what the boxes show
    auto begin = [&] {
      editField = 60;
      edit.clear();
    };
    auto commit = [&] {
      char* end = nullptr;
      const double v = std::strtod(edit.c_str(), &end);
      if (end != edit.c_str() && sel < buttons && cells[sel].put) todo = [f = cells[sel].put, v] { f(v); };
      editField = -1;
    };
    bool fresh = false;
    for (int i = 0; i < n; i++) {
      const Cell& c = cells[i];
      const float x = c.x * s, y0 = c.y * s, w = c.w * s, h = s * 2.2f;
      const bool hov = c.on && m.x >= x && m.x < x + w && m.y >= y0 && m.y < y0 + h, button = i >= buttons;
      if (hov && !naming && editField < 0 && frameNo > 5 && (md.x || md.y)) sel = i;
      if (hov && click && !naming) {
        if (editField == 60) commit();
        const bool was = todo != nullptr;
        sel = i;
        if (!c.number)
          todo = [first = todo, f = c.step, q = !button && m.x < x + s * 2 ? -1 : 1] {
            if (first) first();
            f(q);
          };
        else if (m.x > x + w - s * 3.2f)
          todo = [first = todo, f = c.step, q = m.x > x + w - s * 1.6f ? 1 : -1] {
            if (first) first();
            f(q);
          };
        else if (!was || editField != 60)
          begin(), fresh = true;
      }
      const bool cur = sel == i, typing = cur && editField == 60;
      const float e = std::max(1.f, s * 0.12f);
      fpv::drawRect(x, y0, w, h, cur ? fpv::Color3{255, 150, 70} : fpv::Color3{78, 94, 106});
      fpv::drawRect(x + e, y0 + e, w - 2 * e, h - 2 * e,
                    typing   ? fpv::Color3{60, 44, 30}
                    : button ? fpv::Color3{44, 58, 68}
                             : fpv::Color3{26, 34, 41});
      const fpv::Color3 tc = !c.on ? fpv::Color3{110, 120, 128} : cur ? fpv::Color3{255, 255, 255} : fpv::Color3{190, 218, 232};
      const std::string t = typing ? edit + "_" : i == 0 && naming ? edit + "_" : c.text;
      if (c.number) {
        fpv::drawText(x + s * 0.6f, y0 + s * 0.6f, s, t, tc, false);
        fpv::drawText(x + w - s * 3, y0 + s * 0.6f, s, "-", {255, 170, 100}, false);
        fpv::drawText(x + w - s * 1.5f, y0 + s * 0.6f, s, "+", {255, 170, 100}, false);
      } else {
        fpv::drawText(x + (w - fpv::textWidth(t, s)) / 2, y0 + s * 0.6f, s, t, tc, false);
        if (!button)
          fpv::drawText(x + s * 0.6f, y0 + s * 0.6f, s, "<", {255, 170, 100}, false),
              fpv::drawText(x + w - s * 1.6f, y0 + s * 0.6f, s, ">", {255, 170, 100}, false);
      }
    }
    if (editField == 60 && !fresh) {
      for (int ch = GetCharPressed(); ch; ch = GetCharPressed())
        if (((ch >= '0' && ch <= '9') || ch == '.' || ch == ',') && edit.size() < 5) edit += ch == ',' ? '.' : (char)ch;
      if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !edit.empty()) edit.pop_back();
      const bool tab = IsKeyPressed(KEY_TAB);
      if (tab || menuKey(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) {
        commit();
        if (tab) sel = (sel + 1) % n;
      } else if (menuKey(KEY_ESCAPE))
        editField = -1;
      else if (click && !todo)
        commit();
    } else if (editField < 0 && !fresh) {
      const Cell& c = cells[sel];
      int q = 0;
      for (int ch = GetCharPressed(); ch; ch = GetCharPressed()) {
        if (c.number && editField < 0 && ((ch >= '0' && ch <= '9') || ch == '.')) begin();
        if (editField == 60 && ((ch >= '0' && ch <= '9') || ch == '.')) edit += (char)ch;
        if (ch == '+') q = 1;
        if (ch == '-') q = -1;
      }
      const float wh = GetMouseWheelMove();
      if (wh && c.number) q = wh > 0 ? 1 : -1;
      if (IsKeyPressed(KEY_PAGE_UP) || IsKeyPressedRepeat(KEY_PAGE_UP)) q = 1;
      if (IsKeyPressed(KEY_PAGE_DOWN) || IsKeyPressedRepeat(KEY_PAGE_DOWN)) q = -1;
      if (q && c.number)
        todo = [f = c.step, q = q * (IsKeyDown(KEY_LEFT_SHIFT) ? 10 : 1)] { f(q); };
      else if (editField < 0 && menuKey(KEY_ENTER)) {
        if (c.number)
          begin();
        else if (c.on)
          todo = [f = c.step] { f(1); };
      }
      if (editField < 0) {  // arrow keys go to the nearest box in that direction, or change a choice
        auto key = [](int k) { return menuKey(k); };
        const int dx = key(KEY_RIGHT) - key(KEY_LEFT), dy = key(KEY_DOWN) - key(KEY_UP);
        if (dx && sel < 2)
          todo = [f = c.step, dx] { f(dx); };
        else if (dx || dy) {
          float best = 1e9f;
          int to = sel;
          for (int i = 0; i < n; i++) {
            const float ex = cells[i].x + cells[i].w / 2 - c.x - c.w / 2, ey = cells[i].y - c.y;
            const float along = dx ? ex * dx : ey * dy, off = std::fabs(dx ? ey : ex);
            if (i == sel || !cells[i].on || along < 0.5f || (dx && off > 1)) continue;
            const float cost = dx ? along : along * 20 + off;
            if (cost < best) best = cost, to = i;
          }
          sel = to;
        }
        if (menuKey(KEY_ESCAPE)) act = 1;
      }
    }

    // ---- graphs: stick to turn rate, and the throttle; the dots are the sticks right now ----
    auto graph = [&](float y0, float w, float h) {
      fpv::drawRect(gx * s, y0 * s, w * s, h * s, {26, 34, 41});
      fpv::drawRect((gx + w / 2) * s, y0 * s, 1, h * s, {86, 102, 114});
      fpv::drawRect(gx * s, (y0 + h / 2) * s, w * s, 1, {86, 102, 114});
    };
    auto dot = [&](float y0, float w, float h, float px, float py, float size, fpv::Color3 c) {  // px, py: 0..1
      fpv::drawRect((gx + px * w) * s - size * s / 2, (y0 + (1 - py) * h) * s - size * s / 2, size * s, size * s, c);
    };
    const float gw = std::min(23.5f, W / s - gx - 3), gh = 14, ty = 23.5f, th = 11.5f;
    if (gw > 8) {
      float top = 1;
      for (int a = 0; a < 3; a++) top = std::max(top, fpv::betaflightRate(r, a, 1));
      graph(7.2f, gw, gh);
      const int hot = sel >= 2 && sel < 11 ? (sel - 2) / 3 : -1;
      for (int o = 0; o < 3; o++) {
        const int a = hot < 0 ? 2 - o : (hot + 1 + o) % 3;  // the axis being changed lies on top
        for (int q = 0; q <= 240; q++)
          dot(7.2f, gw, gh, q / 240.f, 0.5f + fpv::betaflightRate(r, a, q / 120.f - 1) / top * 0.49f, hot == a ? 0.34f : 0.2f,
              axc[a]);
      }
      const float in[3] = {rc.roll, rc.pitch, rc.yaw};
      for (int a = 0; a < 3; a++)
        if (std::fabs(in[a]) > 0.01f)
          dot(7.2f, gw, gh, (in[a] + 1) / 2, 0.5f + fpv::betaflightRate(r, a, in[a]) / top * 0.49f, 0.9f, axc[a]);
      label(gx + 0.5f, 7.8f, TextFormat("%.0f deg/s", top), {230, 236, 240});
      graph(ty, gw, th);
      for (int q = 0; q <= 160; q++)
        dot(ty, gw, th, q / 160.f, fpv::throttleOut(r, q / 160.f) * 0.98f + 0.01f, 0.24f, {255, 190, 120});
      if (rc.throttle > 0.005f)
        dot(ty, gw, th, rc.throttle, fpv::throttleOut(r, rc.throttle) * 0.98f + 0.01f, 0.9f, {255, 122, 26});
      label(gx + 0.5f, ty + 0.6f, "throttle", {230, 236, 240});
    }
    footer(naming                 ? "Type a name for the new profile, then Enter."
           : editField == 60      ? "Type the number. Enter takes it, Tab goes on to the next box, Esc cancels."
           : sel == 0 || sel == 1 ? "Left and right choose. Each quad keeps its own profile."
           : sel == buttons + 4   ? "Copy the Betaflight CLI text first (diff or dump), or drop a file here."
           : sel == buttons + 5   ? "Copies the rates as text for the Betaflight CLI."
           : sel < buttons        ? "Click a number and type it. + and - or the mouse wheel: small steps."
                                  : "Everything is saved by itself. Undo goes back to how it was before.");
    if (naming) {
      std::string nn;
      if (textField(0, nn, 20) && !nn.empty()) {
        const fpv::Rates c = st.profiles[st.prof()];
        st.profiles[nn] = c;
        st.prof() = nn;
        st.save();
      }
    }
    if (todo) {
      todo();
      r.thrStart = std::min(r.thrStart, r.thrEnd - 0.05f);
      if (!act) st.save();
    }
    switch (act) {
      case 1:
        ratesWas.clear();
        return back();
      case 2:
        st.profiles = ratesWas;
        st.save();
        say("Back to how the rates were when you opened this screen.", true);
        break;
      case 3:
        st.profiles[st.prof()] =
            Settings::stockProfiles().count(st.prof()) ? Settings::stockProfiles()[st.prof()] : fpv::betaflightDefaultRates();
        st.save();
        say("Default values set. Undo brings yours back.", true);
        break;
      case 4:
        editField = 0;
        edit = "";
        while (GetCharPressed()) {}
        break;
      case 5: {
        const char* t = GetClipboardText();
        importRates(t ? t : "", "the clipboard");
        break;
      }
      case 6: {
        std::string t = fpv::ratesToCliText(st.profiles[st.prof()], st.prof()), f = st.prof();
        SetClipboardText(t.c_str());
        for (char& c : f)
          if (!std::isalnum((unsigned char)c)) c = '_';
        std::error_code e;
        fs::create_directories(ratesDir(), e);
        f = ratesDir() + "/" + f + ".txt";
        std::ofstream(f) << t;
        say("Copied. Also saved as " + f, true);
        break;
      }
      case 7:
        st.profiles.erase(st.prof());
        st.save();
        break;
    }
  }
  std::map<std::string, fpv::Rates> ratesWas;  // for Undo
  bool bindNeg = false;
  static int anyKey() {
    for (int m = MOUSE_BUTTON_RIGHT; m <= MOUSE_BUTTON_EXTRA; m++)  // left only chooses things in the menus
      if (IsMouseButtonPressed(m)) return fpv::kMouseKey + m;
    return GetKeyPressed();
  }
  int calmNoise = 0;                        // the setting to go back to when the static key switches it off
  bool bindAdd = false, bindFresh = false;  // add to what is there; nothing arrived yet
  void freeKey(int k) {                     // one key does one thing
    for (int c = 0; c < fpv::kChannels; c++) {
      auto& b = binds.ch[c];
      bool had = false;
      auto take = [&](fpv::Binding& o) {
        for (int* v : {&o.keyPos, &o.keyNeg})
          if (*v == k) *v = 0, had = true;
      };
      take(b);
      for (auto& o : b.also) take(o);
      tidyBind(b);
      if (had && c != bindCh) say(std::string("That key was \"") + fpv::kChannelName[c] + "\" before.");
    }
  }
  static void tidyBind(fpv::Binding& b) {
    for (size_t i = 0; i < b.also.size();) b.also[i].empty() ? void(b.also.erase(b.also.begin() + i)) : void(i++);
    if (b.empty() && !b.also.empty()) {
      auto rest = b.also;
      b = rest[0];
      b.also.assign(rest.begin() + 1, rest.end());
    }
  }
  // Where the new input goes: over everything that was there, or next to it.
  fpv::Binding& bindTarget() {
    auto& b = binds.ch[bindCh];
    if (bindFresh) {
      bindFresh = false;
      if (wizard >= 0)
        b.axis = b.button = -1, b.also.clear();  // the steps ask for the controller, keys stay
      else if (!bindAdd)
        b = {};
      else if (!b.empty())
        b.also.push_back({});
    }
    return bindAdd && !b.also.empty() ? b.also.back() : b;
  }
  void ask(int c, bool add) {
    msg.clear();
    bindNeg = false, bindAdd = add, bindFresh = true;
    bindCh = c;
    padBase = pad;
    bindT = GetTime();
    while (GetKeyPressed()) {}
  }
  // ---- the keyboard as a picture: keys_ui.h ----
  int keyPick = 0;  // the key that gets a new task
  const struct KeyJob* jobOf(int key) const;
  void giveKey(int key, const struct KeyJob*);
  void keysScreen();
  void assign() {
    float s = u(), y = s * 8.6f, d = s * 2.12f;
    title("ASSIGN KEYS");
    fpv::drawText(s * 4, s * 6.2f, s, bindKey.substr(0, 40), {160, 205, 225}, false);
    const bool sticks = pad.present;
    bool took = false;  // this frame's key or click was the answer, not a choice in the list
    if (bindCh >= 0) {
      bool stick = bindCh < 4, done = false;
      if (IsKeyPressed(KEY_ESCAPE) || (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && wizard < 0)) {
        took = IsKeyPressed(KEY_ESCAPE);  // a click goes on to the line it hits
        bindCh = wizard = -1;
        bindNeg = false;
      } else {
        size_t m = 0;
        float best = 0.6f;  // the axis that moved most
        for (size_t i = 0; sticks && i < pad.axes.size() && i < padBase.axes.size(); i++)
          if (std::fabs(pad.axes[i] - padBase.axes[i]) > best)
            best = std::fabs(pad.axes[i] - padBase.axes[i]), m = i, done = true;
        if (done) {
          auto& b = bindTarget();
          b.axis = (int)m;
          b.invert = pad.axes[m] < padBase.axes[m];
          b.button = -1;
          if (wizard >= 0 && bindCh == fpv::kThrottle) binds.throttleFromCentre = std::fabs(padBase.axes[m]) < 0.4f;
        }
        if (!done)
          for (size_t i = 0; sticks && i < pad.buttons.size() && i < padBase.buttons.size(); i++)
            if (pad.buttons[i] && !padBase.buttons[i] && !stick) {
              auto& b = bindTarget();
              b.button = (int)i;
              b.axis = -1;
              done = true;
              break;
            }
        if (!done && wizard < 0 && GetTime() - bindT > 0.2)
          if (int k = anyKey()) {
            freeKey(k);
            auto& b = bindTarget();
            (bindNeg ? b.keyNeg : b.keyPos) = k;
            took = true;
            if (stick && !bindNeg) {  // then the key for the other direction
              bindNeg = true;
              bindT = GetTime();
              saveBinds();
            } else
              done = true;
          }
        if (done) {
          saveBinds();
          bindCh = -1;
          bindNeg = false;
          padBase = pad;
          bindT = GetTime();
          if (wizard >= 0 && (wizard += wizard == fpv::kYaw ? 2 : 1) > fpv::kMode) {
            wizard = -1;
            say("Controller set up. Check the bars, then go back and fly.", true);
          }
        }
      }
    } else if (wizard >= 0) {  // wait until the sticks are at rest before asking for the next channel
      if (IsKeyPressed(KEY_ESCAPE)) wizard = -1;
      for (size_t i = 0; i < pad.axes.size() && i < padBase.axes.size(); i++)
        if (std::fabs(pad.axes[i] - padBase.axes[i]) > 0.05f) {
          padBase = pad;
          bindT = GetTime();
        }
      if (wizard >= 0 && GetTime() - bindT > 0.5) bindCh = wizard, bindAdd = false, bindFresh = true;
    }
    static const char* kAsk[] = {"push ROLL fully right",
                                 "push PITCH fully forward",
                                 "push THROTTLE fully up",
                                 "push YAW fully right",
                                 "flip the ARM switch or press a button",
                                 "flip the MODE switch",
                                 "move a switch or press a button",
                                 "move a switch or press a button",
                                 "move a switch or press a button",
                                 "move a switch or press a button",
                                 "move a switch or press a button",
                                 "move a switch or press a button",
                                 "move a switch or press a button"};
    static_assert(sizeof kAsk / sizeof *kAsk == fpv::kChannels, "one question for every channel");
    static const char* kKeys[2][4] = {
        {"key to ROLL RIGHT", "key to TILT FORWARD", "key for THROTTLE UP", "key to TURN RIGHT"},
        {"now the key to ROLL LEFT", "now the key to TILT BACK", "now THROTTLE DOWN", "now the key to TURN LEFT"}};
    int i = 0;
    for (int c = 0; c < fpv::kChannels; c++) {
      const int at = i++;
      bool wait = bindCh == c;
      const bool idle = bindCh < 0 && wizard < 0;
      const std::string have = fpv::describe(binds.ch[c], c < 4, sticks, xbox());
      // A small + behind what is assigned adds another one.
      bool plus = false;
      float px = 0;
      if (idle && !binds.ch[c].empty() && binds.ch[c].also.size() < 3) {
        px = std::min(s * 28 + fpv::textWidth(have, s) + s * 1.2f, s * 55);
        const Vector2 m = GetMousePosition();
        plus = m.x > px - s * 0.6f && m.x < px + s * 1.6f && m.y >= y - s * 0.5f && m.y < y + s * 1.5f;
      }
      int r = row(at, y, fpv::kChannelName[c],
                  wait ? (sticks && !bindNeg ? kAsk[c]
                          : c < 4            ? kKeys[bindNeg][c]
                                             : "press a key")
                  : mouse() && c == fpv::kYaw
                      ? "MOUSE" + (binds.ch[c].keyPos ? ", " + fpv::describe(binds.ch[c], true, false) : std::string())
                      : have,
                  false);
      if (px > 0 && bindCh < 0) {
        fpv::drawRect(px - s * 0.35f, y - s * 0.35f, s * 1.7f, s * 1.7f,
                      plus ? fpv::Color3{224, 123, 40} : fpv::Color3{52, 68, 79});
        fpv::drawText(px, y, s, "+", {240, 244, 246}, false);
      }
      if (!took && bindCh < 0 && wizard < 0 && sel == at && (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE))) {
        binds.ch[c] = {};
        saveBinds();
      }
      if (r == 2 && !took) { ask(c, plus); }
      if (idle && !took && sel == at && (IsKeyPressed(KEY_INSERT) || IsKeyPressed(KEY_KP_ADD))) ask(c, true);
      if (c < 4) {
        float v = c == 0 ? rc.roll : c == 1 ? rc.pitch : c == 2 ? rc.throttle * 2 - 1 : rc.yaw, x = s * 58, w = s * 12;
        if (x + w < W) {
          fpv::drawRect(x, y + s * 0.3f, w, s * 0.4f, {60, 74, 84});
          fpv::drawRect(x + (v + 1) / 2 * w - s * 0.3f, y, s * 0.6f, s, {224, 123, 40});
        }
      }
      y += d;
    }
    const int act = buttons(i, {{"Back"}, {"Restore defaults"}});
    if (act == 1) {
      binds = stockBinds();
      saveBinds();
    }
    if (act == 0) return back();
    nav(i);
    footer(bindCh >= 0 || wizard >= 0 ? "Esc cancels" : "Click: a new one instead.   +: one more.   Delete: remove it.");
  }
  void controls() {
    std::vector<Opt> o{{"Fly with", flyWith(), [&](int k) { switchControl(k); },
                        pad.present    ? "Your controller flies. Left and right switch to the keyboard."
                        : st.keys == 1 ? "WASD tilts, the mouse turns, SPACE is the throttle."
                        : st.keys == 3 ? "WASD tilts, left and right arrows turn, SPACE is the throttle."
                        : st.keys      ? "Arrow keys tilt, W and S throttle, A and D turn."
                                       : "Plug in a controller, or press left and right to choose the keyboard."}};
    if (pad.present) {
      o.push_back({"Set up step by step", "...",
                   [&](int) {
                     go(Screen::Assign);
                     wizard = 0;
                     padBase = pad;
                     bindT = GetTime();
                     say("Throttle down, switches off, let go of the sticks. Then follow the text next to each channel.", true);
                   },
                   "For a new radio or gamepad. EdgeTX radios: choose USB Joystick on the radio."});
      o.push_back({binds.cal.empty() ? "Calibrate sticks" : "Calibrate sticks again", "...",
                   [&](int) {
                     calStep = 0;
                     calib.start(pad);
                     go(Screen::Calibrate);
                   },
                   "When a stick does not reach its ends or does not rest in the middle."});
    }
    if (mouse()) o.push_back({"Mouse speed", pct(st.mouseSpeed), [&](int r) { st.mouseSpeed += r * 10; }, ""});
    if (spring())
      o.push_back({"Letting go of throttle", st.mouseSink ? "sinks slowly" : "cuts the throttle",
                   [&](int) { st.mouseSink = !st.mouseSink; }, ""});
    o.push_back({"Arming", st.handArm ? "by hand" : "automatic", [&](int) { st.handArm = !st.handArm; },
                 !st.handArm   ? "Throttle down starts a countdown, a landing stops the motors."
                 : pad.present ? "Left stick down and right: start. Down and left: stop. Or " + armKey() + "."
                               : armKey() + " starts and stops the motors."});
    o.push_back({"Keyboard", "...", [&](int) { go(Screen::Keys); }, "Layouts to choose from, and a picture of what every key does."});
    o.push_back({"Assign keys", "...", [&](int) { go(Screen::Assign); }, "Change what every stick, switch and key does."});
    if (pad.present) {
      o.push_back({"Throttle", binds.throttleFromCentre ? "zero at stick centre" : "zero at stick bottom",
                   [&](int) { binds.throttleFromCentre = !binds.throttleFromCentre, saveBinds(); },
                   "Centre is for gamepads whose stick springs back.", true});
      o.push_back({"Deadband", TextFormat("%.0f%%", binds.deadband * 100),
                   [&](int r) { binds.deadband = fpv::clampv(binds.deadband + r * 0.01, 0.0, 0.2), saveBinds(); },
                   "Ignores small movements around the middle.", true});
    }
    options("CONTROLS", o, nullptr);
    if (scr != Screen::Controls) return;
    const float s = u(), w = s * 16;  // what arrives right now
    float y = H - s * 16.6f;
    const float v[4] = {rc.roll, rc.pitch, rc.throttle * 2 - 1, rc.yaw};
    for (int c = 0; c < 4; c++, y += s * 1.7f) {
      fpv::drawText(s * 30, y, s, fpv::kChannelName[c], {160, 172, 180}, false);
      fpv::drawRect(s * 46, y + s * 0.3f, w, s * 0.4f, {60, 74, 84});
      fpv::drawRect(s * 46 + (v[c] + 1) / 2 * w - s * 0.3f, y, s * 0.6f, s, {224, 123, 40});
    }
  }
  std::string armKey() {
    return binds.ch[fpv::kArm].empty() ? "a key you assign" : fpv::describe(binds.ch[fpv::kArm], false, pad.present, xbox());
  }
  static std::string pct(int v) { return std::to_string(v) + "%"; }
  static std::string onoff(bool v) { return v ? "on" : "off"; }
  template <class T>
  static T next(std::vector<T> v, T cur, int d) {
    size_t k = 0;
    for (size_t i = 0; i < v.size(); i++)
      if (std::fabs(double(v[i]) - double(cur)) < std::fabs(double(v[k]) - double(cur))) k = i;
    return v[held((int)k, d, (int)v.size())];
  }
  struct Opt {
    std::string name, value;
    std::function<void(int)> change;
    std::string help;
    bool more = false;  // only shown after "More options"
  };
  void options(const char* t, const std::vector<Opt>& all, void (App::*apply)(), float top = 8) {
    std::vector<const Opt*> o;
    int rare = 0, toggle = -1;
    for (auto& x : all)
      if (!x.more) o.push_back(&x);
    for (auto& x : all) rare += x.more;
    if (rare) toggle = (int)o.size(), o.push_back(nullptr);
    if (expand)
      for (auto& x : all)
        if (x.more) o.push_back(&x);
    const float s = u(), d = std::min(s * 2.4f, (H - s * (9.6f + top)) / float(o.size()));
    float y = s * top;
    title(t);
    std::string help;
    for (int i = 0; i < (int)o.size(); i++, y += d) {
      if (i == toggle) {
        if (row(i, y, expand ? "Fewer options" : "More options", expand ? "" : std::to_string(rare) + " more", false) == 2)
          expand = !expand;
        continue;
      }
      if (int r = row(i, y, o[i]->name, o[i]->value, o[i]->value != "...")) {
        const Screen was = scr;
        o[i]->change(r);
        if (scr != was) return;  // opened another page
        if (apply) (this->*apply)();
        st.clampAll();
        st.save();
      }
      if (sel == i) help = o[i]->help;
    }
    int n = (int)o.size();
    if (backButton(n)) return back();
    nav(n);
    footer(help.empty() ? "Left and right change a value. Esc goes back." : help);
  }
  static constexpr const char* kGfx[] = {"low", "medium", "high", "super", "custom", "ultra", "extreme", "extreme performance"};
  void settings() {
    const float s = u(), d = s * 2.35f;
    float y = s * 8;
    int i = 0;
    title("SETTINGS");
    auto page = [&](const char* name, const std::string& what, Screen to) {
      const bool r = row(i++, y, name, what, false) == 2;
      y += d;
      if (r) go(to);
      return r;
    };
    if (page("Controls", flyWith(), Screen::Controls)) return;
    if (page("Rates", st.prof(), Screen::Rates)) return;
    if (page("Graphics", kGfx[st.gfx], Screen::Graphics)) return;
    if (page("Camera and OSD", std::to_string(st.fov) + " deg view, " + std::to_string(tilt()) + " deg tilt", Screen::View))
      return;
    if (page("Sound", pct(st.volMaster), Screen::Sound)) return;
    if (page("Damage, battery, wind", st.rules.god ? "god mode" : "for flying offline", Screen::Flight)) return;
    if (!kWeb && !net && page("Online", st.name, Screen::Server)) return;
    if (page("Updates", std::string("version ") + fpv::kVersion, Screen::Updates)) return;
    if (!kWeb) {
      const bool report = row(i++, y, "Report a problem", "all logs in one file", false) == 2;
      y += d;
      if (report) {
        const std::string f = fpv::makeReport();
        if (f.empty()) return say("The report could not be written.");
        OpenURL(fs::path(f).parent_path().string().c_str());
        return say("Send the file ARKIZA-report.txt from the folder that just opened.", true);
      }
    }
    const int act = buttons(i, {{"Back"}, {"Reset settings", true, true}});
    if (act == 1) {
      Settings n;
      n.updates = st.updates;
      std::vector<json> v;
      n.prefs([&](const char*, auto& x) { v.push_back(x); });
      size_t k = 0;
      st.prefs([&](const char*, auto& x) { x = v[k++]; });
      st.rules = {};
      applyVideo();
      applySound();
      st.save();
      say("Settings are back to standard.", true);
    }
    if (act == 0) return back();
    nav(i);
    footer(sel == i - 1 ? "Everything as on the first day. Controls, rates and server stay." : "Everything is saved on this computer.");
  }
  // A change to a single effect turns the chosen level into the pilot's own.
  std::function<void(int)> own(std::function<void(int)> f) {
    return [this, f](int r) {
      const fpv::Look was = st;
      auto all = [](fpv::LookValues v) {
        std::vector<int> o;
        v.each("", [&](const char*, auto& x) { o.push_back(int(x)); });
        return o;
      };
      st.touch(), f(r);
      if (all(st) == all(was)) static_cast<fpv::Look&>(st) = was;  // already at the end: nothing changed
    };
  }
  Opt level(const char* name, int& v, std::vector<const char*> names, const char* help) {
    const int n = (int)names.size();
    return {name, names[fpv::clampv(v, 0, n - 1)], own([&v, n](int r) { v = held(v, r, n); }), help};
  }
  Opt sw(const char* name, bool& v, const char* help) {
    return {name, onoff(v), own([&v](int) { v = !v; }), help};
  }
  Opt num(const char* name, int& v, std::vector<int> steps, const char* unit, const char* help) {
    return {name, std::to_string(v) + unit, own([this, &v, steps](int r) { v = next<int>(steps, v, r); }), help};
  }
  void levels() {  // all of them side by side
    const float s = u(), k = s * 0.92f;
    float x = s * 4;
    const Vector2 m = GetMousePosition();
    for (int l : st.kOrder) {
      if (l == fpv::kOwnLook && st.gfx != l && !st.ownKept()) continue;
      const bool on = st.gfx == l, ice = l == fpv::kFrozen;
      const std::string t = kGfx[l];
      const float w = fpv::textWidth(t, k) + s * 1.2f, y = s * 7.2f, h = s * 2.2f;
      const bool hov = m.x >= x && m.x < x + w && m.y >= y && m.y < y + h;
      const fpv::Color3 c = ice ? fpv::Color3{150, 84, 224} : fpv::Color3{224, 123, 40};
      fpv::drawRect(x, y, w, h, on ? c : hov ? fpv::Color3{62, 76, 88} : fpv::Color3{38, 50, 60});
      if (!on && ice) fpv::drawRect(x, y + h - s * 0.18f, w, s * 0.18f, c);
      fpv::drawText(x + s * 0.6f, y + s * 0.6f, k, t, on ? fpv::Color3{255, 255, 255} : ice ? fpv::Color3{196, 150, 250} : fpv::Color3{205, 214, 220}, false);
      if (hov && !on && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) st.level(l), st.gfxAuto = false, videoLater(), st.clampAll(), st.save();
      x += w + s * 0.4f;
    }
  }
  void graphics() {
    std::vector<Opt> o{
        {"Quality", kGfx[st.gfx], [&](int r) { st.next(r); },
         st.gfx == fpv::kExtremePlus ? "Traces rays of light. For strong graphics cards only, far slower than Ultra."
         : st.gfx == fpv::kFrozen    ? "Ultra, painted while loading, so light to fly. Factory and maps with a 2."
                                     : "Sets everything below as well. Loads when you leave this menu."},
        {"Look", st.game ? "game" : "realistic", [&](int) { st.game = !st.game; },
         "Photographs or painted. The five original maps are always painted, Neon District never."},
        {"Display", st.fullscreen ? "borderless, whole screen" : "window", [&](int) { st.fullscreen = !st.fullscreen; },
         "F11 or Alt+Enter also switches."},
        {"Screen or goggles", screenName(st.screen),
         [&](int r) {
           st.screen = around(st.screen, r, std::max(screens, st.screen) + 1);
           if (st.screen) st.fullscreen = true;
         },
         "Goggles with HDMI and USB-C display glasses are screens too."},
        {"Render resolution", pct(st.scale),
         own([&](int r) { st.scale = next<int>({40, 50, 60, 70, 80, 90, 100, 125, 150, 200}, st.scale, r); }),
         "Lower this first if flying is not smooth. Above 100% smooths every edge."},
        {"Frame rate limit", st.fpsLimit ? std::to_string(st.fpsLimit) + " fps" : "none",
         [&](int r) { st.fpsLimit = next<int>({0, 60, 75, 90, 120, 144, 165, 240, 360}, st.fpsLimit, r); }, ""},
        {"Vertical sync", onoff(st.vsync), [&](int) { st.vsync = !st.vsync; },
         "Off gives the lowest delay but the picture can tear.", true},
        {"View distance", pct(st.range), own([&](int r) { st.range = next<int>({40, 60, 80, 100}, st.range, r); }), "", true},
        {"Edge smoothing", onoff(st.msaa), own([&](int) { st.msaa = !st.msaa; }),
         "Takes effect the next time the program starts.", true},
        {"FPS on screen", onoff(st.showFps), [&](int) { st.showFps = !st.showFps; },
         "Pictures per second, top right while you fly."}};
    if (st.enhanced()) {
      o.push_back({"Light and shadow", "...", [&](int) { go(Screen::Light); },
                   "Shadows, global illumination, occlusion, light shafts.", true});
      o.push_back({"Surfaces and nature", "...", [&](int) { go(Screen::Surface); },
                   "Textures, relief, trees, grass, water, particles.", true});
      o.push_back(
          {"Picture effects", "...", [&](int) { go(Screen::Picture); }, "Glow, exposure, sharpness, motion blur, lens.", true});
    } else {
      o.push_back({"Shadows", onoff(st.shadows), own([&](int) { st.shadows = !st.shadows; }), "", true});
      o.push_back({"Surface textures", onoff(st.textures), own([&](int) { st.textures = !st.textures; }),
                   "Patterns on ground, walls, roofs, leaves and water.", true});
      o.push_back({"Grass and flowers", onoff(st.detail), own([&](int) { st.detail = !st.detail; }), "", true});
    }
    levels();
    options("GRAPHICS", o, &App::videoLater, 11.5f);
  }
  void light() {
    auto& h = st.hd;
    options(
        "LIGHT AND SHADOW",
        {level("Shadows", h.shadows, {"off", "simple", "soft", "soft, real penumbra", "penumbra and contact"},
               "Contact adds the fine shadows of blades, joints and small things."),
         num("Shadow detail", h.shadowSize, {1024, 2048, 4096}, " px", ""),
         level("Global illumination", h.gi, {"off", "normal", "fine", "finest"},
               "Light that bounces off ground and walls. Calculated in the background."),
         sw("Ray traced shadows", h.rayShadows, "Sharp where things touch, softer with distance, also from drones. For strong graphics cards."),
         level("Ray traced mirrors", h.rayMirrors, {"off", "half size", "full size"},
               "Water, puddles, glass and metal show the real surroundings. For strong graphics cards."),
         sw("Ray traced close light", h.rayLight, "Things darken and colour what is right next to them. For strong graphics cards."),
         level("Ambient occlusion", h.ao, {"off", "low", "medium", "high", "full size"}, "Darker corners and contact shadows."),
         level("Volumetric light", h.rays, {"off", "low", "medium", "high", "extreme"},
               "Shafts of sunlight in the air. Needs shadows."),
         num("Ground mist and dust", h.mist, {0, 25, 50, 75, 100}, "%", "Thin haze near the ground and in halls. Needs volumetric light."),
         sw("Cloud shadows", h.cloudShadows, "Drift over the land. Only with ray tracing."),
         sw("Subsurface scattering", h.sss, "Leaves and grass glow when the sun is behind them.")},
        &App::videoLater);
  }
  void surface() {
    auto& h = st.hd;
    options(
        "SURFACES AND NATURE",
        {sw("Procedural textures", h.textures, ""),
         num("Texture detail", h.texSize, {256, 512, 1024, 2048}, " px", "2048 needs about 1 GB of video memory."),
         level("Displacement", h.displacement, {"off", "normal", "fine", "finest", "finest, own shadows"}, "Stones and joints with real depth."),
         num("Wet ground", h.rain, {0, 25, 50, 75, 100}, "%", "Puddles and damp stone after the rain. Only on photographic maps with ray traced mirrors."),
         level("Fine detail", h.fine, {"off", "grass", "crisp", "finest"},
               "Thin grass blades and rock far away, then sharp sun shadows and steady edges, then grain close up."),
         sw("Texture splatting", h.splat, "Grass, earth, rock and paths blend into each other."),
         sw("Edge wear", h.wear, "Chipped and worn edges."),
         sw("Alpha masks", h.masks, "Cut-out leaves. Off also removes grass and fractal trees."),
         level("Fractal trees", h.trees, {"off", "normal", "detailed", "detailed far away"}, "Trees grown branch by branch."),
         level("Grass", h.grass, {"off", "low", "medium", "high", "very high", "super", "densest"}, ""),
         sw("Wind", h.wind, "Moves leaves and grass."), level("Water", h.water, {"flat", "flow map", "flow and turbulence"}, ""),
         level("Reflections", h.reflections, {"sky only", "half size", "full size"}, "Mirror image of the world in the water."),
         level("Particles", h.particles, {"off", "few", "normal", "many", "very many"},
               "Pollen, falling leaves, prop wash dust, spray, soft smoke.")},
        &App::videoLater);
  }
  void picture() {
    auto& h = st.hd;
    std::vector<int> p{0, 25, 50, 75, 100};
    options("PICTURE",
            {sw("Realistic look", h.photo, "Natural colours, weathered walls and the light response of a camera."),
             level("Clouds", h.clouds, {"off", "flat", "volumetric", "volumetric, fine"}, ""),
             num("Glow", h.bloom, {0, 25, 40, 50, 75, 100, 150, 200}, "%", ""),
             num("Exposure", h.exposure, {50, 60, 70, 80, 90, 100, 110, 120, 140, 160, 200}, "%", ""),
             num("Sharpen", h.sharpen, p, "%", ""), num("Motion blur", h.blur, p, "%", ""),
             num("Lens effects", h.lens, p, "%", "Colour fringes, dark corners and grain of a small camera."),
             sw("Edge smoothing", h.fxaa, "")},
            &App::videoLater);
  }
  void view() {
    options("CAMERA AND OSD",
            {{"Field of view", std::to_string(st.fov) + " deg", [&](int r) { st.fov += (IsKeyDown(KEY_LEFT_SHIFT) ? 1 : 5) * r; },
              "Measured from top to bottom, 50 to 130. Hold Shift for single degrees."},
             {"Camera tilt", std::to_string(tilt()) + " deg",
              [&](int r) { st.tiltFor[st.quad] = fpv::clampv(tilt() + r * (IsKeyDown(KEY_LEFT_SHIFT) ? 5 : 1), 0, 80); },
              "In flight: up and down arrows with a controller, Page Up and Down with the keyboard."},
             {"OSD layout",
              st.osdHide & fpv::kHideAll ? "off"
                                         : std::vector<const char*>{"classic", "minimal", "racing", "everything"}[st.osdStyle],
              [&](int r) {
                const int k = around(st.osdHide & fpv::kHideAll ? 4 : st.osdStyle, r, 5);
                st.osdHide = k == 4 ? st.osdHide | fpv::kHideAll : st.osdHide & ~fpv::kHideAll;
                if (k < 4) st.osdStyle = k;
              },
              ""},
             {"Centre pointer",
              std::vector<const char*>{"classic", "dot", "cross", "open cross", "wings", "circle", "chevron", "none"}[st.pointer],
              [&](int r) { st.pointer = around(st.pointer, r, 8); }, ""},
             {"Video static",
              st.noise == 1   ? "off"
              : st.noise == 2 ? "analogue, always"
                              : "only when damaged",
              [&](int r) { st.noise = held(st.noise, r, 3); },
              "The static key switches it in flight. Always: snow, tearing and lost colours far from the start, behind walls and hills, like a real analogue link. "
              "Off keeps the picture clean even after a crash."},
             {"Show stick inputs", onoff(st.sticks), [&](int) { st.sticks = !st.sticks; },
              "Draws both sticks in flight, for a controller and for keyboard and mouse."},
             {"OSD details", "...", [&](int) { go(Screen::Osd); }, "Size, colour, units, and what is shown."},
             {"Picture shape",
              st.shape == 1   ? "4:3"
              : st.shape == 2 ? "16:9"
                              : "fill the window",
              [&](int r) { st.shape = around(st.shape, r, 3); }, "4:3 looks like classic analogue goggles.", true},
             {"Damage shake", pct(st.shake), [&](int r) { st.shake += 25 * r; }, "", true}},
            nullptr);
  }
  void osdScreen() {
    auto bit = [&](int b) { return onoff(!(st.osdHide & b)); };
    auto flip = [&](int b) { return [this, b](int) { st.osdHide ^= b; }; };
    options("OSD DETAILS",
            {{"OSD colour", std::vector<const char*>{"white", "green", "amber", "cyan"}[st.osdColor],
              [&](int r) { st.osdColor = around(st.osdColor, r, 4); }, ""},
             {"OSD text size", pct(st.osdSize), [&](int r) { st.osdSize += 5 * r; }, ""},
             {"Units", st.imperial ? "mph and feet" : "km/h and metres", [&](int) { st.imperial = !st.imperial; }, ""},
             {"Low battery warning", TextFormat("%.1f V per cell", st.warnCell), [&](int r) { st.warnCell += 0.1 * r; }, ""},
             {"Horizon",
              st.osdHide & fpv::kHideHorizon ? "off" : std::vector<const char*>{"narrow", "wide", "solid bars"}[st.horizon],
              [&](int r) {
                int k = around(st.osdHide & fpv::kHideHorizon ? 3 : st.horizon, r, 4);
                st.osdHide = k == 3 ? st.osdHide | fpv::kHideHorizon : st.osdHide & ~fpv::kHideHorizon;
                if (k < 3) st.horizon = k;
              },
              ""},
             {"OSD area", pct(st.osdArea), [&](int r) { st.osdArea += 5 * r; }, "Smaller moves the numbers towards the middle."},
             {"Lap times", bit(fpv::kHideLaps), flip(fpv::kHideLaps), ""},
             {"Next medal", onoff(st.medalLine), [&](int) { st.medalLine = !st.medalLine; },
              "How far away it is during a lap, with the lap times."},
             {"Link quality", bit(fpv::kHideLink), flip(fpv::kHideLink), ""},
             {"Damage picture", bit(fpv::kHideDamage), flip(fpv::kHideDamage), "Appears when something is damaged."}},
            nullptr);
  }
  std::vector<std::pair<double, fpv::Chime>> tryOut;  // what the sound page plays: seconds, sound
  double tryT = 0;
  void sound() {
    tryT += std::min((double)GetFrameTime(), .1);
    for (int k = 0; !tryOut.empty() && tryOut[0].first <= tryT; k++) {
      const auto c = tryOut[0].second;
      tryOut.erase(tryOut.begin());
      chime(c, c == fpv::Chime::Record ? 0 : int(tryT / .39));
    }
    options("SOUND",
            {{"Master volume", pct(st.volMaster), [&](int r) { st.volMaster += 5 * r; }, ""},
             {"Motors", pct(st.volMotor), [&](int r) { st.volMotor += 5 * r; },
              "Pitch follows the real motor speed and blade count."},
             {"Wind", pct(st.volWind), [&](int r) { st.volWind += 5 * r; }, ""},
             {"Crashes and beeps", pct(st.volFx),
              [&](int r) {
                st.volFx += 5 * r;
                fpv::gSynth.effects = st.volFx / 100.f;
                fpv::gSynth.chime(st.gateSound < fpv::kChimeSets ? st.gateSound : 0, fpv::Chime::Gate);
              },
              "Also the countdown and the gates."},
             {"Countdown sound", fpv::chimeName(st.countSound),
              [&](int k) {
                st.countSound = around(st.countSound, k, fpv::kChimeSets + 1);
                tryOut = {{0, fpv::Chime::Count}, {.45, fpv::Chime::Count}, {.9, fpv::Chime::Count}, {1.35, fpv::Chime::Go}}, tryT = 0;
              },
              "3, 2, 1 and GO. You hear it when you change it."},
             {"Gate sound", fpv::chimeName(st.gateSound),
              [&](int k) {
                st.gateSound = around(st.gateSound, k, fpv::kChimeSets + 1);
                tryOut = {{0, fpv::Chime::Gate}, {.4, fpv::Chime::Gate}, {.8, fpv::Chime::Faster}, {1.2, fpv::Chime::Faster}, {1.6, fpv::Chime::Record}}, tryT = 0;
              },
              "Each gate is a step higher, up to the chord at the finish. Two notes up: faster than your best lap. One down: slower."}},
            &App::applySound);
  }
  void flightOptions() {
    auto& r = st.rules;
    auto isNear = [](double a, double b) { return std::fabs(a - b) < 0.01; };
    options("DAMAGE, BATTERY, WIND",
            {{"God mode", onoff(r.god), [&](int) { r.god = !r.god; }, "Nothing breaks, water holds you, the battery stays full."},
             {"Damage",
              r.damage == 0           ? "off"
              : isNear(r.damage, 0.5) ? "light"
              : isNear(r.damage, 1)   ? "realistic"
              : isNear(r.damage, 2)   ? "fragile"
                                      : TextFormat("x%.1f", r.damage),
              [&](int k) { r.damage = next<double>({0, .5, 1, 2}, r.damage, k); },
              "Heavy quads break more easily than whoops. Water always costs you the quad."},
             {"Battery drain",
              r.drain == 0         ? "never empties"
              : isNear(r.drain, 1) ? "realistic"
                                   : TextFormat("x%.1f", r.drain),
              [&](int k) { r.drain = next<double>({0, .5, 1, 2, 4}, r.drain, k); }, ""},
             {"Wind", r.wind == 0 ? "calm" : TextFormat("%.0f m/s", r.wind),
              [&](int k) { r.wind = fpv::clampv(r.wind + k, 0.0, 15.0); }, "Gusts included, weaker near the ground."},
             {"New quad after a crash", st.autoReset ? std::to_string(st.autoReset) + " s" : "press reset",
              [&](int k) { st.autoReset = next<int>({0, 1, 2, 3, 5}, st.autoReset, k); }, "Applies online too."},
             {"Countdown after a reset", onoff(!st.skipCount), [&](int) { st.skipCount = !st.skipCount; },
              "Off puts you back in the air at once.", true},
             {"Battery condition",
              r.wear < .01         ? "new"
              : isNear(r.wear, .5) ? "used"
              : isNear(r.wear, 1)  ? "worn out"
                                   : TextFormat("%.0f%% worn", r.wear * 100),
              [&](int k) { r.wear = next<double>({0, .5, 1}, r.wear, k); }, "Worn packs sag more and hold less.", true},
             {"Winter flying", onoff(r.cold), [&](int) { r.cold = !r.cold; }, "A cold battery sags much more.", true},
             {"Voltage sag", onoff(r.sag), [&](int) { r.sag = !r.sag; }, "", true},
             {"Wind direction", TextFormat("%.0f deg", r.windDir),
              [&](int k) { r.windDir = std::fmod(r.windDir + 45 * k + 360, 360); }, "", true},
             {"Simulation speed", pct(st.simSpeed), [&](int k) { st.simSpeed = next<int>({25, 50, 75, 100}, st.simSpeed, k); },
              "Slow motion for practice. Best laps count only at 100%.", true},
             {"Radio delay", TextFormat("%d ms", st.radioMs), [&](int k) { st.radioMs = fpv::clampv(st.radioMs + k, 0, 200); },
              "Extra delay between your sticks and the quad.", true}},
            nullptr);
  }
  void calibrate() {
    float s = u(), y = s * 8;
    title("CALIBRATE STICKS");
    if (!pad.present || pad.axes.size() != calib.range.size()) {
      say("The controller was disconnected.");
      scr = Screen::Controls;
      return;
    }
    if (calStep == 0) calib.sweep(pad);
    if (calStep == 1) calib.rest(pad);
    const char* text[3][2] = {
        {"1 of 2: Move both sticks around their full edge a few times,", "and flip every switch. Then press Enter."},
        {"2 of 2: Let go of the sticks and put the throttle all the way down.", "Wait a moment, then press Enter."},
        {"Done. Check that every bar follows its stick and reaches both ends.", "Press Enter (A on a gamepad) to finish."}};
    for (int i = 0; i < 2; i++) fpv::drawText(s * 4, y + i * s * 1.7f, s, text[calStep][i], {240, 244, 246}, false);
    y += s * 5.4f;
    for (size_t i = 0; i < pad.axes.size() && i < 10; i++) {
      std::string n = "AXIS " + std::to_string(i);
      for (int c = 0; c < 6; c++)
        if (binds.ch[c].axis == (int)i) n = fpv::kChannelName[c];
      float x = s * 20, w = std::min(W - s * 34, s * 40), v = pad.axes[i];
      auto px = [&](float a) { return x + (fpv::clampv(a, -1.f, 1.f) + 1) / 2 * w; };
      fpv::drawText(s * 4, y, s, n, {205, 214, 220}, false);
      fpv::drawRect(x, y + s * 0.3f, w, s * 0.4f, {60, 74, 84});
      if (calStep == 2)
        v = i < binds.cal.size() ? binds.cal[i].apply(v) : v;
      else
        fpv::drawRect(px(calib.range[i].lo), y + s * 0.3f, px(calib.range[i].hi) - px(calib.range[i].lo), s * 0.4f,
                      {90, 160, 120});
      fpv::drawRect(px(v) - s * 0.3f, y, s * 0.6f, s, {224, 123, 40});
      fpv::drawText(x + w + s, y, s, TextFormat("%+.2f", v), {160, 205, 225}, false);
      y += s * 2;
    }
    if (menuKey(KEY_ENTER) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
      if (calStep == 0) {
        std::string miss;
        for (int c : calib.unmoved(binds)) miss += (miss.empty() ? "" : ", ") + std::string(fpv::kChannelName[c]);
        if (miss.empty())
          calStep = 1, msg.clear();
        else
          say("Not moved far enough yet: " + miss + ".");
      } else if (calStep == 1) {
        calib.finish(binds);
        saveBinds();
        calStep = 2;
      } else
        return back();
    }
    if (menuKey(KEY_ESCAPE)) return back();
    footer(xbox() ? "A continues, B cancels" : "Enter continues, Esc cancels");
  }
  void pause() {
    float s = u(), y = s * 7.4f, d = s * 2.05f;
    int i = 0;
    fpv::drawRect(0, 0, (float)W, (float)H, {14, 19, 24}, 0.72f);
    title(net ? "MENU" : "PAUSED");
    if (row(i++, y, "Resume", "", false) == 2) {
      scr = Screen::Fly;
      return;
    }
    if (row(i++, y += d, "Reset now", fpv::describe(binds.ch[fpv::kReset], false, pad.present, xbox()), false) == 2) {
      askReset = true;
      scr = Screen::Fly;
      return;
    }
    if (!story.on()) {  // both change when the flight goes on
      if (int r = row(i++, y += d, "Drone", quadName(quadWant.empty() ? st.quad : quadWant), true, true, true)) {
        if (r == 2) {  // its parts, rates and colours
          if (flown.is_null()) flown = setup(), flownName = st.quad;
          if (!quadWant.empty()) st.quad = quadWant, quadWant.clear();
          return go(Screen::Quad);
        }
        quadWant = quadAfter(quadWant.empty() ? st.quad : quadWant, r);
        if (quadWant == st.quad) quadWant.clear();
      }
      if (!net)
        if (int r = row(i++, y += d, "Map", mapName(mapWant.empty() ? st.map : mapWant), true)) {
          mapWant = other(mapNames(), mapWant.empty() ? st.map : mapWant, r);
          if (mapWant == st.map) mapWant.clear();
        }
    }
    bool pads = false;
    for (auto& t : tracks) pads |= t.pad;
    if (pads && mapWant.empty())
      if (int r = row(i++, y += d, "Reset goes to", home_ < 0 ? "start of the map" : "start of " + tracks[home_].name, true)) {
        const int n = (int)tracks.size() + 1;  // 0 is the map
        int k = around(home_ + 1, r, n);
        while (k > 0 && !tracks[k - 1].pad) k = around(k, r, n);
        home_ = k - 1;
        homePicked = true, goal_ = -1;
      }
    if (net && row(i++, y += d, "Lobbies",
                   net->lobby.name + ", " + std::to_string(net->scores().size()) + " of " + std::to_string(net->lobby.max),
                   false) == 2) {
      loungeT = kLobbyNews;
      return go(Screen::Lobby);
    }
    if (!story.on() && row(i++, y += d, "Track and laps", trackName(), false) == 2) return go(Screen::Track);
    if (row(i++, y += d, "Missions", "level " + std::to_string(st.prog.level()), false) == 2) return go(Screen::Missions);
    if (!kWeb && row(i++, y += d, "Clips", fpv::describe(binds.ch[fpv::kClip], false, pad.present, xbox()) + " saves the last " + std::to_string(st.clipSec) + " s", false) == 2)
      return go(Screen::Clips);
    if (story.on() && row(i++, y += d, "End the contract", "finished stages are kept", false) == 2) {
      story.stop(), setCourse();
      scr = Screen::Fly;
      return;
    }
    if (row(i++, y += d, "Settings", "", false) == 2) return go(Screen::Settings);
    if (row(i++, y += d, "Leave flight", "", false) == 2) {
      leave();
      return;
    }
    nav(i);
    y += d * 1.5f;
    if (story.on()) {
      fpv::drawText(s * 4, y, s, upper(story.contract().name) + ", STAGE " + std::to_string(story.at() + 1), {255, 190, 120},
                    false);
      for (auto& l : wrapped(story.stage().text, 66)) fpv::drawText(s * 4, y += s * 1.6f, s, l, {220, 226, 230}, false);
    }
    if (!story.on() && sel == 2) return footer("Left and right: another drone.   Enter: its parts, rates and colours.");
    if (!quadWant.empty() || !mapWant.empty() || (!flown.is_null() && (st.quad != flownName || setup() != flown)))
      return footer(mapWant.empty() ? "Resume to fly this drone." : "Resume to fly on this map.");
    footer(net ? "The server keeps running, and a controller still flies." : xbox() ? "B or Esc resumes" : "Esc resumes");
  }
  std::string trackName() {
    static const char* kC[3] = {"tracks of the map", "my own course", "off, only freestyle"};
    const bool have = st.courses.count(mapId()) && !st.courses[mapId()].empty();
    return st.course == 1 && !have ? "my own course (none yet)" : kC[st.course];
  }
  void track() {
    float s = u(), y = s * 8, d = s * 2.35f;
    int i = 0;
    title("TRACK AND LAPS");
    if (int r = row(i++, y, "Track", trackName(), true)) {
      st.course = around(st.course, r, 3);
      setCourse();
      st.save();
    }
    if (int r = row(i++, y += d, "Guide arrows", std::vector<const char*>{"off", "small", "medium", "large"}[st.arrows], true)) {
      st.arrows = held(st.arrows, r, 4);
      setCourse();
      st.save();
    }
    if (row(i++, y += d, "Timer and ghost: against", st.versus ? "the lap before" : "my best lap", true)) {
      st.versus = !st.versus;
      trial.vsLast = st.versus;
      st.save();
    }
    if (row(i++, y += d, "Ghost of that lap", st.ghost ? "flies along" : "off", true)) {
      st.ghost = !st.ghost;
      st.save();
    }
    if (row(i++, y += d, recording ? "Stop recording" : "Record my own course",
            recording
                ? std::to_string(draft.size()) + " checkpoints so far"
                : "press " + fpv::describe(binds.ch[fpv::kMark], false, pad.present, xbox()) + " in flight for each checkpoint",
            false) == 2) {
      if (recording)
        recording = false;
      else
        note("PRESS " + fpv::describe(binds.ch[fpv::kMark], false, pad.present, xbox()) + " WHERE THE START LINE SHOULD BE"),
            toastT = 6;
      scr = Screen::Fly;
      return;
    }
    int have = 0;
    for (auto& t : tracks) have += st.laps.count(lapKey(t.id)) && st.laps[lapKey(t.id)].ms > 0;
    const int act = buttons(i, {{"Back"}, {"Clear lap records here", have > 0, true}});
    if (act == 1) {
      for (auto& t : tracks) st.laps.erase(lapKey(t.id));
      setCourse();
      st.save();
    }
    if (act == 0) return back();
    nav(i);
    y += d * 1.3f;
    if (many()) {  // the best lap on every track of this map
      fpv::drawText(s * 4, y, s, "BEST LAPS", {160, 205, 225}, false);
      for (auto& t : tracks) {
        const std::string k = lapKey(t.id);
        const bool done = st.laps.count(k) && st.laps[k].ms > 0;
        fpv::drawText(s * 16, y, s, t.name, {220, 226, 230}, false);
        fpv::drawText(s * 42, y, s, done ? lapText(st.laps[k].ms) : "-", {220, 226, 230}, false);
        const std::string key = mapId() + "/" + t.id;
        const auto* c = courses.find(key);
        const auto m = st.prog.medals.find(key + "/" + stockDrone(st.quad));
        starRow(s * 34, y, s, c ? c->stars : 0), medalDot(s * 51, y, s, m == st.prog.medals.end() ? 0 : m->second);
        y += s * 1.4f;
      }
      y += s * 0.8f;
    }
    if (!trial.history.empty()) {  // last laps with their speeds
      fpv::drawText(s * 4, y, s, "LAST LAPS", {160, 205, 225}, false);
      const size_t n = trial.history.size(), room = (size_t)std::max(1.f, (H - s * 9.8f - y) / (s * 1.4f));
      for (size_t k = 0; k < std::min({n, room, size_t(5)}); k++) {
        auto& l = trial.history[n - 1 - k];
        float avg = 0;
        for (float v : l.speed) avg += v / l.speed.size();
        double f = st.imperial ? 2.23694 : 3.6;
        fpv::drawText(
            s * 16, y + k * s * 1.4f, s,
            lapText(l.ms) + TextFormat("  top %.0f  at checkpoints %.0f %s", l.top * f, avg * f, st.imperial ? "mph" : "km/h"),
            l.ms == trial.best.ms ? fpv::Color3{120, 255, 140} : fpv::Color3{220, 226, 230}, false);
      }
    }
    footer("Left and right change a value. Esc goes back.");
  }
  static std::string lapText(float ms) { return TextFormat("%d:%05.2f", (int)ms / 60000, std::fmod(ms, 60000.f) / 1000); }
  void leave() {
    st.prog.broke(false), story.stop(), panelT = 0;
    net.reset();
    sitl.reset();
    flying = false;
    quiet();
    scr = Screen::Menu;
    sel = 0;
  }
  // While a menu covers an online flight the controller stays live but keys belong to the menu.
  void tellPilot() {
    const auto& c = net ? net->own() : craft;
    pilot.fcArmed = c.out.armed;
    pilot.broken = brokenT > 0.4;
  }
  void keepOnline() {
    if (!net) return;
    tellPilot();
    fpv::Bindings b = binds;
    for (auto& c : b.ch) c.keyPos = c.keyNeg = 0;
    pilot.settle();  // the buttons work the menu now
    rc = pilot.read(b, pad, 0);
    if (!pad.present) rc.throttle = 0, rc.roll = rc.pitch = rc.yaw = 0;
    if (net->own().out.armed) rc.throttle = fpv::throttleStick(st.profiles[st.prof()], rc.throttle);
    net->update(rc, false);
  }
  // Text boxes of the online screen: a click puts the cursor in, a box reached with the arrow keys has it at once.
  enum { kBoxes = 100 };  // editField of the first one
  // Copied text often brings blanks, line ends or a few words along.
  static std::string pasted(int id) {
    const char* c = GetClipboardText();
    std::string all, first, word, best;
    for (const char* p = c ? c : "";; p++) {
      if (*p > 32 && *p < 127) {
        all += *p, word += *p;
        continue;
      }
      if (first.empty()) first = word;
      if (word.size() == 43) best = word;
      word.clear();
      if (!*p) break;
    }
    if (id == 2) return best.empty() ? all : best;  // a terminal may break a token into two lines
    if (id) return first;
    std::string name;  // may have blanks inside
    for (const char* p = c ? c : ""; *p && *p != '\n'; p++)
      if (*p >= 32 && *p < 127 && (*p != 32 || !name.empty())) name += *p;
    return name;
  }
  struct Undo {  // of one text box
    std::vector<std::string> past, future;
    double last = -10;
  };
  std::map<int, Undo> undo;
  // Before v changes. Letters typed in one go are taken back together.
  void changing(int id, const std::string& v, bool typing) {
    Undo& h = undo[id];
    if (!typing || GetTime() - h.last > 1 || h.past.empty()) h.past.push_back(v);
    if (h.past.size() > 100) h.past.erase(h.past.begin());
    h.last = typing ? GetTime() : -10;
    h.future.clear();
  }
  bool undoKeys(int id, std::string& v) {  // Ctrl+Z, Ctrl+Y and Ctrl+Shift+Z, as the letters are on this keyboard
    const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
    auto key = [](int k) { return IsKeyPressed(k) || IsKeyPressedRepeat(k); };
    auto letter = [&](char want, int k) {
      for (int q = KEY_A; q <= KEY_Z; q++)
        if (const char* n = glfwGetKeyName(q, 0); n && (n[0] | 32) == want) return key(q);
      return key(k);
    };
    const bool z = letter('z', KEY_Z), y = letter('y', KEY_Y);
    if (!z && !y) return false;
    Undo& h = undo[id];
    auto &from = y || shift ? h.future : h.past, &to = y || shift ? h.past : h.future;
    if (from.empty()) return false;
    to.push_back(v), v = from.back(), from.pop_back();
    h.last = -10;
    return true;
  }
  void box(int n, int id, float y, const char* label, std::string& v, size_t mx, const char* hint) {
    const float s = u(), x = s * 20, w = s * 44, h = s * 2.2f, px = x + w + s * 0.8f, pw = s * 7;
    const Vector2 m = GetMousePosition(), d = GetMouseDelta();
    const bool level = m.y >= y - s * 0.6f && m.y < y - s * 0.6f + h, over = level && m.x >= s * 4 && m.x < x + w,
               button = level && m.x >= px && m.x < px + pw;
    if ((over || button) && editField < 0 && frameNo > 5 && (d.x || d.y)) sel = n;
    auto paste = [&] {
      const std::string t = pasted(id).substr(0, mx);
      if (t.empty()) return say("Nothing to paste. Copy the text first.");
      changing(id, v, false);
      v = t, msg.clear(), st.save();
    };
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && (over || button)) sel = n, editField = kBoxes + id, typed = GetTime();
    if ((button && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || (over && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT))) paste();
    const bool in = editField == kBoxes + id, cur = in || (editField < 0 && sel == n);
    if (cur && (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER))) {
      if (IsKeyPressed(KEY_V)) paste();
      if (IsKeyPressed(KEY_C) && id != 2 && !v.empty()) SetClipboardText(v.c_str());
      if (undoKeys(id, v)) st.save();
      if (in && IsKeyPressed(KEY_BACKSPACE)) changing(id, v, false), v.clear();
      while (GetCharPressed()) {}
    } else if (in) {
      for (int c = GetCharPressed(); c; c = GetCharPressed())
        if (c >= (id ? 33 : 32) && c < 127 && v.size() < mx) changing(id, v, true), v += (char)c, typed = GetTime();
      if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !v.empty())
        changing(id, v, true), v.pop_back(), typed = GetTime();
      if (IsKeyPressed(KEY_DELETE)) changing(id, v, false), v.clear();
    }
    fpv::drawText(s * 4, y, s, label, cur ? fpv::Color3{255, 255, 255} : fpv::Color3{205, 214, 220}, false);
    const float e = std::max(1.f, s * 0.12f), top = y - s * 0.6f;
    fpv::drawRect(x, top, w, h, in ? fpv::Color3{255, 150, 70} : cur ? fpv::Color3{150, 166, 176} : fpv::Color3{78, 94, 106});
    fpv::drawRect(x + e, top + e, w - 2 * e, h - 2 * e, {22, 30, 36});
    std::string t = id == 2 ? std::string(v.size(), '*') : v;  // the token stays hidden
    while (!t.empty() && fpv::textWidth(t, s) > w - s * (id == 2 ? 9 : 2)) t.erase(0, 1);
    if (v.empty() && !in) fpv::drawText(x + s * 0.7f, y, s, hint, {105, 118, 127}, false);
    fpv::drawText(x + s * 0.7f, y, s, t, {225, 236, 242}, false);
    if (in && std::fmod(GetTime() - typed, 1.0) < 0.55)
      fpv::drawRect(x + s * 0.8f + fpv::textWidth(t, s), y - s * 0.2f, std::max(2.f, s * 0.14f), s * 1.4f, {255, 190, 120});
    if (id == 2 && !v.empty()) {  // stars alone do not show a token that was cut off or pasted twice
      const bool whole = v.size() == 43;
      const std::string n = whole ? "43 of 43" : std::to_string(v.size()) + " of 43";
      fpv::drawText(x + w - s * 0.7f - fpv::textWidth(n, s * 0.8f), y + s * 0.1f, s * 0.8f, n,
                    whole ? fpv::Color3{130, 215, 140} : fpv::Color3{255, 130, 110}, false);
    }
    fpv::drawRect(px, top, pw, h, button ? fpv::Color3{224, 123, 40} : fpv::Color3{44, 58, 68});
    fpv::drawText(px + (pw - fpv::textWidth("Paste", s)) / 2, y, s, "Paste", {240, 244, 246}, false);
  }
  double typed = 0, dropT = 0;
  int dropRow = -1;  // server whose Remove was clicked once
  std::string newHost, newToken;
  double backUntil = 0, backNext = 0;  // the server is being updated: try again until then
  void lost() {
    const bool update = net->updating;
    const std::string e = net->lastError.empty() ? "Connection to the server was lost." : net->lastError;
    leave();
    if (!update) return say(e);
    go(Screen::Server);
    backUntil = GetTime() + 180, backNext = GetTime() + 5;
  }
  // The server restarts with a new version. True while waiting for it.
  bool comingBack() {
    if (!backUntil) return false;
    const float s = u();
    title("SERVER UPDATE");
    fpv::drawText(s * 4, s * 9, s, "The server is updating itself.", {240, 244, 246}, false);
    fpv::drawText(s * 4, s * 11.5f, s, std::string("Connecting again by itself") + std::string(1 + int(GetTime() * 2) % 3, '.'),
                  {160, 205, 225}, false);
    footer("Esc stops waiting.");
    if (menuKey(KEY_ESCAPE)) return backUntil = 0, true;
    if (GetTime() < backNext) return true;
    startOnline(false);
    if (scr != Screen::Server)
      backUntil = 0;
    else if (GetTime() > backUntil)
      backUntil = 0, say("The server did not come back within three minutes. Try again later.");
    else
      msg.clear(), backNext = GetTime() + 4;
    return true;
  }
  void server() {
    if (comingBack()) return;
    float s = u(), y = s * 8, d = s * 2.6f;
    int i = 0;
    title("ONLINE");
    std::map<int, int> boxes;  // row, id
    const int had = sel;
    int go1 = 0;
    auto join = [&] {
      st.host = newHost, st.token = newToken, st.port = 7777;
      sel = (int)st.servers.size() + 2;  // on Connect, to try again with Enter
      startOnline(false);
    };
    const bool ready = !newHost.empty() && !newToken.empty();
    if (editField >= kBoxes) {  // what leads out of a box
      const bool esc = menuKey(KEY_ESCAPE), enter = menuKey(KEY_ENTER), named = editField == kBoxes;
      if (IsKeyPressed(KEY_TAB)) go1 = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT) ? -1 : 1;
      if (esc || go1 || menuKey(KEY_UP) || menuKey(KEY_DOWN) || IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || enter)
        editField = -1, st.save();
      if (enter && ready && !named) return join();
      if (enter) go1 = 1;
      if (esc) return;
    }
    auto f = [&](const char* l, int id, std::string& v, size_t mx, const char* hint) {
      boxes[i] = id;
      box(i++, id, y, l, v, mx, hint);
      y += d;
    };
    auto head = [&](const char* t) { fpv::drawText(s * 4, y, s, t, {224, 123, 40}, false), y += s * 2.2f; };
    if (!expand) {
      if (!st.servers.empty()) head("YOUR SERVERS");
      for (size_t k = 0; k < st.servers.size(); k++) {
        const auto v = st.servers[k];
        const float px = s * 64.8f, pw = s * 10.6f;
        const Vector2 m = GetMousePosition();
        const bool over = m.x >= px && m.x < px + pw && m.y >= y - s * 0.6f && m.y < y + s * 1.6f;
        const bool click = over && editField < 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
        const bool del = click || (sel == i && editField < 0 && IsKeyPressed(KEY_DELETE));
        if (dropRow == (int)k && GetTime() > dropT) dropRow = -1;
        const bool sure = dropRow == (int)k;
        const int hit = row(i++, y, v.host + (v.port == 7777 ? "" : ":" + std::to_string(v.port)), "", false);
        fpv::drawRect(px, y - s * 0.6f, pw, s * 2.2f,
                      sure   ? fpv::Color3{190, 60, 45}
                      : over ? fpv::Color3{224, 123, 40}
                             : fpv::Color3{60, 76, 88});
        const char* word = sure ? "Sure?" : "Remove";
        fpv::drawText(px + (pw - fpv::textWidth(word, s)) / 2, y, s, word, {240, 244, 246}, false);
        if (del && !sure)
          dropRow = (int)k, dropT = GetTime() + 4;
        else if (del) {
          st.pins.erase(v.host + ":" + std::to_string(v.port));
          if (st.host == v.host && st.port == v.port) st.host.clear(), st.token.clear();
          st.servers.erase(st.servers.begin() + k);
          dropRow = -1, msg.clear(), st.save();
          return;
        } else if (hit == 2 && !over) {
          st.host = v.host, st.token = v.token, st.port = v.port;
          return startOnline(false);
        }
        y += d;
      }
      y += st.servers.empty() ? 0 : s * 0.8f;
      head("NEW SERVER");
      f("Server address", 1, newHost, 200, "for example 100.101.102.103");
      f("Access token", 2, newToken, 100, "from the person who runs the server");
      if (row(i++, y, "Connect", ready ? "" : "needs an address and a token", false, ready) == 2) return join();
      y += d + s * 0.8f;
      f("Pilot name", 0, st.name, 20, "what others see");
    }
    if (row(i++, y, expand ? "Fewer options" : "More options", "", false) == 2) return void((expand = !expand, sel = 0));
    y += d;
    if (expand) {
      d = s * 2.2f;
      auto turn = [&](const char* n, const std::string& v, std::function<void(int)> change) {
        if (int r = row(i++, y, n, v, true)) change(r), st.clampAll(), st.save();
        y += d;
      };
      turn("Pilots and lap times", onoff(st.board), [&](int) { st.board = st.board ? 0 : 2; });
      turn("Trails behind pilots", std::vector<const char*>{"off", "short", "long"}[st.trails],
           [&](int r) { st.trails = held(st.trails, r, 3); });
      turn("Outlines around drones", onoff(st.edges), [&](int) { st.edges = !st.edges; });
      turn("Names above quads", onoff(st.tags), [&](int) { st.tags = !st.tags; });
      static const std::map<std::string, std::string> modes{
          {"auto", "automatic"}, {"client", "this computer"}, {"host", "the server, in the browser"}};
      turn("Picture is drawn by", modes.count(st.mode) ? modes.at(st.mode) : st.mode,
           [&](int r) { st.mode = other(modes, st.mode, r); });
    }
    if (backButton(i)) return back();
    if (go1)
      sel = (sel + go1 + i) % i;
    else
      nav(i);
    if (scr == Screen::Server && sel != had && editField < 0 && boxes.count(sel) &&
        (go1 || menuKey(KEY_UP) || menuKey(KEY_DOWN)))  // not when the mouse only passes over it
      editField = kBoxes + boxes[sel], typed = GetTime();
    footer(st.servers.empty() ? "Click a box and type or paste. Ctrl+Z takes it back."
                              : "Click a server to fly there, or enter a new one below.");
  }
  void sounds(const fpv::QuadState& s, const fpv::QuadParams& p, bool armed, const fpv::LapState& l, bool paused, bool noGates) {
    auto& y = fpv::gSynth;
    if (paused) return quiet();
    float slow = net ? 1.f : st.simSpeed / 100.f;
    y.blades = (float)p.blades;
    y.wRef = float(p.vCellMax * p.cells / p.ke * 0.7) * slow;
    y.speed = (float)fpv::len(s.vel);
    for (int i = 0; i < 4; i++) {
      y.w[i] = (float)s.motorW[i] * slow;
      y.imbalance[i] = (float)fpv::propImbalance(s.prop[i], p.blades);
    }
    double jolt = fpv::len(s.vel - lastVel);
    if (jolt > 1.5 && s.fate != fpv::kInWater && wallT - beepT > 0.05) y.play(fpv::Sfx::Hit, float(jolt / 9)), beepT = wallT;
    if (armed != wasArmed && !(armed && st.countSound < fpv::kChimeSets && (lastCount == 1 || wallT - goT < .5))) y.play(armed ? fpv::Sfx::Arm : fpv::Sfx::Disarm);
    wasArmed = armed;
    if (armed && s.vbat / p.cells < st.warnCell && wallT - battT > 1.5) y.play(fpv::Sfx::Battery), battT = wallT;
  }
  std::string quadWant, mapWant;  // chosen in the pause menu
  json flown;                     // what was in the air when its parts were opened from there
  std::string flownName;
  json newSetup;                  // for the server, which takes another drone only while the motors are off
  double offT = 0, flownMass = 0;
  fpv::ChaseYaw chaseYaw;
  void swap() {
    const std::string wasQuad = st.quad, wasMap = st.map;
    if (!quadWant.empty()) st.quad = quadWant;
    if (!mapWant.empty() && !net) st.map = mapWant;
    quadWant.clear(), mapWant.clear();
    if (auto e = fpv::validate(db, cfg()); !e.empty()) {
      st.quad = wasQuad, st.map = wasMap;
      if (fpv::validate(db, cfg()).empty()) return note(upper(e[0]));
      if (flown.is_null()) flown = json::object();
      go(Screen::Quad);  // parts that do not fit each other do not fly
      return say(e[0]);
    }
    flown = nullptr;
    st.save(), landFresh = true;
    if (net) {
      newSetup = setup(), newSetup["type"] = "setup", offT = 0;
      return;
    }
    const int mode = rc.mode, home = home_;
    const bool picked = homePicked;
    if (st.map != wasMap)
      startLocal();
    else {
      prm = fpv::buildQuad(db, cfg());
      startFc();
      enterFly();
      home_ = home, homePicked = picked;
      respawn();
    }
    pilot.setMode(mode);
    note(upper(cfg().name));
  }
  // Motors off, then the new drone. The server puts it on the start platform.
  void swapOnline(double dt) {
    if (!net) return newSetup = nullptr, flownMass = 0, void();
    if (flownMass != net->params().mass) {
      if (flownMass) setCourse(), note(upper(cfg().name));
      flownMass = net->params().mass;
      if (spring()) hover = fpv::hoverThrottle(net->params());
    }
    if (newSetup.is_null()) return;
    pilot.restart();
    offT = net->own().out.armed ? 0 : offT + dt;
    if (offT > 0.4) net->sendControl(newSetup), newSetup = nullptr, flownMass = -1;
  }
  // ---- parts of a picture that the flight and a clip have in common ----
  void intoPicture(int& w, int& h) {
    w = std::max(160, W * pixels / 100);
    h = std::max(90, H * pixels / 100);
    if (rt.texture.width != w || rt.texture.height != h) {
      if (rt.id) UnloadRenderTexture(rt);
      rt = LoadRenderTexture(w, h);
      SetTextureFilter(rt.texture, TEXTURE_FILTER_BILINEAR);
    }
    rlEnableFramebuffer(rt.id);
  }
  void stretchPicture() {  // the smaller picture over the window
    rlSetTexture(rt.texture.id);
    rlBegin(RL_QUADS);
    rlColor4ub(255, 255, 255, 255);
    rlTexCoord2f(0, 1), rlVertex2f(0, 0);
    rlTexCoord2f(0, 0), rlVertex2f(0, (float)H);
    rlTexCoord2f(1, 0), rlVertex2f((float)W, (float)H);
    rlTexCoord2f(1, 1), rlVertex2f((float)W, 0);
    rlEnd();
    rlDrawRenderBatchActive();
    rlSetTexture(rlGetTextureIdDefault());
  }
  void shapeOf(int w, int h, int& vw, int& vh) const {
    const double as = st.shape == 1 ? 4.0 / 3 : st.shape == 2 ? 16.0 / 9 : double(w) / h;
    vw = std::min(w, (int)std::lround(h * as)), vh = std::min(h, (int)std::lround(w / as));
  }
  void shapeBars() {
    int vw, vh;
    shapeOf(W, H, vw, vh);
    if (vw < W)
      fpv::drawRect(0, 0, (W - vw) / 2.f, (float)H, {0, 0, 0}),
          fpv::drawRect((W + vw) / 2.f, 0, (W - vw) / 2.f + 1, (float)H, {0, 0, 0});
    if (vh < H)
      fpv::drawRect(0, 0, (float)W, (H - vh) / 2.f, {0, 0, 0}),
          fpv::drawRect(0, (H + vh) / 2.f, (float)W, (H - vh) / 2.f + 1, {0, 0, 0});
  }
  void osdLook(fpv::OsdData& o) const {
    o.warnCell = (float)st.warnCell, o.imperial = st.imperial, o.showSticks = st.sticks;
    o.hide = st.osdHide, o.noise = st.noise, o.textSize = st.osdSize / 100.f, o.area = st.osdArea / 100.f;
    o.style = st.osdStyle, o.pointer = st.pointer, o.horizon = st.horizon, o.color = st.osdColor;
  }
  void drawOsdIn(const fpv::OsdData& o, int w, int h) {
    int vw, vh;
    shapeOf(w, h, vw, vh);
    rlPushMatrix();
    rlTranslatef((w - vw) / 2.f, (h - vh) / 2.f, 0);
    fpv::drawOsd(o, vw, vh);
    rlPopMatrix();
  }
  void shadowsOf(const fpv::QuadState& s, const fpv::V3& pos, const fpv::Quat& q, const fpv::QuadParams& p,
                 const std::vector<fpv::RemoteQuad>& rem) {
    std::vector<fpv::HdDrone> all;  // for shadows and mirrors: the own one too, although the pilot never sees it
    auto put = [&](const fpv::V3& at, const fpv::Quat& how, const fpv::QuadParams& k, double tip) {
      all.push_back({at, how, k.frame.wheelbase / 2, k.propD / 2, k.frame.wheelbase * .08, tip});
    };
    double rev = 0;
    for (int i = 0; i < 4; i++) rev += std::fabs(s.motorW[i]) / 4;
    if (s.fate != fpv::kExploded && photo.empty()) put(pos, q, p, rev * p.propD / 2 / 100);
    for (auto& r : rem) put(r.pos, r.q, *r.p, 0);
    fpv::hdDrones(all);
  }
  // The lap to beat flies along as a pale quad: it leaves the start portal in the moment in which the own time begins, so
  // it shows who is ahead. Until then it waits in the portal.
  void drawGhost(const fpv::QuadParams& p, fpv::V3 eye, double lapMs, double dt) {
    if (!st.ghost || story.on() || recording || trial.gates.empty()) return;
    if (!trial.racing() && !atTrack()) return;
    fpv::DrawQuad d;
    if (!fpv::ghostAt(trial.ref(), trial.racing() ? lapMs : 0, d.pos, d.q)) return;
    const double away = fpv::len(d.pos - eye);
    d.ghost = 0.92f * (float)fpv::clampv((away - 0.3) / 0.9, 0.0, 1.0);  // never in the way when it is right in front
    if (d.ghost <= 0.01f) return;
    ghostRot = std::fmod(ghostRot + dt * 900, 2 * fpv::kPi);
    d.p = &p;
    for (int i = 0; i < 4; i++) d.rotorAngle[i] = ghostRot + i, d.rotorW[i] = 1500;
    if (d.ghost > 0.9f) d.line = 1, d.lineColor = {225, 250, 255};
    fpv::drawQuadModel(d);
  }
  double ghostRot = 0;
  bool atTrack() const { return home_ >= 0 && home_ == onTrack; }  // not racing, but still at the start of this track
  void drawOthers(const std::vector<fpv::RemoteQuad>& rem, double dt, bool edges = false) {
    for (auto& r : rem) {
      auto& a = rrot[r.id];
      fpv::DrawQuad d;
      d.pos = r.pos;
      d.q = r.q;
      d.p = r.p;
      for (int i = 0; i < 4; i++) {
        a[i] = std::fmod(a[i] + r.rotorW[i] * dt, 2 * fpv::kPi);
        d.rotorAngle[i] = a[i];
        d.rotorW[i] = r.rotorW[i];
        d.bladesLost[i] = r.blades >> (2 * i) & 3;
      }
      d.armGone = r.flags >> 4;
      if (edges) d.line = 1, d.lineColor = pilotColour(r.colour);
      fpv::drawQuadModel(d);
      fx.watch(r.id, *d.p, r.pos, r.q, {}, d.bladesLost, d.armGone, r.flags & 4 ? 1 : r.flags & 8 ? 2 : 0, false);
    }
  }
  // ---- clips: clips_ui.h ----
  fpv::ClipRecorder tape;
  std::string flownBuild;  // the drone in the air, for the tape
  bool filmCut = false;
  void film(const fpv::QuadState& s, const fpv::V3& pos, const fpv::Quat& q, bool armed, double lapMs, const std::vector<fpv::RemoteQuad>& rem);
  bool saveClip();
  std::future<std::string> clipJob;  // writes the file; what went wrong, or nothing
  void clipDone(bool wait);
  struct SavedClip {
    std::string file, map, quad, length, day;
  };
  std::vector<SavedClip> clipList;
  int clipTop = 0, clipSel = 0, clipKill = -1;
  void listClips();
  void clipsScreen();
  void clipPicture(double sdt, float speed, bool jump);
  // ---- clips as videos: film_ui.h ----
  struct Filming {
    std::unique_ptr<fpv::FilmWriter> out;
    fpv::FilmFormat f;
    bool test = false;    // only to see how long it takes
    int k = 0, all = 0;   // pictures done and wanted
    double busy = 0, was = -1;  // seconds of work, and the moment of the picture before
    int64_t samples = 0;
    std::string path, name;
  } film_;
  RenderTexture2D canvas{};     // the picture of the video, while one is drawn
  bool onCanvas = false;
  fpv::Look filmLook, filmBefore;  // graphics of the video, and those to go back to
  double filmIdle = 0, filmEach = 0;  // seconds since the last change; per picture, 0: not measured yet
  bool filmSwap = false, filmSaved = false;
  std::string filmFile;
  void filmOpen();
  void filmClose();
  void filmPage(double dt);
  void filmBegin(bool test);
  bool filmWork(double budget);
  void filmStop();
  void filmFrame();
  void filmKeep();
  std::vector<float> filmPcm;
  fpv::Clip clip;
  fpv::ClipView shot_;
  fpv::ClipCams clipCams;
  fpv::QuadParams clipQuad;
  std::vector<fpv::QuadParams> clipOthers;
  fpv::VideoLink clipVideo;
  std::string clipMapBack;  // the map that was chosen before
  double clipT = 0, clipIdle = 0;
  int clipSpeed = 3, clipEye = 0;
  bool clipRuns = true, clipPadV = false, clipDrag = false, clipArmed = false;
  void watchClip(const std::string& file);
  void endClip();
  void replay(double dt);
  void fly(double dt) {
    double t0 = GetTime();
    if (scr == Screen::Fly && !flown.is_null() && quadWant.empty() && mapWant.empty() && st.quad == flownName && setup() == flown)
      flown = nullptr;  // looked at, not changed
    if (scr == Screen::Fly && (!quadWant.empty() || !mapWant.empty() || !flown.is_null())) swap();
    if (scr == Screen::Quad) return;
    swapOnline(dt);
    const bool paused = scr == Screen::Pause;
    pilot.byHand = st.handArm && !demo;
    pilot.skipCount = st.skipCount && !st.handArm;
    tellPilot();
    bool rst = false;
    if (paused)
      keepOnline(), pilot.settle();
    else {
      bool used = false;  // arrows fly the quad when a keyboard pilot uses them
      for (auto& c : binds.ch)
        for (int k : {c.keyPos, c.keyNeg}) used |= k == KEY_UP || k == KEY_DOWN;
      pilot.camKeys = !used || (pad.present && binds.ch[fpv::kPitch].axis >= 0);
      auto hit = [&](int arrow, int page) {
        return (pilot.camKeys && (IsKeyPressed(arrow) || IsKeyPressedRepeat(arrow))) || IsKeyPressed(page) ||
               IsKeyPressedRepeat(page);
      };
      int step = hit(KEY_UP, KEY_PAGE_UP) - hit(KEY_DOWN, KEY_PAGE_DOWN);
      tiltT += dt;
      if (step) {
        st.tiltFor[st.quad] = fpv::clampv(tilt() + step, 0, 80);
        note("CAMERA " + std::to_string(tilt()) + " DEG");
        toastT = 1.2, tiltT = 0, tiltDirty = true;
      } else if (tiltDirty && tiltT > 0.7)
        st.save(), tiltDirty = false;
      fpv::MouseFly mf;
      if (spring()) {
        mf.on = true, mf.sink = st.mouseSink;
        mf.dx = mouseSkip > 0 || !mouse() ? 0 : GetMouseDelta().x;
        mouseSkip = std::max(0, mouseSkip - 1);
        mf.degrees = 0.0012f * st.mouseSpeed;
        mf.hover = (float)hover;
        mf.rates = &st.profiles[st.prof()];
      }
      rc = pilot.read(binds, pad, dt, mf);
      if (spring() && rc.mode != st.mouseMode) st.mouseMode = rc.mode, st.save();
      rst = pilot.reset || askReset;
      if (pilot.menuPressed) wantMenu = true;
      if (pilot.viewPressed) chase = !chase;
    }
    const auto& own0 = net ? net->own().s : craft.s;
    const auto& prm0 = net ? net->params() : prm;
    if (!fpv::canFly(own0, prm0) || (own0.onGround && own0.q.rot({0, 0, 1}).z < -0.2 && fpv::len(own0.vel) < 0.5))
      brokenT += paused ? 0 : dt;
    else
      brokenT = 0;
    if (st.autoReset && brokenT > st.autoReset) {
      rst = true;
      brokenT = 0;
      pilot.restart(st.skipCount && !st.handArm);
    }
    // Landed, or stuck somewhere: with the throttle down the motors stop.
    if (!paused && !demo && !st.handArm && rest.step(map(), own0.pos, own0.q, rc.throttle, pilot.on(), dt)) pilot.land();
    if (askReset) pilot.restart();
    askReset = false;
    wallT += dt;
    toastT -= dt;
    if (!soak.v.empty() && !paused) {
      const double t = GetTime();
      demoT = std::fmod(demoT + std::min(dt, 0.08), 9);  // nine seconds, then the next start
      rc = {}, rc.arm = demoT > 1, pilot.fcArmed = rc.arm;
      if (demoT > 1.3) rc.throttle = 0.45f + 0.4f * std::sin(t * 2.1), rc.pitch = 0.25f + 0.5f * std::sin(t * 1.3), rc.roll = 0.6f * std::sin(t * 3.7), rc.yaw = std::sin(t * 0.9);
      if (demoT < 0.1) respawn();
    }
    if (demo && !paused) {
      demoT += std::min(dt, 0.08);  // slow computers must not arm and throttle up in one frame
      rc = {};
      rc.arm = demoT > 1;
      rc.mode = 1;
      const auto& c = net ? net->own().s : craft.s;
      const auto& pp = net ? net->params() : prm;
      if (demoT > 1.3) {
        double hov = pp.frame.pusher ? 0.28 : pp.frame.ducted ? 0.22 : 0.135;
        rc.throttle = (float)fpv::clampv(hov + 0.05 * (4 + (net ? net->world.spawn.z : world.spawn.z) - c.pos.z) - 0.06 * c.vel.z,
                                         0.0, 0.6);
        rc.pitch = demoT > 3 ? 0.18f : 0;
      }
      chase = demoChase;
    }
    if (!paused && (net ? net->own().out.armed : craft.out.armed))
      rc.throttle = fpv::throttleStick(st.profiles[st.prof()], rc.throttle);
    fpv::V3 pos;
    fpv::Quat q;
    const fpv::QuadState* s;
    const fpv::QuadParams* p;
    fpv::LapState* lp = &trial.lap;
    const fpv::World* w;
    uint32_t tk;
    bool armed;
    std::vector<fpv::RemoteQuad> rem;
    if (net) {
      if (!paused) net->update(rc, rst, home_);
      if (!net->alive()) { return lost(); }
      pos = net->viewPos();
      q = net->viewQuat();
      s = &net->own().s;
      p = &net->params();
      w = &net->world;
      tk = net->tick();
      if (rst) trial.restart();
      const auto& o2 = net->own().s;
      if (fpv::V3 a; flownPath.step(tk, o2.pos, a)) timeIt(a, o2.pos, fpv::len(o2.vel), tk, !net->rules().god, o2.q);
      armed = net->own().out.armed;
      rem = net->remotes();
      if (!paused) remember(pos, rem);
    } else {
      if (rst && !resetHeld) respawn();
      resetHeld = rst;
      fpv::SimOptions so;
      so.rules = st.rules;
      if (!paused) acc += std::min(dt, 0.1) * 10 * st.simSpeed;
      try {
        while (acc >= 1) {
          acc -= 1;
          tick++;
          fpv::V3 a = craft.s.pos;
          rcLine[tick & 255] = rc;
          craft.step(flownQuad(), world, rcLine[(tick - st.radioMs) & 255], tick / fpv::kBlock, so, tick, sitl.get());
          if (!craft.s.crashed) { timeIt(a, craft.s.pos, fpv::len(craft.s.vel), tick, st.simSpeed == 100 && !st.rules.god, craft.s.q); }
        }
      } catch (std::exception& e) {
        say(e.what());
        sitl.reset();
        fcName = "built-in controller";
      }
      s = &craft.s;
      p = &prm;
      w = &world;
      tk = tick;
      armed = craft.out.armed;
      pos = s->pos + s->vel * (acc * 1e-3);
      q = s->q * fpv::Quat::rotvec(s->w * (acc * 1e-3));
    }
    if (rst && !paused) homePicked = false;
    if (paused) dt = 0;
    if (!kWeb && !paused && photo.empty()) {
      if (rst) filmCut = true;
      tape.scene(mapId(), net ? net->ownBuild() : flownBuild, tilt());
      if (tape.due(std::min(dt, 0.1) * (net ? 1 : st.simSpeed / 100.0))) film(*s, pos, q, armed, lp->start >= 0 ? tk - lp->start : -1.0, rem);
      if (pilot.clipPressed) saveClip();
    }
    if (w->uid != courseUid) {
      if (courseUid && !fpv::hdPainted(*w)) beginLoad();
      courseUid = w->uid, setCourse();
    }  // the server changed the map
    if (story.on() && (pilot.trackPressed || pilot.markPressed) && !paused) note("NOT DURING A CONTRACT");
    if (!paused && pilot.trackPressed && !recording && !story.on()) toggleTrack();
    if (!paused && pilot.staticPressed) {  // between static and what was set before it
      if (st.noise != 2) calmNoise = st.noise;
      st.noise = st.noise == 2 ? calmNoise : 2;
      note(st.noise == 2 ? "STATIC ON" : st.noise == 1 ? "STATIC OFF" : "STATIC ONLY WHEN DAMAGED");
      st.save();
    }
    if (!paused && pilot.markPressed && !story.on()) mark(pos, s->vel, q, p->frame.ducted);
    if (trial.passed) {
      trial.passed = false;
      route.forget();
      leaving.reset();
      passT = wallT;
      ghost = trial.gates[trial.pass.gate];
      const auto& a = trial.pass;
      chime(a.record       ? fpv::Chime::Record
            : a.lap        ? fpv::Chime::Lap
            : !a.hasDelta  ? fpv::Chime::Gate
            : a.delta <= 0 ? fpv::Chime::Faster
                           : fpv::Chime::Slower,
            a.gate);
      if (trial.pass.record) {
        st.laps[trialKey] = trial.best;
        st.save();
      }
      lapNews();
    }
    if (trial.racing() && !paused && !recording) {  // left the track: back to free flight, the start gate begins again
      const int n = (int)trial.gates.size(), nx = trial.lap.next, pv = (nx + n - 1) % n;
      const double small = p->frame.ducted ? 0.5 : 1;
      const auto& sp = trial.best.split;
      double usual = sp.size() == trial.gates.size() ? (nx ? sp[nx] : trial.best.ms) / 1000 - sp[pv] / 1000 : 0;
      auto l = route.planned(nx);
      const std::vector<fpv::V3> direct{trial.gates[pv].c, trial.gates[nx].c};
      const bool planned = l && l->size() > 1;
      double room = small * (planned ? 15 : 15 + 0.35 * fpv::len(direct[1] - direct[0]));
      if (leaving.step(pos, planned ? *l : direct, room, usual, dt * (net ? 1 : st.simSpeed / 100.0)) || s->crashed) {
        trial.restart();
        route.forget();
        leaving.reset();
        lastLaps = lastGate = 0;
        if (!s->crashed) note("FREE FLIGHT. THE WHITE DOTS LEAD TO THE TRACKS");
      }
    } else {
      leaving.reset();
    }
    if (!paused) watchLap(*s, *p, *w, dt);
    if (!paused) watchHome(pos, armed && !s->crashed && !rst);
    if (armed) flight += dt;
    if (s->crashed && pilot.reset) flight = 0;
    for (int i = 0; i < 4; i++) rot[i] = std::fmod(rot[i] + s->motorW[i] * dt, 2 * fpv::kPi);
    const bool outside = chase || s->fate == fpv::kExploded;
    sounds(*s, *p, armed, *lp, paused, trial.gates.empty());
    fpv::Camera cam = fpv::fpvCamera(pos, q, *p, tilt(), st.fov);
    double vib = 0;  // what a damaged quad does to the picture
    for (int i = 0; i < 4; i++) {
      double k = s->motorW[i] * p->propD / 2 / 110;
      vib += k * k * (fpv::propImbalance(s->prop[i], p->blades) + (s->arm[i] > 0 && s->arm[i] < .6 ? .35 : 0));
    }
    if (vib > 0 && !paused) {
      double a = std::min(vib, 1.5) * 0.011 * st.shake / 100;
      auto n = [&](int c) { return fpv::hash01((uint32_t)(wallT * 1e4), c, 3) * 2 - 1; };
      cam.q = cam.q * fpv::Quat::rotvec({a * n(1), a * n(2), a * n(3) * .6});
    }
    if (!outside) chaseYaw.on = false;
    if (outside) {
      const double a = chaseYaw.step(q, s->vel, paused ? 0 : std::min(dt, .1)), L = chaseAway(*p);
      cam.pos = pos + fpv::V3{-std::cos(a) * L, -std::sin(a) * L, L * 0.45};
      cam.pos.z = std::max(cam.pos.z, std::max(w->ground(cam.pos.x, cam.pos.y), w->waterZ) + 0.12);
      cam.q = fpv::Quat::axis({0, 0, 1}, a) * fpv::Quat::axis({0, 1, 0}, 0.33);
      cam.fovY = 60;
      if (s->fate == fpv::kExploded) {  // stay where it happened and watch
        if (!holding) eyeHold = cam.pos + fpv::V3{0, 0, p->radius * 0.8} - fpv::V3{std::cos(a), std::sin(a), 0} * (p->radius * 5);
        holding = true;
        cam.pos = eyeHold;
        cam.pos.z = std::max(cam.pos.z, w->ground(cam.pos.x, cam.pos.y) + 0.3);
        fpv::V3 l = pos - cam.pos;
        cam.q =
            fpv::Quat::axis({0, 0, 1}, std::atan2(l.y, l.x)) * fpv::Quat::axis({0, 1, 0}, -std::atan2(l.z, std::hypot(l.x, l.y)));
      }
    }
    if (photo.size() == 5) {  // --photo x,y,height,yaw,pitch: a still camera for pictures of the maps
      cam.pos = {photo[0], photo[1], std::max(w->ground(photo[0], photo[1]), w->waterZ) + photo[2]};
      cam.q = fpv::Quat::axis({0, 0, 1}, photo[3] * fpv::kPi / 180) * fpv::Quat::axis({0, 1, 0}, -photo[4] * fpv::kPi / 180);
      cam.fovY = 60;
    }
    if (!paused) stepStory(*s, pos, cam, dt), seekGold(pos);
    int rw = W, rh = H;
    {
      fpv::OsdData d{};
      fpv::osdDamage(d, *s);
      video.step(*w, pos, q, outside && s->fate != 2 ? 1 : st.noise, d.hullLoss, d.fate, net ? net->stats.lq() : 100,
                 paused ? 0 : dt);
    }
    const bool air = video.on() && photo.empty(), viaTex = air || pixels != 100;
    if (viaTex) intoPicture(rw, rh);
    shadowsOf(*s, pos, q, *p, rem);
    fpv::beginScene(cam, rw, rh, *w);
    fpv::drawWorld(nullptr);
    if (recording) {
      for (size_t i = 0; i < draft.size(); i++) fpv::drawCheckpoint(draft[i], i ? 0.35f : 1.f);
    } else if (!trial.gates.empty() && !trial.racing()) {
      std::vector<fpv::V3> dots;  // free flight: the ways in, with a dot on each that shows through walls
      for (auto& t : tracks) fpv::drawCheckpoint(t.gates[0], 0.45f), dots.push_back(t.gates[0].c);
      if (!paused) fpv::drawBeacons(dots, 2 * std::tan(cam.fovY * fpv::kPi / 360) / rh);
      const double gap = p->frame.ducted ? 1.6 : 3;
      for (auto& t : tracks) {  // a few arrows show from which side to fly in
        const fpv::Gate& g = t.gates[0];
        if (!st.arrows || fpv::len(g.c - pos) > 70) continue;
        double back = 0;
        fpv::V3 n;
        double d;
        while (back < 4 * gap && !w->contact(g.c - g.dir() * (back + 0.5), 0.3, n, d)) back += 0.5;
        const std::vector<fpv::V3> in{g.c - g.dir() * back, g.c};
        if (back > gap) fpv::drawArrows(in, in[0], gap, back, back, 1.1 + .4 * st.arrows);
      }
    } else if (!trial.gates.empty()) {
      const int n = (int)trial.gates.size(), nx = lp->next;
      if (n > 1) fpv::drawCheckpoint(trial.gates[(nx + 1) % n], 0.25f);
      fpv::drawCheckpoint(trial.gates[nx], 1);
      if (wallT - passT < 0.45) fpv::drawCheckpoint(ghost, float(1 - (wallT - passT) / 0.45), float((wallT - passT) * 1.2));
      if (st.arrows && fpv::canFly(*s, *p)) {
        const double gap = p->frame.ducted ? 1.6 : 3.6;
        if (auto l = route.leg(nx); l && !l->empty()) {
          double off = 1e9;
          for (auto& q2 : *l) off = std::min(off, fpv::len(q2 - pos));
          lostT = off > gap * 1.6 ? lostT + dt : 0;  // left the line: plan a new one from here
          if (lostT > 0.4 && !route.busy()) route.detour(pos, nx), lostT = 0;
          std::vector<fpv::V3> line = *l;  // through the gate and on along the next two legs
          double first = 0;
          for (size_t i = 1; i < line.size(); i++) first += fpv::len(line[i] - line[i - 1]);
          for (int k = 1; k <= 2 && k < n; k++)
            if (auto m = route.leg((nx + k) % n); m && !m->empty())
              line.insert(line.end(), m->begin() + 1, m->end());
            else
              break;
          fpv::drawArrows(line, pos, gap, gap * 13, first, .55 + .45 * st.arrows);
        }
      }
    }
    if (!fpv::hdTraced()) fpv::drawGroundShadow(pos, p->radius * 0.8);
    if (net) drawTrails(rem);
    drawGoals(pos, q, *p, cam, rh);
    if (outside) {
      fpv::DrawQuad d;
      d.pos = pos;
      d.q = q;
      d.p = p;
      for (int i = 0; i < 4; i++) {
        d.rotorAngle[i] = rot[i];
        d.rotorW[i] = s->motorW[i];
      }
      d.damage(*s);
      fpv::drawQuadModel(d);
    }
    drawOthers(rem, dt, st.edges && net);
    drawGhost(*p, cam.pos, double(tk - trial.lap.start), dt);
    {
      fpv::DrawQuad d;
      d.p = p;
      d.damage(*s);
      fx.watch(-1, *p, pos, q, lastVel, d.bladesLost, d.armGone, s->fate, true);
      const double sdt = paused ? 0 : dt * (net ? 1 : st.simSpeed / 100.0);
      fx.draw(*w, dt * (net ? 1 : st.simSpeed / 100.0), cam);
      double rev = 0;
      for (int i = 0; i < 4; i++) rev += std::fabs(s->motorW[i]) / 4;
      fpv::drawAmbient(*w, cam, pos, p->radius, rev * p->propD / 2 / 100, sdt);
      lastVel = s->vel;
    }
    fpv::endScene();
    fpv::OsdData o{};
    o.volts = (float)s->vbat;
    o.cells = p->cells;
    o.amps = (float)s->amps;
    o.mah = (float)(s->usedAh * 1000);
    o.throttle = rc.throttle;
    double r, pi, y;
    fpv::toEuler(q, r, pi, y);
    o.roll = (float)r;
    o.pitch = (float)pi;
    o.alt = float(pos.z - w->spawn.z);
    o.edge = std::max(std::fabs(pos.x), std::fabs(pos.y)) > w->size * 0.92;
    o.speed = (float)fpv::len(s->vel);
    o.armed = armed;
    o.armSwitch = false;
    o.waiting = !armed && !demo;  // the countdown tells the pilot what to do
    o.crashed = s->crashed;
    fpv::osdDamage(o, *s);
    if (outside) o.hullLoss = std::min(o.hullLoss, 0.29f);  // the outside view has no video link
    o.noiseT = (float)std::fmod(wallT, 1000.0);
    o.fovY = (float)cam.fovY;
    osdLook(o);
    o.stick[0] = rc.roll;
    o.stick[1] = rc.pitch;
    o.stick[2] = rc.throttle;
    o.stick[3] = rc.yaw;
    o.mode = rc.mode;
    o.lap = lp->laps;
    o.gate = lp->next;
    o.gates = trial.racing() ? (int)trial.gates.size() : 0;
    {
      const auto& a = trial.pass;
      o.cpAge = float(wallT - passT + 1e-3);
      o.cpSpeed = a.speed, o.cpDelta = a.delta, o.cpMs = a.ms, o.cpTop = a.top;
      o.cpLap = a.lap, o.cpHasDelta = a.hasDelta, o.cpRecord = a.record, o.cpGate = a.gate;
      o.hasLive = trial.hasLive, o.live = trial.live;
      o.lastMs = trial.history.empty() ? 0 : trial.history.back().ms;
    }
    o.lapMs = lp->start >= 0 ? float(tk - lp->start) : -1;
    o.bestMs = (float)lp->best;
    o.flightMs = (float)(flight * 1000);
    if (net) {
      o.rtt = (float)net->stats.rttMs;
      o.loss = (float)std::max(net->stats.downLoss, net->stats.upLoss);
      o.lq = (float)net->stats.lq();
    } else {
      o.rtt = -1;
      o.lq = 100;
    }
    const auto osd = [&](int w, int h) {
      if (!paused && photo.empty()) drawOsdIn(o, w, h);
    };
    if (air) {  // the flight controller writes into the camera picture, so the text suffers with it
      fpv::beginOverlay(rw, rh);
      osd(rw, rh);
      fpv::endOverlay();
    }
    if (viaTex) rlDisableFramebuffer();
    fpv::beginOverlay(W, H);
    if (air)
      fpv::drawVideo(rt.texture.id, W, H, video.snow, video.look, wallT);
    else if (viaTex)
      stretchPicture();
    {
      if (!air) osd(W, H);
      if (net && !paused) drawTags(cam, rem);
      if (!paused && !demo) drawPortalName(cam);
      if (net && !paused && photo.empty()) drawBoard();
      if (!paused && photo.empty()) drawGoalText(cam, o.lapMs, dt);
      shapeBars();
    }
    if (!paused) autoGfx(dt);
    if (st.showFps) {
      const std::string t = TextFormat("%.0f FPS", fps);
      const float z = std::max(8.f, u() * 0.8f);
      fpv::drawText(W - fpv::textWidth(t, z) - u() * 0.6f, H * 0.2f - z * 1.6f, z, t, {220, 226, 230});
    }
    if (net && !net->lastError.empty() && !net->updating && (errT += dt) > 6) net->lastError.clear(), errT = 0;
    if (net && !net->lastError.empty()) fpv::drawText(u() * 4, H * 0.3f, u(), net->lastError, {255, 150, 120});
    if (net && net->unstable()) {  // the own flight goes on, only the others stand still
      const std::string t = net->silentMs() > 3000 ? TextFormat("CONNECTION UNSTABLE, %.0f S", net->silentMs() / 1000) : "CONNECTION UNSTABLE";
      fpv::drawText((W - fpv::textWidth(t, u() * 0.9f)) / 2, H * 0.24f, u() * 0.9f, t, {255, 190, 120});
    }
    if (toastT > 0 && !paused) fpv::drawText((W - fpv::textWidth(toast, u())) / 2, H * 0.30f, u(), toast, {255, 224, 120});
    if (flight < 3 && !demo && !paused && toastT <= 0) {
      std::string h = std::string((xbox() ? "Menu button or Esc: menu   " : "Esc: menu   ")) +
                      fpv::describe(binds.ch[fpv::kReset], false, pad.present, xbox()) + ": reset";
      fpv::drawText((W - fpv::textWidth(h, u())) / 2, H * 0.22f, u(), h, {220, 226, 230});
    }
    if (const int c = trial.racing() && !paused && !s->crashed ? leaving.count() : 0) {
      const std::string t =
          (leaving.slow ? "FLY ON, THE LAP ENDS IN " : "BACK TO THE TRACK, THE LAP ENDS IN ") + std::to_string(c);
      fpv::drawText((W - fpv::textWidth(t, u() * 1.3f)) / 2, H * 0.26f, u() * 1.3f, t, {255, 224, 120});
      if (c != leaveCount) chime(fpv::Chime::Count);
      leaveCount = c;
    } else {
      leaveCount = 0;
    }
    if (!paused && !demo && !s->crashed && fpv::canFly(*s, *p)) {
      const int c = pilot.count();
      const std::string t = c ? std::to_string(c) : pilot.goes() ? pilot.byHand ? "ARMED" : "GO" : "";
      if (c != lastCount && c) chime(fpv::Chime::Count);
      if (!c && lastCount == 1 && pilot.goes()) chime(fpv::Chime::Go), goT = wallT;
      lastCount = c;
      const float z = u() * 5;
      if (!t.empty())
        fpv::drawText((W - fpv::textWidth(t, z)) / 2, H * 0.36f, z, t,
                      c ? fpv::Color3{255, 224, 120} : fpv::Color3{70, 235, 120});
      else if (!pilot.on() && brokenT <= 0) {
        const std::string w1 = pilot.byHand ? pilot.refused ? "THROTTLE DOWN FIRST"
                                              : pad.present ? "DISARMED. LEFT STICK DOWN AND RIGHT, OR " + upper(armKey())
                                                            : "DISARMED. " + upper(armKey()) + " ARMS"
                               : !pilot.landed() ? "THROTTLE ALL THE WAY DOWN TO START"
                               : s->q.rot({0, 0, 1}).z < 0.8
                                   ? "MOTORS OFF. " + fpv::describe(binds.ch[fpv::kReset], false, pad.present, xbox()) +
                                         " RESETS, OR THROTTLE UP AND DOWN TO START"
                                   : "MOTORS OFF. THROTTLE UP AND DOWN TO START";
        fpv::drawText((W - fpv::textWidth(w1, u())) / 2, H * 0.40f, u(), w1, {255, 224, 120});
      }
    }
    if (paused) pause();
    drawBanner(paused ? GetFrameTime() : dt);
    fpv::endOverlay();
    if (!paused && (IsKeyPressed(KEY_ESCAPE) || wantMenu)) {
      wantMenu = false;
      scr = Screen::Pause;
      sel = 0;
      msg.clear();
      quiet();
    }
    lastFrame = t0;
  }
};
#include "missions_ui.h"
#include "clips_ui.h"
#include "keys_ui.h"
#include "film_ui.h"
// Without a window: for scripts and for the automatic test of the installer.
static int updateNow() {
  using U = fpv::Updater;
  U u;
  auto wait = [&] {
    while (u.state() == U::Checking || u.state() == U::Loading) std::this_thread::sleep_for(std::chrono::milliseconds(50));
  };
  u.check();
  wait();
  if (u.state() == U::Current) return puts("This is the newest version."), 0;
  if (u.state() == U::Found) {
    if (!U::canInstall()) return printf("Version %s is at %s\n", u.info().version.c_str(), U::page().c_str()), 3;
    u.download();
    wait();
  }
  std::string why = u.error();
  if (u.state() == U::Ready && u.install(why)) return puts("The installer is running."), 0;
  return fprintf(stderr, "%s\n", why.c_str()), 1;
}
int main(int argc, char** argv) {
  App a;
  int ww = 1280, wh = 720, frames = 0;
  bool local = false, online = false, uncapped = false;
  int gfx = -1, look = -1;
  std::string scrName;
  Settings over;
  for (int i = 1; i < argc; i++) {
    std::string k = argv[i];
    auto v = [&] {
      if (i + 1 >= argc) {
        fprintf(stderr, "missing value for %s\n", k.c_str());
        exit(2);
      }
      return std::string(argv[++i]);
    };
    if (k == "--local")
      local = true;
    else if (k == "--connect") {
      online = true;
      over.host = v();
    } else if (k == "--token-file") {
      std::ifstream f(v());
      f >> over.token;
    } else if (k == "--quad")
      over.quad = v();
    else if (k == "--map")
      over.map = v();
    else if (k == "--mode")
      over.mode = v();
    else if (k == "--size") {
      std::string s = v();
      sscanf(s.c_str(), "%dx%d", &ww, &wh);
    } else if (k == "--demo")
      a.demo = std::stoi(v());
    else if (k == "--shot")
      a.shot = v();
    else if (k == "--photo") {
      std::string s = v();
      a.photo.resize(5);
      if (sscanf(s.c_str(), "%lf,%lf,%lf,%lf,%lf", &a.photo[0], &a.photo[1], &a.photo[2], &a.photo[3], &a.photo[4]) != 5)
        a.photo.clear();
    } else if (k == "--chase")
      a.demoChase = true;
    else if (k == "--screen")
      scrName = v();
    else if (k == "--contract") {  // id:stage
      const std::string s = v();
      const size_t c = s.find(':');
      a.contractWant = s.substr(0, c), a.contractStage = c == std::string::npos ? 0 : std::stoi(s.substr(c + 1)) - 1;
    } else if (k == "--trust-new")
      a.trustNew = true;
    else if (k == "--graphics")
      gfx = std::stoi(v());
    else if (k == "--look") {
      const std::string s = v();
      if (s != "game" && s != "real") return fprintf(stderr, "--look is game or real\n"), 2;
      look = s == "game";
    } else if (k == "--uncapped")
      uncapped = true;
    else if (k == "--version")
      return puts(fpv::kVersion), 0;
    else if (k == "--update")
      return updateNow();
    else {
      printf(
          "usage: fpv_client [--local | --connect HOST[:PORT]] [--token-file FILE] [--mode auto|client|host] [--quad ID] [--map "
          "ID] [--size WxH] [--graphics 0-7] [--look game|real] [--uncapped]\n");
      return k == "--help" ? 0 : 2;
    }
  }
  SetTraceLogLevel(LOG_WARNING);
  a.st.load(configPath());
  if (!kWeb) fpv::crashWatch((fs::path(configPath()).parent_path() / "crash.txt").string());
  if (gfx >= 0) a.st.level(std::min(gfx, (int)fpv::kFrozen)), a.st.gfxAuto = false;
  if (look >= 0) a.st.game = look;
  if (uncapped) a.st.vsync = false, a.st.fpsLimit = 0;
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | (a.st.msaa && a.st.relief == 100 ? FLAG_MSAA_4X_HINT : 0) |
                 (a.st.vsync ? FLAG_VSYNC_HINT : 0));
  InitWindow(ww, wh, "ARKIZA Flight Sim");
  if (!IsWindowReady()) {
    fprintf(stderr, "cannot open a window (OpenGL 3.3 is required)\n");
    return 1;
  }
  SetExitKey(0);
  try {
    fpv::netInit();
    a.data = findData();
    a.db.load(a.data);
    for (auto& [k, q] : a.db.quads) a.presets[k] = fpv::buildQuad(a.db, q);
    a.loadGoals();
    a.applyVideo(!local && !online && !a.demo);
    if (const char* e = std::getenv("FPV_SOAK")) {
      std::stringstream i(e);
      for (std::string x; std::getline(i, x, ',');) a.soak.v.push_back(x);
      a.soak.t = 5;
    }
    a.applySound();
    if (!a.demo) fpv::audioStart();  // carries on silently without a sound device
    if (local || online) {
      auto& s = a.st;
      s.quad = argc && over.quad != "freestyle5" ? over.quad : s.quad;
      if (over.map != "race") s.map = over.map;
      if (over.mode != "auto") s.mode = over.mode;
      if (online) {
        size_t c = over.host.rfind(':');
        s.host = over.host.substr(0, c);
        if (c != std::string::npos) s.port = std::stoi(over.host.substr(c + 1));
        if (!over.token.empty()) s.token = over.token;
      }
    }
    std::map<std::string, Screen> sc{
        {"quad", Screen::Quad},       {"rates", Screen::Rates},         {"controls", Screen::Controls},
        {"server", Screen::Server},   {"settings", Screen::Settings},   {"assign", Screen::Assign}, {"keys", Screen::Keys},
        {"osd", Screen::Osd},         {"graphics", Screen::Graphics},   {"light", Screen::Light},
        {"surface", Screen::Surface}, {"picture", Screen::Picture},     {"view", Screen::View},
        {"sound", Screen::Sound},     {"flight", Screen::Flight},       {"updates", Screen::Updates},
        {"menu", Screen::Menu},       {"colours", Screen::Paint},       {"missions", Screen::Missions},
        {"medals", Screen::Medals},   {"contracts", Screen::Contracts}, {"rewards", Screen::Rewards},
        {"clips", Screen::Clips}};
    if (!a.demo) {
      if (a.st.lastVersion != fpv::kVersion) {
        a.updFresh = !a.st.lastVersion.empty() && fpv::newerVersion(fpv::kVersion, a.st.lastVersion);
        a.st.lastVersion = fpv::kVersion;
        a.st.ignorePad.clear();  // up to 1.0.26 a click could put a controller aside and never bring it back
        if (a.updFresh && !local && !online) a.scr = Screen::Updates;
      }
      if (a.st.updates != 2) a.upd.check();
    }
    if (sc.count(scrName)) a.scr = sc[scrName], a.landT = a.titleT = App::kIntro;
    double last = GetTime(), start = last;
    bool begun = false;
    std::vector<double> ft;
    std::vector<double> lat;
    int code = 0;
    std::function<bool()> frame = [&]() -> bool {  // false ends the program
      double in0 = GetTime(), dt = in0 - last;
      last = in0;
      a.W = GetScreenWidth();
      a.H = GetScreenHeight();
      frames++;
      a.frameNo = frames;
      a.findPad();
      if (static int seen = -1, lvl = -1; !kWeb && (seen != (int)a.scr || lvl != a.st.gfx)) {
        seen = (int)a.scr, lvl = a.st.gfx;
        fpv::crashDoing("screen " + std::to_string(seen) + ", graphics " + std::to_string(lvl) + ", map " + a.mapId() +
                        (a.net ? ", online" : "") + ", " + a.st.quad);
      }
      fpv::crashBeat();
      if (!a.gone.empty()) a.sweep();
      a.soakStep(dt);
      a.logWork();
      if (!kWeb && frames % 60 == 0 && GetMonitorCount() != a.screens) a.applyWindow();  // goggles were plugged in or out
      if (a.scr != Screen::Fly && frames > 5)
        a.menuFps = a.menuFps ? a.menuFps * 0.95 + 0.05 / std::max(dt, 1e-4) : 1 / std::max(dt, 1e-4);
      if (!begun && frames > (a.demo ? 3 : 20)) {
        begun = true;
        if (local) a.startLocal();
        if (online) a.startOnline(true);
        if (a.demo && a.scr != Screen::Fly && (local || online)) {
          fprintf(stderr, "%s\n", a.msg.c_str());
          CloseWindow();
          code = 1;
          return false;
        }
        last = GetTime();
        if (a.demo) start = last;  // loading does not count
      }
      if (IsKeyPressed(KEY_F11) || (IsKeyPressed(KEY_ENTER) && (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT))))
        a.st.fullscreen = !a.st.fullscreen, a.applyWindow();
      a.fps = a.fps ? a.fps * 0.95 + 0.05 / std::max(dt, 1e-4) : 60;
      BeginDrawing();
      if (a.gfxWant && (a.scr == Screen::Fly || a.scr == Screen::Pause || a.scr == Screen::Menu || a.scr == Screen::Replay))
        a.scr == Screen::Menu ? a.applyVideo() : (a.beginLoad(), a.applyVideo());  // once, when the world comes back into view
      if (begun && a.demo && scrName == "pause" && a.scr == Screen::Fly && GetTime() - start > a.demo * .8) a.scr = Screen::Pause;
      bool flying = a.scr == Screen::Fly || a.scr == Screen::Pause;
      if (kWeb && a.mouseHeld) {  // Esc gives the mouse back to the browser, so that is where the menu opens
        bool l = mouseLocked();
        if (a.wasLocked && !l) a.wantMenu = true;
        a.wasLocked = l;
      }
      a.holdMouse(a.mouse() && a.scr == Screen::Fly && !a.demo);
      if (flying)
        a.clipDone(false), a.fly(dt);
      else {
        if (a.net) {
          a.keepOnline();
          if (!a.net->alive()) { a.lost(); }
        } else
          a.pilot.settle(), a.rc = a.pilot.read(a.binds, a.pad, dt);
        a.clipDone(false);
        if (!a.gfxWant && a.scr != Screen::Replay && a.scr != Screen::Film) a.landWork(dt);
        if (a.scr == Screen::Menu)
          a.landScene(dt);
        else if (a.scr == Screen::Replay)
          a.replay(dt);
        else if (a.scr == Screen::Film)
          a.filmPage(dt);
        else {
          rlClearColor(22, 29, 35, 255);
          rlClearScreenBuffers();
        }
        fpv::beginOverlay(a.W, a.H);
        switch (a.scr) {
          case Screen::Menu:
            a.menu(dt);
            break;
          case Screen::Quad:
            a.quadScreen();
            break;
          case Screen::Paint:
            a.paintScreen();
            break;
          case Screen::Rates:
            a.rates();
            break;
          case Screen::Controls:
            a.controls();
            break;
          case Screen::Server:
            a.server();
            break;
          case Screen::Calibrate:
            a.calibrate();
            break;
          case Screen::Settings:
            a.settings();
            break;
          case Screen::Updates:
            a.updatesScreen();
            break;
          case Screen::Graphics:
            a.graphics();
            break;
          case Screen::Light:
            a.light();
            break;
          case Screen::Surface:
            a.surface();
            break;
          case Screen::Picture:
            a.picture();
            break;
          case Screen::Assign:
            a.assign();
            break;
          case Screen::Keys:
            a.keysScreen();
            break;
          case Screen::Lobby:
            a.lobbyScreen();
            break;
          case Screen::Osd:
            a.osdScreen();
            break;
          case Screen::Track:
            a.track();
            break;
          case Screen::Missions:
            a.missionsScreen();
            break;
          case Screen::Medals:
            a.medalsScreen();
            break;
          case Screen::Contracts:
            a.contractsScreen();
            break;
          case Screen::Rewards:
            a.rewardsScreen();
            break;
          case Screen::Clips:
            a.clipsScreen();
            break;
          case Screen::View:
            a.view();
            break;
          case Screen::Sound:
            a.sound();
            break;
          case Screen::Flight:
            a.flightOptions();
            break;
          default:
            break;
        }
        a.drawBanner(dt);
        fpv::endOverlay();
      }
      bool last1 = a.demo && GetTime() - start > a.demo && (!(local || online) || ft.size() > 5);
      if (last1 && !a.shot.empty()) {
        rlDrawRenderBatchActive();
        Image im = LoadImageFromScreen();
        ExportImage(im, a.shot.c_str());
        UnloadImage(im);
      }
      rlSetTexture(0);
      EndDrawing();
      a.endLoad();
      if (flying) {
        ft.push_back(dt * 1000);
        lat.push_back((GetTime() - in0) * 1000);
      }
      return !last1;
    };
#ifdef __EMSCRIPTEN__
    static auto* loop = &frame;  // the browser calls it; this function stays where it is
    emscripten_set_main_loop([] { (*loop)(); }, 0, true);
#endif
    double failed = -100;
    for (bool on = true; on && !a.quit && !WindowShouldClose();) try {
        on = frame();
      } catch (std::exception& e) {  // it ends the flight, not the game, unless it happens again at once
        if (a.demo || GetTime() - failed < 10) throw;
        failed = GetTime();
        fprintf(stderr, "error: %s\n", e.what());
        fpv::crashNote(e.what());
        if (a.net || a.flying) a.leave();
        a.lounge.reset();
        a.scr = Screen::Menu;
        a.say(e.what());
        rlDisableFramebuffer();
        EndDrawing();
      }
    if (code) return code;
    if (a.demo && !ft.empty()) {
      std::sort(ft.begin(), ft.end());
      std::sort(lat.begin(), lat.end());
      printf("frames %zu, frame time median %.2f ms p99 %.2f ms, input to frame handed to display median %.2f ms p99 %.2f ms\n",
             ft.size(), ft[ft.size() / 2], ft[ft.size() * 99 / 100], lat[lat.size() / 2], lat[lat.size() * 99 / 100]);
      if (a.net)
        printf("network: rtt %.1f ms, sent back %llu times, controller %s\n", a.net->stats.rttMs,
               (unsigned long long)a.net->stats.jumps, a.net->fcName.c_str());
      auto& s = a.net ? a.net->own().s : a.craft.s;
      printf("position %.1f %.1f %.1f crashed=%d\n", s.pos.x, s.pos.y, s.pos.z, s.crashed);
    }
    if (!a.demo) a.st.save();
  } catch (std::exception& e) {
    fprintf(stderr, "error: %s\n", e.what());
    fpv::crashNote(e.what());
    CloseWindow();
    return 1;
  }
  a.net.reset();
  a.sitl.reset();
  fpv::audioStop();
  CloseWindow();
  fpv::logEnd();
  return 0;
}
