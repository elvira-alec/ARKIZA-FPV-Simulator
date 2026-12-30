// Turns a map with painted surfaces into a photographic one. Nothing moves: every face stays where it was and only gets one of
// the photographed surfaces instead, chosen from what it was made of and how big it is.
#include "photograph.h"
#include "material.h"
namespace fpv {
void photograph(World& w, const Skins& k) {
  std::vector<char> plant(w.solids.size(), 0);
  for (auto& p : w.plants)
    for (uint32_t i = p.s0; i < p.s1 && i < plant.size(); i++) plant[i] = 1;
  for (size_t i = 0; i < w.solids.size(); i++) {
    const Solid& s = w.solids[i];
    if (plant[i] || !s.hard) continue;  // photographs of plants stand in for them
    const V3 e = s.hi - s.lo;
    const double a = std::max({e.x, e.y, e.z}), c = std::min({e.x, e.y, e.z}), b = e.x + e.y + e.z - a - c;
    const bool rod = b < .22 || (b < .35 && a > 6 * b);
    for (uint32_t f = s.f0; f < s.f0 + s.nf; f++) {
      Face& F = w.faces[f];
      if (photographed(F.mat)) continue;
      const Mat m = materialOf(F);
      double area = 0, edge = 0;
      for (int q = 0; q < F.nv; q++) edge = std::max(edge, len(w.verts[F.v0 + (q + 1) % F.nv] - w.verts[F.v0 + q]));
      for (int q = 1; q + 1 < F.nv; q++)
        area += len(cross(w.verts[F.v0 + q] - w.verts[F.v0], w.verts[F.v0 + q + 1] - w.verts[F.v0])) / 2;
      const double r = F.c.r, g = F.c.g, u = F.c.b, hi = std::max({r, g, u}), lo = std::min({r, g, u}), sat = hi > 0 ? (hi - lo) / hi : 0;
      const bool up = F.n.z > .9;
      Real o = rConcrete;
      switch (m) {
        case kMasonry: o = up ? k.path : k.masonry; break;
        case kBrick: o = !k.corrugated && sat > .55 && !rod ? rWood : rod || a < 1 || (edge > 1.8 && area < .42 * edge) ? (k.corrugated ? rRust : rWood) : rBrick; break;
        case kPlanks: o = rWood; break;
        case kTiles:  // upright: a gable, or the edge of the boards under the tiles
          o = std::fabs(F.n.z) > .15 ? k.tiles : k.corrugated ? rRoof : area < 1.2 || edge > 14 * area / edge ? rWood : hi > 205 ? rSheet : k.masonry;
          break;
        case kRock:
        case kDirt:
        case kGrass:
        case kLeaf: o = rRubble; break;
        case kCobble: o = k.path; break;
        case kMetal: o = !rod && k.corrugated && sat > .3 && area > 2 ? rRoof : rSheet; break;
        default: o = rod || sat > .3 ? rSheet : up ? rFloor : hi > 205 ? rSheet : rConcrete;
      }
      F.mat = o;
      // Paint out in the weather is duller than on a palette.
      const double l = .3 * r + .55 * g + .15 * u;
      auto dull = [&](double v) { return uint8_t(clampv((l + (v - l) * k.colour) * k.bright, 0., 255.)); };
      F.c = {dull(r), dull(g), dull(u)};
    }
  }
}
}  // namespace fpv
