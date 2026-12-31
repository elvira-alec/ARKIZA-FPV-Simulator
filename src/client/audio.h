// Synthesised sound: motors from their real speed and blade count, wind, hits, beeps. No sample files.
#pragma once
#include <atomic>
#include <cstdint>
#include "chimes.h"
namespace fpv {
struct Volumes {
  float master = 0.7f, motor = 0.8f, wind = 0.6f, effects = 0.8f;
};
enum class Sfx { None, Hit, Explosion, Splash, Snap, Arm, Disarm, Battery, Tune };
class Synth {
 public:
  // Called from the game loop.
  std::atomic<float> w[4] = {}, imbalance[4] = {}, wRef{2500}, blades{3}, speed{0};
  std::atomic<float> master{0.7f}, motor{0.8f}, wind{0.6f}, effects{0.8f};
  void play(Sfx, float strength = 1);
  void chime(int set, Chime, int step = 0, float strength = 1);
  // Called from the sound thread.
  std::atomic<bool> away{false};  // a video takes the sound, the loudspeakers are silent
  void render(float* out, int frames, float rate);

 private:
  struct Shot {
    std::atomic<int> kind{0};
    std::atomic<float> strength{1};
    std::atomic<int> tune{0};  // set, chime and step in one number
    float t = 0, lp = 0;
  } shot_[8];
  float room_[4096] = {}, damp_ = 0;  // a little room for the chimes
  int roomAt_ = 0, roomRest_ = 0;
  std::atomic<int> next_{0};
  float sw_[4] = {}, ph_[4] = {}, rot_[4] = {}, amp_ = 0, lp1_ = 0, lp2_ = 0, sp_ = 0;
  uint32_t rng_ = 1;
  float noise();
};
extern Synth gSynth;
bool audioStart();  // false when the computer has no sound device
void audioStop();
}  // namespace fpv
