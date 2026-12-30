// Flat-shaded scene drawing on top of rlgl only, so the desktop client and the headless
// HOST_RENDER worker share exactly the same code.
#pragma once
#include <deque>
#include "osd.h"
#include "physics.h"
namespace fpv {
struct Paint {
  const char* name;
  Color3 c;
  uint8_t alpha = 255;  // less for see-through plastic
  uint8_t finish = 0;   // 1 metallic, 2 with dark stripes
};
constexpr int kPaints = 39, kFreePaints = 23;  // the others come with a colourway, see client/missions.cpp
extern const Paint kPaint[kPaints];  // the first one stands for "as sold"
inline Color3 painted(const QuadConfig& q, int part, Color3 sold) {
  const int i = q.paint[part];
  return i > 0 && i < kPaints ? kPaint[i].c : sold;
}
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
  uint8_t armGone = 0, bladesLost[4] = {};  // damage: one bit per arm, blades per prop
  float armBend[4] = {};
  void damage(const QuadState& s) {
    for (int i = 0; i < 4; i++) {
      if (s.arm[i] <= 0) armGone |= 1 << i;
      bladesLost[i] = (uint8_t)fpv::bladesLost(s.prop[i], p->blades);
      armBend[i] = s.arm[i] < 0.6 ? float(1 - s.arm[i]) : 0;
    }
  }
};
struct Bit {  // debris, fire, smoke, spray
  V3 p;
  Quat q;
  V3 size;
  Color3 c;
};
struct RenderOptions {
  double range = 1;  // view distance multiplier
  bool shadows = true, detail = true, textures = true;
  bool game = false;  // photographic maps with painted surfaces, on every level
};
void setRenderOptions(const RenderOptions&);
const RenderOptions& renderOptions();
void drawBits(const std::vector<Bit>&);
Camera fpvCamera(const V3& pos, Quat q, const QuadParams&, double tiltDeg = -1, double fovY = 95);  // tilt < 0: the quad's own
struct WorldStats {
  int ground, props, shadow, drawn;
};  // triangles; drawn = in the last frame
WorldStats worldStats();
struct SceneHooks {  // the enhanced renderer takes over the world when it is set and says yes
  bool (*begin)(const Camera&, int w, int h, const World&) = nullptr;
  void (*draw)() = nullptr;
  void (*end)() = nullptr;
};
extern SceneHooks gHooks;
void beginScene(const Camera&, int w, int h, const World&);
void drawWorld(const Gate*);  // marks this opening, or none
void drawCheckpoint(const Gate&, float strength, float grow = 0);
// White dots that lead to the start portals, visible through everything. From afar they stay as large as they are on the
// screen, close by they grow like any other thing. pixel: size of one pixel at a distance of one metre.
void drawBeacons(const std::vector<V3>&, double pixel);
struct Glow {  // a soft ball of coloured light
  V3 p;
  double size;
  Color3 c;
  float a = 1;
};
void drawGlows(const std::vector<Glow>&);
void drawArrows(const std::vector<V3>& line, const V3& pos, double spacing, double reach, double gate, double scale);
struct TrailPoint {
  V3 p;
  float t;  // seconds, any clock
};
// A faint ribbon along the way somebody flew, fading out towards its end.
void drawTrail(const std::deque<TrailPoint>&, float now, float life, double width, Color3);
bool toScreen(const Camera&, const V3&, int w, int h, float& x, float& y);  // false when behind the camera
void drawGroundShadow(const V3& pos, double radius);
void drawQuadModel(const DrawQuad&);
void endScene();
// One quad in a part of the window, over what is drawn there. Call beginOverlay again afterwards.
void drawQuadPreview(const DrawQuad&, const Camera&, const World&, int x, int y, int w, int h, int windowH, Color3 back,
                     bool keep = false);  // keep: in front of what is there
void beginOverlay(int w, int h);
void drawRect(float x, float y, float w, float h, Color3 c, float alpha = 1);
void drawText(float x, float y, float size, const std::string&, Color3 c, bool outline = true);  // size is glyph height
float textWidth(const std::string&, float size);
void drawOsd(const OsdData&, int w, int h);
// Draws a finished picture as an analogue receiver shows it. snow and look: see VideoLink.
void drawVideo(unsigned tex, int w, int h, float snow, float look, double time);
void endOverlay();
}  // namespace fpv
