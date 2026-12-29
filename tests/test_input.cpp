// Controller handling with simulated devices. EdgeTX and ExpressLRS reports are built the way their firmware does.
#include <cstdio>
#include "input.h"
using namespace fpv;
static int n = 0, bad = 0;
#define CHECK(x)                                                 \
  do {                                                           \
    n++;                                                         \
    if (!(x)) bad++, printf("FAIL line %d %s\\n", __LINE__, #x); \
  } while (0)
static bool near(float a, float b) { return std::fabs(a - b) < 0.002f; }
int main() {
  // channels: roll .5, pitch -.25, throttle 75%, yaw -1, arm on, mode low
  const float ch[8] = {0.5f, -0.25f, 0.5f, -1, 1, -1, 0, 0};
  auto fly = [&](PadState p, const char* what) {
    Bindings b = defaultBindings(kindOf(p));
    Pilot pl;
    RcInput r = pl.read(b, p, 0.004);
    printf("%s: roll %.2f pitch %.2f throttle %.2f yaw %.2f arm %d mode %d\n", what, r.roll, r.pitch, r.throttle, r.yaw, r.arm,
           r.mode);
    CHECK(near(r.roll, .5f) && near(r.pitch, -.25f) && near(r.throttle, .75f) && near(r.yaw, -1) && r.arm && r.mode == 0);
  };
  PadState usb;
  usb.present = true;
  usb.name = "Radiomaster Pocket Joystick";
  for (float c : ch) {  // usbd_hid_joystick.c: value = output + 1024, limited to 0..2047; the OS scales to -1..1
    int v = std::min(2047, std::max(0, int(c * 1024) + 1024));
    usb.axes.push_back(v / 2047.f * 2 - 1);
  }
  usb.buttons.assign(24, 0);
  CHECK(kindOf(usb) == PadKind::Radio);
  fly(usb, "RadioMaster Pocket, USB");
  usb.mapped = true;  // even if a controller database claims it is a gamepad
  fly(usb, "same, listed as gamepad");
  PadState ble;
  ble.present = true;
  ble.name = "ELRS Joystick";
  for (int i : {0, 1, 4, 5, 2, 3, 6, 7}) ble.axes.push_back(ch[i]);
  ble.buttons.assign(8, 0);
  fly(ble, "ExpressLRS, Bluetooth");
  {  // three-position mode switch, arm switch follows its position
    Pilot pl;
    Bindings b = defaultBindings(kindOf(usb));
    int want[3] = {0, 2, 1}, i = 0;
    for (float v : {-1.f, 0.f, 1.f}) {
      usb.axes[5] = v;
      CHECK(pl.read(b, usb, .004).mode == want[i++]);
    }
    usb.axes[4] = -1;
    CHECK(!pl.read(b, usb, .004).arm);
    usb.axes[2] = -1;
    CHECK(pl.read(b, usb, .004).throttle == 0);
  }
  PadState gp;
  gp.present = gp.mapped = true;
  gp.name = "Xbox Controller";
  gp.axes = {0, 0, 1, -1, -1, -1};
  gp.buttons.assign(15, 0);
  Pilot pl;
  Bindings b = defaultBindings(kindOf(gp));
  RcInput r = pl.read(b, gp, .004);
  CHECK(r.roll == 1 && r.pitch == 1 && r.throttle == 0 && !r.arm);
  gp.buttons[0] = 1;
  CHECK(pl.read(b, gp, .004).arm);
  CHECK(pl.read(b, gp, .004).arm);  // held, not toggled again
  Bindings c = bindingsFromJson(bindingsToJson(b), Bindings{});
  CHECK(c.ch[kPitch].invert && c.ch[kThrottle].axis == 1 && c.throttleFromCentre);
  printf("%d checks, %d failures\n", n, bad);
  return bad != 0;
}
