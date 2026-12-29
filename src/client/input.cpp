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
Bindings defaultBindings(bool pad) {
  Bindings b;
  auto s = [&](int c, int axis, bool inv, int btn, int kp, int kn) { b.ch[c] = {axis, inv, btn, kp, kn}; };
  if (pad) {
    b.throttleFromCentre = true;
    s(kRoll, 2, false, -1, KEY_RIGHT, KEY_LEFT);
    s(kPitch, 3, true, -1, KEY_UP, KEY_DOWN);
    s(kThrottle, 1, true, -1, KEY_W, KEY_S);
    s(kYaw, 0, false, -1, KEY_D, KEY_A);
    s(kArm, -1, false, 0, KEY_SPACE, 0);
    s(kMode, -1, false, 1, KEY_M, 0);
    s(kReset, -1, false, 2, KEY_R, 0);
    s(kView, -1, false, 3, KEY_V, 0);
  } else {
    s(kRoll, 0, false, -1, KEY_RIGHT, KEY_LEFT);
    s(kPitch, 1, false, -1, KEY_UP, KEY_DOWN);
    s(kThrottle, 2, false, -1, KEY_W, KEY_S);
    s(kYaw, 3, false, -1, KEY_D, KEY_A);
    s(kArm, 4, false, -1, KEY_SPACE, 0);
    s(kMode, 5, false, -1, KEY_M, 0);
    s(kReset, -1, false, -1, KEY_R, 0);
    s(kView, -1, false, -1, KEY_V, 0);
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
  PadState p;
  for (int i = 0; i < 16; i++)
    if (glfwJoystickPresent(i)) {
      p.present = true;
      p.id = i;
      const char* n = glfwGetJoystickName(i);
      p.name = n ? n : "controller";
      if (glfwJoystickIsGamepad(i)) {
        GLFWgamepadstate s;
        if (glfwGetGamepadState(i, &s)) {
          p.mapped = true;
          p.axes.assign(s.axes, s.axes + 6);
          p.buttons.assign(s.buttons, s.buttons + 15);
          return p;
        }
      }
      int k = 0;
      const float* a = glfwGetJoystickAxes(i, &k);
      p.axes.assign(a, a + (a ? k : 0));
      const unsigned char* b = glfwGetJoystickButtons(i, &k);
      p.buttons.assign(b, b + (b ? k : 0));
      return p;
    }
  return p;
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
