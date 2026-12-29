// Minimal vector maths. World frame: x east, y north, z up. Body frame: x forward, y left, z up.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace fpv {
constexpr double kPi = 3.14159265358979323846, kG = 9.80665, kRho = 1.225;
template <class T>
T clampv(T v, T a, T b) {
  return v < a ? a : (v > b ? b : v);
}
struct V3 {
  double x = 0, y = 0, z = 0;
  double& operator[](int i) { return i == 0 ? x : i == 1 ? y : z; }
  double operator[](int i) const { return i == 0 ? x : i == 1 ? y : z; }
  V3 operator+(V3 o) const { return {x + o.x, y + o.y, z + o.z}; }
  V3 operator-(V3 o) const { return {x - o.x, y - o.y, z - o.z}; }
  V3 operator*(double s) const { return {x * s, y * s, z * s}; }
  V3 operator-() const { return {-x, -y, -z}; }
  V3& operator+=(V3 o) {
    x += o.x;
    y += o.y;
    z += o.z;
    return *this;
  }
};
inline double dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 norm(V3 a) {
  double l = len(a);
  return l > 1e-12 ? a * (1 / l) : V3{};
}
struct Quat {
  double w = 1, x = 0, y = 0, z = 0;
  Quat operator*(Quat b) const {
    return {w * b.w - x * b.x - y * b.y - z * b.z, w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
            w * b.z + x * b.y - y * b.x + z * b.w};
  }
  Quat conj() const { return {w, -x, -y, -z}; }
  V3 rot(V3 v) const {
    V3 u{x, y, z}, t = cross(u, v) * 2;
    return v + t * w + cross(u, t);
  }
  V3 inv(V3 v) const { return conj().rot(v); }
  Quat normalized() const {
    double n = std::sqrt(w * w + x * x + y * y + z * z);
    return n > 0 ? Quat{w / n, x / n, y / n, z / n} : Quat{};
  }
  static Quat axis(V3 a, double ang) {
    a = norm(a);
    double s = std::sin(ang / 2);
    return {std::cos(ang / 2), a.x * s, a.y * s, a.z * s};
  }
  static Quat rotvec(V3 r) {
    double a = len(r);
    if (a < 1e-9) return Quat{1, r.x / 2, r.y / 2, r.z / 2}.normalized();
    return axis(r, a);
  }
};
struct M3 {
  double m[3][3] = {};
  V3 operator*(V3 v) const {
    V3 r;
    for (int i = 0; i < 3; i++) r[i] = m[i][0] * v.x + m[i][1] * v.y + m[i][2] * v.z;
    return r;
  }
  M3 inverse() const {
    auto& a = m;
    M3 r;
    double d = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
               a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
    for (int i = 0; i < 3; i++)
      for (int j = 0; j < 3; j++) {
        int a1 = (j + 1) % 3, a2 = (j + 2) % 3, b1 = (i + 1) % 3, b2 = (i + 2) % 3;
        r.m[i][j] = (a[a1][b1] * a[a2][b2] - a[a1][b2] * a[a2][b1]) / d;
      }
    return r;
  }
};
// Roll/pitch/yaw in degrees for display: roll right +, pitch nose-up +, yaw heading clockwise from north.
inline void toEuler(Quat q, double& roll, double& pitch, double& yaw) {
  V3 f = q.rot({1, 0, 0}), l = q.rot({0, 1, 0}), u = q.rot({0, 0, 1});
  pitch = std::asin(clampv(f.z, -1.0, 1.0)) * 180 / kPi;
  roll = std::atan2(l.z, u.z) * 180 / kPi;
  yaw = std::atan2(f.x, f.y) * 180 / kPi;
  if (yaw < 0) yaw += 360;
}
// Noise that depends only on (seed, tick, channel). Client and server get identical values
// for the same tick, so noise never causes prediction error and needs no replicated RNG state.
inline uint64_t hash64(uint64_t x) {
  x ^= x >> 30;
  x *= 0xbf58476d1ce4e5b9ull;
  x ^= x >> 27;
  x *= 0x94d049bb133111ebull;
  return x ^ (x >> 31);
}
inline double tickNoise(uint32_t seed, uint64_t tick, uint32_t ch) {  // ~unit variance
  uint64_t h = hash64(tick * 0x9e3779b97f4a7c15ull + ((uint64_t)seed << 32 | ch));
  double s = 0;
  for (int i = 0; i < 4; i++) s += double((h >> (16 * i)) & 0xffff) / 65535.0 - 0.5;
  return s * 1.7320508;
}
}  // namespace fpv
