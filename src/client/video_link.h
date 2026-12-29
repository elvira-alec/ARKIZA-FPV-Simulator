#pragma once
#include <algorithm>
#include <cmath>
#include "world.h"
namespace fpv {
// Strength of an analogue 5.8 GHz picture between the quad and the pilot, who stands at the start.
struct VideoLink {
  float snow = 0, look = 0, roll = 0;  // noise 0..1; how analogue the picture is at all 0..1; picture heights it has slipped
  double t = 0, rollV = 0, lost = 0, nextRay = 0, blocked = 0, shade = 0;
  static double wave(double x, uint32_t s) {  // smooth noise 0..1
    const double i = std::floor(x), f = x - i, k = f * f * (3 - 2 * f);
    return hash01((uint32_t)(int64_t)i, s, 77) * (1 - k) + hash01((uint32_t)((int64_t)i + 1), s, 77) * k;
  }
  // Losses on the way in dB: distance, walls and hills, the blind spot above and below the antenna, echoes.
  double loss(const World& w, V3 pos, Quat q, double dt) {
    const V3 home = w.spawn + V3{0, 0, 1.6}, d = pos - home;
    const double far_ = std::max(3.0, len(d));
    if ((nextRay -= dt) <= 0 && far_ > 3.5) {
      nextRay = 0.08;
      blocked = 0;
      V3 at = home, n;
      Color3 c;
      const V3 dir = d * (1 / len(d));
      for (int i = 0; i < 4; i++) {
        const double left = len(pos - at) - 0.4;
        double hit = 0;
        if (left <= 0 || !w.raycast(at, dir, left, hit, n, c)) break;
        blocked += 8, at = at + dir * (hit + 0.6);
      }
    }
    shade += (blocked - shade) * std::min(1.0, dt * 9);
    const double axis = std::fabs(dot(q.rot({0, 0, 1}), d * (1 / far_)));
    const double echo = wave(pos.x * 2.3 + pos.y * 1.1, 1) + wave(pos.y * 2.1 - pos.z * 2.7, 2) - 1;
    return 20 * std::log10(far_ / 3) + shade + 9 * axis * axis * axis * axis + echo * (2.5 + shade * .35);
  }
  // mode as in OsdData::noise. hull 0..1 lost, fate as in QuadState, lq in percent.
  void step(const World& w, V3 pos, Quat q, int mode, double hull, int fate, double lq, double dt) {
    t += dt;
    double s = 0;
    if (mode == 2) s = .05 + .95 * std::pow(clampv((loss(w, pos, q, dt) + (100 - lq) * .3 - 33) / 27, 0.0, 1.0), 1.4);
    if (mode != 1) {
      const double worn = clampv((hull - .3) * .9, 0.0, .6), gap = clampv((wave(t * 1.7, 5) - .5) / .3, 0.0, 1.0);
      const double b = fate == 2 ? 1 : fate == 3 ? .92 : worn * (.35 + .9 * gap + .25 * wave(t * 9, 6));  // a loose plug
      s = 1 - (1 - s) * (1 - clampv(b, 0.0, 1.0));
    }
    snow += float((s - snow) * std::min(1.0, dt * 25));
    if (mode == 1) snow = 0;
    look = mode == 2 ? 1 : clampv(snow / .12f, 0.f, 1.f);
    if ((lost -= dt) > 0) {
      roll = float(std::fmod(roll + rollV * dt + 1, 1.0));
    } else {  // the receiver finds the start of the picture again
      roll = roll > .5f ? 1 - (1 - roll) * float(std::exp(-dt * 18)) : roll * float(std::exp(-dt * 18));
      const double r = hash01((uint32_t)(t * 1e4), 3, 9);
      if (snow > .45f && r < dt * 3.5 * (snow - .35f))
        lost = .12 + .5 * hash01((uint32_t)(t * 1e4), 4, 9), rollV = r * 1e3 - std::floor(r * 1e3) > .4 ? 1.3 : -.8;
    }
  }
  bool on() const { return look > .01f; }
};
}  // namespace fpv
