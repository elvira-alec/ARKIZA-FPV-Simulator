// What time does to buildings, as shapes and not as pictures of it: broken edges, plaster that has come off in thick sheets with the
// bricks behind it, stones that stand out of the wall, dirt and rubble where walls meet the ground. Only drawn: chips lie inside the
// walls and everything else stands out by a few centimetres, so neither collisions nor the baked light know of it. No OpenGL.
#pragma once
#include "trim.h"
namespace fpv {
struct ReliefCell {  // a neighbourhood: near by the detailed triangles are drawn, far away the plain ones
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  int first = 0, n = 0, plain = 0, plainN = 0;
};
struct Relief {
  std::vector<RealVtx> v;
  std::vector<ReliefCell> cells;
  std::vector<GlassVtx> glass;  // panes, when asked for
};
// detail: 0 everything, 1 for weak computers: only what changes an outline or a large surface.
Relief buildRelief(const World&, const RealLayout&, int detail, bool trim = false);  // trim: with the fine shapes of trim.h
}  // namespace fpv
