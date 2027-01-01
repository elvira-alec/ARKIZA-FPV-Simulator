// What the faces of the scenery are made of.
#pragma once
#include <algorithm>
#include "world.h"
namespace fpv {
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
// The material of a scenery face, read from its colour unless the builder named one.
inline Mat materialOf(const Face& f) {
  if (photographed(f.mat)) {  // photographic maps without their photographs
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
// The colour of a face: no two boards or small stones are quite the same. Large walls keep theirs, as they often
// consist of several solids.
inline Color3 toned(const World& w, size_t solid, const Face& f) {
  if (materialOf(f) != kPlanks && !w.isFine(solid)) return f.c;
  auto c = [&](int v, double k) { return uint8_t(clampv(v * k, 0., 255.)); };
  const uint32_t s = uint32_t(solid);
  const double v = .90 + .20 * hash01(s, 1, 57), warm = .05 * (hash01(s, 2, 57) - .5);
  return {c(f.c.r, v * (1 + warm)), c(f.c.g, v), c(f.c.b, v * (1 - warm))};
}
}  // namespace fpv
