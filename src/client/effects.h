// Debris, fire, smoke and spray. Only for the eye: nothing here touches the simulation.
#pragma once
#include <map>
#include "audio.h"
#include "hd.h"
#include "scene.h"
namespace fpv {
class Effects {
 public:
  void clear() {
    p_.clear();
    last_.clear();
  }
  // Compare a quad with its last known condition and show what broke.
  void watch(int id, const QuadParams& q, V3 pos, Quat rot, V3 vel, const uint8_t blades[4], uint8_t arms, int fate, bool own) {
    auto it = last_.find(id);
    Seen now{};
    std::copy(blades, blades + 4, now.blades);
    now.arms = arms;
    now.fate = fate;
    if (it == last_.end()) {
      last_[id] = now;
      return;
    }
    Seen& o = it->second;
    const Color3 carbon{40, 42, 46};
    double R = q.radius;
    for (int i = 0; i < 4; i++) {
      V3 m = pos + rot.rot(q.motorPos[i]);
      for (int k = o.blades[i]; k < blades[i]; k++)
        add(m, vel * 0.4 + rv(7), {q.propD * .45, q.propD * .1, .002}, i & 1 ? Color3{60, 200, 220} : Color3{240, 150, 50}, 5,
            true);
      if ((arms >> i & 1) && !(o.arms >> i & 1)) {
        V3 a = pos + rot.rot(q.motorPos[i] * 0.6);
        add(a, vel * 0.7 + rv(3), {R * .7, q.frame.armWidth, q.frame.armThick}, carbon, 8, true);
        add(m, vel * 0.7 + rv(3), V3{1, 1, 1} * (q.motor.statorD / 1000 * 1.3), {200, 60, 50}, 8, true);
        if (own) gSynth.play(Sfx::Snap);
      }
    }
    if (fate == kExploded && o.fate != kExploded) explode(pos, vel, R, own);
    if (fate == kInWater && o.fate != kInWater) {
      for (int i = 0; i < 40; i++) {
        V3 v = rv(2.2);
        v.z = 1.5 + 5 * r();
        add(pos, v, V3{1, 1, 1} * (R * (.1 + .25 * r())), i & 1 ? Color3{226, 240, 246} : Color3{130, 196, 214}, 1.4, false);
      }
      if (own) gSynth.play(Sfx::Splash);
    }
    o = now;
  }
  void draw(const World& w, double dt, const Camera& camera) {
    std::vector<Bit> b;
    std::vector<Sprite> soft;
    size_t k = 0;
    for (auto& e : p_) {
      e.t += dt;
      if (e.t > e.life) continue;
      e.v += V3{0, 0, e.rise ? 1.2 : -kG} * dt;
      e.v = e.v * (1 - std::min(1.0, dt * (e.rise ? 1.8 : 0.35)));
      e.p += e.v * dt;
      double g = w.ground(e.p.x, e.p.y) + e.size.z * .5 + 0.01;
      if (!e.rise && e.p.z < g) {
        e.p.z = g;
        e.v = V3{e.v.x * .6, e.v.y * .6, std::fabs(e.v.z) > .6 ? std::fabs(e.v.z) * .35 : 0};
        e.spin = e.spin * .5;
      }
      e.q = (e.q * Quat::rotvec(e.spin * dt)).normalized();
      double u = e.t / e.life, s = e.grow    ? (0.5 + 1.8 * std::sqrt(u)) * (u > .6 ? (1 - u) / .4 : 1)
                                   : u > .85 ? (1 - u) / .15
                                             : 1;
      if (e.grow && hdOn())
        soft.push_back({e.p, e.size.x * s * 1.3, e.c, .75 * (1 - u)});
      else
        b.push_back({e.p, e.q, e.size * s, e.c});
      p_[k++] = e;
    }
    p_.resize(k);
    drawBits(b);
    drawSprites(soft, camera);
  }

 private:
  struct P {
    V3 p, v, size, spin;
    Quat q;
    Color3 c;
    double t, life;
    bool rise, grow;
  };
  struct Seen {
    uint8_t blades[4], arms;
    int fate;
  };
  std::vector<P> p_;
  std::map<int, Seen> last_;
  uint32_t n_ = 0;
  double r() { return hash01(++n_, 3, 9); }
  V3 rv(double s) { return V3{r() - .5, r() - .5, r() - .3} * (2 * s); }
  void add(V3 p, V3 v, V3 size, Color3 c, double life, bool spin, bool rise = false, bool grow = false) {
    if (p_.size() > 600) p_.erase(p_.begin());
    p_.push_back({p, v, size, spin ? rv(18) : rv(3), Quat::rotvec(rv(3)), c, 0, life * (.7 + .6 * r()), rise, grow});
  }
  void explode(V3 o, V3 vel, double R, bool own) {
    static const Color3 fire[] = {{255, 236, 150}, {255, 186, 60}, {250, 120, 36}, {214, 64, 30}};
    double k = std::max(R, 0.08);
    for (int i = 0; i < 46; i++)
      add(o, vel * .15 + rv(9 * k + 1.5), V3{1, 1, 1} * (k * (.5 + 1.3 * r())), fire[i & 3], .75, false, true, true);
    for (int i = 0; i < 26; i++) {
      int g = 50 + int(r() * 60);
      add(o + rv(k), rv(3 * k + .5), V3{1, 1, 1} * (k * (.7 + 1.4 * r())), {(uint8_t)g, (uint8_t)g, (uint8_t)(g + 4)}, 3.4, false,
          true, true);
    }
    for (int i = 0; i < 24; i++)
      add(o, vel * .4 + rv(14), {k * .5 * r() + .01, k * .2, k * .08}, i % 3 ? Color3{40, 42, 46} : Color3{220, 180, 40}, 7,
          true);
    if (own) gSynth.play(Sfx::Explosion);
  }
};
}  // namespace fpv
