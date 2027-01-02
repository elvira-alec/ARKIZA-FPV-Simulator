#include "input.h"
#include "raylib.h"
extern "C" {  // from the GLFW copy inside raylib
int glfwJoystickPresent(int);
int glfwJoystickIsGamepad(int);
const float* glfwGetJoystickAxes(int, int*);
const unsigned char* glfwGetJoystickButtons(int, int*);
const char* glfwGetJoystickName(int);
const char* glfwGetJoystickGUID(int);
struct GLFWgamepadstate {
  unsigned char buttons[15];
  float axes[6];
};
int glfwGetGamepadState(int, GLFWgamepadstate*);
}
namespace fpv {
const char* kChannelName[kChannels] = {"Roll",       "Pitch",       "Throttle",       "Yaw",        "Arm, disarm", "Flight mode",
                                       "Reset quad", "Change view", "Set checkpoint", "Pause menu", "Track on/off",
                                       "Static on/off", "Save a clip"};
static std::string lower(std::string s) {
  for (char& c : s) c = (char)tolower((unsigned char)c);
  return s;
}
PadKind kindOf(const PadState& p) {
  if (!p.present) return PadKind::Keyboard;
  std::string n = lower(p.name);
  auto has = [&](const char* k) { return n.find(k) != std::string::npos; };
  for (const char* k : {"radiomaster", "edgetx", "opentx", "taranis", "frsky", "jumper", "flysky", "betafpv", "tbs", "tango",
                        "iflight", "axisflying"})
    if (has(k)) return PadKind::Radio;
  if (has("elrs") || has("expresslrs")) return PadKind::ElrsBluetooth;
  return p.mapped ? PadKind::Gamepad : PadKind::Radio;
}
Bindings defaultBindings(PadKind kind) {
  Bindings b;
  // Keys work next to every controller.
  const int keys[kChannels][2] = {{KEY_RIGHT, KEY_LEFT},
                                  {KEY_UP, KEY_DOWN},
                                  {KEY_W, KEY_S},
                                  {KEY_D, KEY_A},
                                  {KEY_X, 0},
                                  {KEY_G, 0},
                                  {KEY_R, 0},
                                  {KEY_V, 0},
                                  {KEY_M, 0},
                                  {KEY_P, 0},
                                  {KEY_T, 0},
                                  {KEY_C, 0},
                                  {KEY_B, 0}};
  for (int i = 0; i < kChannels; i++) b.ch[i] = {-1, false, -1, keys[i][0], keys[i][1], {}};
  auto axes = [&](std::initializer_list<int> a) {  // roll, pitch, throttle, yaw, arm, mode
    int i = 0;
    for (int x : a) b.ch[i++].axis = x;
  };
  switch (kind) {
    case PadKind::Keyboard:
      break;
    case PadKind::Gamepad:
      axes({2, 3, 1, 0});
      b.ch[kPitch].invert = b.ch[kThrottle].invert = true;
      // A 0, B 1, X 2, Y 3, LB 4, RB 5, View 6, Menu 7. A stays free, it chooses in the menus.
      b.ch[kMode].button = 1, b.ch[kReset].button = 2, b.ch[kView].button = 3;
      b.ch[kClip].button = 4, b.ch[kMark].button = 5, b.ch[kTrack].button = 6, b.ch[kMenu].button = 7;
      b.deadband = 0.06;  // sprung thumb sticks come to rest a little off the middle
      b.throttleFromCentre = true;
      break;
    case PadKind::Radio:  // EdgeTX and OpenTX over USB: CH1-CH8 are axes 0-7 (usbd_hid_joystick.c)
      axes({0, 1, 2, 3, 4, 5});
      b.deadband = 0;
      break;
    case PadKind::ElrsBluetooth:  // ExpressLRS sends CH1 CH2 CH5 CH6 CH3 CH4 (devBLE.cpp, ESP32-BLE-Gamepad 0.7.5)
      axes({0, 1, 4, 5, 2, 3});
      b.deadband = 0;
      break;
  }
  b.ch[kArm].axis = -1;  // a switch arms only when the pilot chose it, otherwise a flick would stop the motors
  return b;
}
json bindingsToJson(const Bindings& b) {
  json j = {{"arm_key", true}, {"throttle_from_centre", b.throttleFromCentre}, {"deadband", b.deadband}, {"key_rate", b.keyRate}};
  for (auto& c : b.cal) j["calibration"].push_back({c.lo, c.mid, c.hi});
  for (int i = 0; i < kChannels; i++) {
    auto& c = b.ch[i];
    auto one = [](const Binding& k) {
      return json{{"axis", k.axis}, {"invert", k.invert}, {"button", k.button}, {"key_pos", k.keyPos}, {"key_neg", k.keyNeg}};
    };
    json e = one(c);
    for (auto& k : c.also) e["also"].push_back(one(k));
    j["channels"].push_back(e);
  }
  return j;
}
Bindings bindingsFromJson(const json& j, Bindings b) {
  b.throttleFromCentre = j.value("throttle_from_centre", b.throttleFromCentre);
  b.deadband = j.value("deadband", b.deadband);
  b.keyRate = j.value("key_rate", b.keyRate);
  b.cal.clear();
  if (j.contains("calibration"))
    for (auto& c : j["calibration"]) {
      AxisCal k{c.at(0), c.at(1), c.at(2)};
      b.cal.push_back(k.hi - k.lo > 0.1f && k.mid >= k.lo && k.mid <= k.hi ? k : AxisCal{});
    }
  if (j.contains("channels"))
    for (size_t i = 0; i < j["channels"].size() && i < kChannels; i++) {
      auto& c = j["channels"][i];
      auto one = [](const json& k) {
        Binding o;
        o.axis = k.value("axis", -1);
        o.invert = k.value("invert", false);
        o.button = k.value("button", -1);
        o.keyPos = k.value("key_pos", 0);
        o.keyNeg = k.value("key_neg", 0);
        return o;
      };
      b.ch[i] = one(c);
      if (c.contains("also"))
        for (auto& k : c["also"])
          if (b.ch[i].also.size() < 3) b.ch[i].also.push_back(one(k));
    }
  if (j.contains("channels") && j["channels"].size() <= kStatic) {
    // Saved before static had a key. The old standard keys move on: mode M to G, checkpoint C to M, static gets C. What the
    // pilot chose stays, and a key that is taken is not given twice.
    auto uses = [&](int key) {
      for (int i = 0; i < kStatic; i++) {
        bool u = b.ch[i].keyPos == key || b.ch[i].keyNeg == key;
        for (auto& o : b.ch[i].also) u |= o.keyPos == key || o.keyNeg == key;
        if (u) return true;
      }
      return false;
    };
    auto move = [&](int c, int from, int to) {
      if (uses(to)) return;
      if (b.ch[c].keyPos == from) b.ch[c].keyPos = to;
      for (auto& o : b.ch[c].also)
        if (o.keyPos == from) o.keyPos = to;
    };
    move(kMode, KEY_M, KEY_G);
    move(kMark, KEY_C, KEY_M);
    if (uses(KEY_C)) b.ch[kStatic] = {};
  }
  if (j.contains("channels") && j["channels"].size() <= kClip)  // saved before clips had a key: what the pilot chose stays
    for (int i = 0; i < kClip; i++) {
      auto look = [&](const Binding& k) {
        if (k.keyPos == KEY_B || k.keyNeg == KEY_B) b.ch[kClip].keyPos = 0;
        if (k.button >= 0 && k.button == b.ch[kClip].button) b.ch[kClip].button = -1;
      };
      look(b.ch[i]);
      for (auto& o : b.ch[i].also) look(o);
    }
  if (!j.value("arm_key", false) && j.contains("channels")) {  // saved before it could be chosen
    b.ch[kArm] = {};
    b.ch[kArm].keyPos = KEY_X;
    for (int i = 0; i < kChannels; i++) {
      bool u = i != kArm && (b.ch[i].keyPos == KEY_X || b.ch[i].keyNeg == KEY_X);
      for (auto& o : b.ch[i].also) u |= o.keyPos == KEY_X || o.keyNeg == KEY_X;
      if (u) b.ch[kArm] = {};
    }
  }
  return b;
}
int padRank(const PadState& p, const std::string& guid) {
  if (!p.present) return 0;
  // EdgeTX and OpenTX: USB vendor 1209, product 4F54, whatever the radio calls itself
  if (guid.size() >= 20 && guid.compare(8, 4, "0912") == 0 && guid.compare(16, 4, "544f") == 0) return 6;
  PadState q = p;
  q.mapped = true;  // now only a known name makes it a radio
  if (kindOf(q) != PadKind::Gamepad) return 5;
  if (p.mapped) return 3;
  return p.axes.size() >= 4 ? 4 : p.axes.size() >= 2 ? 1 : 0;  // some keyboards and mice pretend to be a joystick
}
void PadChoice::look(const PadState& p, bool calm) {
  for (auto& r : rest_)
    if (r.id == p.id && r.name == p.name && r.axes.size() == p.axes.size() && r.buttons.size() == p.buttons.size()) {
      bool used = false;
      for (size_t i = 0; i < p.axes.size(); i++) used |= std::fabs(p.axes[i] - r.axes[i]) > 0.5f;
      for (size_t i = 0; i < p.buttons.size(); i++) used |= p.buttons[i] && !r.buttons[i];
      if (used || !calm) r = p;
      if (used && calm) last_ = p.id;
      return;
    }
  rest_.erase(std::remove_if(rest_.begin(), rest_.end(), [&](const PadState& r) { return r.id == p.id; }), rest_.end());
  if (last_ == p.id) last_ = -1;  // another one in the same place
  rest_.push_back(p);
}
void PadMenu::step(const PadState& p, bool inMenu, bool stick, double dt) {
  bool now[kKeys] = {};
  if (kindOf(p) == PadKind::Gamepad && p.axes.size() >= 2 && p.buttons.size() >= 15) {
    const float x = stick ? p.axes[0] : 0, y = stick ? p.axes[1] : 0;
    const bool tall = std::fabs(y) >= std::fabs(x);
    now[kUp] = p.buttons[11] || (tall && y < -0.6f), now[kDown] = p.buttons[13] || (tall && y > 0.6f);
    now[kLeft] = p.buttons[14] || (!tall && x < -0.6f), now[kRight] = p.buttons[12] || (!tall && x > 0.6f);
    now[kOk] = p.buttons[0], now[kBack] = p.buttons[1] || p.buttons[7];
  }
  bool any = false;
  for (int k = 0; k < kOk; k++) any |= now[k] && was_[k];
  held_ = any ? held_ + (float)dt : 0;
  const bool again = held_ > 0.45f;  // held: goes on by itself
  if (again) held_ -= 0.09f;
  for (int k = 0; k < kKeys; k++) {
    hit_[k] = inMenu && now[k] && (!was_[k] || (again && k < kOk));
    was_[k] = now[k];
  }
}
PadState readPad(bool calm) {
  static PadChoice choice;
  PadState best;
  int top = 0;
  auto take = [&](const PadState& p) {
    const char* g = glfwGetJoystickGUID(p.id);
    int r = padRank(p, g ? g : "");
    if (r) choice.look(p, calm), r += choice.extra(p.id);
    if (r > top) top = r, best = p;
  };
  for (int i = 0; i < 16; i++) {
    if (!glfwJoystickPresent(i)) continue;
    PadState p;
    p.present = true;
    p.id = i;
    const char* n = glfwGetJoystickName(i);
    p.name = n ? n : "controller";
    p.mapped = glfwJoystickIsGamepad(i);
    if (kindOf(p) == PadKind::Gamepad) {
      GLFWgamepadstate s;
#ifdef __EMSCRIPTEN__
      continue;  // not available there
#endif
      if (glfwGetGamepadState(i, &s)) {
        p.axes.assign(s.axes, s.axes + 6);
        p.buttons.assign(s.buttons, s.buttons + 15);
      }
      take(p);
      continue;
    }
    int k = 0;
    const float* a = glfwGetJoystickAxes(i, &k);
    p.axes.assign(a, a + (a ? k : 0));
    const unsigned char* b = glfwGetJoystickButtons(i, &k);
    p.buttons.assign(b, b + (b ? k : 0));
    take(p);
  }
  if (!best.present) sparePad(best);
  return best;
}
std::string padList() {
  std::string s;
  for (int i = 0; i < 16; i++) {
    if (!glfwJoystickPresent(i)) continue;
    int a = 0, b = 0;
    glfwGetJoystickAxes(i, &a), glfwGetJoystickButtons(i, &b);
    const char *n = glfwGetJoystickName(i), *g = glfwGetJoystickGUID(i);
    PadState p;
    p.present = true, p.id = i, p.name = n ? n : "", p.mapped = glfwJoystickIsGamepad(i), p.axes.resize(a), p.buttons.resize(b);
    s += "[" + p.name + ", " + std::to_string(a) + " axes, " + std::to_string(b) + " buttons, id " + (g ? g : "") + ", rank " +
         std::to_string(padRank(p, g ? g : "")) + "] ";
  }
  return s.empty() ? "none open" : s;
}
float AxisCal::apply(float v) const {
  // 1% spare at the ends so that worn sticks still reach full travel.
  float s = v < mid ? (mid - lo) * 0.99f : (hi - mid) * 0.99f;
  return s < 0.02f ? (v < mid ? -1.f : 1.f) : clampv((v - mid) / s, -1.f, 1.f);
}
void Calibrator::start(const PadState& p) {
  range.clear();
  for (float v : p.axes) range.push_back({v, v, v});
  sum_.assign(p.axes.size(), 0);
  lo_ = hi_ = p.axes;
  n_ = 0;
}
void Calibrator::sweep(const PadState& p) {
  for (size_t i = 0; i < p.axes.size() && i < range.size(); i++) {
    range[i].lo = std::min(range[i].lo, p.axes[i]);
    range[i].hi = std::max(range[i].hi, p.axes[i]);
  }
}
void Calibrator::rest(const PadState& p) {
  if (!n_) lo_ = hi_ = p.axes;
  n_++;
  for (size_t i = 0; i < p.axes.size() && i < sum_.size(); i++) {
    sum_[i] += p.axes[i];
    lo_[i] = std::min(lo_[i], p.axes[i]);
    hi_[i] = std::max(hi_[i], p.axes[i]);
    if (hi_[i] - lo_[i] > 0.15f) {  // still moving: start again
      std::fill(sum_.begin(), sum_.end(), 0.f);
      n_ = 0;
      return;
    }
  }
}
std::vector<int> Calibrator::unmoved(const Bindings& b) const {
  std::vector<int> o;
  for (int c = 0; c < 4; c++) {
    int a = b.ch[c].axis;
    if (a >= 0 && a < (int)range.size() && range[a].hi - range[a].lo < 1.0f) o.push_back(c);
  }
  return o;
}
void Calibrator::finish(Bindings& b) const {
  b.cal.assign(range.size(), {});
  double noise = 0;
  for (size_t i = 0; i < range.size(); i++) {
    if (range[i].hi - range[i].lo < 1.0f) continue;  // not moved, leave as it is
    AxisCal c = range[i];
    c.mid = (c.lo + c.hi) / 2;
    for (int k = 0; k < 4; k++)  // sprung sticks: the true centre is where they come to rest
      if (b.ch[k].axis == (int)i && (k != kThrottle || b.throttleFromCentre) && n_) {
        float m = sum_[i] / n_;
        if (m > c.lo + 0.3f && m < c.hi - 0.3f) c.mid = m;
        noise = std::max(noise, (double)(hi_[i] - lo_[i]) / 2);
      }
    b.cal[i] = c;
  }
  b.deadband = clampv(std::max(b.deadband, noise * 1.3), 0.0, 0.1);  // sticks that jitter at rest need a little more
}
Bindings mouseBindings() {
  Bindings b = defaultBindings(PadKind::Keyboard);
  const int k[4][2] = {{KEY_D, KEY_A}, {KEY_W, KEY_S}, {KEY_SPACE, kMouseKey + MOUSE_BUTTON_RIGHT}, {0, 0}};
  for (int i = 0; i < 4; i++) b.ch[i].keyPos = k[i][0], b.ch[i].keyNeg = k[i][1];
  return b;
}
Bindings spaceBindings() {
  Bindings b = mouseBindings();
  b.ch[kThrottle].keyNeg = KEY_Q;
  b.ch[kYaw].keyPos = KEY_RIGHT, b.ch[kYaw].keyNeg = KEY_LEFT;
  return b;
}
void Pilot::restart(bool now) {
  on_ = landed_ = false;
  force_ = now;
  // The flight controller has to see the quad disarmed for a moment, or it does not arm.
  t_ = now ? kReady - 0.12f : 0;
  off_ = 0, n_ = 0;
  thr_ = mouseThr_ = turn_ = 0;
}
void Pilot::launch(bool low, double dt) {
  dt = std::min(dt, 0.08);  // a slow picture must not swallow the countdown
  if (broken && !force_) {
    if (on_) restart();
    return;
  }
  if (on_) {
    t_ += (float)dt;
    off_ = fcArmed ? 0 : off_ + (float)dt;
    if (off_ > 0.5f) restart(true);  // it did not take the command: once more
    return;
  }
  if (byHand && !force_) return void(t_ = 0);
  if (!low && !force_ && t_ <= 0) return;  // once it counts, it counts to the end, wherever the throttle goes
  t_ += (float)dt;
  if (t_ >= kReady) on_ = true, force_ = false, off_ = 0;
}
void Pilot::hands(const Bindings& b, const RcInput& r, float stick, bool key, bool sw, bool hasSwitch, double dt) {
  int want = 0;  // 1 start, -1 stop
  if (key && !pArm_ && !settle_) want = on_ ? -1 : 1;
  if (hasSwitch && seen_ && sw != pSwitch_ && !settle_) want = sw ? 1 : -1;
  if (byHand) {
    // Thumb sticks run in a circle, so their corner is nearer, and with zero throttle in the middle "down" is below it.
    const bool thumb = b.throttleFromCentre, down = thumb ? stick < -0.55f : r.throttle < 0.05f;
    const float side = thumb ? 0.55f : 0.9f;
    // Stopping needs the right stick at rest or down as well, so that no trick in the air can do it.
    const bool rest = (std::fabs(r.roll) < 0.15f && std::fabs(r.pitch) < 0.15f) || r.pitch < -side;
    const int at = !down ? 0 : r.yaw > side && !on_ ? 1 : r.yaw < -side && on_ && rest ? -1 : 0;
    hold_ = at && at * hold_ >= 0 ? hold_ + at * (float)std::min(dt, 0.08) : 0;
    if (hold_ > 0.3f) want = 1, hold_ = 0;
    if (hold_ < -0.5f) want = -1, hold_ = 0;
  }
  pArm_ = key, pSwitch_ = sw, seen_ = hasSwitch;
  if (on_ || r.throttle < 0.05f) refused = false;
  if (want < 0 && (on_ || t_ > 0)) restart(), landed_ = true;
  if (want <= 0 || on_ || broken) return;
  if (r.throttle >= 0.05f) return void(refused = true);
  landed_ = false;
  if (byHand) restart(true);  // at once, without counting
}
RcInput Pilot::read(const Bindings& b, const PadState& p, double dt, const MouseFly& mouse) {
  auto value = [&](const Binding& k, float& v) {
    if (k.axis < 0 || k.axis >= (int)p.axes.size()) return false;
    v = clampv(p.axes[k.axis], -1.f, 1.f);
    if (k.axis < (int)b.cal.size()) v = b.cal[k.axis].apply(v);
    if (k.invert) v = -v;
    return true;
  };
  auto each = [&](int c, auto f) {
    f(b.ch[c]);
    for (auto& k : b.ch[c].also) f(k);
  };
  auto axis = [&](int c, float& v) {  // of several sticks the one that is moved most counts
    bool any = false;
    float x = 0;
    each(c, [&](const Binding& k) {
      if (value(k, x) && (!any || (c == kThrottle ? x > v : std::fabs(x) > std::fabs(v)))) v = x, any = true;
    });
    return any;
  };
  auto IsDown = [&](int k) {
    return k && !(camKeys && (k == KEY_UP || k == KEY_DOWN)) &&
           (k >= kMouseKey ? IsMouseButtonDown(k - kMouseKey) : IsKeyDown(k));
  };
  auto keys = [&](int c) {
    float v = 0;
    each(c, [&](const Binding& k) { v += (IsDown(k.keyPos) ? 1.f : 0.f) - (IsDown(k.keyNeg) ? 1.f : 0.f); });
    return clampv(v, -1.f, 1.f);
  };
  auto down = [&](int c) {
    bool d = false;
    each(c, [&](const Binding& k) {
      d |= (k.button >= 0 && k.button < (int)p.buttons.size() && p.buttons[k.button]) || IsDown(k.keyPos);
    });
    return d;
  };
  auto less = [&](int c) {
    bool d = false;
    each(c, [&](const Binding& k) { d |= IsDown(k.keyNeg); });
    return d;
  };
  RcInput r;
  float* out[4] = {&r.roll, &r.pitch, nullptr, &r.yaw};
  float raw[4] = {};
  for (int c : {kRoll, kPitch, kYaw}) {
    float v = 0;
    if (axis(c, v)) {
      raw[c] = v;
      v = clampv(v > rest_[c] ? (v - rest_[c]) / (1 - rest_[c]) : (v - rest_[c]) / (1 + rest_[c]), -1.f, 1.f);
      v = std::fabs(v) < b.deadband ? 0 : (v - std::copysign((float)b.deadband, v)) / (1 - (float)b.deadband);
    }
    float t = keys(c) * (float)b.keyRate;
    key_[c] += (t - key_[c]) * (float)std::min(1.0, dt * 14);
    if (std::fabs(key_[c]) < 0.004f) key_[c] = 0;
    *out[c] = clampv(v + key_[c], -1.f, 1.f);
  }
  float v = 0;
  bool stick = axis(kThrottle, v);
  if (!mouse.on) thr_ = on_ ? clampv(thr_ + keys(kThrottle) * (float)dt * 0.6f, 0.f, 1.f) : 0;
  float t = 0;
  if (stick) {
    t = b.throttleFromCentre ? std::max(0.f, (v - (float)b.deadband) / (1 - (float)b.deadband)) : (v + 1) / 2;
    if (!b.throttleFromCentre && t < 0.01f) t = 0;
  }
  r.throttle = std::max(t, thr_);
  auto pressed = [&](int c, bool& was) {  // buttons, keys and switches alike
    bool n = down(c);
    each(c, [&](const Binding& k) { n |= value(k, v) && v > 0.5f; });
    bool hit = n && !was && !settle_;
    was = n;
    return hit;
  };
  reset = pressed(kReset, pReset_);
  if (reset) restart(skipCount);
  const bool was = on_;
  if (r.throttle > 0.2f || down(kThrottle)) landed_ = false;
  {
    bool key = down(kArm), sw = false, has = false;
    each(kArm, [&](const Binding& k) {
      float x = 0;
      if (value(k, x)) has = true, sw |= x > 0.3f;
    });
    float x = 0;
    if (!axis(kThrottle, x)) x = 0;
    hands(b, r, x, key, sw, has, dt);
  }
  launch(r.throttle < 0.05f && !landed_, dt);
  // During the countdown nobody steers yet: a small steady value is where the stick rests, not a wish to turn.
  if (!on_ && t_ > 0 && !force_) {
    bool calm = true;
    for (int c : {kRoll, kPitch, kYaw}) {
      if (!n_) lo_[c] = hi_[c] = raw[c], sum_[c] = 0;
      lo_[c] = std::min(lo_[c], raw[c]), hi_[c] = std::max(hi_[c], raw[c]), sum_[c] += raw[c];
      calm &= hi_[c] - lo_[c] < 0.03f;
    }
    n_ = calm ? n_ + 1 : 0;
    if (n_ && t_ > kReady * 0.8f)
      for (int c : {kRoll, kPitch, kYaw})
        if (const float m = sum_[c] / n_; std::fabs(m) < 0.12f) rest_[c] = m;
  }
  const bool wait = !on_ || !was || (!fcArmed && off_ < 0.5f);  // it only arms without throttle, whatever is held
  if (wait) r.throttle = 0;
  // A switch on an axis sets the mode by its position. A channel without a switch in the mixer of the radio stays in the
  // middle for ever and is left alone. Buttons and keys go through the modes.
  if (value(b.ch[kMode], v) && (live_ = live_ || std::fabs(v) > 0.5f)) mode_ = v < -0.33f ? 0 : v > 0.33f ? 1 : 2;
  bool m = down(kMode);
  if (m && !pMode_ && !settle_) mode_ = (mode_ + 1) % 3;
  pMode_ = m;
  viewPressed = pressed(kView, pView_);
  markPressed = pressed(kMark, pMark_);
  menuPressed = pressed(kMenu, pMenu_);
  trackPressed = pressed(kTrack, pTrack_);
  staticPressed = pressed(kStatic, pStatic_);
  clipPressed = pressed(kClip, pClip_);
  settle_ = false;
  if (mouse.on && mouse.rates) {
    // Every movement turns the quad by the same angle, whatever the yaw rates are.
    const float top = betaflightRate(*mouse.rates, 2, 1);
    turn_ = clampv(turn_ + mouse.dx * mouse.degrees, -90.f, 90.f);
    const float want = std::min(std::fabs(turn_) / 0.04f, top);
    float lo = 0, hi = 1;
    for (int i = 0; i < 14; i++) {
      float m2 = (lo + hi) / 2;
      (betaflightRate(*mouse.rates, 2, m2) < want ? lo : hi) = m2;
    }
    if (want > 0.5f) r.yaw = clampv(r.yaw + std::copysign(hi, turn_), -1.f, 1.f);
    turn_ -= std::copysign(std::min(want * (float)dt, std::fabs(turn_)), turn_);
    if (wait || less(kThrottle) || reset)
      mouseThr_ = 0;
    else if (down(kThrottle))
      mouseThr_ = std::min(1.f, std::max(mouseThr_, mouse.hover) * std::exp(1.9f * (float)std::min(dt, 0.1)));
    else if (mouseThr_ > 0)
      mouseThr_ += ((mouse.sink ? mouse.hover * 0.95f : 0) - mouseThr_) * (float)std::min(1.0, dt * (mouse.sink ? 9 : 25));
    if (mouseThr_ < 0.004f) mouseThr_ = 0;
    r.throttle = std::max(r.throttle, mouseThr_);
  }
  r.arm = on_;
  r.mode = (uint8_t)mode_;
  return r;
}
std::string describeKey(int k) {
  const std::string n = keyName(k);
  return n.find(' ') == std::string::npos && k < kMouseKey ? "Key " + n : n;
}
std::string keyName(int k) {
  if (k >= kMouseKey) {
    const int n = k - kMouseKey;
    return n == 0 ? "LEFT CLICK" : n == 1 ? "RIGHT CLICK" : n == 2 ? "MIDDLE CLICK" : "MOUSE " + std::to_string(n + 1);
  }
  if (k >= 33 && k <= 96) return std::string(1, (char)k);
  switch (k) {
    case KEY_SPACE:
      return "SPACE";
    case KEY_UP:
      return "UP";
    case KEY_DOWN:
      return "DOWN";
    case KEY_LEFT:
      return "LEFT";
    case KEY_RIGHT:
      return "RIGHT";
    case KEY_TAB:
      return "TAB";
    case KEY_ENTER:
      return "ENTER";
    case KEY_LEFT_SHIFT:
      return "LSHIFT";
    case KEY_LEFT_CONTROL:
      return "LCTRL";
    case KEY_BACKSPACE:
      return "BKSP";
    case KEY_RIGHT_SHIFT:
      return "RSHIFT";
    case KEY_RIGHT_CONTROL:
      return "RCTRL";
    case KEY_LEFT_ALT:
      return "LALT";
    case KEY_RIGHT_ALT:
      return "RALT";
    case KEY_CAPS_LOCK:
      return "CAPS";
    case KEY_INSERT:
      return "INS";
    case KEY_DELETE:
      return "DEL";
    case KEY_HOME:
      return "HOME";
    case KEY_END:
      return "END";
    case KEY_PAGE_UP:
      return "PGUP";
    case KEY_PAGE_DOWN:
      return "PGDN";
    case KEY_KP_DECIMAL:
      return "N.";
    case KEY_KP_DIVIDE:
      return "N/";
    case KEY_KP_MULTIPLY:
      return "N*";
    case KEY_KP_SUBTRACT:
      return "N-";
    case KEY_KP_ADD:
      return "N+";
    case KEY_KP_ENTER:
      return "NENT";
  }
  if (k >= KEY_KP_0 && k <= KEY_KP_9) return "N" + std::to_string(k - KEY_KP_0);
  if (k >= KEY_F1 && k <= KEY_F12) return "F" + std::to_string(k - KEY_F1 + 1);
  return "KEY" + std::to_string(k);
}
std::string describe(const Binding& b, bool stick, bool pad, bool gamepad) {
  static const char* const kButton[15] = {"A",
                                          "B",
                                          "X",
                                          "Y",
                                          "LB",
                                          "RB",
                                          "VIEW BUTTON",
                                          "MENU BUTTON",
                                          "XBOX BUTTON",
                                          "LEFT STICK PRESS",
                                          "RIGHT STICK PRESS",
                                          "D-PAD UP",
                                          "D-PAD RIGHT",
                                          "D-PAD DOWN",
                                          "D-PAD LEFT"};
  static const char* const kStick[6] = {"LEFT STICK X", "LEFT STICK Y", "RIGHT STICK X", "RIGHT STICK Y", "LT", "RT"};
  std::string s;
  auto add = [&](const std::string& t) { s += (s.empty() ? "" : ", ") + t; };
  auto one = [&](const Binding& k) {
    if (pad && k.axis >= 0)
      add((gamepad && k.axis < 6 ? kStick[k.axis] : "AXIS " + std::to_string(k.axis)) + (k.invert && !gamepad ? " INV" : ""));
    else if (pad && k.button >= 0)
      add(gamepad && k.button < 15 ? kButton[k.button] : "BUTTON " + std::to_string(k.button));
    std::string n = k.keyPos ? keyName(k.keyPos) : "";
    if (stick && k.keyNeg) n = (n.empty() ? "-" : n) + "/" + keyName(k.keyNeg);
    if (!n.empty()) add(n);
  };
  one(b);
  for (auto& k : b.also) one(k);
  return s.empty() ? "not set" : s;
}
}  // namespace fpv
