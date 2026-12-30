#pragma once
#include <cmath>
#include "math3.h"
namespace fpv {
// Direction the outside camera looks in. The nose alone will not do: past straight down, as at full speed, it points
// backwards on the map and the camera would jump in front of the quad.
struct ChaseYaw {
  double yaw = 0;
  bool on = false;  // false: the next step takes the direction at once
  double step(const Quat& q, const V3& vel, double dt) {
    const V3 f = q.rot({1, 0, 0}), u = q.rot({0, 0, 1});
    V3 h{std::cos(yaw), std::sin(yaw), 0};
    if (u.z > .1)
      h = f - u * f.z;  // the more the nose points up or down, the more the top of the quad tells which way is ahead
    else if (std::hypot(vel.x, vel.y) > 2)
      h = vel;  // on its back: the way it flies
    if (!on) h = u.z > .1 ? h : f, yaw = std::atan2(h.y, h.x), on = true;
    yaw += std::remainder(std::atan2(h.y, h.x) - yaw, 2 * kPi) * (1 - std::exp(-dt * 14));
    return yaw = std::remainder(yaw, 2 * kPi);
  }
};
}  // namespace fpv
