// Compresses pictures for the graphics card while the game runs: BC7, one line of colours per block of 4 by 4 pixels (mode 6), a quarter
// of the memory. Nothing here knows OpenGL, so it can run in the background.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>
namespace fpv {
inline void bc7Block(const uint8_t* px, size_t stride, uint8_t* out) {  // px: RGBA
  float v[16][4], m[4] = {};
  for (int i = 0; i < 16; i++) {
    const uint8_t* p = px + size_t(i / 4) * stride + size_t(i % 4) * 4;
    for (int k = 0; k < 4; k++) v[i][k] = p[k], m[k] += p[k] / 16.f;
  }
  float c[4][4] = {}, d[4] = {1, 1, 1, .1f};  // the direction in which the block varies most
  for (auto& q : v)
    for (int a = 0; a < 4; a++)
      for (int b = 0; b < 4; b++) c[a][b] += (q[a] - m[a]) * (q[b] - m[b]);
  for (int n = 0; n < 5; n++) {
    float e[4] = {}, l = 1e-9f;
    for (int a = 0; a < 4; a++) {
      for (int b = 0; b < 4; b++) e[a] += c[a][b] * d[b];
      l = std::max(l, std::fabs(e[a]));
    }
    if (l < 1e-6f) break;
    for (int a = 0; a < 4; a++) d[a] = e[a] / l;
  }
  float l2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2] + d[3] * d[3], lo = 1e9f, hi = -1e9f;
  for (auto& q : v) {
    float t = 0;
    for (int k = 0; k < 4; k++) t += (q[k] - m[k]) * d[k];
    lo = std::min(lo, t), hi = std::max(hi, t);
  }
  const float in = (hi - lo) * .016f;  // the ends are seldom met exactly
  lo = (lo + in) / l2, hi = (hi - in) / l2;
  int q[2][4], pb[2];
  float r[2][4];
  for (int e = 0; e < 2; e++) {
    float best = 1e9f;
    for (int p = 0; p < 2; p++) {
      float err = 0;
      int t[4];
      for (int k = 0; k < 4; k++) {
        const float w = std::min(255.f, std::max(0.f, m[k] + d[k] * (e ? hi : lo)));
        t[k] = std::min(127, std::max(0, int((w - p) / 2 + .5f)));
        const float x = t[k] * 2 + p - w;
        err += x * x;
      }
      if (err >= best) continue;
      best = err, pb[e] = p;
      for (int k = 0; k < 4; k++) q[e][k] = t[k], r[e][k] = float(t[k] * 2 + p);
    }
  }
  float dd = 0, dir[4];
  for (int k = 0; k < 4; k++) dir[k] = r[1][k] - r[0][k], dd += dir[k] * dir[k];
  int idx[16];
  for (int i = 0; i < 16; i++) {
    float t = 0;
    for (int k = 0; k < 4; k++) t += (v[i][k] - r[0][k]) * dir[k];
    idx[i] = dd > 0 ? std::min(15, std::max(0, int(t / dd * 15 + .5f))) : 0;
  }
  if (idx[0] > 7) {  // the first one has no room for its highest bit
    for (int k = 0; k < 4; k++) std::swap(q[0][k], q[1][k]);
    std::swap(pb[0], pb[1]);
    for (int& i : idx) i = 15 - i;
  }
  uint64_t w[2] = {};
  int at = 0;
  auto put = [&](uint64_t x, int n) {
    w[at >> 6] |= x << (at & 63);
    if ((at & 63) + n > 64) w[1] |= x >> (64 - (at & 63));
    at += n;
  };
  put(64, 7);
  for (int k = 0; k < 4; k++) put(uint64_t(q[0][k]), 7), put(uint64_t(q[1][k]), 7);
  put(uint64_t(pb[0]), 1), put(uint64_t(pb[1]), 1);
  for (int i = 0; i < 16; i++) put(uint64_t(idx[i]), i ? 4 : 3);
  for (int i = 0; i < 16; i++) out[i] = uint8_t(w[i >> 3] >> (i % 8 * 8));
}
inline std::vector<uint8_t> bc7(const uint8_t* px, int w, int h) {
  const int W = std::max(1, (w + 3) / 4), H = std::max(1, (h + 3) / 4);
  std::vector<uint8_t> o(size_t(W) * H * 16);
  uint8_t edge[64];
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      const uint8_t* s = px + (size_t(y) * 4 * w + size_t(x) * 4) * 4;
      size_t stride = size_t(w) * 4;
      if (w < 4 || h < 4) {
        for (int i = 0; i < 16; i++) memcpy(edge + i * 4, px + (size_t(std::min(i / 4, h - 1)) * w + std::min(i % 4, w - 1)) * 4, 4);
        s = edge, stride = 16;
      }
      bc7Block(s, stride, &o[(size_t(y) * W + x) * 16]);
    }
  return o;
}
// Half the size. light: the first three are brightness as the eye sees it, which must be added up as light.
inline std::vector<uint8_t> halved(const std::vector<uint8_t>& p, int w, int h, bool light) {
  const int W = std::max(1, w / 2), H = std::max(1, h / 2), dx = w > 1 ? 4 : 0, dy = h > 1 ? w * 4 : 0;
  std::vector<uint8_t> o(size_t(W) * H * 4);
  static const std::vector<uint8_t> root = [] {
    std::vector<uint8_t> r(65536);
    for (int i = 0; i < 65536; i++) r[size_t(i)] = uint8_t(std::min(255., std::sqrt(double(i)) + .5));
    return r;
  }();
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) {
      const uint8_t* s = &p[(size_t(y) * (h > 1 ? 2 : 1) * w + size_t(x) * (w > 1 ? 2 : 1)) * 4];
      uint8_t* d = &o[(size_t(y) * W + x) * 4];
      for (int k = 0; k < 4; k++) {
        const int a = s[k], b = s[k + dx], c = s[k + dy], e = s[k + dx + dy];
        d[k] = light && k < 3 ? root[size_t((a * a + b * b + c * c + e * e) / 4)] : uint8_t((a + b + c + e + 2) / 4);
      }
    }
  return o;
}
}  // namespace fpv
