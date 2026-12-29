// Controller handling with simulated devices. EdgeTX and ExpressLRS reports are built the way their firmware does.
#include <cstdio>
#include "input.h"
#include "raylib.h"
#include "update.h"
using namespace fpv;
static int n = 0, bad = 0;
#define CHECK(x)                                                 \
  do {                                                           \
    n++;                                                         \
    if (!(x)) bad++, printf("FAIL line %d %s\\n", __LINE__, #x); \
  } while (0)
static bool isNear(float a, float b) { return std::fabs(a - b) < 0.002f; }
int main() {
  // channels: roll .5, pitch -.25, throttle 75%, yaw -1, arm on, mode low
  const float ch[8] = {0.5f, -0.25f, 0.5f, -1, 1, -1, 0, 0};
  auto fly = [&](PadState p, const char* what) {
    Bindings b = defaultBindings(kindOf(p));
    Pilot pl;
    RcInput r = pl.read(b, p, 0.004);
    printf("%s: roll %.2f pitch %.2f throttle %.2f yaw %.2f arm %d mode %d\n", what, r.roll, r.pitch, r.throttle, r.yaw, r.arm,
           r.mode);
    CHECK(isNear(r.roll, .5f) && isNear(r.pitch, -.25f) && isNear(r.throttle, .75f) && isNear(r.yaw, -1) && r.arm && r.mode == 0);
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
  {  // a new EdgeTX model has only the four sticks: CH5 and CH6 stay in the middle
    PadState four = usb;
    four.axes[4] = four.axes[5] = 0;
    Pilot pl;
    Bindings b = defaultBindings(kindOf(four));
    RcInput r = pl.read(b, four, .004);
    CHECK(!r.arm && r.mode == 0 && !pl.armSwitch());
    four.axes[4] = 1;
    CHECK(pl.read(b, four, .004).arm && pl.armSwitch());
    four.axes[4] = 0;  // from now on it is a switch, the middle is off
    CHECK(!pl.read(b, four, .004).arm);
  }
  {  // arming without an arm channel: by the sticks, or by the first free switch that is flipped
    PadState four = usb;
    four.axes = {0, 0, -1, 0, 0, 0, -1, 0};
    Pilot pl;
    Bindings b = defaultBindings(PadKind::Radio);
    auto run = [&](double s) {
      RcInput r;
      for (double t = 0; t < s; t += .01) r = pl.read(b, four, .01);
      return r.arm;
    };
    CHECK(!run(1.5) && pl.learned < 0);
    four.axes[3] = 1;
    CHECK(!run(.3) && run(.4));
    four.axes[3] = 0;
    CHECK(run(2));
    four.axes[3] = -1, four.axes[2] = 0;
    CHECK(run(3));  // not with throttle up
    four.axes[2] = -1;
    CHECK(run(.8) && !run(.4));
    four.axes[3] = 0, run(1.5);
    four.axes[6] = 1;
    pl.read(b, four, .01);
    CHECK(pl.learned == 6);
    four.axes[6] = -1, run(.1);
    four.buttons[3] = 1;
    pl.read(b, four, .01);
    CHECK(pl.learned == 103);
    b.ch[kArm].axis = -1, b.ch[kArm].button = 3;
    four.buttons[3] = 0, run(.1);
    pl.disarm();
    four.buttons[3] = 1;
    CHECK(run(1));
    four.buttons[3] = 0;
    CHECK(!run(.1));  // a switch that is put back
    four.buttons[3] = 1, run(.2), four.buttons[3] = 0;
    CHECK(run(1));  // a sprung one
  }
  {  // which of several devices flies
    PadState odd = usb, pad = usb, mouse = usb;
    odd.mapped = mouse.mapped = false;
    odd.name = "USB Joystick", pad.name = "Xbox Controller", mouse.name = "Gaming Mouse";
    mouse.axes.resize(1);
    const std::string edge = "0300000009120000544f000000000000";
    CHECK(kindOf(odd) == PadKind::Radio && padRank(odd, edge) > padRank(odd, "03000000341200000000"));
    CHECK(padRank(usb, "") > padRank(odd, "") && padRank(odd, "") > padRank(pad, "") && padRank(pad, "") > padRank(mouse, ""));
    CHECK(padRank(mouse, "") == 0 && padRank({}, edge) == 0);
    odd.name = "Radiomaster Pocket ELRS";
    CHECK(kindOf(odd) == PadKind::Radio);
  }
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
  {  // calibration of a worn radio: short travel, off centre, jitter
    PadState p;
    p.present = true;
    p.name = "RadioMaster Pocket";
    p.axes.assign(8, 0);
    p.axes[2] = -.8f;
    Bindings q = defaultBindings(kindOf(p));
    Calibrator k;
    k.start(p);
    for (int i = 0; i < 400; i++) {
      float s = std::sin(i * .05f);
      p.axes[0] = .06f + (s > 0 ? .80f : .90f) * s;
      p.axes[1] = .9f * s;
      p.axes[2] = .05f + .85f * s;
      k.sweep(p);
    }
    CHECK(k.unmoved(q).size() == 1 && k.unmoved(q)[0] == kYaw);
    for (int i = 0; i < 400; i++) {
      p.axes[3] = std::sin(i * .05f);
      k.sweep(p);
    }
    CHECK(k.unmoved(q).empty());
    p.axes[2] = -.8f;
    for (int i = 0; i < 100; i++) {
      p.axes[0] = .06f + .01f * (i % 3 - 1);
      p.axes[1] = p.axes[3] = 0;
      k.rest(p);
    }
    k.finish(q);
    q = bindingsFromJson(bindingsToJson(q), Bindings{});
    CHECK(q.deadband > 0.01 && q.deadband < 0.03);
    auto at = [&](float r, float t) {
      p.axes[0] = r;
      p.axes[2] = t;
      Pilot z;
      return z.read(q, p, .004);
    };
    CHECK(at(.06f, -.8f).roll == 0 && at(.06f, -.8f).throttle == 0);
    CHECK(at(.86f, .9f).roll == 1 && at(.86f, .9f).throttle == 1);
    CHECK(at(-.84f, .05f).roll == -1 && std::fabs(at(0, .05f).throttle - .5f) < .01f);
  }
  {  // --- WASD and mouse: the turn follows the mouse, the throttle needs an armed quad
    for (Rates rt : {betaflightDefaultRates(), Rates{}}) {
      Pilot pl;
      Bindings b = mouseBindings();
      CHECK(b.ch[kThrottle].keyPos == KEY_SPACE && b.ch[kArm].keyPos == KEY_E && b.ch[kPitch].keyPos == KEY_W &&
            b.ch[kRoll].keyPos == KEY_D);
      MouseFly m;
      m.on = true, m.rates = &rt, m.dx = 300, m.degrees = 0.1f;
      double turned = 0;
      for (int i = 0; i < 800; i++) {
        RcInput r = pl.read(b, {}, 0.002, m);
        turned += betaflightRate(rt, 2, r.yaw) * 0.002;
        CHECK(r.throttle == 0);  // not armed
        m.dx = 0;
      }
      printf("mouse: 30 deg asked, %.1f deg turned\n", turned);
      CHECK(std::fabs(turned - 30) < 1.5);
      for (bool sink : {false, true}) {  // letting go drops the quad, or keeps a bit less than hovering
        Pilot q;
        MouseFly t;
        t.on = true, t.sink = sink, t.hover = 0.2f, t.rates = &rt;
        PadState arm;
        arm.present = true;
        arm.buttons = {1, 1};
        Bindings c = b;
        c.ch[kArm].button = 0, c.ch[kThrottle].button = 1;
        RcInput r;
        for (int i = 0; i < 100; i++) r = q.read(c, arm, 0.005, t);
        CHECK(r.arm && r.throttle > 0.4f);
        arm.buttons[1] = 0;
        for (int i = 0; i < 200; i++) r = q.read(c, arm, 0.005, t);
        CHECK(sink ? isNear(r.throttle, 0.19f) : r.throttle == 0);
      }
    }
  }
  {  // --- updates
    CHECK(newerVersion("1.0.1", "1.0.0") && newerVersion("1.10.0", "1.9.9") && newerVersion("2.0.0", "1.9.9"));
    CHECK(!newerVersion("1.0.0", "1.0.0") && !newerVersion("0.9.9", "1.0.0"));
    CHECK(!validVersion("1.0") && !validVersion("1.0.0-x") && !validVersion("../1.0.0") && !validVersion("") &&
          !validVersion("1..0"));
    auto text = [](std::string v, std::string sha, std::string size) {
      return "{\"version\":\"" + v + "\",\"notes\":[\"a\"],\"files\":{\"ARKIZA-Flight-Sim-Setup.exe\":{\"size\":" + size +
             ",\"sha256\":\"" + sha + "\"}}}";
    };
    auto fails = [&](std::string t) {
      try {
        parseUpdate(t);
      } catch (std::exception&) { return true; }
      return false;
    };
    const std::string h(64, 'a');
    CHECK(parseUpdate(text("1.2.3", h, "5")).version == "1.2.3");
    CHECK(fails("") && fails("{}") && fails(text("1.2.3/..", h, "5")) && fails(text("1.2.3", "zz", "5")) &&
          fails(text("1.2.3", h, "-1")) && fails(text("1.2.3", h, "99999999999")));
  }
  printf("%d checks, %d failures\n", n, bad);
  return bad != 0;
}
