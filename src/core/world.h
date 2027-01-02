// The world: a height-map terrain plus scenery made of convex low-poly solids. Rendering and
// collision use the same shapes, so a quad hits exactly what the pilot sees.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <array>
#include <vector>
#include "math3.h"
namespace fpv {
struct Color3 {
  uint8_t r = 150, g = 150, b = 150;
};
struct Terrain {
  int n = 0;  // samples per side; 0 = flat ground at z = 0
  double cell = 4, half = 0;
  std::vector<float> h;
  std::vector<Color3> col;  // two triangles per cell
  float at(int i, int j) const { return h[size_t(j) * n + i]; }
  double height(double x, double y, V3* normal = nullptr) const;
};
struct Face {
  V3 n;
  double d;
  uint32_t v0;
  uint16_t nv;
  Color3 c;
  uint8_t mat = 255;  // surface pattern, see render/textures.h; 255 = chosen from the colour
};
// Surfaces with photographs and baked light (Face::mat from here on), see render/real.h.
enum Real : uint8_t { rConcrete = 32, rFloor, rPlaster, rOffice, rBrick, rRust, rSheet, rWood, rTiles, rRoof, rRubble, rEnd };
constexpr bool photographed(uint8_t mat) { return mat >= rConcrete && mat < rEnd; }  // 255 is none of them
struct Solid {
  V3 lo, hi;
  uint32_t f0;
  uint16_t nf;
  bool hard;  // false: grass and flowers, drawn but not hit
};
struct Gate {
  V3 c;
  double yaw = 0, w = 2, h = 2;
  bool lap = false;
  double pitch = 0;  // direction of travel: up +, straight down -pi/2
  // Edge of the opening that the gate stands in: metres along side() and up(), around c + dir() * deep. Empty where
  // nothing bounds the gate, then it is the rectangle.
  std::vector<std::array<float, 2>> rim;
  double deep = 0;
  V3 dir() const { return {std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)}; }
  V3 side() const { return {-std::sin(yaw), std::cos(yaw), 0}; }
  V3 up() const { return cross(dir(), side()); }
};
// Checkpoints in flying order. The first one is the start portal, and no other part of the track leads through it.
struct Track {
  std::string id, name;
  std::vector<Gate> gates;
  bool pad = false;  // has its own platform in front of the start portal, out of the way of every lap
  V3 start;          // the middle of its top
  double startYaw = 0;
};
struct Path {
  std::vector<V3> p;  // left and right edge points, alternating
  Color3 col;
};  // dirt track laid on the terrain
struct Plant {     // trees and bushes, so that a better renderer can grow its own version in the same place
  char kind;       // o oak, b birch, p pine, m palm, u bush, g grass tuft
  V3 pos, lo, hi;  // foot, and the box around the whole plant
  Color3 leaf;
  uint32_t s0, s1, seed;  // its solids
};
struct Theme {
  Color3 skyTop{70, 130, 200}, skyLow{190, 215, 230}, fog{190, 210, 222}, water{50, 120, 150}, peak{120, 140, 165};
  V3 sun{0.5, 0.35, 0.6};
  double fogDist = 700, peaks = 1;
  double skySun = 0;  // photographic maps: where the sun stands in the picture of the sky, degrees
  V3 sunLight{3.23, 2.87, 2.05};
  bool night = false;  // the moon is its sun; signs and windows give their own light
};
// Photographic maps: scanned objects, painted walls and wild plants. The map files list them, tools/things.py makes them.
enum Thing : uint8_t { tCar, tDrum, tDrumBlue, tTyre, tDesk, tChair, tShelf, tBarrier, tTrunk, kThings };
struct ThingAt {
  uint8_t kind;
  V3 pos;  // middle of its foot
  Quat q;
  double scale;
  V3 size;          // unscaled, before it was turned
  uint32_t s0 = 0;  // its first solid
};
struct Decal {
  uint8_t kind;
  V3 pos, n;  // middle, and where the wall faces
  double h;
};
// Signs, shop windows and lamps: flat pictures that shine. Their cells lie in signs.jpg of the map, in this order, see tools/neon.py.
enum Cell : uint8_t {
  gRamen, gIzakaya, gKaraoke, gPharmacy, gDrone, gCafe, gGames, gParts, gHotel, gSushi,  // upright
  gDistrict, gNoodles, gNeon, gRepair,                                                   // lying
  gScreen0, gScreen1, gShopRamen, gShopMarket, gShopGames, gShopPub,
  gWindow0, gDark0 = gWindow0 + 12, gDark3 = gWindow0 + 15, gDrinks, gCoffee, gLantern, gLamp, gStrip, gPoster, kCells
};
struct NeonSign {
  uint8_t cell;
  V3 pos, u, v;       // middle; to the right and up, half its size each
  V3 light;           // how bright the picture is, by colour
  float power = 0;    // light it throws on its surroundings, in the colours of its picture; 0: none
  uint8_t flicker = 0;
};
struct Weeds {
  V3 c;
  double r;
  int n;
};
// A solid that stands for something round: its flat sides touch this circle with their edges.
struct Round {
  V3 a, b;  // middle of both ends
  double r0, r1;
  uint32_t f0;  // first face of the solid
  uint16_t sides;
};
int roundSides(double r, double off, int most);  // as many as keep a drawn edge within off metres of the circle
struct World {
  std::string id, name;
  struct Area {
    double x0, x1, y0, y1;
  };
  std::vector<Area> paved, built;  // photographic maps: asphalt, and houses with gravel around them
  std::vector<ThingAt> things;
  std::vector<Decal> decals;
  std::vector<Weeds> weeds;
  std::vector<NeonSign> glows;  // besides those that grow on the ground by themselves
  std::string light;         // folder with the pictures of a photographic map, empty on all others
  double wear = 1;           // of a photographic map: 1 = left to rot for decades, 0 = new
  bool earth = false;        // bare soil instead of asphalt gives the ground its grain on weak computers
  double lightDense = 6.5;   // spots of baked light per metre
  double groundLight = 100;  // the light picture of the ground reaches this far to each side
  double snowZ = 1e9;        // snow lies above this height
  double lush = 0;           // 0 dry grass, 1 green meadows
  bool hewn = false;         // walls of stone are laid from blocks
  bool rocky = false;        // bare rock on steep ground, gravel at the water
  double soil = 0;           // bare earth this far around the middle
  bool photoTrees = false;   // its trees are photographs too, and woods stand around it
  bool dado = true;          // its office walls are painted green up to the elbow
  float tile[13] = {3, 3, 3, 3, 2, 1.5f, 2, 1.5f, 1.6f, 3, 1.5f, 4, 2.6f};  // metres per repeat of each of its pictures
  struct Own {
    Color3 c;
    uint8_t mat;
  };
  std::vector<Own> own;  // what the faces were painted with before they got photographs, see photograph.cpp
  uint32_t uid = 0;      // changes with every load, so renderers know when to rebuild
  Terrain terrain;
  std::vector<V3> verts;
  std::vector<Face> faces;
  std::vector<Solid> solids;
  std::vector<uint32_t> fine;  // small parts in rising order, only drawn near by
  bool isFine(size_t solid) const { return std::binary_search(fine.begin(), fine.end(), uint32_t(solid)); }
  std::vector<char> buried() const;  // for every face: lies against something else or in the ground, nobody can see it
  std::vector<Round> rounds;
  std::vector<int> roundOf() const;  // for every solid, -1 = has flat sides
  std::vector<Track> tracks;
  std::vector<Path> paths;
  std::vector<Plant> plants;
  Theme theme;
  V3 spawn{0, 0, 0};
  double spawnYaw = 0, size = 100, waterZ = -1e9;
  double restitution = 0.35, friction = 0.5;
  static World load(const std::string& path);
  double ground(double x, double y) const { return terrain.height(x, y); }
  bool inWater(V3 p) const { return p.z < waterZ; }
  // Deepest contact of a sphere with the world. Returns false when clear. round: what is round counts as round, as the
  // quad feels it, otherwise by its flat sides, where the light and the chips were worked out.
  bool contact(V3 p, double r, V3& n, double& depth, bool round = false) const;
  // First thing a ray meets within far metres. dir must have length one.
  bool raycast(V3 from, V3 dir, double far_, double& dist, V3& n, Color3& c) const;
  void addSolid(const std::vector<std::vector<V3>>& polygons, const std::vector<Color3>& colors, bool hard = true,
                uint8_t mat = 255);
  void buildGrid();  // call after adding solids

 private:
  double gridHalf_ = 0, gridCell_ = 4;
  int gridN_ = 0;
  std::vector<uint32_t> cellStart_, cellItems_;
  std::vector<int> roundOf_;
  double bulge_ = 0;  // the most that a circle stands out over its flat sides
};
// Sequential gate progress: gates must be taken in order and in the marked direction. The start portal begins a new
// lap at any time.
struct LapState {
  int next = 0;
  int laps = 0;
  int64_t start = -1, last = 0, best = 0;
};
// took: ms from one place to the other, for ways longer than one tick.
void updateLap(const std::vector<Gate>&, LapState&, V3 from, V3 to, int64_t tick, int64_t took = 0);
// The curve a pilot would draw from one opening to the next, if nothing were in the way. k: wider or tighter.
std::vector<V3> swing(V3 a, V3 da, V3 b, V3 db, double k = 1);
void fitGate(const World&, Gate&);  // feels out the rim
bool inRim(const Gate&, double side, double up);
bool passes(const Gate&, V3 from, V3 to);  // through the opening in the right direction

// Scenery catalogue, see scenery.cpp.
struct PropDef {
  std::string type;
  V3 pos;
  double yaw = 0, scale = 1, w = 0, h = 0, len = 0;
  uint32_t seed = 1;
  int variant = 0;
};
constexpr double kPadHalf = 0.9;       // half the width of the platforms where the quads start
void addProp(World&, const PropDef&);  // throws on an unknown type
double hash01(uint32_t a, uint32_t b, uint32_t c);
bool closed(const World& w, const Solid& s);  // a body without holes: its faces are never seen from behind
}  // namespace fpv
