#pragma once
#include <algorithm>
#include <cmath>
#include "physics.h"
namespace fpv {
// Strength of an analogue 5.8 GHz picture between the quad and the pilot, who stands at the start.
struct VideoLink {
  static constexpr double kWorst = .56;  // the worst picture inside the map: rough, but the way ahead stays visible
  float snow = 0, look = 0;              // noise 0..1; how analogue the picture is at all 0..1
  double t = 0, nextRay = 0, blocked = 0, shade = 0;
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
        blocked += 6, at = at + dir * (hit + 0.6);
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
    if (mode == 2) {  // fades bit by bit inside the map, and is only lost altogether beyond its edge
      const double weak = std::max(0.0, loss(w, pos, q, dt) + (100 - lq) * .3 - 37) / 24;
      s = .03 + (kWorst - .03) * (1 - std::exp(-std::pow(weak, 1.5)));
      const double beyond = (std::max(std::fabs(pos.x), std::fabs(pos.y)) / w.size - 1) / .12;
      s += (1 - s) * clampv(beyond, 0.0, 1.0);
    }
    if (mode != 1) {
      const double worn = clampv((hull - .3) * .9, 0.0, .6), gap = clampv((wave(t * 1.7, 5) - .5) / .3, 0.0, 1.0);
      const double b = fate == 2 || fate == kOutOfRange ? 1
                       : fate == 3                      ? .92
                                                        : std::min(kWorst, worn * (.35 + .9 * gap + .25 * wave(t * 9, 6)));
      s = 1 - (1 - s) * (1 - clampv(b, 0.0, 1.0));
    }
    snow += float((s - snow) * std::min(1.0, dt * 25));
    if (mode == 1) snow = 0;
    look = mode == 2 ? 1 : clampv(snow / .12f, 0.f, 1.f);
  }
  bool on() const { return look > .01f; }
};
}  // namespace fpv
