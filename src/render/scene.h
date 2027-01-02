// Flat-shaded scene drawing on top of rlgl only, so the desktop client and the headless
// HOST_RENDER worker share exactly the same code.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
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
  float ghost = 0;  // above 0: a pale shape to look through, this dense
  float line = 0;   // above 0: an edge of this colour around the whole shape, this dense; tiny ones are drawn larger then
  Color3 lineColor;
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
bool gameLooked(const World&);  // painted surfaces here? A map at night lives from its light and keeps the photographs
void drawBits(const std::vector<Bit>&);
Camera fpvCamera(const V3& pos, Quat q, const QuadParams&, double tiltDeg = -1, double fovY = 95);  // tilt < 0: the quad's own
struct WorldStats {
  int ground, props, shadow, drawn;
};  // triangles; drawn = in the last frame
WorldStats worldStats();
// A map made ready while another one is on the screen. All the thinking happens on a thread of its own, what must be handed
// to the graphics card is noted down and done a little in every picture, and the new map appears when all of it is there.
struct ScenePrep {
  std::function<void(ScenePrep&, const World&)> work;  // for the thread
  std::vector<std::function<void()>> gl;               // for the pictures
  std::vector<std::function<void()>> last;             // takes the place of the old map
  std::function<void()> undo;
  size_t at = 0;
  std::atomic<bool> stop{false};
};
std::shared_ptr<ScenePrep> newScene();       // notes the graphics settings of this moment
// Goes on for so long. True: all of it is there, and with take beginScene shows the world without a wait from now on.
bool uploadScene(ScenePrep&, double ms, bool take = true);
void dropScene(ScenePrep&);                  // not wanted any more
bool sceneHas(const World&);                 // beginScene would show it without a wait
// Hands work on, or does it at once when nobody prepares anything.
struct Upload {
  ScenePrep* p = nullptr;
  template <class F>
  void operator()(F&& f) const {
    if (p)
      p->gl.emplace_back(std::forward<F>(f));
    else
      f();
  }
  template <class F>
  void take(F&& f) const {  // the step to the new map, once everything is there
    if (p)
      p->last.emplace_back(std::forward<F>(f));
    else
      f();
  }
  bool stopped() const { return p && p->stop; }
};
void keepPainted(World&& own, uint32_t of);  // the game look of the map with that uid, worked out already
struct SceneHooks {  // the enhanced renderer takes over the world when it is set and says yes
  std::shared_ptr<ScenePrep> (*prepare)() = nullptr;  // null while it is switched off
  bool (*has)(const World&) = nullptr;                   // this map is on the graphics card
  bool (*begin)(const Camera&, int w, int h, const World&) = nullptr;
  void (*draw)() = nullptr;
  void (*end)() = nullptr;
};
extern SceneHooks gHooks;
// Seconds, for clouds, water, wind and lights. While a video is made it is the time in the video.
double sceneClock();
void sceneClockAt(double seconds);  // below 0: the real time again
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
