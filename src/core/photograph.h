// Photographic versions of maps that were built with painted surfaces, see photograph.cpp.
#pragma once
#include "world.h"
namespace fpv {
struct Skins {
  Real masonry = rConcrete, tiles = rRoof, path = rFloor;
  bool corrugated = true;  // large painted sheets of metal
  double colour = .78, bright = .92;
};
void photograph(World&, const Skins&);
// The same map with painted surfaces, for the game look: every wall, tree and platform where it was. Only for drawing.
World gameLook(const World&);
}  // namespace fpv
