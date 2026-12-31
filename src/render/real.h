// Photographic surfaces with baked light. The shapes stay simple; everything finer comes from pictures: colour, relief,
// peeling paint, and the light of sun, sky and all their bounces, worked out once by tools/bake.cpp. Shared by both
// renderers and the baker, so it knows nothing of OpenGL.
#pragma once
#include <memory>
#include "world.h"
namespace fpv {
constexpr int kReals = rEnd - rConcrete;
struct RealVtx {
  float p[3], uv[2], lm[2];  // place, metres along the surface, place on the light picture
  float edge[4];             // metres to each real edge of the face, 99 where the surface goes on
  int8_t n[4], t[4];
  uint8_t c[4];  // average colour of the surface
  uint8_t m[4];  // material
};
struct Chart {  // one visible face on the light picture
  uint32_t face;
  V3 U, W;          // its axes
  double u0, w0;    // corner in metres
  int x, y, w, h;   // texels, with a rim of one around
  double du, dw;    // metres per texel
  V3 at(const World& wd, double tx, double ty) const {  // world position of a texel
    const Face& f = wd.faces[face];
    return f.n * f.d + U * (u0 + (tx - x - 1) * du) + W * (w0 + (ty - y - 1) * dw);
  }
};
struct RealLayout {
  std::vector<Chart> charts;
  int w = 2048, h = 0;
  uint32_t key = 0;  // changes with the shapes: tells whether a light picture still fits
};
RealLayout realLayout(const World&);
struct RealSkin {  // how one face wears its photograph and its light
  const World& w;
  const RealLayout& L;
  const Chart& c;
  const Face& F;
  V3 mid, out[4];                        // towards the inside, for every real edge
  double off[4] = {99, 99, 99, 99}, U0, W0, su, sw;
  RealSkin(const World&, const RealLayout&, const Chart&);
  RealVtx at(V3 p) const;
};
struct RealMesh {
  std::vector<RealVtx> v;  // triangles, sorted by material
  int first[kReals + 1] = {};
};
RealMesh realMesh(const World&, const RealLayout&);
struct Picture {
  int w = 0, h = 0;
  std::vector<uint8_t> px;  // RGB
  explicit operator bool() const { return w > 0; }
};
Picture loadPicture(const std::string& path, int shrink = 1);  // JPEG; empty when it is not there
// The land around a photographic map: fields, woods, and mountains where the theme wants them. a goes round once from 0 to 1, s runs
// from the rim of the terrain (0) to the farthest peaks (1).
V3 landAt(const World&, double a, double s);
struct LandVtx {
  V3 p, n;
  float c[3];  // linear; {1, 1, 1} is the grass of the map itself
  float wild;  // 0: the grass of the map, 1: only the colour counts
};
std::vector<LandVtx> landMesh(const World&, int detail);  // triangles; 0 fine, 1 for weak computers
std::vector<uint8_t> groundCover(const World&, int n);         // RGBA: asphalt, gravel, grass, puddles; n by n, whole terrain
// A thread that must not take time away from the pictures. Threads started by it ask for calm() and do the same.
bool calm();
void calmDown();
double softNoise(double x, double y, uint32_t seed);  // 0 to 1, smooth
extern const char* const kRealNames[kReals];
}  // namespace fpv
