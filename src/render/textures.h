// Surface patterns, drawn at start-up from clean shapes (blades, bricks, planks ...) into small
// textures. Every channel holds one grey pattern whose mean is 0.5, so it only modulates the colour
// of the surface: three 512x512 textures give twelve materials. Included by scene.cpp only.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include "world.h"
namespace fpv {
struct Canvas {
  static constexpr int N = 512;
  std::vector<float> p = std::vector<float>(N * N, 0.5f);
  uint32_t k = 0, seed;
  explicit Canvas(uint32_t s) : seed(s) {}
  float rnd(float a = 0, float b = 1) { return a + (b - a) * (float)hash01(seed, ++k, 17); }
  // Paints the inside of a signed distance function with soft edges; everything wraps around.
  template <class F>
  void paint(float x0, float y0, float x1, float y1, float v, float alpha, F sdf) {
    for (int y = (int)std::floor(y0) - 1; y <= y1 + 1; y++)
      for (int x = (int)std::floor(x0) - 1; x <= x1 + 1; x++) {
        float c = clampv(0.5f - sdf(x + 0.5f, y + 0.5f), 0.f, 1.f) * alpha;
        float& q = p[size_t(y & (N - 1)) * N + (x & (N - 1))];
        q += (v - q) * c;
      }
  }
  void line(float ax, float ay, float bx, float by, float r0, float r1, float v, float a = 1) {
    float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy + 1e-6f, m = std::max(r0, r1);
    paint(std::min(ax, bx) - m, std::min(ay, by) - m, std::max(ax, bx) + m, std::max(ay, by) + m, v, a, [=](float x, float y) {
      float t = clampv(((x - ax) * dx + (y - ay) * dy) / l, 0.f, 1.f);
      return std::hypot(x - ax - t * dx, y - ay - t * dy) - (r0 + (r1 - r0) * t);
    });
  }
  void rect(float cx, float cy, float hx, float hy, float round, float v, float a = 1) {
    paint(cx - hx, cy - hy, cx + hx, cy + hy, v, a, [=](float x, float y) {
      float qx = std::fabs(x - cx) - hx + round, qy = std::fabs(y - cy) - hy + round;
      return std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - round;
    });
  }
  void dot(float x, float y, float r, float v, float a = 1) { line(x, y, x, y, r, r, v, a); }
  void ring(float cx, float cy, float r, float w, float v, float a = 1) {
    paint(cx - r - w, cy - r - w, cx + r + w, cy + r + w, v, a,
          [=](float x, float y) { return std::fabs(std::hypot(x - cx, y - cy) - r) - w; });
  }
  void chip(float cx, float cy, float r, int n, float v, float a = 1) {  // irregular convex stone
    float ph = rnd(0, 6.28f), nx[9], ny[9], d[9];
    for (int i = 0; i < n; i++) {
      float t = ph + i * 6.2832f / n + rnd(-.3f, .3f);
      nx[i] = std::cos(t), ny[i] = std::sin(t), d[i] = r * rnd(.62f, 1);
    }
    paint(cx - r * 1.5f, cy - r * 1.5f, cx + r * 1.5f, cy + r * 1.5f, v, a, [&](float x, float y) {
      float m = -1e9f;
      for (int i = 0; i < n; i++) m = std::max(m, (x - cx) * nx[i] + (y - cy) * ny[i] - d[i]);
      return m;
    });
  }
  void crack(float x, float y, float dir, int n, float w, float v) {
    for (int i = 0; i < n; i++) {
      dir += rnd(-.7f, .7f);
      float l = rnd(12, 30), X = x + std::cos(dir) * l, Y = y + std::sin(dir) * l, r = w * (1 - i / float(n));
      line(x + 1.5f, y + 1.5f, X + 1.5f, Y + 1.5f, r, r * .8f, .62f, .5f);
      line(x, y, X, Y, r, r * .8f, v);
      x = X, y = Y;
    }
  }
  void blotches(int n, float r0, float r1, float amp) {
    for (int i = 0; i < n; i++) chip(rnd(0, N), rnd(0, N), rnd(r0, r1), 7, .5f + rnd(-amp, amp), .7f);
  }
  void normalise(uint8_t* out) {  // to channel bytes with a mean of one half
    double s = 0;
    for (float v : p) s += v;
    float off = 0.5f - float(s / p.size());
    for (size_t i = 0; i < p.size(); i++) out[i * 4] = (uint8_t)clampv((p[i] + off) * 255 + .5f, 0.f, 255.f);
  }
};
// Order matters: texture = material / 4, channel = material % 4.
enum Mat : uint8_t {
  kGrass,
  kDirt,
  kRock,
  kLeaf,
  kMasonry,
  kPlanks,
  kTiles,
  kBrick,
  kConcrete,
  kMetal,
  kCobble,
  kRipple,
  kPlain = 255
};
const float kTile[12] = {3.2f, 3.5f, 6, 1.7f, 3.4f, 1.9f, 2.4f, 1.9f, 4, 2.6f, 2.6f, 9};  // metres per repeat
inline void drawMaterial(Canvas& c, int m) {
  const float N = Canvas::N;
  auto rows = [&](int nr, int nc, float gap, float round, float mortar, float vary, bool wild) {
    c.rect(N / 2, N / 2, N, N, 0, mortar);
    float h = N / nr;
    for (int r = 0; r < nr; r++) {
      float x = (r & 1) * N / nc / 2 + (wild ? c.rnd(0, 40) : 0), end = x + N;
      for (int i = 0; i < nc; i++) {
        float w = i + 1 == nc ? end - x : N / nc * (wild ? c.rnd(.72f, 1.25f) : 1), cx = x + w / 2, cy = (r + .5f) * h,
              v = .54f + c.rnd(-vary, vary);
        c.rect(cx, cy, w / 2 - gap, h / 2 - gap, round, v - .12f);
        c.rect(cx - 1, cy + 1.5f, w / 2 - gap - 1.5f, h / 2 - gap - 1.5f, round, v + .07f);
        c.rect(cx, cy, w / 2 - gap - 3, h / 2 - gap - 3, round, v);
        for (int k = wild ? 5 : 2; k--;) {
          float px = cx + c.rnd(-.4f, .4f) * w, py = cy + c.rnd(-.3f, .3f) * h;
          c.chip(px, py, c.rnd(1.5f, wild ? 6 : 3), 5, v + c.rnd(-.12f, .08f), .8f);
        }
        x += w;
      }
    }
  };
  switch (m) {
    case kGrass:
      c.blotches(60, 25, 60, .05f);
      for (int i = 0; i < 1500; i++) {  // single blades, all leaning roughly the same way
        float x = c.rnd(0, N), y = c.rnd(0, N), a = 1.35f + c.rnd(-.45f, .45f), l = c.rnd(9, 24), v = c.rnd(.36f, .66f),
              m = c.rnd(-3, 3);
        c.line(x, y, x + std::cos(a) * l * .5f + m, y + std::sin(a) * l * .5f, 1.9f, 1.5f, v, .85f);
        c.line(x + std::cos(a) * l * .5f + m, y + std::sin(a) * l * .5f, x + std::cos(a) * l, y + std::sin(a) * l, 1.5f, .3f,
               v + .03f, .85f);
      }
      for (int i = 0; i < 24; i++) c.dot(c.rnd(0, N), c.rnd(0, N), 2.2f, .76f);
      break;
    case kDirt:
      c.blotches(70, 20, 60, .06f);
      for (int i = 0; i < 260; i++) {
        float x = c.rnd(0, N), y = c.rnd(0, N), r = 2 + 8 * std::pow(c.rnd(), 3.f), v = c.rnd(.5f, .74f);
        c.chip(x + r * .3f, y - r * .35f, r * 1.1f, 6, .33f, .8f);
        c.chip(x, y, r, 6, v);
      }
      for (int i = 0; i < 500; i++) c.dot(c.rnd(0, N), c.rnd(0, N), c.rnd(.7f, 1.5f), c.rnd() < .5f ? .36f : .66f);
      break;
    case kRock:
      for (int i = 0; i < 90; i++) c.chip(c.rnd(0, N), c.rnd(0, N), c.rnd(25, 75), 5, .5f + c.rnd(-.09f, .09f));
      for (int i = 0; i < 16; i++) c.crack(c.rnd(0, N), c.rnd(0, N), c.rnd(0, 6.28f), 7, 1.9f, .27f);
      for (int i = 0; i < 90; i++) c.chip(c.rnd(0, N), c.rnd(0, N), c.rnd(2, 6), 5, c.rnd(.38f, .64f));
      break;
    case kLeaf:
      c.rect(N / 2, N / 2, N, N, 0, .36f);
      for (int i = 0; i < 900; i++) {
        float x = c.rnd(0, N), y = c.rnd(0, N), a = c.rnd(0, 6.28f), l = c.rnd(12, 20),
              v = .36f + .30f * i / 900 + c.rnd(-.06f, .06f), dx = std::cos(a), dy = std::sin(a);
        c.line(x - dx, y - 2, x + dx * l * .5f, y + dy * l * .5f - 2, 2, 6.4f, v - .14f, .7f);
        c.line(x, y, x + dx * l * .5f, y + dy * l * .5f, 1.5f, 5.5f, v);
        c.line(x + dx * l * .5f, y + dy * l * .5f, x + dx * l, y + dy * l, 5.5f, .5f, v);
        c.line(x, y, x + dx * l * .9f, y + dy * l * .9f, .8f, .4f, v + .1f);
      }
      break;
    case kMasonry:
      rows(7, 4, 2.6f, 6, .33f, .07f, true);
      break;
    case kPlanks:
      for (int r = 0; r < 6; r++) {
        float h = N / 6, y = r * h, v = .52f + c.rnd(-.07f, .07f), j = c.rnd(0, N);
        c.rect(N / 2, y + h / 2, N, h / 2, 0, v);
        for (int g = 0; g < 7; g++) {  // grain: long gentle waves
          float gy = y + h * (g + .5f + c.rnd(-.3f, .3f)) / 7, ph = c.rnd(0, 6.28f), am = c.rnd(.8f, 2.6f),
                t = v + (g & 1 ? -.09f : -.05f);
          auto Y = [&](int i) { return gy + am * std::sin(ph + i * 6.2832f / 16 * (1 + g % 2)); };
          for (int i = 0; i < 16; i++) c.line(i * 32.f, Y(i), i * 32.f + 32, Y(i + 1), 1, 1, t);
        }
        float kx = c.rnd(0, N), ky = y + h * .5f;
        c.dot(kx, ky, 8, v - .06f), c.ring(kx, ky, 7, .9f, v - .15f), c.dot(kx, ky, 3.4f, v - .2f);
        c.rect(j, y + h / 2, 1.6f, h / 2, 0, .26f);
        for (float s : {-9.f, 9.f}) c.dot(j + s, y + h * .25f, 2, .28f), c.dot(j + s, y + h * .75f, 2, .28f);
        c.rect(N / 2, y + 1, N, 2, 0, .24f);
        c.rect(N / 2, y + 4.5f, N, 1.2f, 0, v + .1f);
      }
      break;
    case kTiles:
      c.rect(N / 2, N / 2, N, N, 0, .3f);
      for (int r = 7; r >= -1; r--)  // rows overlap downwards
        for (int i = 0; i < 8; i++) {
          float x = (i + .5f + (r & 1) * .5f) * 64, y = r * 64.f, v = .55f + (float)hash01((r + 8) % 8, i, 3) * .16f - .08f;
          if (r == -1) continue;
          c.rect(x, y + 26, 31, 40, 20, v - .22f);
          c.rect(x, y + 30, 29.5f, 40, 20, v);
          c.rect(x - 14, y + 34, 5, 24, 5, v + .06f, .8f);
        }
      for (int i = 0; i < 8; i++) c.rect((i + .5f) * 64 + 0, 511, 27, 1.5f, 0, .5f, .5f);
      break;
    case kBrick:
      rows(16, 8, 1.9f, 2.5f, .74f, .10f, false);
      break;
    case kConcrete:
      c.blotches(60, 20, 70, .035f);
      for (int i = 0; i < 260; i++) c.dot(c.rnd(0, N), c.rnd(0, N), c.rnd(.8f, 2.2f), c.rnd(.36f, .46f));
      for (int i = 0; i < 4; i++) c.crack(c.rnd(0, N), c.rnd(0, N), c.rnd(0, 6.28f), 8, 1.2f, .33f);
      for (int i = 0; i < 2; i++) {  // seams left by the formwork, and tie holes
        c.rect(i * 256.f, N / 2, 1.3f, N, 0, .36f), c.rect(i * 256.f + 3, N / 2, 1.2f, N, 0, .58f);
        c.rect(N / 2, i * 256.f, N, 1.3f, 0, .36f);
        for (int j = 0; j < 2; j++)
          for (float s : {-1.f, 1.f})
            c.dot(i * 256 + 128 + s * 70, j * 256 + 128.f, 5, .34f), c.ring(i * 256 + 128 + s * 70, j * 256 + 128.f, 6, .8f, .6f);
      }
      break;
    case kMetal:
      c.blotches(25, 20, 60, .03f);
      for (int i = 0; i < 50; i++) {
        float x = c.rnd(0, N), y = c.rnd(0, N), l = c.rnd(10, 45), a = c.rnd(-.5f, .5f);
        c.line(x, y, x + std::cos(a) * l, y + std::sin(a) * l, .9f, .3f, c.rnd() < .6f ? .62f : .4f, .8f);
      }
      for (int i = 0; i < 2; i++) {
        c.rect(i * 256.f, N / 2, 2, N, 0, .27f), c.rect(i * 256.f + 4, N / 2, 1.5f, N, 0, .64f);
        c.rect(N / 2, i * 256.f, N, 2, 0, .27f), c.rect(N / 2, i * 256.f + 4, N, 1.5f, 0, .64f);
        for (int j = 0; j < 8; j++)
          for (float s : {-14.f, 14.f}) {
            float t = j * 64.f + 32;
            c.dot(i * 256 + s + 1, t - 1, 4, .3f), c.dot(i * 256 + s, t, 3.2f, .66f);
            c.dot(t + 1, i * 256 + s - 1, 4, .3f), c.dot(t, i * 256 + s, 3.2f, .66f);
          }
      }
      for (int i = 0; i < 18; i++) {  // rust runs
        float x = c.rnd(0, N), y = c.rnd(0, N);
        c.line(x, y, x, y - c.rnd(20, 60), 2.4f, .5f, .38f, .5f);
      }
      break;
    case kCobble:
      c.rect(N / 2, N / 2, N, N, 0, .3f);
      for (int j = 0; j < 12; j++)
        for (int i = 0; i < 12; i++) {
          float s = N / 12, x = (i + .5f + (j & 1) * .5f) * s + c.rnd(-2, 2), y = (j + .5f) * s + c.rnd(-2, 2),
                v = .55f + c.rnd(-.1f, .1f), a = s / 2 - c.rnd(2, 4), b = s / 2 - c.rnd(2, 4);
          c.rect(x, y, a, b, 9, v - .1f);
          c.rect(x - 1.5f, y + 1.5f, a - 3, b - 3, 8, v + .04f);
          c.rect(x - 4, y + 5, a - 10, b - 12, 5, v + .1f, .7f);
        }
      break;
    default:  // water
      for (int i = 0; i < 90; i++) {
        float x = c.rnd(0, N), y = c.rnd(0, N), l = c.rnd(9, 20), v = i % 3 ? c.rnd(.6f, .8f) : .36f, w = c.rnd(1.2f, 2.6f);
        for (int s = -1; s <= 1; s += 2)
          c.line(x, y, x + s * l, y - l * .28f, w, w * .7f, v),
              c.line(x + s * l, y - l * .28f, x + s * l * 2, y - l * .2f, w * .7f, .3f, v);
      }
  }
}
inline void materialTexture(int t, std::vector<uint8_t>& rgba) {
  rgba.assign(size_t(Canvas::N) * Canvas::N * 4, 0);
  for (int k = 0; k < 4; k++) {
    Canvas c(t * 4 + k + 1);
    drawMaterial(c, t * 4 + k);
    c.normalise(rgba.data() + k);
  }
}
// The material of a scenery face, read from its colour unless the builder named one.
inline Mat materialOf(const Face& f) {
  if (f.mat >= rConcrete && f.mat < rEnd) {  // photographic maps without their photographs
    static const Mat k[] = {kConcrete, kConcrete, kConcrete, kConcrete, kBrick, kMetal, kMetal, kPlanks, kTiles, kConcrete, kRock};
    return k[f.mat - rConcrete];
  }
  if (f.mat != kPlain) return (Mat)f.mat;
  double r = f.c.r, g = f.c.g, b = f.c.b, hi = std::max({r, g, b}), lo = std::min({r, g, b}), v = hi / 255,
         s = hi > 0 ? (hi - lo) / hi : 0, h = 0;
  if (hi > lo) h = hi == r ? 60 * (g - b) / (hi - lo) : hi == g ? 120 + 60 * (b - r) / (hi - lo) : 240 + 60 * (r - g) / (hi - lo);
  bool slope = f.n.z > 0.2 && f.n.z < 0.97;
  if (s < 0.06 || (s < 0.2 && v > 0.85)) return v < 0.5 ? kMetal : kConcrete;
  if (h > 65 && h < 170 && v < 0.62) return kLeaf;
  if (h > 180 && h < 260) return slope && s < 0.35 && v < 0.5 ? kTiles : kMetal;
  if (h < 20 && s > 0.35 && s < 0.78 && v < 0.75) return slope ? kTiles : kBrick;
  if (h >= 14 && h < 48 && s >= 0.45) return kPlanks;
  if (h >= 10 && h < 65 && s < 0.45) return v > 0.8 ? kConcrete : kMasonry;
  return kMetal;
}
}  // namespace fpv
