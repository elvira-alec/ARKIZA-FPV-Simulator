// Boxes within boxes around a bag of triangles, so that a ray meets a handful of them instead of all. Built on the processor,
// walked in the shaders of hd_trace.h. No OpenGL.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
namespace fpv::bvh {
struct Tri {
  float p[3][3];
  uint32_t a[8];     // what the shader wants to know about the surface
  bool holes = false;  // a picture decides where it is solid
};
// One node is two texels of four 32-bit numbers, one per child: six 16-bit bounds and where to go on. The top bit marks a
// leaf: bits 3 to 30 the first triangle, bits 0 to 2 how many follow it.
struct Tree {
  std::vector<uint32_t> node;
  std::vector<float> tri;       // three texels per triangle: corner, two edges; the first w tells about holes
  std::vector<uint32_t> attr;   // two texels per triangle
  int root[2] = {-1, -1};       // -1: nothing in it
  float lo[3], step[3];         // of the 16-bit numbers
  int depth = 0;
};
constexpr int kDeep = 26, kLeaf = 4;
struct Builder {
  Tree& t;
  const std::vector<Tri>& in;
  const std::atomic<bool>& stop;
  struct Ref {
    float lo[3], hi[3], c[3];
    uint32_t i;
  };
  std::vector<Ref> r;
  static float area(const float* lo, const float* hi) {
    const float x = hi[0] - lo[0], y = hi[1] - lo[1], z = hi[2] - lo[2];
    return x < 0 ? 0 : x * y + y * z + z * x;
  }
  static void grow(float* lo, float* hi, const float* a, const float* b) {
    for (int k = 0; k < 3; k++) lo[k] = std::min(lo[k], a[k]), hi[k] = std::max(hi[k], b[k]);
  }
  void pack(uint32_t* o, const float* lo, const float* hi, uint32_t next) const {
    uint32_t q[6];
    for (int k = 0; k < 3; k++) {  // always a little larger, never smaller
      q[k] = (uint32_t)std::clamp(std::floor((lo[k] - t.lo[k]) / t.step[k]) - 1, 0.f, 65535.f);
      q[k + 3] = (uint32_t)std::clamp(std::ceil((hi[k] - t.lo[k]) / t.step[k]) + 1, 0.f, 65535.f);
    }
    o[0] = q[0] | q[1] << 16, o[1] = q[2] | q[3] << 16, o[2] = q[4] | q[5] << 16, o[3] = next;
  }
  uint32_t leaf(int a, int b) {
    const uint32_t first = uint32_t(t.tri.size() / 12);
    for (int i = a; i < b; i++) {
      const Tri& s = in[r[i].i];
      for (int k = 0; k < 3; k++) t.tri.push_back(s.p[0][k]);
      t.tri.push_back(s.holes);
      for (int e = 1; e < 3; e++) {
        for (int k = 0; k < 3; k++) t.tri.push_back(s.p[e][k] - s.p[0][k]);
        t.tri.push_back(0);
      }
      t.attr.insert(t.attr.end(), s.a, s.a + 8);
    }
    return 0x80000000u | first << 3 | uint32_t(b - a - 1);
  }
  // Returns the link to what holds the references a to b.
  uint32_t build(int a, int b, int depth, float* lo, float* hi) {
    float cl[3] = {1e30f, 1e30f, 1e30f}, ch[3] = {-1e30f, -1e30f, -1e30f};
    for (int k = 0; k < 3; k++) lo[k] = 1e30f, hi[k] = -1e30f;
    for (int i = a; i < b; i++) grow(lo, hi, r[i].lo, r[i].hi), grow(cl, ch, r[i].c, r[i].c);
    t.depth = std::max(t.depth, depth);
    const int n = b - a;
    if (stop || n <= 2) return leaf(a, b);
    int axis = 0;
    for (int k = 1; k < 3; k++)
      if (ch[k] - cl[k] > ch[axis] - cl[axis]) axis = k;
    int mid = -1, left = 1;
    while ((1 << left) * kLeaf < n) left++;
    if (depth + left < kDeep - 1) {  // the cheapest of many cuts, as long as the stack of the shader allows uneven ones
      constexpr int B = 16;
      float best = n <= kLeaf ? area(lo, hi) * (n - 1.f) : 1e30f;
      int cut = -1, on = 0;
      for (int k = 0; k < 3; k++) {
        if (ch[k] - cl[k] < 1e-6f) continue;
        struct Bin {
          float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
          int n = 0;
        } bin[B];
        const float s = B * .9999f / (ch[k] - cl[k]);
        for (int i = a; i < b; i++) {
          Bin& q = bin[int((r[i].c[k] - cl[k]) * s)];
          grow(q.lo, q.hi, r[i].lo, r[i].hi), q.n++;
        }
        float right[B];
        Bin sum;
        for (int i = B - 1; i > 0; i--) grow(sum.lo, sum.hi, bin[i].lo, bin[i].hi), sum.n += bin[i].n, right[i] = area(sum.lo, sum.hi) * sum.n;
        sum = {};
        for (int i = 0; i + 1 < B; i++) {
          grow(sum.lo, sum.hi, bin[i].lo, bin[i].hi), sum.n += bin[i].n;
          const float c = area(sum.lo, sum.hi) * sum.n + right[i + 1];
          if (sum.n && sum.n < n && c < best) best = c, cut = i, on = k;
        }
      }
      if (cut >= 0) {
        const float s = B * .9999f / (ch[on] - cl[on]);
        mid = int(std::partition(r.begin() + a, r.begin() + b, [&](const Ref& q) { return int((q.c[on] - cl[on]) * s) <= cut; }) - r.begin());
      } else if (n <= kLeaf)
        return leaf(a, b);
    }
    if (mid <= a || mid >= b) {
      if (n <= kLeaf) return leaf(a, b);
      mid = (a + b) / 2;
      std::nth_element(r.begin() + a, r.begin() + mid, r.begin() + b, [&](const Ref& x, const Ref& y) { return x.c[axis] < y.c[axis]; });
    }
    const size_t at = t.node.size();
    t.node.resize(at + 8);
    float l[3], h[3];
    uint32_t c = build(a, mid, depth + 1, l, h);
    pack(&t.node[at], l, h, c);
    c = build(mid, b, depth + 1, l, h);
    pack(&t.node[at + 4], l, h, c);
    return uint32_t(at / 8);
  }
  void run(int which, const std::vector<uint32_t>& of) {
    if (of.empty()) return;
    r.clear();
    for (uint32_t i : of) {
      Ref q;
      q.i = i;
      for (int k = 0; k < 3; k++) {
        const float a = in[i].p[0][k], b = in[i].p[1][k], c = in[i].p[2][k];
        q.lo[k] = std::min({a, b, c}), q.hi[k] = std::max({a, b, c}), q.c[k] = (q.lo[k] + q.hi[k]) * .5f;
      }
      r.push_back(q);
    }
    float l[3], h[3];
    const uint32_t link = build(0, (int)r.size(), 0, l, h);
    if (link >> 31) {  // too few for a node: one with an empty second half
      const size_t at = t.node.size();
      t.node.resize(at + 8);
      pack(&t.node[at], l, h, link), pack(&t.node[at + 4], l, h, link);
      t.root[which] = int(at / 8);
    } else
      t.root[which] = int(link);
  }
};
// first: what throws shadows and is near; second: the rest, only for mirrors.
inline Tree build(const std::vector<Tri>& v, const std::vector<uint32_t>& first, const std::vector<uint32_t>& second,
                  const std::atomic<bool>& stop) {
  Tree t;
  float hi[3] = {-1e30f, -1e30f, -1e30f};
  for (int k = 0; k < 3; k++) t.lo[k] = 1e30f;
  for (auto& q : v)
    for (auto& p : q.p) Builder::grow(t.lo, hi, p, p);
  if (v.empty()) t.lo[0] = t.lo[1] = t.lo[2] = 0, hi[0] = hi[1] = hi[2] = 1;
  for (int k = 0; k < 3; k++) t.step[k] = std::max((hi[k] - t.lo[k]) / 65530.f, 1e-6f);
  Builder b{t, v, stop, {}};
  b.run(0, first), b.run(1, second);
  return t;
}
// The same walk as in the shader, for the test. Returns the distance, or most. visits counts the nodes.
inline float cast(const Tree& t, int root, const float* o, const float* d, float most, int* visits = nullptr) {
  if (root == -1) return most;
  float qo[3], id[3];
  for (int k = 0; k < 3; k++) {
    const float e = std::fabs(d[k]) < 1e-6f ? 1e-6f : d[k];
    qo[k] = (o[k] - t.lo[k]) / t.step[k], id[k] = t.step[k] / e;
  }
  uint32_t stack[kDeep + 2], cur = uint32_t(root);
  int sp = 0;
  for (;;) {
    if (cur >> 31) {
      const uint32_t first = (cur & 0x7fffffffu) >> 3, n = (cur & 7u) + 1;
      for (uint32_t i = first; i < first + n; i++) {
        const float *v = &t.tri[i * 12], *a = v + 4, *b = v + 8;
        const float p[3] = {d[1] * b[2] - d[2] * b[1], d[2] * b[0] - d[0] * b[2], d[0] * b[1] - d[1] * b[0]};
        const float det = a[0] * p[0] + a[1] * p[1] + a[2] * p[2];
        if (det == 0) continue;
        const float s[3] = {o[0] - v[0], o[1] - v[1], o[2] - v[2]}, u = (s[0] * p[0] + s[1] * p[1] + s[2] * p[2]) / det;
        const float q[3] = {s[1] * a[2] - s[2] * a[1], s[2] * a[0] - s[0] * a[2], s[0] * a[1] - s[1] * a[0]};
        const float w = (d[0] * q[0] + d[1] * q[1] + d[2] * q[2]) / det, at = (b[0] * q[0] + b[1] * q[1] + b[2] * q[2]) / det;
        if (u >= 0 && w >= 0 && u + w <= 1 && at > 0 && at < most) most = at;
      }
    } else {
      if (visits) ++*visits;
      float in[2];
      bool hit[2];
      for (int c = 0; c < 2; c++) {
        const uint32_t* n = &t.node[size_t(cur) * 8 + c * 4];
        const float b[6] = {float(n[0] & 65535), float(n[0] >> 16), float(n[1] & 65535), float(n[1] >> 16), float(n[2] & 65535), float(n[2] >> 16)};
        float near_ = 0, far_ = most;
        for (int k = 0; k < 3; k++) {
          const float x = (b[k] - qo[k]) * id[k], y = (b[k + 3] - qo[k]) * id[k];
          near_ = std::max(near_, std::min(x, y)), far_ = std::min(far_, std::max(x, y));
        }
        hit[c] = near_ <= far_, in[c] = near_;
      }
      const uint32_t l = t.node[size_t(cur) * 8 + 3], r = t.node[size_t(cur) * 8 + 7];
      if (hit[0] && hit[1]) {
        const bool swap = in[1] < in[0];
        stack[sp++] = swap ? l : r, cur = swap ? r : l;
        continue;
      }
      if (hit[0] || hit[1]) {
        cur = hit[0] ? l : r;
        continue;
      }
    }
    if (!sp) return most;
    cur = stack[--sp];
  }
}
}  // namespace fpv::bvh
