// Enhanced renderer for the desktop client (OpenGL 3.3). The classic renderer in scene.cpp stays the
// lowest preset and is what the server uses.
#pragma once
#include "scene.h"
namespace fpv {
struct HdOptions {
  int shadows = 2;                                  // 0 off, 1 simple, 2 soft, 3 soft with real penumbra
  int shadowSize = 2048;                            // pixels per side
  int reflections = 1;                              // 0 sky only, 1 half size, 2 full size
  int ao = 1, gi = 1, rays = 1;                     // ambient occlusion 0-3, global illumination 0-2, volumetric light 0-3
  int displacement = 1;                             // 0 off, 1 or 2 steps of relief
  int texSize = 512;                                // pixels per material
  int trees = 1, grass = 2, water = 1, clouds = 1;  // fractal trees 0-2, grass 0-4, water 0-2, clouds 0-2
  bool textures = true, splat = true, masks = true, sss = true, wear = true, wind = true, fxaa = true;
  int bloom = 50, exposure = 100, sharpen = 0, blur = 0, lens = 0;  // percent
  int particles = 1;                                                // 0 off to 3 many
  double range = 1;
};
HdOptions hdPreset(int level);  // 1 medium, 2 high, 3 ultra
const char* hdStart();          // null when ready, otherwise why this computer cannot run it
void hdSet(const HdOptions&, bool on);
bool hdOn();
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
