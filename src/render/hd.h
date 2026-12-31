// Enhanced renderer for the desktop client (OpenGL 3.3). The classic renderer in scene.cpp stays the
// lowest preset and is what the server uses.
#pragma once
#include "scene.h"
namespace fpv {
struct HdOptions {
  int shadows = 2;               // 0 off, 1 simple, 2 soft, 3 soft with real penumbra, 4 also where small things touch
  int shadowSize = 2048;         // pixels per side
  int reflections = 1;           // 0 sky only, 1 half size, 2 full size
  int ao = 1, gi = 1, rays = 1;  // ambient occlusion 0-4, global illumination 0-3, volumetric light 0-4
  int displacement = 1;          // 0 off, 1 to 3 steps of relief, 4 relief that throws shadows on itself
  int texSize = 512;             // pixels per material
  int trees = 1, grass = 2, water = 1, clouds = 1;  // fractal trees 0-3, grass 0-6, water 0-2, clouds 0-3
  bool textures = true, splat = true, masks = true, sss = true, wear = true, wind = true, fxaa = true;
  bool photo = false;                                               // colours, weathering and film response as in a photograph
  int bloom = 50, exposure = 100, sharpen = 0, blur = 0, lens = 0;  // percent
  int particles = 1;                                                // 0 off to 4 very many
  int fine = 0;  // 0 off, 1 fine grass and distant rock, 2 also crisp sun shadows and steady edges, 3 also close-up grain
  int frozen = 0;        // millions of pixels into which walls and ground are painted once while loading; 0: painted anew in every picture
  int frozenPasses = 8;  // how often each of them, for soft shadows without grain
  bool rayShadows = false, rayLight = false;  // traced through the triangles of the world: sun shadows; nearby light and occlusion
  int rayMirrors = 0;                         // 0 off, 1 half size, 2 full size
  int mist = 0;                               // percent, on the ground and in halls
  int rain = 0;                               // percent of it that still stands on the ground, needs ray traced mirrors
  bool cloudShadows = false;                  // drifting over the land
  double range = 1;
  bool traced() const { return rayShadows || rayLight || rayMirrors > 0; }
};
inline HdOptions hdPreset(int l) {  // 0 nothing, 1 medium, 2 high, 3 ultra, 5 extreme, 6 extreme+, 7 extreme frozen (4 stands for the pilot's own choice)
  HdOptions o;
  if (l <= 0) {
    o.shadows = o.reflections = o.ao = o.gi = o.rays = o.displacement = o.trees = o.grass = o.water = o.clouds = o.bloom =
        o.particles = 0;
    o.shadowSize = 1024, o.texSize = 256, o.textures = o.splat = o.masks = o.sss = o.wear = o.wind = o.fxaa = false;
  }
  if (l == 1) o.grass = 1, o.rays = 0, o.bloom = 40;
  if (l == 2) o.reflections = 2, o.ao = 2, o.rays = 1, o.texSize = 1024, o.grass = 3, o.water = 2, o.clouds = 2, o.particles = 2,
    o.fine = 1;
  if (l >= 3)
    o.shadows = 3, o.shadowSize = 4096, o.reflections = 2, o.ao = 3, o.gi = 2, o.rays = 2, o.displacement = 2, o.texSize = 1024,
    o.trees = 2, o.grass = 4, o.water = 2, o.clouds = 2, o.particles = 3, o.fine = 2, o.sharpen = 30, o.lens = 20;
  if (l >= 5)
    o.photo = true, o.shadows = 4, o.rays = 3, o.particles = 4, o.fine = 3, o.sharpen = 40,
    o.lens = 35;  // looks real for a step more than ultra
  if (l == 6)
    o.rayShadows = o.rayLight = o.cloudShadows = true, o.rayMirrors = 2, o.mist = 25, o.rain = 50, o.displacement = 4, o.grass = 6, o.rays = 4,
    o.trees = 3, o.clouds = 3, o.blur = 45, o.lens = 45;
  if (l == 7)  // looks like extreme and costs next to nothing: nearly everything is worked out before take-off
    o.frozen = 200, o.shadowSize = 1024, o.shadows = o.ao = o.gi = o.rays = o.displacement = 0, o.reflections = 1, o.trees = 1, o.grass = 3, o.water = o.clouds = 1, o.particles = 2,
    o.fine = 1, o.bloom = 40, o.sharpen = 32, o.lens = 35;
  return o;
}
const char* hdStart();  // null when ready, otherwise why this computer cannot run it
bool hdStarting(double ms);  // the same in pieces of so long; false: finished, or not possible
void hdSet(const HdOptions&, bool on);
// Behind the menu the levels that need seconds of painting or sorting before the first picture are shown a step lighter.
int hdFree();             // MB free on the graphics card, 0 where the driver does not tell
std::string hdMemory();  // what the game holds on the graphics card and what is free there, in MB; walks over everything, only while loading
std::string hdGpu();  // name of the graphics card and its driver version
void hdSoft(bool on);
bool hdHeavy();                // the chosen level is one of them
bool hdPainted(const World&);  // and this map is ready for it
bool hdOn();
// While something long is worked out inside a picture: shows `picture` (a frame buffer of w x h) with a small bar that
// fills up. Quick work shows nothing at all. hdLoaded is true once the long picture is finished.
void hdLoading(unsigned picture, int w, int h);  // 0: over
bool hdLoaded();
void hdLoadStep(double part);  // 0 to 1: shows how far it is
bool hdPainting();      // the next picture takes some seconds, because the whole map is painted (frozen)
const char* hdTraceProblem();  // why ray tracing had to be switched off, or null
bool hdTraced();              // shadows of the drones come from ray tracing in this picture
struct HdDrone {              // a simple shape stands for a drone in shadows and mirrors
  V3 pos;
  Quat q;
  double radius, prop, height;  // middle to motor, radius of a prop, half the body
  double wash = 0;              // blade tip speed / 100 m/s
};
void hdDrones(const std::vector<HdDrone>&);
void hdLens(float& x, float& y, int w, int h);  // from a straight picture to where the lens shows it
const char* hdInfo();  // what the background light bake is doing
struct Sprite {        // soft round particle, or a leaf when turn is not 0
  V3 p;
  double size;
  Color3 c;
  double a, turn = 0;
};
void drawSprites(const std::vector<Sprite>&, const Camera&);
// Pollen, falling leaves, prop wash dust and spray around the camera. wash: blade tip speed / 100 m/s.
void drawAmbient(const World&, const Camera&, V3 quad, double radius, double wash, double dt);
}  // namespace fpv
