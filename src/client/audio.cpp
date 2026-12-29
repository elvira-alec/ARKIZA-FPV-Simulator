#include "audio.h"
#include <algorithm>
#include <cmath>
#include "raylib.h"
namespace fpv {
Synth gSynth;
static const float kTau = 6.2831853f;
float Synth::noise() {
  rng_ = rng_ * 1664525u + 1013904223u;
  return (rng_ >> 9) / 4194304.0f - 1;
}
void Synth::play(Sfx k, float s) {
  auto& c = shot_[next_++ % 6];
  c.kind = 0;
  c.strength = std::min(s, 1.5f);
  c.kind = (int)k | 256;  // 256: start from t = 0
}
void Synth::render(float* out, int n, float rate) {
  float dt = 1 / rate, ref = std::max(wRef.load(), 1.f), B = std::max(blades.load(), 1.f), mv = motor, wv = wind, ev = effects,
        ma = master;
  for (int i = 0; i < n; i++) {
    float x = 0;
    for (int m = 0; m < 4; m++) {
      sw_[m] += (w[m] - sw_[m]) * dt * 60;
      float r = sw_[m] / ref;
      if (r < 0.01f) continue;
      rot_[m] = std::fmod(rot_[m] + sw_[m] * dt, kTau * 64);
      float p = rot_[m], b = p * B, a = 0.05f + 0.2f * r * r;
      // Blade passing tone and overtones, magnet whine, and a once-per-turn thump when a blade is missing.
      float top = sw_[m] * B / kTau * 4 < rate * 0.45f ? 1.f : 0.f;
      x += mv * a *
           (std::sin(b) + 0.55f * std::sin(2 * b + 0.5f) + 0.3f * std::sin(3 * b + 1.1f) + top * 0.18f * std::sin(4 * b) +
            0.25f * std::sin(p) * imbalance[m] * 3) *
           std::min(1.f, r * 12);
      if (sw_[m] * 7 / kTau < rate * 0.45f) x += mv * 0.035f * r * std::sin(p * 7);
      x += mv * 0.05f * r * r * noise();
    }
    x *= 0.55f;
    sp_ += (speed - sp_) * dt * 8;
    float k = std::min(sp_ / 38, 1.2f), cut = 0.02f + 0.10f * k;
    lp1_ += (noise() - lp1_) * cut;
    lp2_ += (lp1_ - lp2_) * cut;
    x += wv * k * k * 2.6f * lp2_;
    for (auto& s : shot_) {
      int kind = s.kind;
      if (!kind) continue;
      if (kind & 256) {
        if (s.kind.compare_exchange_strong(kind, kind & 255)) s.t = s.lp = 0;
        kind &= 255;
      }
      float t = s.t += dt, st = s.strength, y = 0, end = 0.3f, nz = noise();
      auto beep = [&](float f, float len) {
        return t < len ? 0.22f * std::sin(kTau * f * t) * std::min(1.f, std::min(t, len - t) * 200) : 0.f;
      };
      switch ((Sfx)kind) {
        case Sfx::Hit:
          s.lp += (nz - s.lp) * 0.35f;
          y = st * (s.lp * 0.9f * std::exp(-t * 28) + 0.4f * std::sin(kTau * 170 * t) * std::exp(-t * 35));
          break;
        case Sfx::Snap:
          y = st * nz * 0.8f * std::exp(-t * 60) + 0.3f * std::sin(kTau * 900 * t) * std::exp(-t * 45);
          break;
        case Sfx::Explosion:
          end = 2.2f;
          s.lp += (nz - s.lp) * (0.02f + 0.3f * std::exp(-t * 7));
          y = 2.4f * s.lp * std::exp(-t * 2.4f) + 0.8f * std::sin(kTau * (45 + 60 * std::exp(-t * 9)) * t) * std::exp(-t * 4);
          break;
        case Sfx::Splash:
          end = 0.9f;
          s.lp += (nz - s.lp) * 0.16f;
          y = 1.5f * s.lp * std::min(1.f, t * 40) * std::exp(-t * 6);
          break;
        case Sfx::Arm:
          y = beep(t < 0.09f ? 880.f : 1320.f, 0.2f);
          break;
        case Sfx::Disarm:
          y = beep(t < 0.09f ? 1320.f : 880.f, 0.2f);
          break;
        case Sfx::Gate:
          y = beep(1046, 0.09f);
          break;
        case Sfx::Lap:
          y = beep(t < 0.12f ? 1046.f : t < 0.24f ? 1318.f : 1568.f, 0.38f), end = 0.4f;
          break;
        case Sfx::Battery:
          y = beep(2200, 0.12f);
          break;
        default:
          break;
      }
      x += ev * y;
      if (t > end) s.kind.compare_exchange_strong(kind, 0);
    }
    out[i] = std::tanh(x * ma * 1.2f);
  }
}
static AudioStream gStream;
static bool gOn = false;
bool audioStart() {
  InitAudioDevice();
  if (!IsAudioDeviceReady()) return false;
  SetAudioStreamBufferSizeDefault(512);
  gStream = LoadAudioStream(48000, 32, 1);
  SetAudioStreamCallback(gStream, [](void* b, unsigned n) { gSynth.render((float*)b, (int)n, 48000); });
  PlayAudioStream(gStream);
  return gOn = true;
}
void audioStop() {
  if (gOn) UnloadAudioStream(gStream);
  gOn = false;
  if (IsAudioDeviceReady()) CloseAudioDevice();
}
}  // namespace fpv
