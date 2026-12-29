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
const char* kChannelName[kChannels] = {"Roll",       "Pitch",       "Throttle",       "Yaw",        "Arm (AUX1)",  "Mode (AUX2)",
                                       "Reset quad", "Change view", "Set checkpoint", "Pause menu", "Track on/off"};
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
                                  {KEY_SPACE, 0},
                                  {KEY_M, 0},
                                  {KEY_R, 0},
                                  {KEY_V, 0},
                                  {KEY_C, 0},
                                  {KEY_P, 0},
                                  {KEY_T, 0}};
  for (int i = 0; i < kChannels; i++) b.ch[i] = {-1, false, -1, keys[i][0], keys[i][1]};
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
      for (int i = 0; i < 4; i++) b.ch[kArm + i].button = i;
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
  return b;
}
json bindingsToJson(const Bindings& b) {
  json j = {{"throttle_from_centre", b.throttleFromCentre}, {"deadband", b.deadband}, {"key_rate", b.keyRate}};
  for (auto& c : b.cal) j["calibration"].push_back({c.lo, c.mid, c.hi});
  for (int i = 0; i < kChannels; i++) {
    auto& c = b.ch[i];
    j["channels"].push_back(
        {{"axis", c.axis}, {"invert", c.invert}, {"button", c.button}, {"key_pos", c.keyPos}, {"key_neg", c.keyNeg}});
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
      auto& o = b.ch[i];
      o.axis = c.value("axis", -1);
      o.invert = c.value("invert", false);
      o.button = c.value("button", -1);
      o.keyPos = c.value("key_pos", 0);
      o.keyNeg = c.value("key_neg", 0);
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
PadState readPad() {
  PadState best;
  int top = 0;
  auto take = [&](const PadState& p) {
    const char* g = glfwGetJoystickGUID(p.id);
    const int r = padRank(p, g ? g : "");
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
  return best;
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
  const int k[5][2] = {{KEY_D, KEY_A}, {KEY_W, KEY_S}, {KEY_SPACE, kMouseKey + MOUSE_BUTTON_RIGHT}, {0, 0}, {KEY_E, 0}};
  for (int i = 0; i < 5; i++) b.ch[i].keyPos = k[i][0], b.ch[i].keyNeg = k[i][1];
  return b;
}
RcInput Pilot::read(const Bindings& b, const PadState& p, double dt, const MouseFly& mouse) {
  auto axis = [&](int c, float& v) {
    auto& k = b.ch[c];
    if (k.axis < 0 || k.axis >= (int)p.axes.size()) return false;
    v = clampv(p.axes[k.axis], -1.f, 1.f);
    if (k.axis < (int)b.cal.size()) v = b.cal[k.axis].apply(v);
    if (k.invert) v = -v;
    return true;
  };
  auto IsDown = [&](int k) {
    return k && !(camKeys && (k == KEY_UP || k == KEY_DOWN)) &&
           (k >= kMouseKey ? IsMouseButtonDown(k - kMouseKey) : IsKeyDown(k));
  };
  auto keys = [&](int c) {
    auto& k = b.ch[c];
    return (IsDown(k.keyPos) ? 1.f : 0.f) - (IsDown(k.keyNeg) ? 1.f : 0.f);
  };
  auto down = [&](int c) {
    auto& k = b.ch[c];
    return (k.button >= 0 && k.button < (int)p.buttons.size() && p.buttons[k.button]) || IsDown(k.keyPos);
  };
  RcInput r;
  float* out[4] = {&r.roll, &r.pitch, nullptr, &r.yaw};
  for (int c : {kRoll, kPitch, kYaw}) {
    float v = 0;
    if (axis(c, v)) v = std::fabs(v) < b.deadband ? 0 : (v - std::copysign((float)b.deadband, v)) / (1 - (float)b.deadband);
    float t = keys(c) * (float)b.keyRate;
    key_[c] += (t - key_[c]) * (float)std::min(1.0, dt * 14);
    if (std::fabs(key_[c]) < 0.004f) key_[c] = 0;
    *out[c] = clampv(v + key_[c], -1.f, 1.f);
  }
  float v = 0;
  bool stick = axis(kThrottle, v);
  if (!mouse.on) thr_ = clampv(thr_ + keys(kThrottle) * (float)dt * 0.6f, 0.f, 1.f);
  float t = 0;
  if (stick) {
    t = b.throttleFromCentre ? std::max(0.f, (v - (float)b.deadband) / (1 - (float)b.deadband)) : (v + 1) / 2;
    if (!b.throttleFromCentre && t < 0.01f) t = 0;
  }
  r.throttle = std::max(t, thr_);
  // A switch on an axis follows its position; buttons and keys toggle.
  // A channel without a switch in the radio's mixer stays in the middle: then the key arms and the mode is left alone.
  if (!axis(kArm, v))
    live_[0] = false;
  else if (live_[0] = live_[0] || std::fabs(v) > 0.5f; live_[0])
    arm_ = v > 0.2f;
  bool a = down(kArm);
  if (a && !pArm_ && !live_[0]) {
    arm_ = !arm_;
    armT_ = 0;
    if (arm_) thr_ = 0;
  }
  const PadKind kind = kindOf(p);
  const bool radio = p.present && kind != PadKind::Gamepad;
  armT_ += (float)dt;
  // A button of a radio is a switch: put back, it disarms. A short press of a sprung switch does not.
  if (!a && pArm_ && radio && b.ch[kArm].button >= 0 && armT_ > 0.6f) arm_ = false;
  pArm_ = a;
  if (p.present && !live_[0]) {  // sticks alone, as in Betaflight: throttle down, yaw to the right arms, to the left disarms
    const bool calm = r.throttle < 0.05f && std::fabs(r.roll) < 0.4f && std::fabs(r.pitch) < 0.4f;
    stickT_ = calm && (arm_ ? r.yaw < -0.9f && byStick_ : r.yaw > 0.9f) ? stickT_ + (float)dt : 0;
    if (stickT_ > (arm_ ? 1.0f : 0.5f)) arm_ = byStick_ = !arm_, stickT_ = 0;
  }
  if (!arm_) byStick_ = false;
  learned = -1;
  if (radio && !live_[0] && !arm_ && b.ch[kArm].button < 0) {  // the first free switch that is flipped becomes the arm switch
    auto free = [&](int axis, int button) {
      for (auto& c : b.ch)
        if ((axis >= 0 && c.axis == axis) || (button >= 0 && c.button == button)) return false;
      return true;
    };
    if (was_.size() != p.axes.size() || wasB_.size() != p.buttons.size()) was_ = p.axes, wasB_ = p.buttons, wait_ = 0;
    wait_ += (float)dt;
    for (int i = 0; i < (int)p.axes.size(); i++) {
      if (wait_ > 1 && std::fabs(p.axes[i] - was_[i]) > 0.7f && std::fabs(p.axes[i]) > 0.8f && free(i, -1)) learned = i;
      if (std::fabs(p.axes[i] - was_[i]) > 0.7f) was_[i] = p.axes[i];
    }
    for (int i = 0; i < (int)p.buttons.size(); i++)
      if (wait_ > 1 && p.buttons[i] && !wasB_[i] && free(-1, i)) learned = 100 + i;
    wasB_ = p.buttons;
  }
  if (axis(kMode, v) && (live_[1] = live_[1] || std::fabs(v) > 0.5f)) mode_ = v < -0.33f ? 0 : v > 0.33f ? 1 : 2;
  bool m = down(kMode);
  if (m && !pMode_) mode_ = (mode_ + 1) % 3;
  pMode_ = m;
  auto pressed = [&](int c, bool& was) {  // buttons, keys and switches alike
    bool n = down(c) || (axis(c, v) && v > 0.5f), hit = n && !was;
    was = n;
    return hit;
  };
  reset = pressed(kReset, pReset_);
  if (reset) {
    thr_ = 0;
    auto& k = b.ch[kArm];
    if ((k.axis < 0 || !live_[0]) && !keepArm) arm_ = false;
  }
  viewPressed = pressed(kView, pView_);
  markPressed = pressed(kMark, pMark_);
  menuPressed = pressed(kMenu, pMenu_);
  trackPressed = pressed(kTrack, pTrack_);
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
    if (!arm_ || IsDown(b.ch[kThrottle].keyNeg) || reset)
      mouseThr_ = 0;
    else if (down(kThrottle))
      mouseThr_ = std::min(1.f, std::max(mouseThr_, mouse.hover) * std::exp(1.9f * (float)std::min(dt, 0.1)));
    else if (mouseThr_ > 0)
      mouseThr_ += ((mouse.sink ? mouse.hover * 0.95f : 0) - mouseThr_) * (float)std::min(1.0, dt * (mouse.sink ? 9 : 25));
    if (mouseThr_ < 0.004f) mouseThr_ = 0;
    r.throttle = std::max(r.throttle, mouseThr_);
  }
  r.arm = arm_;
  r.mode = (uint8_t)mode_;
  return r;
}
static std::string keyName(int k) {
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
  }
  return "KEY" + std::to_string(k);
}
std::string describe(const Binding& b, bool stick, bool pad) {
  std::string s;
  if (pad && b.axis >= 0)
    s = std::string("AXIS ") + std::to_string(b.axis) + (b.invert ? " INV" : "");
  else if (pad && b.button >= 0)
    s = "BUTTON " + std::to_string(b.button);
  std::string k = b.keyPos ? keyName(b.keyPos) : "";
  if (stick && b.keyNeg) k = (k.empty() ? "-" : k) + "/" + keyName(b.keyNeg);
  if (s.empty() && k.empty()) return "not set";
  return s.empty() ? k : k.empty() ? s : s + ", " + k;
}
}  // namespace fpv
