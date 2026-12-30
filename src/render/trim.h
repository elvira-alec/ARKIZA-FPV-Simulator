// Fine shapes on the buildings of a photographic map that are only drawn: frames around openings, sills, copings, ridge and eaves tiles,
// gutters, pipes, cables, quoins, and rooms behind solid panes. All of it lies on surfaces that are there anyway and stands out by a few
// centimetres at most, never into an opening. Neither collisions nor the baked light know of it. No OpenGL.
#pragma once
#include "real.h"
namespace fpv {
struct GlassVtx {
  float p[3];
  int8_t n[4], t[4];
  float uv[4];  // place on the pane in metres, size of the pane
  float seed;
  int chart;     // of RealLayout
  uint8_t e[4];  // light on the wall beside it is not known here: share of the sky it sees
};
struct TrimChunk {
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  int first = 0, n = 0;  // triangles' corners in Trim::v
};
struct Trim {
  std::vector<RealVtx> v;
  std::vector<TrimChunk> chunks;
  std::vector<GlassVtx> glass;
};
Trim buildTrim(const World&, const RealLayout&);
}  // namespace fpv
