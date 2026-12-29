#pragma once
#include <string>
#include <vector>
#include "config.h"
namespace fpv {
// Channels in Betaflight order: AETR sticks, then AUX switches and simulator actions.
enum Channel { kRoll, kPitch, kThrottle, kYaw, kArm, kMode, kReset, kView, kChannels };
extern const char* kChannelName[kChannels];
struct Binding {
  int axis = -1;
  bool invert = false;
  int button = -1;
  int keyPos = 0, keyNeg = 0;
};
struct Bindings {
  std::string device;
  bool throttleFromCentre = false;
  double deadband = 0.02, keyRate = 0.6;
  Binding ch[kChannels];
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
class Pilot {
 public:
  RcInput read(const Bindings&, const PadState&, double dt);
  bool reset = false, viewPressed = false;
  void disarm() {
    arm_ = false;
    thr_ = 0;
  }

 private:
  bool arm_ = false;
  int mode_ = 0;
  float thr_ = 0;
  bool pArm_ = false, pMode_ = false, pView_ = false;
  float key_[4] = {};
};
std::string describe(const Binding&, bool stick, bool pad);
}  // namespace fpv
