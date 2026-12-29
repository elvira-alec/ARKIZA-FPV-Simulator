#include "input.h"
#include "raylib.h"
extern "C" {  // from the GLFW copy inside raylib
int glfwJoystickPresent(int);
int glfwJoystickIsGamepad(int);
const float* glfwGetJoystickAxes(int, int*);
const unsigned char* glfwGetJoystickButtons(int, int*);
const char* glfwGetJoystickName(int);
struct GLFWgamepadstate {
  unsigned char buttons[15];
  float axes[6];
};
int glfwGetGamepadState(int, GLFWgamepadstate*);
}
namespace fpv {
const char* kChannelName[kChannels] = {"Roll", "Pitch", "Throttle", "Yaw", "Arm (AUX1)", "Mode (AUX2)", "Reset", "Change view"};
static std::string lower(std::string s) {
  for (char& c : s) c = (char)tolower((unsigned char)c);
  return s;
}
PadKind kindOf(const PadState& p) {
  if (!p.present) return PadKind::Keyboard;
  std::string n = lower(p.name);
  auto has = [&](const char* k) { return n.find(k) != std::string::npos; };
  if (has("elrs") || has("expresslrs")) return PadKind::ElrsBluetooth;
  for (const char* k : {"radiomaster", "edgetx", "opentx", "taranis", "frsky", "jumper", "flysky", "betafpv", "tbs", "tango",
                        "iflight", "axisflying"})
    if (has(k)) return PadKind::Radio;
  return p.mapped ? PadKind::Gamepad : PadKind::Radio;
}
Bindings defaultBindings(PadKind kind) {
  Bindings b;
  // Keys work next to every controller.
  const int keys[kChannels][2] = {{KEY_RIGHT, KEY_LEFT}, {KEY_UP, KEY_DOWN}, {KEY_W, KEY_S}, {KEY_D, KEY_A},
                                  {KEY_SPACE, 0},        {KEY_M, 0},         {KEY_R, 0},     {KEY_V, 0}};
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
PadState readPad() {
  PadState best;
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
      if (glfwGetGamepadState(i, &s)) {
        p.axes.assign(s.axes, s.axes + 6);
        p.buttons.assign(s.buttons, s.buttons + 15);
      }
      if (!best.present) best = p;
      continue;
    }
    int k = 0;
    const float* a = glfwGetJoystickAxes(i, &k);
    p.axes.assign(a, a + (a ? k : 0));
    const unsigned char* b = glfwGetJoystickButtons(i, &k);
    p.buttons.assign(b, b + (b ? k : 0));
    if (p.axes.size() >= 4) return p;  // a radio wins over a gamepad
  }
  return best;
}
RcInput Pilot::read(const Bindings& b, const PadState& p, double dt) {
  auto axis = [&](int c, float& v) {
    auto& k = b.ch[c];
    if (k.axis < 0 || k.axis >= (int)p.axes.size()) return false;
    v = clampv(p.axes[k.axis], -1.f, 1.f) * (k.invert ? -1 : 1);
    return true;
  };
  auto keys = [&](int c) {
    auto& k = b.ch[c];
    return (k.keyPos && IsKeyDown(k.keyPos) ? 1.f : 0.f) - (k.keyNeg && IsKeyDown(k.keyNeg) ? 1.f : 0.f);
  };
  auto down = [&](int c) {
    auto& k = b.ch[c];
    return (k.button >= 0 && k.button < (int)p.buttons.size() && p.buttons[k.button]) || (k.keyPos && IsKeyDown(k.keyPos));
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
  thr_ = clampv(thr_ + keys(kThrottle) * (float)dt * 0.6f, 0.f, 1.f);
  float t = 0;
  if (stick) {
    t = b.throttleFromCentre ? std::max(0.f, (v - (float)b.deadband) / (1 - (float)b.deadband)) : (v + 1) / 2;
    if (!b.throttleFromCentre && t < 0.01f) t = 0;
  }
  r.throttle = std::max(t, thr_);
  // A switch on an axis follows its position; buttons and keys toggle.
  if (axis(kArm, v)) arm_ = v > 0.2f;
  bool a = down(kArm);
  if (a && !pArm_) {
    arm_ = !arm_;
    if (arm_) thr_ = 0;
  }
  pArm_ = a;
  if (axis(kMode, v)) mode_ = v < -0.33f ? 0 : v > 0.33f ? 1 : 2;
  bool m = down(kMode);
  if (m && !pMode_) mode_ = (mode_ + 1) % 3;
  pMode_ = m;
  reset = down(kReset);
  if (axis(kReset, v) && v > 0.5f) reset = true;
  if (reset) {
    thr_ = 0;
    auto& k = b.ch[kArm];
    if (k.axis < 0) arm_ = false;
  }
  bool w = down(kView);
  viewPressed = w && !pView_;
  pView_ = w;
  r.arm = arm_;
  r.mode = (uint8_t)mode_;
  return r;
}
static std::string keyName(int k) {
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
  std::string k = b.keyPos ? keyName(b.keyPos) + (stick && b.keyNeg ? "/" + keyName(b.keyNeg) : "") : "";
  if (s.empty() && k.empty()) return "not set";
  return s.empty() ? k : k.empty() ? s : s + ", " + k;
}
}  // namespace fpv
