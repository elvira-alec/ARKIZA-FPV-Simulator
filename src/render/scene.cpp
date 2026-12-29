#include "scene.h"
#include "rlgl.h"
#include "font8x8_basic.h"
namespace fpv {
static const V3 kSun = norm(V3{0.45, 0.3, 0.85});
static V3 gEye;
static Color3 lit(Color3 c, V3 n, double dist = 0) {
  double k = 0.62 + 0.38 * std::max(0.0, dot(n, kSun)) - 0.10 * std::max(0.0, -n.z), f = clampv((dist - 60) / 500, 0.0, 0.75);
  auto m = [&](double v, double fog) { return (uint8_t)clampv(v * k * (1 - f) + fog * f, 0.0, 255.0); };
  return {m(c.r, 165), m(c.g, 195), m(c.b, 220)};
}
static void col(Color3 c, float a = 1) { rlColor4ub(c.r, c.g, c.b, (unsigned char)(a * 255)); }
static void vtx(V3 v) {
  rlVertex3f((float)(v.x - gEye.x), (float)(v.y - gEye.y), (float)(v.z - gEye.z));
}  // camera-relative, keeps precision far from the origin
static void face(V3 a, V3 b, V3 c, V3 d, V3 n, Color3 k) {
  rlCheckRenderBatchLimit(6);
  rlBegin(RL_TRIANGLES);
  col(lit(k, n, len((a + c) * 0.5 - gEye)));
  vtx(a);
  vtx(b);
  vtx(c);
  vtx(a);
  vtx(c);
  vtx(d);
  rlEnd();
}
struct Frame3 {
  V3 o;
  Quat q;
  V3 at(double x, double y, double z) const { return o + q.rot({x, y, z}); }
  V3 dir(double x, double y, double z) const { return q.rot({x, y, z}); }
};
static void box(const Frame3& f, V3 c, V3 h, Color3 k) {
  auto P = [&](int sx, int sy, int sz) { return f.at(c.x + sx * h.x, c.y + sy * h.y, c.z + sz * h.z); };
  face(P(-1, -1, 1), P(1, -1, 1), P(1, 1, 1), P(-1, 1, 1), f.dir(0, 0, 1), k);
  face(P(-1, 1, -1), P(1, 1, -1), P(1, -1, -1), P(-1, -1, -1), f.dir(0, 0, -1), k);
  face(P(1, -1, -1), P(1, 1, -1), P(1, 1, 1), P(1, -1, 1), f.dir(1, 0, 0), k);
  face(P(-1, 1, -1), P(-1, -1, -1), P(-1, -1, 1), P(-1, 1, 1), f.dir(-1, 0, 0), k);
  face(P(1, 1, -1), P(-1, 1, -1), P(-1, 1, 1), P(1, 1, 1), f.dir(0, 1, 0), k);
  face(P(-1, -1, -1), P(1, -1, -1), P(1, -1, 1), P(-1, -1, 1), f.dir(0, -1, 0), k);
}
static void tube(const Frame3& f, V3 c, double r, double h, int n, Color3 k, bool caps = true,
                 double inner = 0) {  // axis along z, base at c
  for (int i = 0; i < n; i++) {
    double a = 2 * kPi * i / n, b = 2 * kPi * (i + 1) / n, m = (a + b) / 2, ca = std::cos(a), sa = std::sin(a), cb = std::cos(b),
           sb = std::sin(b);
    auto P = [&](double x, double y, double z) { return f.at(c.x + x, c.y + y, c.z + z); };
    face(P(r * ca, r * sa, 0), P(r * cb, r * sb, 0), P(r * cb, r * sb, h), P(r * ca, r * sa, h),
         f.dir(std::cos(m), std::sin(m), 0), k);
    if (inner > 0)
      face(P(inner * cb, inner * sb, 0), P(inner * ca, inner * sa, 0), P(inner * ca, inner * sa, h), P(inner * cb, inner * sb, h),
           f.dir(-std::cos(m), -std::sin(m), 0), k);
    if (caps) {
      face(P(inner * ca, inner * sa, h), P(r * ca, r * sa, h), P(r * cb, r * sb, h), P(inner * cb, inner * sb, h), f.dir(0, 0, 1),
           k);
      face(P(inner * cb, inner * sb, 0), P(r * cb, r * sb, 0), P(r * ca, r * sa, 0), P(inner * ca, inner * sa, 0),
           f.dir(0, 0, -1), k);
    }
  }
}
Camera fpvCamera(const V3& pos, Quat q, const QuadParams& p) {
  double t = p.config.cameraTilt * kPi / 180;
  V3 off{p.frame.body.x * 0.42, 0, p.frame.body.z * 0.7};
  off = off - p.com;
  return {pos + q.rot(off), q * Quat::axis({0, 1, 0}, -t), 95};
}
void beginScene(const Camera& c, int w, int h, float) {
  gEye = c.pos;
  rlViewport(0, 0, w, h);
  rlClearColor(150, 190, 225, 255);
  rlClearScreenBuffers();
  rlEnableDepthTest();
  rlDisableBackfaceCulling();
  rlSetTexture(rlGetTextureIdDefault());
  rlMatrixMode(RL_PROJECTION);
  rlLoadIdentity();
  double n = 0.02, t = n * std::tan(c.fovY * kPi / 360), r = t * w / h;
  rlFrustum(-r, r, -t, t, n, 1500);
  V3 f = c.q.rot({1, 0, 0}), l = c.q.rot({0, 1, 0}), u = c.q.rot({0, 0, 1});
  float m[16] = {(float)-l.x, (float)u.x, (float)-f.x, 0, (float)-l.y, (float)u.y, (float)-f.y, 0,
                 (float)-l.z, (float)u.z, (float)-f.z, 0, 0,           0,          0,           1};
  rlMatrixMode(RL_MODELVIEW);
  rlLoadIdentity();
  rlMultMatrixf(m);
}
void drawWorld(const World& w, const V3& eye, int next) {
  Frame3 id;
  double S = w.size;  // sky band, ground checker near the player and one large plane beyond
  rlDisableDepthMask();
  double G = 1200;
  face({eye.x - G, eye.y - G, -0.02}, {eye.x + G, eye.y - G, -0.02}, {eye.x + G, eye.y + G, -0.02}, {eye.x - G, eye.y + G, -0.02},
       {0, 0, 1}, {(uint8_t)(w.ground.r * 0.93), (uint8_t)(w.ground.g * 0.93), (uint8_t)(w.ground.b * 0.93)});
  double cell = eye.z > 40 ? 16 : 4;
  int R = 18;
  double cx = std::floor(eye.x / cell), cy = std::floor(eye.y / cell);
  Color3 a = w.ground, b{(uint8_t)(a.r * 0.86), (uint8_t)(a.g * 0.86), (uint8_t)(a.b * 0.86)};
  for (int i = -R; i < R; i++)
    for (int j = -R; j < R; j++) {
      double x = (cx + i) * cell, y = (cy + j) * cell;
      bool odd = ((long)(cx + i) + (long)(cy + j)) & 1;
      face({x, y, 0}, {x + cell, y, 0}, {x + cell, y + cell, 0}, {x, y + cell, 0}, {0, 0, 1}, odd ? a : b);
    }
  rlDrawRenderBatchActive();
  rlEnableDepthMask();
  for (int s = 0; s < 4; s++) {
    double q = s * kPi / 2;
    Frame3 f{{0, 0, 0}, Quat::axis({0, 0, 1}, q)};
    for (double t = -S; t < S; t += S / 5) box(f, {S, t, 0.5}, {0.15, 0.15, 0.5}, {210, 210, 90});
  }
  for (auto& x : w.boxes) box({x.c, Quat::axis({0, 0, 1}, x.yaw)}, {}, x.h, x.col);
  for (auto& p : w.poles)
    for (int i = 0, n = std::max(1, (int)(p.height / 1.5)); i < n; i++) {
      Color3 k = p.col;
      if (i & 1) k = {235, 235, 235};
      tube(id, {p.base.x, p.base.y, p.base.z + p.height * i / n}, p.r, p.height / n, 8, k, i == n - 1);
    }
  if (next >= 0 && next < (int)w.gates.size()) {
    auto& g = w.gates[next];
    Frame3 f{g.c, Quat::axis({0, 0, 1}, g.yaw)};
    double z = g.h / 2 + 0.7;
    box(f, {0, 0, z}, {0.35, 0.12, 0.12}, {255, 240, 60});
    box(f, {0.4, 0, z}, {0.14, 0.26, 0.26}, {255, 240, 60});
  }
}
void drawQuadModel(const DrawQuad& d) {
  const QuadParams& p = *d.p;
  Frame3 f{d.pos, d.q};
  V3 o = -p.com;
  const Frame& fr = p.frame;
  const Color3 carbon{38, 40, 44}, metal{120, 124, 130}, gold{190, 120, 40},
      bell = fr.ducted ? Color3{180, 60, 160} : Color3{200, 60, 50}, tint = fr.ducted ? Color3{235, 235, 240} : carbon;
  double bz = fr.body.z, H = p.motor.statorH / 1000, R = p.motor.statorD / 2000 * 1.25, pr = p.propD / 2;
  for (int i = 0; i < 4; i++) {
    V3 m = p.motorPos[i];
    double mz = o.z + fr.armThick / 2, dist = std::hypot(m.x - o.x, m.y - o.y), a = std::atan2(m.y - o.y, m.x - o.x);
    Frame3 arm{f.at(o.x, o.y, o.z), d.q * Quat::axis({0, 0, 1}, a)};
    box(arm, {dist / 2, 0, 0}, {dist / 2, fr.armWidth / 2, fr.armThick / 2}, tint);
    tube(f, {m.x, m.y, mz}, R, H * 0.5, 10, metal);
    tube(f, {m.x, m.y, mz + H * 0.5}, R * 1.04, H * 1.3, 10, bell);
    tube(f, {m.x, m.y, mz + H * 1.8}, R * 0.3, H * 0.9, 6, gold);
    if (fr.ducted) tube(f, {m.x, m.y, o.z - 0.004}, pr * 1.09, 0.011, 18, tint, true, pr * 1.045);
    // Props: real blades while slow, a translucent disc plus blades when fast. Direction follows the motor.
    double z = m.z;
    for (int b = 0; b < p.blades; b++) {
      double an = p.spin[i] * d.rotorAngle[i] + 2 * kPi * b / p.blades;
      Frame3 bl{f.at(m.x, m.y, z), d.q * Quat::axis({0, 0, 1}, an)};
      double pitch = -p.spin[i] * 0.35, c0 = pr * 0.17, c1 = pr * 0.10;
      auto P = [&](double x, double y) { return bl.at(x, y, y * pitch * (1 - 0.6 * x / pr)); };
      Color3 k = i & 1 ? Color3{60, 200, 220} : Color3{240, 150, 50};
      face(P(pr * 0.08, -c0), P(pr * 0.55, -c0), P(pr * 0.55, c0), P(pr * 0.08, c0), f.dir(0, 0, 1), k);
      face(P(pr * 0.55, -c0), P(pr, -c1), P(pr, c1 * 0.3), P(pr * 0.55, c0), f.dir(0, 0, 1), k);
    }
  }
  if (fr.ducted) {  // whoop: canopy over the board, battery underneath
    box(f, {o.x, o.y, o.z + 0.004}, {0.0145, 0.0145, 0.0025}, {30, 90, 60});
    box(f, {o.x + 0.004, o.y, o.z + 0.014}, {0.014, 0.010, 0.007}, {90, 60, 200});
    Frame3 cam{f.at(o.x + 0.020, o.y, o.z + 0.015), d.q * Quat::axis({0, 1, 0}, -p.config.cameraTilt * kPi / 180)};
    box(cam, {}, {0.004, 0.006, 0.006}, {20, 20, 22});
    box(cam, {0.005, 0, 0}, {0.002, 0.003, 0.003}, {70, 90, 140});
  } else {
    box(f, {o.x, o.y, o.z + 0.004}, {fr.body.x * 0.36, fr.body.y / 2, 0.002}, carbon);
    box(f, {o.x, o.y, o.z + bz}, {fr.body.x / 2, fr.body.y * 0.42, 0.0015}, carbon);
    for (int sx = -1; sx <= 1; sx += 1)
      for (int sy = -1; sy <= 1; sy += 2)
        tube(f, {o.x + sx * fr.body.x * 0.42, o.y + sy * fr.body.y * 0.34, o.z + 0.005}, 0.0025, bz - 0.006, 6, {210, 60, 60},
             false);
    box(f, {o.x, o.y, o.z + 0.012}, {0.018, 0.018, 0.005}, {30, 90, 60});
    for (int sy = -1; sy <= 1; sy += 2)
      box(f, {o.x + fr.body.x * 0.44, o.y + sy * 0.013, o.z + bz * 0.55}, {0.011, 0.001, bz * 0.42}, carbon);
    Frame3 cam{f.at(o.x + fr.body.x * 0.44, o.y, o.z + bz * 0.58), d.q * Quat::axis({0, 1, 0}, -p.config.cameraTilt * kPi / 180)};
    box(cam, {}, {0.009, 0.0095, 0.0095}, {25, 25, 28});
    Frame3 lens{cam.at(0.009, 0, 0), cam.q * Quat::axis({0, 1, 0}, kPi / 2)};
    tube(lens, {}, 0.007, 0.007, 8, {60, 80, 130});
    Frame3 ant{f.at(o.x - fr.body.x * 0.47, o.y, o.z + bz * 0.8), d.q * Quat::axis({0, 1, 0}, -0.7)};
    tube(ant, {}, 0.0018, 0.05, 6, {30, 30, 30});
    tube(ant, {0, 0, 0.05}, 0.0075, 0.012, 8, {220, 60, 60});
  }
  V3 b = o + fr.batteryPos;
  box(f, b, p.battery.dims * 0.5, {50, 60, 90});
  box(f, b, {p.battery.dims.x * 0.12, p.battery.dims.y * 0.515, p.battery.dims.z * 0.53}, {220, 180, 40});
  rlDrawRenderBatchActive();
  rlDisableDepthMask();
  for (int i = 0; i < 4; i++) {
    double al = clampv((d.rotorW[i] - 150) / 900, 0.0, 1.0) * 0.20;
    if (al <= 0.01) continue;
    V3 m = p.motorPos[i];
    Color3 k = lit(i & 1 ? Color3{60, 200, 220} : Color3{240, 150, 50}, {0, 0, 1});
    rlCheckRenderBatchLimit(60);
    rlBegin(RL_TRIANGLES);
    col(k, (float)al);
    for (int s = 0; s < 20; s++) {
      double a = 2 * kPi * s / 20, c = 2 * kPi * (s + 1) / 20;
      vtx(f.at(m.x, m.y, m.z));
      vtx(f.at(m.x + pr * std::cos(a), m.y + pr * std::sin(a), m.z));
      vtx(f.at(m.x + pr * std::cos(c), m.y + pr * std::sin(c), m.z));
    }
    rlEnd();
  }
  rlDrawRenderBatchActive();
  rlEnableDepthMask();
}
void endScene() { rlDrawRenderBatchActive(); }
void beginOverlay(int w, int h) {
  rlDrawRenderBatchActive();
  rlDisableDepthTest();
  rlViewport(0, 0, w, h);
  rlMatrixMode(RL_PROJECTION);
  rlLoadIdentity();
  rlOrtho(0, w, h, 0, 0, 1);
  rlMatrixMode(RL_MODELVIEW);
  rlLoadIdentity();
}
void endOverlay() { rlDrawRenderBatchActive(); }
static void tri2(float ax, float ay, float bx, float by, float cx, float cy) {
  rlVertex2f(ax, ay);
  rlVertex2f(bx, by);
  rlVertex2f(cx, cy);
}
static void quad2(float x, float y, float w, float h) {
  tri2(x, y, x, y + h, x + w, y + h);
  tri2(x, y, x + w, y + h, x + w, y);
}
void drawRect(float x, float y, float w, float h, Color3 c, float a) {
  rlCheckRenderBatchLimit(6);
  rlBegin(RL_TRIANGLES);
  col(c, a);
  quad2(x, y, w, h);
  rlEnd();
}
float textWidth(const std::string& s, float size) { return s.size() * size; }
void drawText(float x, float y, float size, const std::string& s, Color3 c, bool outline) {
  float p = size / 8;
  for (int pass = outline ? 0 : 1; pass < 2; pass++) {
    float cx = x, o = pass ? 0 : p * 0.6f;
    for (unsigned char ch : s) {
      if (ch < 128) {
        rlCheckRenderBatchLimit(8 * 4 * 6);
        rlBegin(RL_TRIANGLES);
        pass ? col(c) : col({0, 0, 0}, 0.75f);
        for (int r = 0; r < 8; r++) {
          int bits = (unsigned char)font8x8_basic[ch][r];
          for (int b = 0; b < 8;) {
            if (!(bits >> b & 1)) {
              b++;
              continue;
            }
            int e = b;
            while (e < 8 && (bits >> e & 1)) e++;
            quad2(cx + b * p - o, y + r * p - o, (e - b) * p + 2 * o, p + 2 * o);
            b = e;
          }
        }
        rlEnd();
      }
      cx += size;
    }
  }
}
void drawOsd(const OsdData& o, int w, int h) {
  float g = std::min(w / 40.0f, h / 22.0f), cw = w / 30.0f, rh = h / 16.0f;
  for (auto& c : layoutOsd(o)) drawText(c.col * cw, c.row * rh, g, c.text, c.warn ? Color3{255, 90, 70} : Color3{245, 245, 245});
  float cx = w / 2.0f, cy = h / 2.0f, ppd = h / 95.0f, R = w * 0.11f;
  float rr = o.roll * (float)kPi / 180, off = o.pitch * ppd, lim = h * 0.3f;
  off = clampv(off, -lim, lim);
  float ca = std::cos(rr), sa = std::sin(rr);
  // Artificial horizon as a rotated dashed bar, crosshair fixed.
  for (int i = -4; i <= 4; i++) {
    if (!i) continue;
    float x0 = (i - 0.35f) * R / 4, x1 = (i + 0.35f) * R / 4, t = std::max(1.5f, h / 360.0f);
    auto P = [&](float x, float y, float& ox, float& oy) {
      ox = cx + x * ca + (y + off) * sa;
      oy = cy - x * sa + (y + off) * ca;
    };
    float a[2], b[2], c[2], d[2];
    P(x0, -t, a[0], a[1]);
    P(x0, t, b[0], b[1]);
    P(x1, t, c[0], c[1]);
    P(x1, -t, d[0], d[1]);
    rlCheckRenderBatchLimit(6);
    rlBegin(RL_TRIANGLES);
    col({255, 255, 255}, 0.9f);
    tri2(a[0], a[1], b[0], b[1], c[0], c[1]);
    tri2(a[0], a[1], c[0], c[1], d[0], d[1]);
    rlEnd();
  }
  float t = std::max(1.0f, h / 220.0f);
  drawRect(cx - 8 * t, cy - t / 2, 5 * t, t, {255, 255, 255});
  drawRect(cx + 3 * t, cy - t / 2, 5 * t, t, {255, 255, 255});
  drawRect(cx - t / 2, cy - t / 2, t, t, {255, 255, 255});
}
}  // namespace fpv
