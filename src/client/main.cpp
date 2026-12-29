#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include "input.h"
#include "session.h"
#include "scene.h"
#include "raylib.h"
#include "rlgl.h"
namespace fs = std::filesystem;
using fpv::json;
static std::string configPath() {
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

struct Settings {
  std::string path, host, token, name = "pilot", mode = "auto", quad = "freestyle5", map = "race", profile = "default",
                                 fc = "auto";
  int port = 7777, radioMs = 0;
  std::string motor, prop, battery;
  std::map<std::string, fpv::Rates> profiles{{"default", {}}};
  std::map<std::string, std::string> pins;
  json binds = json::object();
  bool shadow = false;
  void load(const std::string& p) {
    path = p;
    std::ifstream f(p);
    if (!f) return;
    try {
      json j = json::parse(f);
      host = j.value("host", "");
      port = j.value("port", 7777);
      radioMs = fpv::clampv(j.value("radio_latency_ms", 0), 0, 200);
      token = j.value("token", "");
      name = j.value("name", name);
      mode = j.value("mode", mode);
      quad = j.value("quad", quad);
      map = j.value("map", map);
      fc = j.value("controller", fc);
      motor = j.value("motor", "");
      prop = j.value("prop", "");
      battery = j.value("battery", "");
      profile = j.value("rate_profile", profile);
      if (j.contains("rate_profiles")) {
        profiles.clear();
        for (auto& [k, v] : j["rate_profiles"].items()) profiles[k] = fpv::ratesFromJson(v);
      }
      if (profiles.empty()) profiles["default"] = {};
      if (!profiles.count(profile)) profile = profiles.begin()->first;
      if (j.contains("pins"))
        for (auto& [k, v] : j["pins"].items()) pins[k] = v;
      binds = j.value("bindings", json::object());
    } catch (std::exception& e) { fprintf(stderr, "ignoring damaged settings file: %s\n", e.what()); }
  }
  void save() {
    json j = {{"host", host},
              {"port", port},
              {"radio_latency_ms", radioMs},
              {"token", token},
              {"name", name},
              {"mode", mode},
              {"quad", quad},
              {"map", map},
              {"controller", fc},
              {"motor", motor},
              {"prop", prop},
              {"battery", battery},
              {"rate_profile", profile},
              {"pins", pins},
              {"bindings", binds}};
    for (auto& [k, v] : profiles) j["rate_profiles"][k] = fpv::ratesToJson(v);
    if (!fpv::writePrivateFile(path, j.dump(1) + "\n")) fprintf(stderr, "cannot save %s\n", path.c_str());
  }
};
enum class Screen { Menu, Quad, Rates, Controls, Server, Fly };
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
  std::unique_ptr<fpv::NetSession> net;
  fpv::Craft craft;
  std::unique_ptr<fpv::SitlFc> sitl;
  fpv::QuadParams prm;
  fpv::World world;
  fpv::LapState lap;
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
  int demo = 0;
  std::string shot;
  double demoT = 0;
  bool demoChase = false;

  fpv::QuadConfig cfg() {
    fpv::QuadConfig c = db.quads.count(st.quad) ? db.quads.at(st.quad) : db.quads.begin()->second;
    if (!st.motor.empty()) c.motor = st.motor;
    if (!st.prop.empty()) c.prop = st.prop;
    if (!st.battery.empty()) c.battery = st.battery;
    return c;
  }
  json setup() {
    auto c = cfg();
    return {{"quad", c.preset},
            {"motor", c.motor},
            {"prop", c.prop},
            {"battery", c.battery},
            {"rates", fpv::ratesToJson(st.profiles[st.profile])}};
  }
  std::string bfPath() {
    for (std::string p : {std::string(GetApplicationDirectory()) + "betaflight_sitl", std::string("build/betaflight_sitl"),
                          std::string(GetApplicationDirectory()) + "../betaflight_sitl"})
      if (fs::exists(p)) return p;
    return "";
  }
  void loadBinds() {
    std::string k = pad.present ? pad.name : "keyboard";
    if (k == bindKey) return;
    bindKey = k;
    binds = fpv::defaultBindings(fpv::kindOf(pad));
    if (st.binds.contains(k)) binds = fpv::bindingsFromJson(st.binds[k], binds);
  }
  void saveBinds() {
    st.binds[bindKey] = fpv::bindingsToJson(binds);
    st.save();
  }
  void say(const std::string& m, bool ok = false) {
    msg = m;
    good = ok;
  }
  void respawn() {
    uint32_t sd = 7;
    bool saw = craft.fc.sawDisarm;
    craft = {};
    craft.seed = sd;
    craft.fc.sawDisarm = saw;
    craft.fc.rates = st.profiles[st.profile];
    fpv::resetQuad(craft.s, prm, world);
    lap = {};
    flight = 0;
  }
  void startLocal() {
    auto e = fpv::validate(db, cfg());
    if (!e.empty()) return say(e[0]);
    prm = fpv::buildQuad(db, cfg());
    world = fpv::World::load(data + "/maps/" + st.map + ".json");
    sitl.reset();
    fcName = "built-in controller";
    std::string b = bfPath();
    if (st.fc != "builtin" && !b.empty()) try {
        sitl = std::make_unique<fpv::SitlFc>(b, data + "/betaflight_base.cli", prm.config.cli, st.profiles[st.profile]);
        fcName = "Betaflight SITL";
      } catch (std::exception& x) { say(x.what()); }
    net.reset();
    enterFly();
    respawn();
  }
  void enterFly() {
    scr = Screen::Fly;
    pilot = {};
    acc = 0;
    flight = 0;
    msg.clear();
    rrot.clear();
  }
  void startOnline() {
    if (st.host.empty() || st.token.empty()) {
      scr = Screen::Server;
      sel = 0;
      return say("Enter the server address and your access token first.");
    }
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
                     ". If it matches, choose Fly online again to trust it. Your token was not sent.");
        }
        st.pins[key] = seen;
        st.save();
        n = std::make_unique<fpv::NetSession>(db, data);
        n->connect(st.host, st.port, st.token, seen, seen);
      }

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
      n->join(st.name, setup());
      net = std::move(n);
      sitl.reset();
      enterFly();
    } catch (std::exception& e) { say(e.what()); }
  }
  // ---- widgets ----
  float u() { return std::max(8.0f, std::floor(std::min(W / 80.0f, H / 45.0f) / 1.0f)); }
  void title(const char* t) {
    fpv::drawText(u() * 4, u() * 3, u() * 2, t, {240, 244, 246}, false);
    fpv::drawRect(u() * 4, u() * 5.6f, u() * 6, u() * 0.25f, {224, 123, 40});
  }
  // Returns -1/1 for left/right or 2 when activated.
  int row(int i, float y, const std::string& l, const std::string& v, bool choice, bool on = true) {
    float s = u(), x = s * 4, w = std::min(W - 8 * s, s * 72);
    Vector2 m = GetMousePosition();
    bool hov = on && m.x >= x && m.x < x + w && m.y >= y - s * 0.6f && m.y < y + s * 1.7f;
    Vector2 d = GetMouseDelta();
    if (hov && (d.x || d.y)) sel = i;
    bool cur = sel == i;
    if (cur) fpv::drawRect(x - s * 0.6f, y - s * 0.6f, w, s * 2.2f, {44, 58, 68});
    fpv::Color3 c = on ? (cur ? fpv::Color3{255, 255, 255} : fpv::Color3{205, 214, 220}) : fpv::Color3{120, 130, 138};
    fpv::drawText(x, y, s, l, c, false);
    if (!v.empty())
      fpv::drawText(x + s * 24, y, s, choice && cur ? "< " + v + " >" : v,
                    cur ? fpv::Color3{255, 190, 120} : fpv::Color3{160, 205, 225}, false);
    if (!cur || !on || editField >= 0 || bindCh >= 0 || wizard >= 0) return 0;
    if (choice && (IsKeyPressed(KEY_LEFT) || IsKeyPressedRepeat(KEY_LEFT))) return -1;
    if (choice && (IsKeyPressed(KEY_RIGHT) || IsKeyPressedRepeat(KEY_RIGHT))) return 1;
    if (IsKeyPressed(KEY_ENTER)) return choice ? 1 : 2;
    if (hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return choice ? (m.x < x + s * 27 && m.x > x + s * 23 ? -1 : 1) : 2;
    if (hov && choice && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) return -1;
    return 0;
  }
  void nav(int n) {
    if (editField >= 0 || bindCh >= 0 || wizard >= 0) return;
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressedRepeat(KEY_DOWN)) sel = (sel + 1) % n;
    if (IsKeyPressed(KEY_UP) || IsKeyPressedRepeat(KEY_UP)) sel = (sel + n - 1) % n;
    sel = std::min(sel, n - 1);
    if (IsKeyPressed(KEY_ESCAPE)) {
      if (scr == Screen::Menu)
        quit = true;
      else
        go(Screen::Menu);
    }
  }
  void go(Screen s) {
    st.save();
    scr = s;
    sel = 0;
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
  template <class M>
  static std::string cycle(const M& m, const std::string& cur, int d) {
    std::vector<std::string> k;
    int at = 0;
    for (auto& [id, v] : m) {
      if (id == cur) at = (int)k.size();
      k.push_back(id);
    }
    return k[(at + d + k.size()) % k.size()];
  }
  bool textField(int f, std::string& v, size_t mx) {
    if (editField != f) return false;
    for (int c = GetCharPressed(); c; c = GetCharPressed())
      if (c > 32 && c < 127 && edit.size() < mx) edit += (char)c;
    if ((IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE)) && !edit.empty()) edit.pop_back();
    if ((IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_LEFT_SUPER)) && IsKeyPressed(KEY_V))
      if (const char* c = GetClipboardText())
        for (; *c; c++)
          if (*c > 32 && *c < 127 && edit.size() < mx) edit += *c;
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_TAB)) {
      v = edit;
      editField = -1;
      st.save();
      return true;
    }
    if (IsKeyPressed(KEY_ESCAPE)) editField = -1;
    return false;
  }

  void menu() {
    float s = u(), y = s * 8, d = s * 2.6f;
    title("FPV SIMULATOR");
    static const std::map<std::string, std::string> maps{{"open", "Lighthouse Island"},
                                                         {"park", "Castle Ruins"},
                                                         {"race", "Alpine Valley race"},
                                                         {"site", "Construction Site"},
                                                         {"town", "Old Town"}},
        modes{{"auto", "Automatic"}, {"client", "Render on this PC"}, {"host", "Render on the server"}};
    int r;
    if (row(0, y, "Fly offline", "", false) == 2) return startLocal();
    if (row(1, y += d, "Fly online", st.host.empty() ? "no server set" : st.host + ":" + std::to_string(st.port), false) == 2) {
      say("Connecting...");
      return startOnline();
    }
    if ((r = row(2, y += d, "Map (offline)", maps.count(st.map) ? maps.at(st.map) : st.map, true)))
      st.map = cycle(maps, st.map, r);
    if (row(3, y += d, "Quad and parts", db.quads.count(st.quad) ? db.quads.at(st.quad).name : "", false) == 2)
      return go(Screen::Quad);
    if (row(4, y += d, "Rates", st.profile, false) == 2) return go(Screen::Rates);
    if (row(5, y += d, "Controls", pad.present ? pad.name.substr(0, 34) : "keyboard", false) == 2) return go(Screen::Controls);
    if (row(6, y += d, "Server and name", st.name, false) == 2) return go(Screen::Server);
    if ((r = row(7, y += d, "Online mode", modes.count(st.mode) ? modes.at(st.mode) : st.mode, true)))
      st.mode = cycle(modes, st.mode, r);
    if (row(8, y += d, "Quit", "", false) == 2) quit = true;
    nav(9);
    footer("Arrow keys and Enter, or the mouse");
  }
  void quadScreen() {
    float s = u(), y = s * 8, d = s * 2.4f;
    title("QUAD AND PARTS");
    auto c = cfg();
    int r;
    if ((r = row(0, y, "Quad", db.quads.at(c.preset).name, true))) {
      st.quad = cycle(db.quads, c.preset, r);
      st.motor = st.prop = st.battery = "";
    }
    if ((r = row(1, y += d, "Motor", db.motors.at(c.motor).name, true))) st.motor = cycle(db.motors, c.motor, r);
    if ((r = row(2, y += d, "Propeller", db.props.at(c.prop).name, true))) st.prop = cycle(db.props, c.prop, r);
    if ((r = row(3, y += d, "Battery", db.batteries.at(c.battery).name, true))) st.battery = cycle(db.batteries, c.battery, r);
    if (row(4, y += d, "Restore standard parts", "", false) == 2) st.motor = st.prop = st.battery = "";
    if (row(5, y += d, "Back", "", false) == 2) return go(Screen::Menu);
    y += d * 1.3f;
    auto errs = fpv::validate(db, cfg());
    if (errs.empty()) {
      static std::string key;
      static fpv::QuadParams p;
      static fpv::BenchPoint b;
      auto q = cfg();
      std::string k = q.preset + q.motor + q.prop + q.battery;
      if (k != key) {
        key = k;
        p = fpv::buildQuad(db, q);
        b = fpv::thrustBench(p, 1, fpv::openCircuitCell(1, p.vCellMax) * p.cells * 0.93);
      }
      fpv::drawText(s * 4, y, s,
                    TextFormat("Weight %.0f g   Thrust %.0f g per motor   Thrust to weight %.1f", p.mass * 1000, b.thrustG,
                               4 * b.thrustG / (p.mass * 1000)),
                    {160, 205, 225}, false);
      fpv::drawText(s * 4, y + s * 1.8f, s, TextFormat("Full throttle %.0f A per motor, %.0f rpm", b.amps, b.rpm),
                    {160, 205, 225}, false);
      if (b.amps > p.escAmp || b.amps > p.iMax * 1.15)
        fpv::drawText(s * 4, y + s * 3.6f, s, "Full throttle exceeds the motor or ESC rating.", {255, 190, 90}, false);
    } else
      for (auto& e : errs) {
        size_t per = (size_t)((W - 8 * s) / s);
        std::string m = e;
        while (!m.empty()) {
          size_t k = m.size() <= per ? m.size() : m.rfind(' ', per);
          if (k == std::string::npos || !k) k = per;
          fpv::drawText(s * 4, y, s, m.substr(0, k), {255, 150, 120}, false);
          y += s * 1.6f;
          m = k < m.size() ? m.substr(k + 1) : "";
        }
      }
    nav(6);
    footer("Left and right change a part. Esc goes back.");
  }
  void rates() {
    float s = u(), y = s * 8, d = s * 2.1f;
    title("RATES");
    auto& r = st.profiles[st.profile];
    int k;
    if ((k = row(0, y, "Profile", st.profile, true))) st.profile = cycle(st.profiles, st.profile, k);
    const char* ax[3] = {"Roll", "Pitch", "Yaw"};
    int i = 1;
    y += s * 0.6f;
    for (int a = 0; a < 3; a++) {
      auto adj = [&](const char* n, float& v, float lo, float hi) {
        int q = row(i++, y += d, std::string(ax[a]) + " " + n, TextFormat("%.2f", v), true);
        if (q) v = fpv::clampv(std::round((v + q * (IsKeyDown(KEY_LEFT_SHIFT) ? 0.10f : 0.01f)) * 100) / 100, lo, hi);
      };
      adj("RC rate", r.rcRate[a], 0.01f, 2.55f);
      adj("super rate", r.super[a], 0, 0.99f);
      adj("expo", r.expo[a], 0, 1);
      fpv::drawText(s * 42, y, s, TextFormat("max %.0f deg/s", fpv::betaflightRate(r, a, 1)), {130, 145, 155}, false);
      y += s * 0.4f;
    }
    if (row(10, y += d, "Save as new profile", editField == 0 ? edit + "_" : "", false) == 2) {
      editField = 0;
      edit = "";
      while (GetCharPressed()) {}
    } else {
      std::string n;
      if (textField(0, n, 16) && !n.empty()) {
        fpv::Rates c = st.profiles[st.profile];
        st.profiles[n] = c;
        st.profile = n;
        st.save();
      }
    }
    if (row(11, y += d, "Delete this profile", "", false, st.profiles.size() > 1) == 2) {
      st.profiles.erase(st.profile);
      st.profile = st.profiles.begin()->first;
    }
    if (row(12, y += d, "Back", "", false) == 2) return go(Screen::Menu);
    nav(13);
    footer("Left and right adjust, Shift for bigger steps");
  }
  void controls() {
    float s = u(), y = s * 8, d = s * 2.3f;
    title("CONTROLS");
    fpv::drawText(s * 24, s * 3.5f, s, bindKey.substr(0, 40), {160, 205, 225}, false);
    if (bindCh >= 0) {
      auto& b = binds.ch[bindCh];
      bool stick = bindCh < 4, done = false;
      if (IsKeyPressed(KEY_ESCAPE)) {
        bindCh = wizard = -1;
      } else {
        size_t m = 0;
        float best = 0.6f;  // the axis that moved most
        for (size_t i = 0; i < pad.axes.size() && i < padBase.axes.size(); i++)
          if (std::fabs(pad.axes[i] - padBase.axes[i]) > best)
            best = std::fabs(pad.axes[i] - padBase.axes[i]), m = i, done = true;
        if (done) {
          b.axis = (int)m;
          b.invert = pad.axes[m] < padBase.axes[m];
          b.button = -1;
          if (wizard >= 0 && bindCh == fpv::kThrottle) binds.throttleFromCentre = std::fabs(padBase.axes[m]) < 0.4f;
        }
        if (!done)
          for (size_t i = 0; i < pad.buttons.size() && i < padBase.buttons.size(); i++)
            if (pad.buttons[i] && !padBase.buttons[i] && !stick) {
              b.button = (int)i;
              b.axis = -1;
              done = true;
              break;
            }
        if (!done && wizard < 0 && GetTime() - bindT > 0.2)
          if (int k = GetKeyPressed()) {
            b.keyPos = k;
            if (stick && b.keyNeg == k) b.keyNeg = 0;
            done = true;
          }
        if (done) {
          saveBinds();
          bindCh = -1;
          padBase = pad;
          bindT = GetTime();
          if (wizard >= 0 && ++wizard > fpv::kMode) {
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
      if (wizard >= 0 && GetTime() - bindT > 0.5) bindCh = wizard;
    }
    static const char* kAsk[] = {"push ROLL fully right",           "push PITCH fully forward",
                                 "push THROTTLE fully up",          "push YAW fully right",
                                 "switch ARM off, then on",         "flip the MODE switch",
                                 "move a switch or press a button", "move a switch or press a button"};
    for (int c = 0; c < fpv::kChannels; c++) {
      bool wait = bindCh == c;
      int r = row(c, y, fpv::kChannelName[c], wait ? kAsk[c] : fpv::describe(binds.ch[c], c < 4, pad.present), false);
      if (r == 2) {
        bindCh = c;
        padBase = pad;
        bindT = GetTime();
        while (GetKeyPressed()) {}
      }
      if (c < 4) {
        float v = c == 0 ? rc.roll : c == 1 ? rc.pitch : c == 2 ? rc.throttle * 2 - 1 : rc.yaw, x = s * 58, w = s * 12;
        if (x + w < W) {
          fpv::drawRect(x, y + s * 0.3f, w, s * 0.4f, {60, 74, 84});
          fpv::drawRect(x + (v + 1) / 2 * w - s * 0.3f, y, s * 0.6f, s, {224, 123, 40});
        }
      }
      y += d;
    }
    if (row(8, y, "Set up radio or gamepad", pad.present ? "step by step" : "connect one first", false, pad.present) == 2) {
      wizard = 0;
      padBase = pad;
      bindT = GetTime();
      say("Throttle down, switches off, let go of the sticks. Then follow the text next to each channel.", true);
    }
    if (row(9, y += d, "Throttle", binds.throttleFromCentre ? "zero at stick centre" : "zero at stick bottom", true)) {
      binds.throttleFromCentre = !binds.throttleFromCentre;
      saveBinds();
    }
    if (int r = row(10, y += d, "Deadband", TextFormat("%.0f%%", binds.deadband * 100), true)) {
      binds.deadband = fpv::clampv(binds.deadband + r * 0.01, 0.0, 0.2);
      saveBinds();
    }
    if (int r = row(11, y += d, "Radio latency (offline)", TextFormat("%d ms", st.radioMs), true)) {
      st.radioMs = fpv::clampv(st.radioMs + r, 0, 200);
      st.save();
    }
    if (row(12, y += d, "Restore defaults", "", false) == 2) {
      binds = fpv::defaultBindings(fpv::kindOf(pad));
      saveBinds();
    }
    if (row(13, y += d, "Back", "", false) == 2) return go(Screen::Menu);
    nav(14);
    footer(bindCh >= 0 || wizard >= 0 ? "Esc cancels"
                                      : "Enter rebinds one channel. EdgeTX radios: choose USB Joystick on the radio.");
  }
  void server() {
    float s = u(), y = s * 8, d = s * 2.6f;
    title("SERVER");
    std::string port = std::to_string(st.port);
    auto f = [&](int i, const char* l, std::string& v, size_t mx, bool secret) {
      std::string show = editField == i         ? (secret ? std::string(edit.size(), '*') : edit) + "_"
                         : secret && !v.empty() ? "saved"
                                                : v;
      if (show.size() > 44) show = show.substr(show.size() - 44);
      if (row(i, y, l, show, false) == 2) {
        editField = i;
        edit = secret ? "" : v;
        while (GetCharPressed()) {}
      } else
        textField(i, v, mx);
      y += d;
    };
    f(0, "Address", st.host, 200, false);
    f(1, "Port", port, 5, false);
    f(2, "Access token", st.token, 100, true);
    f(3, "Pilot name", st.name, 20, false);
    int p = atoi(port.c_str());
    if (p > 0 && p < 65536) st.port = p;
    std::string key = st.host + ":" + std::to_string(st.port);
    bool pin = st.pins.count(key);
    if (row(4, y, "Forget server identity", pin ? st.pins[key].substr(0, 24) + "..." : "none stored", false, pin) == 2)
      st.pins.erase(key);
    if (row(5, y += d, "Back", "", false) == 2) return go(Screen::Menu);
    nav(6);
    footer("Enter edits a field, Ctrl+V pastes");
  }
  void fly(double dt) {
    double t0 = GetTime();
    rc = pilot.read(binds, pad, dt);
    bool rst = pilot.reset;
    if (pilot.viewPressed) chase = !chase;
    if (demo) {
      demoT += dt;
      rc = {};
      rc.arm = demoT > 1;
      rc.mode = 1;
      const auto& c = net ? net->own().s : craft.s;
      const auto& pp = net ? net->params() : prm;
      if (demoT > 1.3) {
        double hov = pp.frame.ducted ? 0.22 : 0.135;
        rc.throttle = (float)fpv::clampv(hov + 0.05 * (4 + (net ? net->world.spawn.z : world.spawn.z) - c.pos.z) - 0.06 * c.vel.z,
                                         0.0, 0.6);
        rc.pitch = demoT > 3 ? 0.18f : 0;
      }
      chase = demoChase;
    }
    fpv::V3 pos;
    fpv::Quat q;
    const fpv::QuadState* s;
    const fpv::QuadParams* p;
    fpv::LapState* lp;
    fpv::LapState nl;
    const fpv::World* w;
    uint32_t tk;
    bool armed;
    std::vector<fpv::RemoteQuad> rem;
    if (net) {
      net->update(rc, rst);
      if (!net->alive()) {
        std::string e = net->lastError.empty() ? "Connection to the server was lost." : net->lastError;
        net.reset();
        scr = Screen::Menu;
        return say(e);
      }
      pos = net->viewPos();
      q = net->viewQuat();
      s = &net->own().s;
      p = &net->params();
      nl = net->lap();
      lp = &nl;
      w = &net->world;
      tk = net->tick();
      armed = net->own().out.armed;
      rem = net->remotes();
    } else {
      if (rst && !resetHeld) respawn();
      resetHeld = rst;
      acc += std::min(dt, 0.1) * 1000;
      try {
        while (acc >= 1) {
          acc -= 1;
          tick++;
          fpv::V3 a = craft.s.pos;
          rcLine[tick & 255] = rc;
          craft.step(prm, world, rcLine[(tick - st.radioMs) & 255], tick / fpv::kBlock, fpv::SimOptions{}, tick, sitl.get());
          if (!craft.s.crashed) fpv::updateLap(world, lap, a, craft.s.pos, tick);
        }
      } catch (std::exception& e) {
        say(e.what());
        sitl.reset();
        fcName = "built-in controller";
      }
      s = &craft.s;
      p = &prm;
      lp = &lap;
      w = &world;
      tk = tick;
      armed = craft.out.armed;
      pos = s->pos + s->vel * (acc * 1e-3);
      q = s->q * fpv::Quat::rotvec(s->w * (acc * 1e-3));
    }
    if (armed) flight += dt;
    if (s->crashed && pilot.reset) flight = 0;
    for (int i = 0; i < 4; i++) rot[i] = std::fmod(rot[i] + s->motorW[i] * dt, 2 * fpv::kPi);
    fpv::Camera cam = fpv::fpvCamera(pos, q, *p);
    if (chase) {
      double r, pi, y;
      fpv::toEuler(q, r, pi, y);
      double a = fpv::kPi / 2 - y * fpv::kPi / 180, L = p->radius * 4.2;
      cam.pos = pos + fpv::V3{-std::cos(a) * L, -std::sin(a) * L, L * 0.45};
      cam.pos.z = std::max(cam.pos.z, std::max(w->ground(cam.pos.x, cam.pos.y), w->waterZ) + 0.12);
      cam.q = fpv::Quat::axis({0, 0, 1}, a) * fpv::Quat::axis({0, 1, 0}, 0.33);
      cam.fovY = 60;
    }
    fpv::beginScene(cam, W, H, *w);
    fpv::drawWorld(w->gates.empty() ? -1 : lp->next);
    fpv::drawGroundShadow(pos, p->radius * 0.8);
    if (chase) {
      fpv::DrawQuad d;
      d.pos = pos;
      d.q = q;
      d.p = p;
      for (int i = 0; i < 4; i++) {
        d.rotorAngle[i] = rot[i];
        d.rotorW[i] = s->motorW[i];
      }
      fpv::drawQuadModel(d);
    }
    for (auto& r : rem) {
      auto& a = rrot[r.id];
      fpv::DrawQuad d;
      d.pos = r.pos;
      d.q = r.q;
      auto it = presets.find(r.preset);
      d.p = it == presets.end() ? &presets.begin()->second : &it->second;
      for (int i = 0; i < 4; i++) {
        a[i] = std::fmod(a[i] + r.rotorW[i] * dt, 2 * fpv::kPi);
        d.rotorAngle[i] = a[i];
        d.rotorW[i] = r.rotorW[i];
      }
      fpv::drawQuadModel(d);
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
    o.armSwitch = rc.arm;
    o.crashed = s->crashed;
    o.mode = rc.mode;
    o.lap = lp->laps;
    o.gate = lp->next;
    o.gates = (int)w->gates.size();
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
    fpv::beginOverlay(W, H);
    fpv::drawOsd(o, W, H);
    if (net && !net->lastError.empty()) fpv::drawText(u() * 4, H * 0.3f, u(), net->lastError, {255, 150, 120});
    if (flight < 3 && !demo) {
      std::string h = std::string("Controller: ") + (net ? net->fcName : fcName) + "   Esc: menu";
      fpv::drawText((W - fpv::textWidth(h, u())) / 2, H * 0.22f, u(), h, {220, 226, 230});
    }
    fpv::endOverlay();
    if (IsKeyPressed(KEY_ESCAPE)) {
      net.reset();
      sitl.reset();
      scr = Screen::Menu;
      sel = 0;
    }
    lastFrame = t0;
  }
};
int main(int argc, char** argv) {
  App a;
  int ww = 1280, wh = 720, frames = 0;
  bool local = false, online = false, uncapped = false;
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
    else if (k == "--chase")
      a.demoChase = true;
    else if (k == "--screen")
      scrName = v();
    else if (k == "--trust-new")
      a.trustNew = true;
    else if (k == "--uncapped")
      uncapped = true;
    else {
      printf(
          "usage: fpv_client [--local | --connect HOST[:PORT]] [--token-file FILE] [--mode auto|client|host] [--quad ID] [--map "
          "ID] [--size WxH] [--uncapped]\n");
      return k == "--help" ? 0 : 2;
    }
  }
  SetTraceLogLevel(LOG_WARNING);
  SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | (uncapped ? 0 : FLAG_VSYNC_HINT));
  InitWindow(ww, wh, "FPV Simulator");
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
    a.st.load(configPath());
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
        {"quad", Screen::Quad}, {"rates", Screen::Rates}, {"controls", Screen::Controls}, {"server", Screen::Server}};
    if (sc.count(scrName)) a.scr = sc[scrName];
    double last = GetTime(), start = last;
    bool begun = false;
    std::vector<double> ft;
    std::vector<double> lat;
    while (!a.quit && !WindowShouldClose()) {
      double in0 = GetTime(), dt = in0 - last;
      last = in0;
      a.W = GetScreenWidth();
      a.H = GetScreenHeight();
      a.pad = fpv::readPad();
      a.loadBinds();
      frames++;
      if (a.scr != Screen::Fly && frames > 5)
        a.menuFps = a.menuFps ? a.menuFps * 0.95 + 0.05 / std::max(dt, 1e-4) : 1 / std::max(dt, 1e-4);
      if (!begun && frames > 20) {
        begun = true;
        if (local) a.startLocal();
        if (online) a.startOnline();
        if (a.demo && a.scr != Screen::Fly && (local || online)) {
          fprintf(stderr, "%s\n", a.msg.c_str());
          CloseWindow();
          return 1;
        }
        last = GetTime();
      }
      BeginDrawing();
      bool flying = a.scr == Screen::Fly;
      if (flying)
        a.fly(dt);
      else {
        a.rc = a.pilot.read(a.binds, a.pad, dt);
        rlClearColor(22, 29, 35, 255);
        rlClearScreenBuffers();
        fpv::beginOverlay(a.W, a.H);
        switch (a.scr) {
          case Screen::Menu:
            a.menu();
            break;
          case Screen::Quad:
            a.quadScreen();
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
          default:
            break;
        }
        fpv::endOverlay();
      }
      bool last1 = a.demo && GetTime() - start > a.demo;
      if (last1 && !a.shot.empty()) {
        rlDrawRenderBatchActive();
        Image im = LoadImageFromScreen();
        ExportImage(im, a.shot.c_str());
        UnloadImage(im);
      }
      rlSetTexture(0);
      EndDrawing();
      if (flying) {
        ft.push_back(dt * 1000);
        lat.push_back((GetTime() - in0) * 1000);
      }
      if (last1) break;
    }
    if (a.demo && !ft.empty()) {
      std::sort(ft.begin(), ft.end());
      std::sort(lat.begin(), lat.end());
      printf("frames %zu, frame time median %.2f ms p99 %.2f ms, input to frame handed to display median %.2f ms p99 %.2f ms\n",
             ft.size(), ft[ft.size() / 2], ft[ft.size() * 99 / 100], lat[lat.size() / 2], lat[lat.size() * 99 / 100]);
      if (a.net)
        printf("network: rtt %.1f ms, correction mean %.2f mm max %.1f mm, controller %s\n", a.net->stats.rttMs,
               a.net->stats.corrMm, a.net->stats.corrMaxMm, a.net->fcName.c_str());
      auto& s = a.net ? a.net->own().s : a.craft.s;
      printf("position %.1f %.1f %.1f crashed=%d\n", s.pos.x, s.pos.y, s.pos.z, s.crashed);
    }
    if (!a.demo) a.st.save();
  } catch (std::exception& e) {
    fprintf(stderr, "error: %s\n", e.what());
    CloseWindow();
    return 1;
  }
  a.net.reset();
  a.sitl.reset();
  CloseWindow();
  return 0;
}
