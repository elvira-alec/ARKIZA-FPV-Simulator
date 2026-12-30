// The scanned objects, plants and paintings of a photographic map as one bag of triangles with their light. No OpenGL.
#pragma once
#include "real.h"
namespace fpv {
struct ThingVtx {
  float p[3];
  int8_t n[4];
  uint16_t uv[2];
  uint8_t e[4];  // indirect light, cube root of a third; share of the sun
};
struct ThingMesh {
  std::vector<ThingVtx> v;
  int solid = 0;  // so many of them throw shadows, the rest are plants and paint
  int cards = 0;  // from here on only pictures of plants and trees
};
struct Spot {  // where a plant stands, for a renderer that has real ones
  V3 p;
  char kind = 0;     // '0' to '7': plants, 'r' stone, 't' branch, otherwise a tree
  uint8_t tree = 0;  // 1 a tree of the map (its light only), 2 one on the hills around
  float size = 1;    // height in metres
  uint32_t seed = 0;
  uint8_t e[4] = {};
};
struct LightPictures {
  Picture walls, wallsWay, ground, groundWay;
};
uint32_t thingsKey(const World&);  // tells whether the light worked out for the objects still fits
// detail: 0 full, 1 for weak computers. Empty when the files are missing.
ThingMesh thingMesh(const World&, const RealLayout&, const LightPictures&, int detail, std::vector<Spot>* spots = nullptr);  // spots: also tells where the plants stand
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
  return o;
}
}  // namespace fpv
