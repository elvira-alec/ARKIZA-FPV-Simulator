// Flat-shaded scene drawing on top of rlgl only, so the desktop client and the headless
// HOST_RENDER worker share exactly the same code.
#pragma once
#include "osd.h"
#include "physics.h"
namespace fpv {
struct Camera {
  V3 pos;
  Quat q;
  double fovY = 95;
};  // q: body-style axes, x is the view direction
struct DrawQuad {
  V3 pos;
  Quat q;
  double rotorAngle[4] = {}, rotorW[4] = {};
  const QuadParams* p = nullptr;
  bool own = false;
};
Camera fpvCamera(const V3& pos, Quat q, const QuadParams&);
struct WorldStats {
  int ground, props, shadow, drawn;
};  // triangles; drawn = in the last frame
WorldStats worldStats();
void beginScene(const Camera&, int w, int h, const World&);
void drawWorld(int nextGate);
void drawGroundShadow(const V3& pos, double radius);
void drawQuadModel(const DrawQuad&);
void endScene();
void beginOverlay(int w, int h);
void drawRect(float x, float y, float w, float h, Color3 c, float alpha = 1);
void drawText(float x, float y, float size, const std::string&, Color3 c, bool outline = true);  // size is glyph height
float textWidth(const std::string&, float size);
void drawOsd(const OsdData&, int w, int h);
void endOverlay();
}  // namespace fpv
