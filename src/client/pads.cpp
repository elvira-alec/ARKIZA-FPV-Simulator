// Finds controllers that the start or the moment of plugging in missed. GLFW drops a controller for good when one single
// read fails, and looks for new ones only when Windows announces a device. A radio that was plugged in before the start,
// or that asks "Joystick?" first, could stay invisible until it was plugged in again.
#include "input.h"
#include <algorithm>
#include "math3.h"
#ifdef _WIN32
#include <windows.h>
#include <xinput.h>
#include <mmsystem.h>
#include <cstdio>
extern "C" {  // from the GLFW copy inside raylib
void _glfwDetectJoystickConnectionWin32(void);
void _glfwTerminateJoysticksWin32(void);
int _glfwInitJoysticksWin32(void);
int glfwUpdateGamepadMappings(const char*);
}
#endif
namespace fpv {
#ifdef _WIN32
static int listed() {  // joysticks and gamepads that Windows itself knows
  UINT n = 0;
  GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST));
  std::vector<RAWINPUTDEVICELIST> l(n + 4);
  n = (UINT)l.size();
  const UINT got = GetRawInputDeviceList(l.data(), &n, sizeof(RAWINPUTDEVICELIST));
  if (got == (UINT)-1) return 0;
  int c = 0;
  for (UINT i = 0; i < got; i++) {
    RID_DEVICE_INFO d{};
    d.cbSize = sizeof d;
    UINT size = sizeof d;
    if (l[i].dwType == RIM_TYPEHID && GetRawInputDeviceInfoW(l[i].hDevice, RIDI_DEVICEINFO, &d, &size) != (UINT)-1 &&
        d.hid.usUsagePage == 1 && (d.hid.usUsage == 4 || d.hid.usUsage == 5))
      c++;
  }
  return c;
}
#endif
#ifdef _WIN32
// Controllers that are switched on, as Xbox pads report it. The receiver for wireless Xbox 360 controllers is plugged in
// all the time and Windows says nothing when a controller joins it, so it has to be asked.
static int xboxPads() {
  using Get = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
  static const Get get = [] {
    for (const char* n : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"})
      if (HMODULE m = LoadLibraryA(n))
        if (FARPROC f = GetProcAddress(m, "XInputGetState")) return reinterpret_cast<Get>(reinterpret_cast<void*>(f));
    return Get(nullptr);
  }();
  int c = 0;
  for (DWORD i = 0; get && i < XUSER_MAX_COUNT; i++) {
    XINPUT_STATE s{};
    c += get(i, &s) == ERROR_SUCCESS;
  }
  return c;
}
// Every kind of Xbox pad has the same layout. Without this only the plain one is known, and a wireless one that is just
// connecting can call itself "unknown" and would be taken for a radio.
static void nameXboxPads() {
  std::string all;
  for (int kind = 0; kind < 32; kind++) {
    if (kind == 1) continue;  // known already
    char id[40];
    std::snprintf(id, sizeof id, "78696e707574%02x000000000000000000", kind);
    all += std::string(id) +
           ",Xbox Controller,platform:Windows,a:b0,b:b1,x:b2,y:b3,leftshoulder:b4,rightshoulder:b5,back:b6,start:b7,"
           "leftstick:b8,rightstick:b9,leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:a4,righttrigger:a5,dpup:h0.1,"
           "dpright:h0.2,dpdown:h0.4,dpleft:h0.8,\n";
  }
  glfwUpdateGamepadMappings(all.c_str());
}
#endif
#ifdef _WIN32
static int gStuck = 0;  // looks, half a second apart, in which Windows had a controller and GLFW had none
#endif
bool sparePad(PadState& p) {
#ifdef _WIN32
  static int at = -1, wait = 0;
  static JOYCAPSW caps;
  if (at < 0 && (gStuck < 7 || --wait > 0)) return false;  // the other way comes first, and asking empty places is slow
  JOYINFOEX j{};
  j.dwSize = sizeof j, j.dwFlags = JOY_RETURNALL;
  if (at < 0) {
    wait = 120;
    for (UINT i = 0; i < 16 && at < 0; i++)
      if (joyGetPosEx(i, &j) == JOYERR_NOERROR && joyGetDevCapsW(i, &caps, sizeof caps) == JOYERR_NOERROR && caps.wNumAxes >= 4) at = (int)i;
    if (at < 0) return false;
  }
  if (joyGetPosEx((UINT)at, &j) != JOYERR_NOERROR) return at = -1, false;
  auto axis = [&](bool there, DWORD v, UINT lo, UINT hi) {
    if (there && hi > lo) p.axes.push_back(clampv(2.f * (v - (float)lo) / (hi - (float)lo) - 1, -1.f, 1.f));
  };
  p = {};
  p.present = true, p.id = 100 + at, p.name = "USB controller";
  // In the order of DirectInput: X Y Z Rx Ry Rz.
  axis(true, j.dwXpos, caps.wXmin, caps.wXmax), axis(true, j.dwYpos, caps.wYmin, caps.wYmax);
  axis(caps.wCaps & JOYCAPS_HASZ, j.dwZpos, caps.wZmin, caps.wZmax), axis(caps.wCaps & JOYCAPS_HASU, j.dwUpos, caps.wUmin, caps.wUmax);
  axis(caps.wCaps & JOYCAPS_HASV, j.dwVpos, caps.wVmin, caps.wVmax), axis(caps.wCaps & JOYCAPS_HASR, j.dwRpos, caps.wRmin, caps.wRmax);
  for (UINT i = 0; i < std::min(caps.wNumButtons, 32u); i++) p.buttons.push_back(j.dwButtons >> i & 1);
  return true;
#else
  (void)p;
  return false;
#endif
}
bool lookForPads(double now, bool calm, bool have, bool radio) {
#ifdef _WIN32
  static double next = 0, until = 0, slow = 0;
  static int known = 0, failed = 0;
  if (now < next) return known > 0;
  next = now + 0.5;
  static bool named = false;
  if (!named) nameXboxPads(), named = true;
  static int xbox = 0;
  if (calm || !have) xbox = xboxPads();  // asking for empty places takes a moment, so not in flight
  const int n = listed() + xbox;
  if (n > known) until = now + 4;  // something was plugged in: look a few times
  known = n;
  if (have || !n) failed = 0;
  gStuck = !have && n ? gStuck + 1 : 0;
  // Looking takes some milliseconds, so in flight only after a change. Devices already open are left alone.
  if (now < until || (calm && n && !radio && now > slow)) {
    slow = now + 2;
    if (!have && n && ++failed % 4 == 0) {  // Windows has one and we do not: start the controller system again
      _glfwTerminateJoysticksWin32();
      _glfwInitJoysticksWin32();
    } else
      _glfwDetectJoystickConnectionWin32();
  }
  return n > 0;
#else
  (void)now, (void)calm, (void)have, (void)radio;
  return false;
#endif
}
}  // namespace fpv
