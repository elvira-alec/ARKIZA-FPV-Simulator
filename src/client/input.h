#pragma once
#include <string>
#include <vector>
#include "config.h"
namespace fpv {
// Channels in Betaflight order: AETR sticks, then AUX switches and simulator actions.
enum Channel { kRoll, kPitch, kThrottle, kYaw, kArm, kMode, kReset, kView, kMark, kMenu, kTrack, kChannels };
extern const char* kChannelName[kChannels];
struct Binding {
  int axis = -1;
  bool invert = false;
  int button = -1;
  int keyPos = 0, keyNeg = 0;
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
PadState readPad();  // first connected controller; RC transmitters in USB joystick mode included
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
class Pilot {
 public:
  RcInput read(const Bindings&, const PadState&, double dt);
  bool reset = false, viewPressed = false, markPressed = false, menuPressed = false,
       trackPressed = false;  // true for one read per press
  bool camKeys = false;       // up and down arrows tilt the camera, so they do not fly
  bool keepArm = false;       // a reset leaves the arm switch alone
  void disarm() {
    arm_ = false;
    thr_ = 0;
  }

 private:
  bool arm_ = false;
  int mode_ = 0;
  float thr_ = 0;
  bool pArm_ = false, pMode_ = false, pView_ = false, pReset_ = false, pMark_ = false, pMenu_ = false, pTrack_ = false;
  float key_[4] = {};
};
std::string describe(const Binding&, bool stick, bool pad);
}  // namespace fpv
