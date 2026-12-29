// Synthesised sound: motors from their real speed and blade count, wind, hits, beeps. No sample files.
#pragma once
#include <atomic>
#include <cstdint>
namespace fpv {
struct Volumes {
  float master = 0.7f, motor = 0.8f, wind = 0.6f, effects = 0.8f;
};
enum class Sfx { None, Hit, Explosion, Splash, Snap, Arm, Disarm, Gate, GateFast, GateSlow, Lap, Record, Battery };
class Synth {
 public:
  // Called from the game loop.
  std::atomic<float> w[4] = {}, imbalance[4] = {}, wRef{2500}, blades{3}, speed{0};
  std::atomic<float> master{0.7f}, motor{0.8f}, wind{0.6f}, effects{0.8f};
  void play(Sfx, float strength = 1);
  // Called from the sound thread.
  void render(float* out, int frames, float rate);

 private:
  struct Shot {
    std::atomic<int> kind{0};
    std::atomic<float> strength{1};
    float t = 0, lp = 0;
  } shot_[6];
  std::atomic<int> next_{0};
  float sw_[4] = {}, ph_[4] = {}, rot_[4] = {}, amp_ = 0, lp1_ = 0, lp2_ = 0, sp_ = 0;
  uint32_t rng_ = 1;
  float noise();
};
extern Synth gSynth;
bool audioStart();  // false when the computer has no sound device
void audioStop();
}  // namespace fpv
