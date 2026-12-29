// Finds controllers that the start or the moment of plugging in missed. GLFW drops a controller for good when one single
// read fails, and looks for new ones only when Windows announces a device. A radio that was plugged in before the start,
// or that asks "Joystick?" first, could stay invisible until it was plugged in again.
#include "input.h"
#ifdef _WIN32
#include <windows.h>
extern "C" {  // from the GLFW copy inside raylib
void _glfwDetectJoystickConnectionWin32(void);
void _glfwTerminateJoysticksWin32(void);
int _glfwInitJoysticksWin32(void);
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
bool lookForPads(double now, bool calm, bool have, bool radio) {
#ifdef _WIN32
  static double next = 0, until = 0, slow = 0;
  static int known = 0, failed = 0;
  if (now < next) return known > 0;
  next = now + 0.5;
  const int n = listed();
  if (n > known) until = now + 4;  // something was plugged in: look a few times
  known = n;
  if (have || !n) failed = 0;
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
