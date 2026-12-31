// The sounds of the countdown and the gates: sets to choose from, all made while they play. Each gate of a lap is one
// step higher on a scale of five notes that fit together in any order, and the finish is the chord they lead to.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace fpv {
enum ChimeSet { kAirBell, kGlass, kMarimba, kHarp, kBubble, kArcade, kDrum, kTones, kChimeSets };  // kChimeSets: off
inline const char* chimeName(int set) {
  static const char* const n[] = {"air and bell", "glass", "marimba", "harp", "bubbles", "arcade", "deep drum", "race tones", "off"};
  return n[std::clamp(set, 0, (int)kChimeSets)];
}
enum class Chime { Count, Go, Gate, Faster, Slower, Lap, Record };
struct ChimeVoice {
  static constexpr float kTau = 6.2831853f;
  static float wave(float f, float q) {  // sine, exact late in a long tone as well
    const float x = f * q;
    return std::sin(kTau * (x - std::floor(x)));
  }
  static float root(int set) {
    static const float r[] = {587.33f, 783.99f, 392.f, 293.66f, 523.25f, 523.25f, 98.f, 440.f};
    return r[set];
  }
  static float scale(int set, int step) {  // major pentatonic, two octaves and then around again
    static const int k[] = {0, 2, 4, 7, 9};
    step = ((step % 10) + 10) % 10;
    return root(set) * std::pow(2.f, (12 * (step / 5) + k[step % 5]) / 12.f);
  }
  static float ring(int set) {  // seconds until a note has died away
    static const float s[] = {1.f, 1.6f, .8f, 1.4f, .35f, .5f, .9f, .5f};
    return s[set];
  }
  // One note, q seconds after it was struck. nz: noise.
  static float note(int set, float f, float q, float nz, float hold = 0) {
    if (q <= 0 || q > ring(set) + hold) return 0;
    const float in = std::min(1.f, q * 500), out = std::min(1.f, (ring(set) + hold - q) * 40);
    auto e = [&](float rate) { return std::exp(-q * rate); };
    float y = 0;
    switch (set) {
      case kAirBell:
        y = .62f * e(7) * (wave(f, q) + .3f * wave(f * 1.004f, q) + .35f * wave(f * 2.76f, q) * e(14));
        break;
      case kGlass:  // two strings of partials a hair apart, so that it shimmers
        y = .5f * e(3.4f) * (wave(f, q) + .8f * wave(f * 1.0025f, q)) + .3f * e(6) * wave(f * 2.003f, q) + .22f * e(11) * wave(f * 3.01f, q) +
            .12f * e(22) * wave(f * 5.43f, q);
        break;
      case kMarimba:
        y = .95f * e(7.5f) * wave(f, q) + .34f * e(24) * wave(f * 3.93f, q) + .14f * e(60) * wave(f * 9.2f, q) + .10f * nz * e(260);
        break;
      case kHarp:
        for (int n = 1; n < 7 && f * n < 9000; n++) y += e(2.6f + n * 2.1f) * wave(f * n * (1 + .0004f * n * n), q) / (n * (n == 2 ? .8f : 1.15f));
        y *= .72f;
        break;
      case kBubble: {  // the tone runs up while the bubble closes
        const float up = f * (q + .9f * q * q / .16f * .5f);
        y = 1.05f * std::sin(kTau * (up - std::floor(up))) * std::exp(-q * 15);
        break;
      }
      case kArcade:
        y = .42f * e(6) * (wave(f, q) + wave(f * 3, q) / 3 + wave(f * 5, q) / 5 + .4f * wave(f * 2, q));
        break;
      case kDrum: {  // a skin that is slack a moment after the stroke
        const float x = f * (q + 1.6f / 26 * (1 - e(26)));
        y = 1.25f * e(5.5f) * std::sin(kTau * (x - std::floor(x))) + .3f * e(13) * wave(f * 4, q) + .18f * nz * e(90);
        break;
      }
      case kTones:
        y = .5f * (hold > 0 ? std::exp(-std::max(0.f, q - hold) * 9) : e(9)) * (wave(f, q) + .28f * wave(f * 2, q) + .1f * wave(f * 3, q));
        break;
    }
    return y * in * out;
  }
  static float seconds(int set, Chime c) {
    return ring(set) + (c == Chime::Record ? .55f : c == Chime::Lap ? .35f : c == Chime::Go ? .6f : .2f);
  }
  // step: the number of the gate, and for the countdown the number that is shown.
  static float play(int set, Chime c, int step, float t, float nz) {
    if (set < 0 || set >= kChimeSets) return 0;
    const float r = root(set);
    float y = 0;
    switch (c) {
      case Chime::Count:
        y = .8f * note(set, r, t, nz, set == kTones ? .08f : 0);
        break;
      case Chime::Go:  // the octave, with the fifth in it
        y = .8f * note(set, r * 2, t, nz, set == kTones ? .45f : 0) + .4f * note(set, r * 3, t - .02f, nz, set == kTones ? .43f : 0) +
            (set == kDrum ? .6f * note(set, r, t, nz) : 0);
        break;
      case Chime::Gate:
        y = .9f * note(set, scale(set, step), t, nz);
        break;
      case Chime::Faster:  // two quick steps up
        y = .75f * note(set, scale(set, step), t, nz) + .75f * note(set, scale(set, step) * 1.5f, t - .07f, nz) +
            .3f * note(set, scale(set, step) * 2, t - .14f, nz);
        break;
      case Chime::Slower:  // and one down, softer
        y = .6f * note(set, scale(set, step), t, nz) + .5f * note(set, scale(set, step) * .75f, t - .09f, nz);
        break;
      case Chime::Lap:
      case Chime::Record: {
        static const float k[] = {1, 1.2599f, 1.4983f, 2, 2.5198f, 2.9966f, 4};
        const int n = c == Chime::Record ? 7 : 4;
        for (int i = 0; i < n; i++) y += (.62f - .05f * i) * note(set, r * k[i], t - .075f * i, nz, set == kTones ? .15f : 0);
        break;
      }
    }
    if (set == kAirBell && c >= Chime::Gate) {  // air rushing past the frame
      const float x = (t - .06f) * 22;
      y += .5f * nz * std::exp(-x * x);
    }
    static const float level[] = {1, .76f, 1, 1.05f, 1, 1.32f, 1.35f, 1.45f};  // equally loud to the ear
    return y * level[set] * (c >= Chime::Lap ? 1.3f : 1);
  }
};
}  // namespace fpv
