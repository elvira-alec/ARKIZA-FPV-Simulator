// The scanned objects, plants and paintings of a photographic map as one bag of triangles with their light. No OpenGL.
#pragma once
#include "real.h"
namespace fpv {
struct ThingVtx {
  float p[3];
  int8_t n[4];  // the last: 127 leaves, below zero a lamp that flickers
  uint16_t uv[2];
  uint8_t e[4];  // indirect light, cube root of a third; share of the sun
};
struct ThingMesh {
  std::vector<ThingVtx> v;
  int solid = 0;  // so many of them throw shadows, the rest are plants and paint
};
struct LightPictures {
  Picture walls, wallsWay, ground, groundWay;
};
uint32_t thingsKey(const World&);  // tells whether the light worked out for the objects still fits
// detail: 0 full, 1 for weak computers. Empty when the files are missing.
ThingMesh thingMesh(const World&, const RealLayout&, const LightPictures&, int detail);
struct SignCell {
  double u0, v0, u1, v1, colour[3];  // place in the picture (0 to 1) and its mean light with the brightest channel at one
};
std::vector<SignCell> signCells(const std::string& dir);  // empty: the map has none
inline Picture thingPicture(const std::string& dir) {  // RGBA, unlike other pictures: colour, and where it is solid
  Picture c = loadPicture(dir + "/../things/things.jpg"), a = loadPicture(dir + "/../things/things_a.jpg"), o;
  if (!c || !a) return o;
  o.w = c.w, o.h = c.h, o.px.resize(size_t(c.w) * c.h * 4);
  for (int y = 0; y < c.h; y++)
    for (int x = 0; x < c.w; x++) {
      uint8_t* d = &o.px[(size_t(y) * c.w + x) * 4];
      for (int k = 0; k < 3; k++) d[k] = c.px[(size_t(y) * c.w + x) * 3 + k];
      d[3] = a.px[(size_t(y * a.h / c.h) * a.w + x * a.w / c.w) * 3];
    }
  if (const Picture s = loadPicture(dir + "/signs.jpg"); s && s.w == o.w && s.h * 2 == o.h) {  // the signs hang below
    o.px.reserve(o.px.size() + s.px.size() / 3 * 4);
    for (size_t k = 0; k + 2 < s.px.size(); k += 3) o.px.insert(o.px.end(), {s.px[k], s.px[k + 1], s.px[k + 2], 255});
    o.h += s.h;
  }
  return o;
}
}  // namespace fpv
