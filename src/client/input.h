#pragma once
#include <string>
#include <vector>
#include "config.h"
namespace fpv {
// Channels in Betaflight order: AETR sticks, then AUX switches and simulator actions.
// kArm starts and stops the motors by hand. A switch says which, a key or button changes it.
enum Channel { kRoll, kPitch, kThrottle, kYaw, kArm, kMode, kReset, kView, kMark, kMenu, kTrack, kStatic, kClip, kChannels };
extern const char* kChannelName[kChannels];
struct Binding {
  int axis = -1;
  bool invert = false;
  int button = -1;
  int keyPos = 0, keyNeg = 0;
  std::vector<Binding> also;  // more ways to do the same, one level deep
  bool empty() const { return axis < 0 && button < 0 && !keyPos && !keyNeg; }
};
struct AxisCal {
  float lo = -1, mid = 0, hi = 1;
  float apply(float v) const;
};
struct Bindings {
  std::string device;
  bool throttleFromCentre = false;
  double deadband = 0.02, keyRate = 0.6;
  Binding ch[kChannels];
  std::vector<AxisCal> cal;  // per controller axis; empty = as the system reports it
};

json bindingsToJson(const Bindings&);
Bindings bindingsFromJson(const json&, Bindings base);
struct PadState {
  bool present = false, mapped = false;
  int id = -1;
  std::string name;
  std::vector<float> axes;
  std::vector<unsigned char> buttons;
};
// Call every frame. calm: a pause of some milliseconds does not matter. True when Windows lists a controller.
bool lookForPads(double now, bool calm, bool have, bool radio);
// A controller that Windows has but GLFW cannot open, read the old way (winmm). Only for when there is no other.
bool sparePad(PadState&);
std::string padList();  // everything that calls itself a controller, for the log
int padRank(const PadState&, const std::string& guid);  // the highest one flies, 0 is no controller
// The controller that flies; RC transmitters in USB joystick mode included. With calm (nobody is flying) one that is moved
// or pressed takes over from the others.
PadState readPad(bool calm = false);
class PadChoice {  // which of several controllers was used last
 public:
  void look(const PadState&, bool calm);
  int extra(int id) const { return id == last_ ? 10 : 0; }

 private:
  int last_ = -1;
  std::vector<PadState> rest_;
};
// Steers the menus with a gamepad: D-pad or left stick, A to choose, B to go back. Radios are left out, their sticks
// do not spring back.
class PadMenu {
 public:
  enum Key { kUp, kDown, kLeft, kRight, kOk, kBack, kKeys };
  void step(const PadState&, bool inMenu, bool stick, double dt);  // stick: the left stick may move the choice
  bool hit(Key k) const { return hit_[k]; }

 private:
  bool hit_[kKeys] = {}, was_[kKeys] = {};
  float held_ = 0;
};
enum class PadKind { Keyboard, Gamepad, Radio, ElrsBluetooth };
PadKind kindOf(const PadState&);
Bindings defaultBindings(PadKind);
// Stick calibration: first the full travel of every axis, then the rest position of the sticks.
class Calibrator {
 public:
  void start(const PadState&);
  void sweep(const PadState&);                      // call every frame while the sticks move
  void rest(const PadState&);                       // call every frame while the sticks are let go
  std::vector<int> unmoved(const Bindings&) const;  // stick channels that did not reach full travel yet
  void finish(Bindings&) const;
  std::vector<AxisCal> range;

 private:
  std::vector<float> sum_, lo_, hi_;
  int n_ = 0;
};
// WASD is the right stick, the mouse turns, or keys do when dx stays 0. The throttle channel is one key: held or not.
struct MouseFly {
  bool on = false;
  bool sink = false;      // let go: false cuts the throttle, true keeps a little less than hovering
  float dx = 0;           // points moved to the right since the last read
  float degrees = 0.12f;  // turn for one point
  float hover = 0.2f;     // throttle that holds this quad in the air
  const Rates* rates = nullptr;
};
constexpr int kMouseKey = 1000;  // key codes from here on are mouse buttons
Bindings mouseBindings();        // WASD, space for throttle
Bindings spaceBindings();        // the same without a mouse: the left and right arrows turn
class Pilot {
 public:
  RcInput read(const Bindings&, const PadState&, double dt, const MouseFly& = {});
  bool reset = false, viewPressed = false, markPressed = false, staticPressed = false, clipPressed = false, menuPressed = false,
       trackPressed = false;          // true for one read per press
  bool camKeys = false;               // up and down arrows tilt the camera, so they do not fly
  void settle() { settle_ = true; }   // what is held at the next read was pressed for the menu, not for the quad
  void setMode(int m) { mode_ = m; }  // 0 acro, 1 angle, 2 horizon
  // Pulling the throttle all the way down once starts a short countdown, then the quad is armed
  // until it lands, breaks or is reset. The caller tells every frame how the flight controller sees it.
  bool fcArmed = false, broken = false;
  // Or by hand, as on a real quad without an arm switch: left stick down and right starts the motors, down and left stops
  // them. Nothing else does then, a landing neither. The key or switch for it works in both cases.
  bool byHand = false;
  bool refused = false;  // wanted to start, but the throttle is up
  bool skipCount = false;                                     // a reset puts the quad back in the air at once
  static constexpr float kCount = 0.6f, kReady = 3 * kCount;  // seconds for one number, and for all three
  void restart(bool now = false);
  void land() {  // motors off after a landing or when stuck; starts again after throttle up and down
    if (on_) restart(), landed_ = true;
  }
  bool landed() const { return landed_; }
  int count() const { return byHand || on_ || t_ <= 0 ? 0 : 3 - std::min(2, int(t_ / kCount)); }  // 3, 2, 1, or 0
  bool on() const { return on_; }
  bool goes() const { return on_ && t_ < kReady + 0.7f; }  // just started

 private:
  void launch(bool low, double dt);
  void hands(const Bindings&, const RcInput&, float stick, bool key, bool sw, bool hasSwitch, double dt);
  bool settle_ = false, landed_ = false, on_ = false, force_ = false,
       live_ = false;  // live_: the mode channel has shown a switch position
  float t_ = 0, off_ = 0, hold_ = 0;  // hold_: seconds the sticks are in a corner, below zero for stop
  bool pArm_ = false, pSwitch_ = false, seen_ = false;
  float rest_[4] = {}, lo_[4] = {}, hi_[4] = {}, sum_[4] = {};  // where the sticks are when nobody touches them
  int n_ = 0;
  int mode_ = 0;
  float thr_ = 0, mouseThr_ = 0, turn_ = 0;
  bool pMode_ = false, pView_ = false, pReset_ = false, pMark_ = false, pMenu_ = false, pTrack_ = false, pStatic_ = false, pClip_ = false;
  float key_[4] = {};
};
std::string keyName(int);      // short, as on the key
std::string describeKey(int);  // in a sentence
std::string describe(const Binding&, bool stick, bool pad, bool gamepad = false);  // gamepad: names as on an Xbox pad
}  // namespace fpv
