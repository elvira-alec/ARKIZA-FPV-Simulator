// Finds controllers that Windows announces late. GLFW looks once, at the moment a device arrives; a radio that asks
// "Joystick?" first, or a slow driver, can be missed then and would stay invisible until the next start.
#include "input.h"
#ifdef _WIN32
#include <windows.h>
extern "C" void _glfwDetectJoystickConnectionWin32(void);
#endif
namespace fpv {
void lookForPads(double now, bool calm, bool have) {
#ifdef _WIN32
  static double next = 0, until = 0, slow = 0;
  static UINT known = 0;
  if (now < next) return;
  next = now + 0.5;
  UINT n = 0;
  GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST));
  if (n != known) known = n, until = now + 4;  // something was plugged in: look a few times
  // Looking takes some milliseconds, so in flight only after a change. Devices already known are left alone.
  if (now < until || (calm && !have && now > slow)) {
    slow = now + 2;
    _glfwDetectJoystickConnectionWin32();
  }
#else
  (void)now, (void)calm, (void)have;
#endif
}
}  // namespace fpv
