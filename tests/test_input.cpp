// Controller handling with simulated devices. EdgeTX and ExpressLRS reports are built the way their firmware does.
#include <cstdio>
#include "chase.h"
#include "input.h"
#include "look.h"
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
// The sticks as they are for some seconds, with a flight controller that does as it is told.
static bool start(Pilot& pl, const Bindings& b, const PadState& p, double s) {
  bool arm = false;
  for (double t = 0; t < s; t += .01) arm = pl.read(b, p, .01).arm, pl.fcArmed = arm;
  return arm;
}
struct Flight {  // arms like Betaflight: throttle down, and after a refusal only once the switch was off
  bool armed = false, saw = true;
  bool step(const RcInput& r) {
    if (!r.arm) return saw = true, armed = false;
    if (!armed && saw) armed = r.throttle < 0.02f, saw = armed;
    return armed;
  }
};
int main() {
  // channels: roll .5, pitch -.25, throttle 75%, yaw -1, arm on, mode low
  const float ch[8] = {0.5f, -0.25f, 0.5f, -1, 1, -1, 0, 0};
  auto fly = [&](PadState p, const char* what) {
    Bindings b = defaultBindings(kindOf(p));
    Pilot pl;
    p.axes[b.ch[kThrottle].axis] = -1;
    CHECK(!start(pl, b, p, 1.7) && start(pl, b, p, .2));
    p.axes[b.ch[kThrottle].axis] = ch[2];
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
  {  // a quality level sets every graphics setting, a single change starts the pilot's own choice from there
    auto same = [](LookValues a, LookValues b) {
      std::vector<double> x, y;
      a.each("", [&](const char*, auto& v) { x.push_back(v); });
      b.each("", [&](const char*, auto& v) { y.push_back(v); });
      return x == y && x.size() == 41;
    };
    Look l;
    for (int k : {kLow, kUltra, kExtreme, kFrozen, kExtremePlus, kMedium, kHigh}) {
      l.hd.clouds = 2, l.scale = 60, l.msaa = false, l.shadows = false;
      l.level(k);
      CHECK(l.gfx == k && same(l, lookPreset(k)) && l.enhanced() == (k != kLow));
    }
    CHECK(!same(lookPreset(kUltra), lookPreset(kExtreme)));
    for (int k = kLow; k <= kUltra; k++) CHECK(!lookPreset(k).hd.photo && lookPreset(k).hd.rays == std::max(0, k - 1));
    CHECK(lookPreset(kExtreme).hd.photo && lookPreset(kExtreme).scale == 100);
    l.touch(), l.hd.clouds = 3;
    CHECK(l.gfx == kOwnLook && l.enhanced() && l.hd.ao == hdPreset(kHigh).ao && !l.gfxAuto);
    LookValues own = l;
    l.next(1);
    CHECK(l.gfx == kOwnLook && same(l, own));  // the last one, nothing starts again from the front
    l.next(-1);
    CHECK(l.gfx == kFrozen && l.ownKept() && !Look().ownKept());
    l.next(1);
    CHECK(l.gfx == kFrozen);
    l.level(kLow), l.next(-1);
    CHECK(l.gfx == kLow && !l.enhanced());
    l.level(kOwnLook);
    CHECK(l.gfx == kOwnLook && same(l, own));  // still there after looking at another level
    l.level(kLow), l.touch(), l.textures = false;
    CHECK(l.gfx == kOwnLook && !l.enhanced());
    l.level(kUltra), l.next(1);
    CHECK(l.gfx == kExtreme && l.lower(false) == kUltra && l.lower(true) == kLow);
    l.next(1);
    CHECK(l.gfx == kExtremePlus && l.lower(false) == kExtreme && l.lower(true) == kExtreme && l.hd.traced());
    l.next(1);
    CHECK(l.gfx == kFrozen && l.hd.frozen > 0 && !l.hd.shadows && !l.hd.ao && l.lower(false) == kMedium);
    l.next(-1);
    CHECK(l.gfx == kExtremePlus);
    for (int k = kLow; k <= kExtreme; k++) CHECK(!lookPreset(k).hd.frozen);
    for (int k : {kLow, kMedium, kHigh, kUltra, kExtreme}) {  // the others know nothing of rays, and none of them leads up
      const HdOptions h = hdPreset(k);
      CHECK(!h.traced() && !h.mist && !h.cloudShadows && h.displacement < 4 && h.grass < 6);
      Look d;
      d.level(k);
      CHECK(d.lower(false) != kExtremePlus && d.lower(true) != kExtremePlus);
    }
    Look stored;
    stored.gfx = 6, stored.loaded(false);
    CHECK(stored.gfx == kExtremePlus && same(stored, lookPreset(kExtremePlus)));
    stored.gfx = 7, stored.loaded(false);
    CHECK(stored.gfx == kFrozen && same(stored, lookPreset(kFrozen)));
    stored.gfx = 8, stored.loaded(false);
    CHECK(stored.gfx == kFrozen);
    CHECK(!l.game);  // the look belongs to no level and stays
    l.game = true;
    for (int k : {kLow, kExtreme, kMedium}) {
      l.level(k);
      CHECK(l.game && l.gfx == k);
    }
    l.next(1), l.touch();
    CHECK(l.game);
    for (int k = kLow; k <= kUltra; k++) {  // files of older versions
      Look f;
      f.gfx = k, f.loaded(true);
      CHECK(f.gfx == k && f.gfxAuto && same(f, lookPreset(k)));
      Look g;
      g.gfx = k, g.scale = 70, g.loaded(true);
      CHECK(g.gfx == kOwnLook && g.scale == 70 && g.enhanced() == (k > 0) && g.hd.grass == hdPreset(k).grass);
    }
    Look o;
    o.gfx = kOwnLook, o.hd.grass = 2, o.scale = 90, o.loaded(true);
    CHECK(o.gfx == kOwnLook && o.hd.grass == 2 && o.scale == 90 && o.enhanced());
  }
  {  // the throttle arms: down, three numbers, off you go
    PadState four = usb;
    four.axes = {0, 0, -.2f, 0, 0, 0, -1, 0};
    Pilot pl;
    Bindings b = defaultBindings(PadKind::Radio);
    CHECK(!start(pl, b, four, 5) && pl.count() == 0);  // not with throttle up
    four.axes[2] = -1;
    CHECK(!start(pl, b, four, .3) && pl.count() == 3);
    CHECK(!start(pl, b, four, .6) && pl.count() == 2);
    CHECK(!start(pl, b, four, .6) && pl.count() == 1);
    four.axes[2] = 0;
    CHECK(!start(pl, b, four, .1) && pl.count() == 1);  // throttle up again: it goes on counting
    CHECK(pl.read(b, four, .01).throttle == 0);
    CHECK(start(pl, b, four, .3) && isNear(pl.read(b, four, .01).throttle, .5f));
    four.axes[2] = 1;
    CHECK(start(pl, b, four, 5) && pl.read(b, four, .01).throttle == 1);
    pl.broken = true;
    CHECK(!start(pl, b, four, 1));
    pl.broken = false, four.axes[2] = -1;
    CHECK(start(pl, b, four, 2));
    b.ch[kReset].button = 3, four.buttons[3] = 1;  // a reset counts again, or not
    CHECK(!start(pl, b, four, 1));
    four.buttons[3] = 0;
    CHECK(start(pl, b, four, 1));
    pl.skipCount = true, four.axes[2] = 0, four.buttons[3] = 1;
    CHECK(!pl.read(b, four, .01).arm && start(pl, b, four, .3));
    // A flight controller that missed the command gets it again.
    pl.fcArmed = false;
    bool off = false;
    for (int i = 0; i < 100; i++) {
      RcInput r = pl.read(b, four, .01);
      off |= !r.arm;
      CHECK(r.throttle == 0);
    }
    CHECK(off);
  }
  {  // arming by hand: left stick down and right starts, down and left stops, a landing or low throttle does nothing
    PadState p = usb;
    p.axes = {0, 0, -1, 0, 0, 0, 0, 0};
    Bindings b = defaultBindings(PadKind::Radio);
    CHECK(b.ch[kArm].keyPos == KEY_X && b.ch[kArm].axis < 0);
    Pilot pl;
    pl.byHand = true;
    CHECK(!start(pl, b, p, 5) && pl.count() == 0);
    p.axes[3] = 1;
    CHECK(!start(pl, b, p, .2) && start(pl, b, p, .4));
    p.axes[3] = 0;
    CHECK(start(pl, b, p, 10));
    p.axes[3] = -1, p.axes[0] = .6f;  // a trick with the throttle down
    CHECK(start(pl, b, p, 3));
    p.axes[2] = -.5f, p.axes[0] = 0;  // yaw with some throttle
    CHECK(start(pl, b, p, 3));
    p.axes[2] = -1;
    CHECK(start(pl, b, p, .4) && !start(pl, b, p, .2) && !start(pl, b, p, 3));
    p.axes[2] = 0, p.axes[3] = 1;  // not with the throttle up
    CHECK(!start(pl, b, p, 2));
    p.axes[2] = -1;
    CHECK(start(pl, b, p, .6));
    p.axes[0] = -1, p.axes[1] = -1, p.axes[3] = -1;  // both sticks down and outwards or inwards
    CHECK(!start(pl, b, p, .7));
    // A switch: its position counts. Where it stands at the start does nothing.
    b.ch[kArm].axis = 4;
    p.axes = {0, 0, -1, 0, 1, 0, 0, 0};
    Pilot s;
    s.byHand = true;
    CHECK(!start(s, b, p, 1));
    p.axes[4] = -1;
    CHECK(!start(s, b, p, 1));
    p.axes[4] = 1, p.axes[2] = 0;
    CHECK(!start(s, b, p, .5) && s.refused);
    p.axes[2] = -1;
    CHECK(!start(s, b, p, .5) && !s.refused);
    p.axes[4] = -1, start(s, b, p, .1), p.axes[4] = 1;
    CHECK(start(s, b, p, .3));
    p.axes[4] = -1, p.axes[2] = .5f;  // and off at any time
    CHECK(!start(s, b, p, .1));
    // Automatic arming: a button stops the motors in the air, and throttle up and down starts them again.
    Bindings k = defaultBindings(PadKind::Radio);
    k.ch[kArm].button = 2;
    p.axes = {0, 0, -1, 0, 0, 0, 0, 0};
    Pilot a;
    CHECK(start(a, k, p, 2));
    p.buttons[2] = 1;
    CHECK(!start(a, k, p, .1));
    p.buttons[2] = 0;
    CHECK(!start(a, k, p, 5) && a.landed());
    p.axes[2] = 0, start(a, k, p, .1), p.axes[2] = -1;
    CHECK(start(a, k, p, 2));
    // Thumb sticks: zero throttle is the middle, so turning there must not stop anything. The corner of the circle does.
    PadState g;
    g.present = g.mapped = true, g.axes = {0, 0, 0, 0, -1, -1}, g.buttons.assign(15, 0);
    Bindings t = defaultBindings(PadKind::Gamepad);
    Pilot h;
    h.byHand = true;
    g.axes[0] = .7f, g.axes[1] = .7f;
    CHECK(start(h, t, g, .6));
    g.axes[0] = -1, g.axes[1] = 0;
    CHECK(start(h, t, g, 3));
    g.axes[0] = -.7f, g.axes[1] = .7f;
    CHECK(!start(h, t, g, .7));
    // Saved before the key existed, and saved now.
    json j = bindingsToJson(b);
    CHECK(bindingsFromJson(j, b).ch[kArm].axis == 4);
    j.erase("arm_key");
    CHECK(bindingsFromJson(j, b).ch[kArm].axis < 0 && bindingsFromJson(j, b).ch[kArm].keyPos == KEY_X);
    j["channels"][kView]["key_pos"] = (int)KEY_X;
    CHECK(bindingsFromJson(j, b).ch[kArm].empty());
  }
  {  // landed or stuck: motors off, and on again only after throttle up and down
    PadState p = usb;
    p.axes = {0, 0, -1, 0, 0, 0, 0, 0};
    Pilot pl;
    Bindings b = defaultBindings(PadKind::Radio);
    CHECK(start(pl, b, p, 2));
    pl.land();
    CHECK(pl.landed() && !start(pl, b, p, 5) && pl.count() == 0);
    p.axes[2] = 0;
    CHECK(!start(pl, b, p, 3) && !pl.landed());
    p.axes[2] = -1;
    CHECK(!start(pl, b, p, 1.7) && start(pl, b, p, .2));
    pl.land(), pl.restart();
    CHECK(start(pl, b, p, 2));  // a reset starts as always
  }
  {  // sticks that do not rest in the middle must not turn the quad
    PadState p = usb;
    p.axes = {.02f, -.03f, -1, -.05f, 0, 0, 0, 0};
    Pilot pl;
    Bindings b = defaultBindings(PadKind::Radio);
    CHECK(start(pl, b, p, 2));
    RcInput r = pl.read(b, p, .01);
    CHECK(isNear(r.roll, 0) && isNear(r.pitch, 0) && isNear(r.yaw, 0));
    p.axes[3] = -1;
    CHECK(pl.read(b, p, .01).yaw == -1);
    p.axes[3] = 1;
    CHECK(pl.read(b, p, .01).yaw == 1);
    Pilot q;  // a stick that is held on purpose is not a rest position
    p.axes[3] = .5f;
    start(q, b, p, 2);
    CHECK(isNear(q.read(b, p, .01).yaw, .5f));
  }
  {  // several inputs for one thing
    PadState p = usb;
    p.axes[2] = -1;
    Bindings b = defaultBindings(PadKind::Radio);
    b.ch[kReset] = {}, b.ch[kReset].button = 1;
    Binding k;
    k.axis = 6;
    b.ch[kReset].also.push_back(k);
    b = bindingsFromJson(bindingsToJson(b), Bindings{});
    CHECK(b.ch[kReset].also.size() == 1 && describe(b.ch[kReset], false, true) == "BUTTON 1, AXIS 6");
    Pilot pl;
    pl.read(b, p, .01);
    CHECK(!pl.reset);
    p.buttons[1] = 1, pl.read(b, p, .01);
    CHECK(pl.reset);
    p.buttons[1] = 0, pl.read(b, p, .01);
    CHECK(!pl.reset);
    p.axes[6] = 1, pl.read(b, p, .01);
    CHECK(pl.reset);
  }
  for (int i = 0; i < 3; i++) lookForPads(i, true, false, false);  // on Windows: asks the system for Xbox pads
  {                                                                // which of several devices flies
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
  {  // three-position mode switch
    Pilot pl;
    Bindings b = defaultBindings(kindOf(usb));
    int want[3] = {0, 2, 1}, i = 0;
    for (float v : {-1.f, 0.f, 1.f}) {
      usb.axes[5] = v;
      CHECK(pl.read(b, usb, .004).mode == want[i++]);
    }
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
  Bindings c = bindingsFromJson(bindingsToJson(b), Bindings{});
  CHECK(c.ch[kPitch].invert && c.ch[kThrottle].axis == 1 && c.throttleFromCentre);
  {  // Xbox controller: throttle from the middle, every button, names, menus
    const Bindings x = defaultBindings(PadKind::Gamepad);
    PadState p = gp;
    p.axes = {0, 0, 0, 0, -1, -1};
    Pilot q;
    CHECK(start(q, x, p, 2));  // the stick rests at zero throttle, so it starts by itself
    p.axes[1] = -1;
    CHECK(isNear(q.read(x, p, .004).throttle, 1));
    p.axes[1] = -.53f;
    CHECK(isNear(q.read(x, p, .004).throttle, .5f));
    p.axes[1] = .8f;
    CHECK(q.read(x, p, .004).throttle == 0);
    p.axes = {.05f, 0, -.05f, .05f, -1, -1};  // worn thumb sticks
    RcInput c = q.read(x, p, .004);
    CHECK(c.roll == 0 && c.pitch == 0 && c.yaw == 0);
    auto press = [&](int k) {
      p.buttons.assign(15, 0);
      q.read(x, p, .004);
      p.buttons[k] = 1;
      return q.read(x, p, .004).mode;
    };
    CHECK(press(1) == 1 && press(0) == 1);
    press(3);
    CHECK(q.viewPressed && !q.markPressed);
    press(5);
    CHECK(q.markPressed);
    press(6);
    CHECK(q.trackPressed);
    press(7);
    CHECK(q.menuPressed && !q.reset);
    press(2);
    CHECK(q.reset);
    p.buttons.assign(15, 0);
    q.read(x, p, .004);
    p.buttons[1] = p.buttons[2] = 1;  // pressed in the menu and still held when the flight goes on
    q.settle();
    CHECK(q.read(x, p, .004).mode == 1 && !q.reset);
    CHECK(q.read(x, p, .004).mode == 1 && !q.reset);
    CHECK(describe(x.ch[kReset], false, true, true) == "X, R" && describe(x.ch[kMenu], false, true, true) == "MENU BUTTON, P");
    CHECK(describe(x.ch[kReset], false, true) == "BUTTON 2, R");
    {  // the outside camera stays behind the quad however far the nose goes down
      for (double head : {0.3, 2.0, -2.8}) {
        const auto off = [&](double yaw, double want) { return std::fabs(std::remainder(yaw - want, 2 * kPi)); };
        const Quat turn = Quat::axis({0, 0, 1}, head);
        ChaseYaw c, d;
        const V3 v{std::cos(head) * 30, std::sin(head) * 30, 0};
        for (double down = 0; down < 165; down += .5)
          CHECK(off(c.step(turn * Quat::axis({0, 1, 0}, down * kPi / 180), v, .004), head) < .02);
        for (double up = 0; up < 85; up += 1)  // nose up and slow
          CHECK(off(d.step(turn * Quat::axis({0, 1, 0}, -up * kPi / 180), {}, .004), head) < .02);
        for (int i = 0; i < 100; i++) d.step(Quat::axis({0, 0, 1}, head + 1), {}, .01);  // a turn is followed
        CHECK(off(d.yaw, head + 1) < .02);
      }
    }
    {  // keys saved before static had one: the old standard keys move on, chosen ones stay
      Bindings d = defaultBindings(PadKind::Keyboard);
      CHECK(d.ch[kStatic].keyPos == KEY_C && d.ch[kMode].keyPos == KEY_G && d.ch[kMark].keyPos == KEY_M);
      for (int i = 0; i < kChannels; i++)
        for (int k = i + 1; k < kChannels; k++) CHECK(!d.ch[i].keyPos || d.ch[i].keyPos != d.ch[k].keyPos);
      json j = bindingsToJson(d);
      CHECK(bindingsFromJson(j, d).ch[kStatic].keyPos == KEY_C);
      CHECK(d.ch[kClip].keyPos == KEY_B && defaultBindings(PadKind::Gamepad).ch[kClip].button == 4);
      j["channels"].erase(kClip);
      CHECK(bindingsFromJson(j, d).ch[kClip].keyPos == KEY_B);
      j["channels"][kView]["key_pos"] = (int)KEY_B;
      CHECK(bindingsFromJson(j, d).ch[kClip].empty() && bindingsFromJson(j, d).ch[kView].keyPos == KEY_B);
      j["channels"][kView]["key_pos"] = (int)KEY_V;
      j["channels"].erase(kStatic);
      j["channels"][kMode]["key_pos"] = (int)KEY_M, j["channels"][kMark]["key_pos"] = (int)KEY_C;
      Bindings o = bindingsFromJson(j, d);
      CHECK(o.ch[kStatic].keyPos == KEY_C && o.ch[kMode].keyPos == KEY_G && o.ch[kMark].keyPos == KEY_M);
      j["channels"][kMode]["key_pos"] = (int)KEY_C, j["channels"][kMark]["key_pos"] = (int)KEY_G;
      o = bindingsFromJson(j, d);
      CHECK(o.ch[kStatic].empty() && o.ch[kMode].keyPos == KEY_C && o.ch[kMark].keyPos == KEY_G);
    }
    PadMenu m;
    p = gp;
    p.axes = {0, 0, 0, 0, -1, -1};
    p.buttons.assign(15, 0);
    auto hits = [&](PadMenu::Key k, bool menu, bool stick, double secs) {
      int n = 0;
      for (double t = 0; t < secs; t += .016) m.step(p, menu, stick, .016), n += m.hit(k);
      return n;
    };
    CHECK(hits(PadMenu::kDown, true, true, 1) == 0);
    p.axes[1] = 1;
    CHECK(hits(PadMenu::kDown, true, true, .3) == 1);
    CHECK(hits(PadMenu::kDown, true, true, 1) >= 6);  // held: goes on
    CHECK(hits(PadMenu::kDown, true, false, 1) == 0);
    p.axes[1] = 0, p.buttons[12] = 1;
    CHECK(hits(PadMenu::kRight, true, false, .2) == 1);
    p.buttons.assign(15, 0);
    p.buttons[7] = 1;
    CHECK(hits(PadMenu::kBack, false, true, .2) == 0 && hits(PadMenu::kBack, true, true, .2) == 0);  // it opened the menu
    p.buttons[7] = 0;
    hits(PadMenu::kBack, true, true, .1);
    p.buttons[7] = 1;
    CHECK(hits(PadMenu::kBack, true, true, .9) == 1);
    p.buttons[7] = 0, p.buttons[0] = 1;
    CHECK(hits(PadMenu::kOk, true, true, .9) == 1);
    p.name = "Radiomaster Pocket", p.axes[1] = 1;
    CHECK(hits(PadMenu::kDown, true, true, .5) == 0);  // a radio does not steer the menu
  }
  {  // a radio and a gamepad together: the one used last flies, but never changes in flight
    PadState radio = usb, x = gp;
    radio.id = 0, x.id = 1;
    x.axes = {0, 0, 0, 0, -1, -1};
    PadChoice c;
    auto look = [&](bool calm) { c.look(radio, calm), c.look(x, calm); };
    look(true), look(true);
    CHECK(c.extra(0) == 0 && c.extra(1) == 0);
    x.buttons[0] = 1;
    look(true);
    CHECK(c.extra(1) > 0 && c.extra(0) == 0);
    radio.axes[0] += .8f;
    look(false), look(true);
    CHECK(c.extra(1) > 0);
    radio.axes[0] -= .8f;
    look(true);
    CHECK(c.extra(0) > 0 && c.extra(1) == 0);
  }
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
      PadState low = p;
      low.axes[0] = .06f, low.axes[2] = -.8f;
      start(z, q, low, 2);
      return z.read(q, p, .004);
    };
    CHECK(at(.06f, -.8f).roll == 0 && at(.06f, -.8f).throttle == 0);
    CHECK(at(.86f, .9f).roll == 1 && at(.86f, .9f).throttle == 1);
    CHECK(at(-.84f, .05f).roll == -1 && std::fabs(at(0, .05f).throttle - .5f) < .01f);
  }
  {  // --- WASD, space and arrows: as with the mouse, but two keys turn and nothing does two things
    const Bindings b = spaceBindings(), m = mouseBindings();
    CHECK(b.ch[kYaw].keyPos == KEY_RIGHT && b.ch[kYaw].keyNeg == KEY_LEFT && b.ch[kThrottle].keyPos == KEY_SPACE);
    for (int c : {kRoll, kPitch}) CHECK(b.ch[c].keyPos == m.ch[c].keyPos && b.ch[c].keyNeg == m.ch[c].keyNeg);
    std::vector<int> used;
    for (auto& c : b.ch)
      for (int k : {c.keyPos, c.keyNeg})
        if (k) {
          CHECK(std::find(used.begin(), used.end(), k) == used.end());
          used.push_back(k);
        }
    CHECK(keyName(KEY_SPACE) == "SPACE" && describeKey(KEY_Q) == "Key Q" && keyName(KEY_KP_4) == "N4");
  }
  {  // --- WASD and mouse: the turn follows the mouse, the throttle needs an armed quad
    for (Rates rt : {betaflightDefaultRates(), Rates{}}) {
      Pilot pl;
      Bindings b = mouseBindings();
      CHECK(b.ch[kThrottle].keyPos == KEY_SPACE && b.ch[kArm].keyPos == KEY_X && b.ch[kPitch].keyPos == KEY_W &&
            b.ch[kRoll].keyPos == KEY_D);
      MouseFly m;
      m.on = true, m.rates = &rt, m.dx = 300, m.degrees = 0.1f;
      double turned = 0;
      for (int i = 0; i < 800; i++) {
        RcInput r = pl.read(b, {}, 0.002, m);
        turned += betaflightRate(rt, 2, r.yaw) * 0.002;
        CHECK(r.throttle == 0);  // nobody presses the key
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
        arm.buttons = {1, 0};
        Bindings c = b;
        c.ch[kThrottle].button = 1;
        RcInput r;
        for (int i = 0; i < 400; i++) r = q.read(c, arm, 0.005, t), q.fcArmed = r.arm;
        arm.buttons[1] = 1;
        for (int i = 0; i < 100; i++) r = q.read(c, arm, 0.005, t);
        CHECK(r.arm && r.throttle > 0.4f);
        arm.buttons[1] = 0;
        for (int i = 0; i < 200; i++) r = q.read(c, arm, 0.005, t);
        CHECK(sink ? isNear(r.throttle, 0.19f) : r.throttle == 0);
        // Reset with the throttle key held all through the countdown: it starts once, and does not count again.
        Pilot h;
        Flight fc;
        arm.buttons[1] = 1;
        int starts = 0;
        bool was = false;
        for (int i = 0; i < 1200; i++) {
          r = h.read(c, arm, 0.005, t);
          h.fcArmed = fc.step(r);
          starts += r.arm && !was, was = r.arm;
        }
        CHECK(starts == 1 && h.fcArmed && r.throttle > 0.4f);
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
