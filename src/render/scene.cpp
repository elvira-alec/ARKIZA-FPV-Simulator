#include <array>
#include <thread>
#include <map>
#include <chrono>
#include "photograph.h"
#include "scene.h"
#include "rlgl.h"
#include "font8x8_basic.h"
#include "quad_model.h"
#include "real.h"
#include "textures.h"
namespace fpv {
static thread_local V3 gSun = norm(V3{0.45, 0.3, 0.85});
static V3 gEye;
static float gMvp[16];
static double gTan = 1, gWide = 1.78;  // half the height of the picture at a distance of 1, and its shape
static uint8_t u8(double v) { return (uint8_t)clampv(v, 0.0, 255.0); }
// Warm sun plus a bluish sky light. Shadowed faces keep only the sky light.
static Color3 lit(Color3 c, V3 n, bool shadow = false) {
  double d = shadow ? 0 : std::max(0.0, dot(n, gSun)), up = 0.5 + 0.5 * n.z;
  return {u8(c.r * (0.36 + 0.14 * up + 0.66 * d)), u8(c.g * (0.40 + 0.15 * up + 0.58 * d)),
          u8(c.b * (0.50 + 0.17 * up + 0.42 * d))};
}
static void col(Color3 c, float a = 1) { rlColor4ub(c.r, c.g, c.b, (unsigned char)(a * 255)); }
static void vtx(V3 v) {
  rlVertex3f((float)(v.x - gEye.x), (float)(v.y - gEye.y), (float)(v.z - gEye.z));
}  // camera-relative, keeps precision far from the origin
static void face(V3 a, V3 b, V3 c, V3 d, V3 n, Color3 k) {
  rlCheckRenderBatchLimit(6);
  rlBegin(RL_TRIANGLES);
  col(lit(k, n));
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
const Paint kPaint[kPaints] = {{"as sold", {}},
                               {"white", {236, 238, 242}},
                               {"silver", {168, 174, 184}},
                               {"black", {26, 27, 31}},
                               {"red", {214, 34, 34}},
                               {"orange", {252, 112, 24}},
                               {"yellow", {250, 212, 30}},
                               {"lime", {150, 230, 40}},
                               {"green", {28, 160, 74}},
                               {"cyan", {40, 210, 224}},
                               {"blue", {40, 96, 232}},
                               {"navy", {26, 40, 104}},
                               {"purple", {122, 60, 220}},
                               {"pink", {250, 90, 180}},
                               {"brown", {120, 76, 44}},
                               {"gold", {212, 160, 60}},
                               {"clear", {226, 232, 240}, 105},
                               {"clear black", {40, 42, 50}, 165},
                               {"clear red", {240, 40, 50}, 140},
                               {"clear orange", {255, 122, 30}, 140},
                               {"clear green", {60, 220, 110}, 135},
                               {"clear blue", {40, 120, 255}, 140},
                               {"clear purple", {140, 70, 240}, 140},
                               {"champagne", {222, 198, 158}, 255, 1},  // from here on kFreePaints
                               {"copper", {198, 110, 66}, 255, 1},
                               {"gunmetal", {86, 94, 108}, 255, 1},
                               {"mint", {146, 226, 194}},
                               {"petrol", {16, 96, 108}},
                               {"sand", {214, 188, 146}},
                               {"burgundy", {116, 20, 42}},
                               {"ice", {192, 226, 242}},
                               {"signal stripes", {252, 132, 20}, 255, 2},
                               {"wasp stripes", {248, 204, 28}, 255, 2},
                               {"royal stripes", {50, 104, 226}, 255, 2},
                               {"solid gold", {255, 190, 60}, 255, 1},
                               {"clear mint", {110, 240, 190}, 140},
                               {"clear gold", {255, 200, 70}, 145},
                               {"olive", {102, 110, 60}},
                               {"coral", {255, 116, 100}}};
static RenderOptions gOpt;
static std::atomic<bool> gPaintedLook{false};  // what the pilot wants; gOpt.game is what the map on the screen gets
void setRenderOptions(const RenderOptions& o) { gOpt = o, gPaintedLook = o.game; }
bool gameLooked(const World& w) { return gPaintedLook && !w.theme.night; }
const RenderOptions& renderOptions() { return gOpt; }
Camera fpvCamera(const V3& pos, Quat q, const QuadParams& p, double tilt, double fov) {
  double t = (tilt < 0 ? p.config.cameraTilt : tilt) * kPi / 180;
  V3 off{p.frame.body.x * 0.42, 0, p.frame.body.z * 0.7};
  if (p.frame.camera.x != 0) off = p.frame.camera;
  off = off - p.com;
  return {pos + q.rot(off), q * Quat::axis({0, 1, 0}, -t), fov};
}

// ---- static world mesh ----
struct Mesh {
  struct Vtx {
    float p[3], uv[2];
    uint8_t c[4], m[4];  // colour, and which texture channel carries the pattern
  };
  unsigned vao = 0, vbo = 0;
  int count = 0, first[4] = {};
  std::vector<Vtx> part[3];  // triangles per texture
  uint8_t mat = kPlain;
  double ov = 0;
  V3 u, v;  // texture axes in world space, already divided by the tile size
  void surface(Mat m, V3 n, V3 along = {}) {
    mat = m;
    ov = 0;
    if (m == kPlain) return;
    if (len(along) > 0)
      u = norm(along), v = cross(n, u);
    else if (std::fabs(n.z) > 0.985)
      u = {1, 0, 0}, v = {0, 1, 0};
    else
      u = norm(cross({0, 0, 1}, n)), v = cross(n, u);
    u = u * (1.0 / kTile[m]);
    v = v * (1.0 / kTile[m]);
  }
  void tri(V3 a, V3 b, V3 c, Color3 k, uint8_t al = 255, const double* dark = nullptr) {
    const V3* q[3] = {&a, &b, &c};
    double U = std::floor(dot(a, u)), V = std::floor(dot(a, v));  // small numbers keep mediump GPUs sharp
    auto& o = part[mat == kPlain ? 0 : mat / 4];
    for (int i = 0; i < 3; i++) {
      double f = dark ? dark[i] : 1;
      Vtx x{{(float)q[i]->x, (float)q[i]->y, (float)q[i]->z},
            {float(dot(*q[i], u) - U), float(dot(*q[i], v) - V + ov)},
            {u8(k.r * f), u8(k.g * f), u8(k.b * f), al},
            {0, 0, 0, 0}};
      if (mat != kPlain) x.m[mat % 4] = 255;
      o.push_back(x);
    }
  }
  void tri(V3 a, V3 b, V3 c, Color3 ka, Color3 kb, Color3 kc) {
    tri(a, b, c, ka);
    Vtx* q = &part[mat == kPlain ? 0 : mat / 4].back() - 1;
    q[0].c[0] = kb.r, q[0].c[1] = kb.g, q[0].c[2] = kb.b;
    q[1].c[0] = kc.r, q[1].c[1] = kc.g, q[1].c[2] = kc.b;
  }
  bool empty() const { return part[0].empty() && part[1].empty() && part[2].empty(); }
  void bind() {
    rlEnableVertexBuffer(vbo);
    const int st = sizeof(Vtx);
    rlSetVertexAttribute(0, 3, RL_FLOAT, false, st, 0);
    rlSetVertexAttribute(1, 2, RL_FLOAT, false, st, 12);
    rlSetVertexAttribute(3, 4, RL_UNSIGNED_BYTE, true, st, 20);
    rlSetVertexAttribute(2, 4, RL_UNSIGNED_BYTE, true, st, 24);
    for (int i = 0; i < 4; i++) rlEnableVertexAttribute(i);
  }
  void free() {
    if (!vbo) return;
    rlUnloadVertexBuffer(vbo);
    rlUnloadVertexArray(vao);
    vbo = vao = 0;
    count = 0;
  }
  void upload() {
    free();
    std::vector<Vtx> all;
    for (int t = 0; t < 3; t++) {
      first[t] = (int)all.size();
      all.insert(all.end(), part[t].begin(), part[t].end());
      part[t] = {};
    }
    first[3] = count = (int)all.size();
    vao = rlLoadVertexArray();
    rlEnableVertexArray(vao);
    vbo = rlLoadVertexBuffer(all.data(), int(all.size() * sizeof(Vtx)), false);
    bind();
    rlDisableVertexArray();
    rlDisableVertexBuffer();
  }
  void draw(int t) {  // the triangles that use texture t
    if (first[t + 1] == first[t]) return;
    if (!rlEnableVertexArray(vao)) bind();  // OpenGL ES 2 without vertex array objects
    rlDrawVertexArray(first[t], first[t + 1] - first[t]);
    rlDisableVertexArray();
    rlDisableVertexBuffer();
  }
};
// World geometry is cut into square chunks so that only what the camera can see is drawn.
struct Layer {
  std::vector<Mesh> m;
  std::vector<V3> lo, hi;
  int n = 0;
  double half = 0, size = 1;
  void reset(double h, int cells) {
    for (auto& x : m) x.free();
    n = cells;
    half = h;
    size = 2 * h / n;
    m.assign(size_t(n) * n, {});
  }
  Mesh& at(double x, double y) {
    auto c = [&](double v) { return clampv((int)std::floor((v + half) / size), 0, n - 1); };
    return m[size_t(c(y)) * n + c(x)];
  }
  void bounds() {
    lo.assign(m.size(), {1e9, 1e9, 1e9});
    hi.assign(m.size(), {-1e9, -1e9, -1e9});
    for (size_t i = 0; i < m.size(); i++) {
      for (auto& part : m[i].part)
        for (auto& x : part)
          for (int a = 0; a < 3; a++) {
            lo[i][a] = std::min(lo[i][a], (double)x.p[a]);
            hi[i][a] = std::max(hi[i][a], (double)x.p[a]);
          }
    }
  }
  int triangles() const {
    int t = 0;
    for (auto& x : m) t += x.count / 3;
    return t;
  }
};
struct ClassicMap {
  Layer ground, props, fine, detail, shadow, water;  // fine: small parts of houses
  Mesh back, sky;
  void free() {
    for (Layer* l : {&ground, &props, &fine, &detail, &shadow, &water})
      for (auto& x : l->m) x.free();
    back.free(), sky.free();
  }
};
static struct : ClassicMap {
  uint32_t uid = 0;
  unsigned shader = 0, tex[3] = {};
  int mvp, eye, fog, params, sun, drawn = 0;
} gW;
static void loadShader() {
  bool es = rlGetVersion() == RL_OPENGL_ES_20 || rlGetVersion() == RL_OPENGL_ES_30;
  std::string v = es ? "#version 100\nprecision highp float;\n#define IN attribute\n#define OUT varying\n"
                     : "#version 330\n#define IN in\n#define OUT out\n";
  std::string f = es ? "#version 100\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump "
                       "float;\n#endif\n#define IN varying\n#define COL gl_FragColor\n#define texture texture2D\n"
                     : "#version 330\n#define IN in\nout vec4 COL;\n";
  v += "IN vec3 vertexPosition;IN vec4 vertexColor;IN vec2 vertexTexCoord;IN vec4 vertexNormal;uniform mat4 mvp;uniform vec3 "
       "eye;uniform vec4 params;uniform vec3 sun;OUT vec4 c;OUT vec4 m;OUT vec2 t;OUT float g;OUT float s;"
       "void main(){c=vertexColor;m=vertexNormal;t=vertexTexCoord+vec2(params.w,params.w*0.6);vec3 d=vertexPosition-eye;float "
       "l=length(d)/params.x;g=(1.0-exp(-l*l))*params.y;s=max(dot(d,sun)/max(length(d),0.01),0.0);s*=s;s*=s*g;"
       "gl_Position=mvp*vec4(d,1.0);gl_Position.z-=params.z*gl_Position.w;}";
  f += "IN vec4 c;IN vec4 m;IN vec2 t;IN float g;IN float s;uniform vec4 fog;uniform sampler2D texture0;"
       "void main(){float k=dot(texture(texture0,t),m)-0.5*dot(m,vec4(1.0));"
       "COL=vec4(mix(c.rgb*(1.0+k*fog.a),fog.rgb,g)+s*vec3(0.20,0.14,0.06),c.a);}";  // haze glows towards the sun
  gW.shader = rlLoadShaderCode(v.c_str(), f.c_str());
  gW.mvp = rlGetLocationUniform(gW.shader, "mvp");
  gW.eye = rlGetLocationUniform(gW.shader, "eye");
  gW.fog = rlGetLocationUniform(gW.shader, "fog");
  gW.params = rlGetLocationUniform(gW.shader, "params");
  gW.sun = rlGetLocationUniform(gW.shader, "sun");
  int zero = 0;
  rlEnableShader(gW.shader);
  rlSetUniform(rlGetLocationUniform(gW.shader, "texture0"), &zero, RL_SHADER_UNIFORM_INT, 1);
  rlDisableShader();
  std::vector<uint8_t> px;
  for (int i = 0; i < 3; i++) {
    materialTexture(i, px);
    int n = Canvas::N, mips = 1;
    gW.tex[i] = rlLoadTexture(px.data(), n, n, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    rlGenTextureMipmaps(gW.tex[i], n, n, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, &mips);
    rlTextureParameters(gW.tex[i], RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_REPEAT);
    rlTextureParameters(gW.tex[i], RL_TEXTURE_WRAP_T, RL_TEXTURE_WRAP_REPEAT);
    rlTextureParameters(gW.tex[i], RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(gW.tex[i], RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_MIP_LINEAR);
    if (!es) rlTextureParameters(gW.tex[i], RL_TEXTURE_FILTER_ANISOTROPIC, 4);
  }
}
static std::vector<V3> clipHalf(const std::vector<V3>& p, double a, double b, double c) {  // keep a x + b y <= c
  std::vector<V3> o;
  for (size_t i = 0; i < p.size(); i++) {
    V3 A = p[i], B = p[(i + 1) % p.size()];
    double da = a * A.x + b * A.y - c, db = a * B.x + b * B.y - c;
    if (da <= 0) o.push_back(A);
    if ((da < 0) != (db < 0) && da != db) o.push_back(A + (B - A) * (da / (da - db)));
  }
  return o;
}
// Cuts a convex ground polygon along the terrain triangles and hands each piece to f(polygon, normal, terrain colour).
template <class F>
static void drape(const World& w, const std::vector<V3>& h, F f) {
  const Terrain& t = w.terrain;
  double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
  for (auto& v : h) x0 = std::min(x0, v.x), x1 = std::max(x1, v.x), y0 = std::min(y0, v.y), y1 = std::max(y1, v.y);
  auto ci = [&](double v) { return clampv((int)std::floor((v + t.half) / t.cell), 0, t.n - 2); };
  for (int j = ci(y0); j <= ci(y1); j++)
    for (int i = ci(x0); i <= ci(x1); i++) {
      double X = i * t.cell - t.half, Y = j * t.cell - t.half;
      auto q = clipHalf(clipHalf(clipHalf(clipHalf(h, -1, 0, -X), 1, 0, X + t.cell), 0, -1, -Y), 0, 1, Y + t.cell);
      for (int tri = 0; tri < 2; tri++) {
        double sg = tri ? 1 : -1;  // triangle 0: u >= v
        auto r = clipHalf(q, sg, -sg, sg * (X - Y));
        if (r.size() < 3) continue;
        V3 n, c = (r[0] + r[1] + r[2]) * (1.0 / 3);
        t.height(c.x, c.y, &n);
        f(r, n, t.col[(size_t(j) * (t.n - 1) + i) * 2 + tri]);
      }
    }
}
static Mat groundMat(Color3 c, V3 n) {
  int hi = std::max({c.r, c.g, c.b}), lo = std::min({c.r, c.g, c.b});
  if (lo > 200) return kConcrete;  // snow
  if (c.g * 1.1 >= c.r && c.g > c.b * 1.35) return kGrass;
  return hi - lo < hi * 0.22 || n.z < 0.75 ? kRock : kDirt;
}
static Mat pathMat(Color3 c) { return std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) < 24 ? kCobble : kDirt; }
static void emit(Mesh& m, const World& w, std::vector<V3> r, Color3 c, double lift) {
  for (auto& v : r) v.z = w.ground(v.x, v.y) + lift;
  for (size_t a = 1; a + 1 < r.size(); a++) m.tri(r[0], r[a], r[a + 1], c);
}
// Sun shadow of one solid, cut along the terrain triangles so it lies exactly on the ground. Shadow
// pieces are opaque, so overlapping shadows do not get darker.
static std::vector<V3> shadowOutline(const World& w, const Solid& s) {
  V3 mid = (s.lo + s.hi) * 0.5;
  double gz = w.ground(mid.x, mid.y);
  for (int i = 0; i < 3; i++) {
    double k = std::max(0.0, mid.z - gz) / gSun.z;
    gz = w.ground(mid.x - gSun.x * k, mid.y - gSun.y * k);
  }
  if (gz < w.waterZ || s.hi.z - gz < 0.15) return {};
  std::vector<V3> p;
  for (int f = 0; f < s.nf; f++) {
    auto& F = w.faces[s.f0 + f];
    for (int k = 0; k < F.nv; k++) {
      V3 v = w.verts[F.v0 + k];
      double h = std::max(0.0, v.z - gz) / gSun.z;
      p.push_back({v.x - gSun.x * h, v.y - gSun.y * h, 0});
    }
  }
  std::sort(p.begin(), p.end(), [](V3 a, V3 b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
  std::vector<V3> h(2 * p.size());
  size_t k = 0;
  auto cr = [](V3 o, V3 a, V3 b) { return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x); };
  for (size_t i = 0; i < p.size(); i++) {
    while (k >= 2 && cr(h[k - 2], h[k - 1], p[i]) <= 1e-9) k--;
    h[k++] = p[i];
  }
  for (size_t i = p.size() - 1, l = k + 1; i > 0; i--) {
    while (k >= l && cr(h[k - 2], h[k - 1], p[i - 1]) <= 1e-9) k--;
    h[k++] = p[i - 1];
  }
  if (k < 4) return {};
  h.resize(k - 1);
  return h;
}
// The outlines of all shadows by place, so that a piece inside a bigger shadow is painted only once.
struct Shadows {
  struct One {
    std::vector<V3> h;
    double area = 0;
  };
  std::vector<One> all;
  std::map<std::pair<int, int>, std::vector<int>> at;
  static int cell(double v) { return (int)std::floor(v / 8); }
  void add(std::vector<V3> h) {
    One o;
    V3 lo = h.empty() ? V3{} : h[0], hi = lo;
    for (size_t i = 0; i < h.size(); i++) {
      const V3 &a = h[i], &b = h[(i + 1) % h.size()];
      o.area += (a.x * b.y - a.y * b.x) / 2;
      lo = {std::min(lo.x, a.x), std::min(lo.y, a.y), 0}, hi = {std::max(hi.x, a.x), std::max(hi.y, a.y), 0};
    }
    o.h = std::move(h);
    if (!o.h.empty())
      for (int x = cell(lo.x); x <= cell(hi.x); x++)
        for (int y = cell(lo.y); y <= cell(hi.y); y++) at[{x, y}].push_back((int)all.size());
    all.push_back(std::move(o));
  }
  bool covered(const std::vector<V3>& piece, int own) const {
    auto it = at.find({cell(piece[0].x), cell(piece[0].y)});
    if (it == at.end()) return false;
    for (int i : it->second) {
      const One& o = all[i];
      if (i == own || o.area < all[own].area || (o.area == all[own].area && i > own)) continue;
      bool in = true;
      for (size_t k = 0; in && k < o.h.size(); k++) {
        const V3 A = o.h[k], e = o.h[(k + 1) % o.h.size()] - A;
        for (auto& v : piece) in = in && e.x * (v.y - A.y) - e.y * (v.x - A.x) >= 0;
      }
      if (in) return true;
    }
    return false;
  }
};
static void castShadow(const World& w, const Shadows& all, int own, Mesh& m) {
  const auto& h = all.all[own].h;
  if (h.empty()) return;
  drape(w, h, [&](const std::vector<V3>& r, V3 n, Color3 c) {
    if (all.covered(r, own)) return;
    auto area = [](const std::vector<V3>& p) {
      double a = 0;
      for (size_t i = 0; i < p.size(); i++) a += p[i].x * p[(i + 1) % p.size()].y - p[i].y * p[(i + 1) % p.size()].x;
      return std::fabs(a);
    };
    const double whole = area(r) * .999;
    bool under = false;  // a track covers this piece: two shadows on top of each other would flicker from afar
    for (auto& P : w.paths)  // where the shadow crosses a track it takes the colour of the track
      for (size_t i = 0; i + 3 < P.p.size(); i += 2) {
        V3 q[4] = {P.p[i], P.p[i + 1], P.p[i + 3], P.p[i + 2]};
        bool out = false;
        for (int a = 0; a < 2; a++) {
          double l = std::min(std::min(q[0][a], q[1][a]), std::min(q[2][a], q[3][a])),
                 u = std::max(std::max(q[0][a], q[1][a]), std::max(q[2][a], q[3][a]));
          double rl = 1e9, ru = -1e9;
          for (auto& v : r) rl = std::min(rl, v[a]), ru = std::max(ru, v[a]);
          out = out || l > ru || u < rl;
        }
        if (out) continue;
        auto cut = r;
        for (int k = 0; k < 4 && cut.size() >= 3; k++) {
          V3 A = q[k], e = q[(k + 1) % 4] - A;
          cut = clipHalf(cut, -(-e.y), -(e.x), -(-e.y * A.x + e.x * A.y));
        }
        if (cut.size() < 3) continue;
        m.surface(pathMat(P.col), {0, 0, 1});
        emit(m, w, cut, lit(P.col, n, true), 0.016);
        under = under || area(cut) >= whole;
      }
    if (under) return;
    m.surface(groundMat(c, n), {0, 0, 1});
    emit(m, w, r, lit(c, n, true), 0.012);
  });
}
// How bright the ground is at every corner of the terrain: less between houses and under roofs. Worked out once and
// put into the colours, so it costs nothing in flight.
struct Openness {
  const Terrain& t;
  std::vector<float> v;
  explicit Openness(const World& w) : t(w.terrain), v(size_t(t.n) * t.n, 1.04f) {
    auto rows = [&](int first, int step) {
      for (int j = first; j < t.n; j += step)
        for (int i = 0; i < t.n; i++) {
          const double X = i * t.cell - t.half, Y = j * t.cell - t.half;
          if (std::max(std::fabs(X), std::fabs(Y)) > w.size + 10) continue;
          const V3 p{X, Y, t.at(i, j) + 1};
          V3 n;
          double d, got = 0, all = 0;
          Color3 c;
          float& o = v[size_t(j) * t.n + i];
          if (w.contact(p, .05, n, d)) {
            o = -1;
            continue;
          }
          constexpr int kRays = 16;
          for (int r = 0; r < kRays; r++) {
            const double z = 1 - (r + .5) / kRays, a = r * 2.39996 + (i * 7 + j * 13) * .61, q = std::sqrt(1 - z * z), much = .35 + z;
            all += much;
            got += much * (w.raycast(p, {q * std::cos(a), q * std::sin(a), z}, 18, d, n, c) ? .6 * clampv(d / 18, 0., 1.) : 1);
          }
          o = float(.66 + .38 * got / all);
        }
    };
#ifdef __EMSCRIPTEN__
    rows(0, 1);
#else
    const bool quiet = calm();
    std::vector<std::thread> th;
    for (int k = 0; k < 3; k++) th.emplace_back([&, k] { if (quiet) calmDown(); rows(k, 3); });
    for (auto& x : th) x.join();
#endif
    for (int pass = 0; pass < 4; pass++) {  // inside of things: like next to them
      const auto o = v;
      for (int j = 1; j + 1 < t.n; j++)
        for (int i = 1; i + 1 < t.n; i++) {
          if (o[size_t(j) * t.n + i] >= 0) continue;
          float s = 0;
          int c = 0;
          for (int q : {-1, 1, -t.n, t.n})
            if (const float a = o[size_t(j) * t.n + i + q]; a >= 0) s += a, c++;
          if (c) v[size_t(j) * t.n + i] = s / c;
        }
    }
    for (float& x : v) x = x < 0 ? .8f : x;
  }
  double at(double x, double y) const {
    if (t.n < 2) return 1;
    const double a = clampv((x + t.half) / t.cell, 0.0, t.n - 1.001), b = clampv((y + t.half) / t.cell, 0.0, t.n - 1.001);
    const int i = int(a), j = int(b);
    const float* q = &v[size_t(j) * t.n + i];
    const double f = a - i, g = b - j;
    return (q[0] * (1 - f) + q[1] * f) * (1 - g) + (q[t.n] * (1 - f) + q[t.n + 1] * f) * g;
  }
};
static void buildSky(ClassicMap& gM, const Theme& t) {
  const double R = 1550;
  Mesh& m = gM.sky;
  m.surface(kPlain, {});
  auto mixc = [](Color3 a, Color3 b, double k) {
    return Color3{u8(a.r + (b.r - a.r) * k), u8(a.g + (b.g - a.g) * k), u8(a.b + (b.b - a.b) * k)};
  };
  const double el[8] = {-1.57, -0.02, 0.10, 0.20, 0.32, 0.52, 0.75, 1.57};
  const Color3 mid = mixc(t.skyLow, t.skyTop, 0.5),
               c[8] = {t.fog, t.fog, t.skyLow, mixc(t.skyLow, mid, 0.5), mid, mixc(mid, t.skyTop, 0.6), t.skyTop, t.skyTop};
  for (int b = 0; b < 7; b++)
    for (int i = 0; i < 32; i++) {
      auto V = [&](int a, int k) {
        const double az = a * kPi / 16, e = el[k];
        return V3{std::cos(az) * std::cos(e), std::sin(az) * std::cos(e), std::sin(e)};
      };
      auto K = [&](V3 p, int k) {  // brighter and warmer towards the sun
        double s = std::max(0.0, dot(p, t.sun));
        s *= s, s *= s * (el[k] < -1 ? 0.0 : 1.0);
        auto up = [&](int v, double d) { return u8(std::min(255.0, v + d * s)); };
        return Color3{up(c[k].r, 58), up(c[k].g, 42), up(c[k].b, 18)};
      };
      const V3 p[4] = {V(i, b), V(i + 1, b), V(i + 1, b + 1), V(i, b + 1)};
      const Color3 k[4] = {K(p[0], b), K(p[1], b), K(p[2], b + 1), K(p[3], b + 1)};
      m.tri(p[0] * R, p[1] * R, p[2] * R, k[0], k[1], k[2]);
      m.tri(p[0] * R, p[2] * R, p[3] * R, k[0], k[2], k[3]);
    }
  const V3 u = norm(cross(t.sun, {0, 0, 1})), v = cross(t.sun, u);
  for (int ring = 0; ring < 2; ring++) {
    const double r = (ring ? 1.7 : 3.4) / 49, D = R * (ring ? .97 : .98);
    for (int i = 0; i < 10; i++) {
      double a = i * kPi / 5, b = (i + 1) * kPi / 5;
      m.tri(t.sun * D, (t.sun + u * (r * std::cos(a)) + v * (r * std::sin(a))) * D,
            (t.sun + u * (r * std::cos(b)) + v * (r * std::sin(b))) * D, {255, 246, 214}, ring ? 255 : 89);
    }
  }
}
static void buildWater(ClassicMap& gM, const World& w) {
  const Terrain& t = w.terrain;
  const double E = t.half;
  if (w.waterZ > -1e8) {
    double cell = t.cell * 2;
    int n = int(2 * E / cell);
    for (int j = 0; j < n; j++)
      for (int i = 0; i < n; i++) {
        double X = i * cell - E, Y = j * cell - E, low = 1e9;
        for (int a = 0; a < 3; a++)
          for (int b = 0; b < 3; b++) low = std::min(low, w.ground(X + a * cell / 2, Y + b * cell / 2));
        if (low > w.waterZ) continue;
        auto P = [&](int a, int b) { return V3{X + a * cell, Y + b * cell, w.waterZ}; };
        for (int k = 0; k < 2; k++) {
          double f = 0.93 + 0.14 * hash01(i, j * 2 + k, 5);
          Color3 c{u8(w.theme.water.r * f), u8(w.theme.water.g * f), u8(w.theme.water.b * f)};
          gM.water.at(X, Y).surface(kRipple, {0, 0, 1});
          k ? gM.water.at(X, Y).tri(P(0, 0), P(1, 1), P(0, 1), c, 205) : gM.water.at(X, Y).tri(P(0, 0), P(1, 0), P(1, 1), c, 205);
        }
      }
    if (w.ground(-E, -E) < w.waterZ) {  // open sea to the horizon
      double F = 1450;
      gM.back.surface(kRipple, {0, 0, 1});
      V3 z{0, 0, w.waterZ};
      auto Q = [&](double x0, double y0, double x1, double y1) {
        V3 a = z + V3{x0, y0, 0}, b = z + V3{x1, y0, 0}, c = z + V3{x1, y1, 0}, d = z + V3{x0, y1, 0};
        gM.back.tri(a, b, c, w.theme.water);
        gM.back.tri(a, c, d, w.theme.water);
      };
      Q(-F, -F, F, -E);
      Q(-F, E, F, F);
      Q(-F, -E, -E, E);
      Q(E, -E, F, E);
    }
  }
}
// The meshes of a map. real: drawn by scene_real.h, only the water is shared.
static void classicMeshes(ClassicMap& gM, const World& w, bool real) {
  gSun = w.theme.sun;
  const Terrain& t = w.terrain;
  double E = t.half;
  int cells = clampv((int)(2 * E / 45), 6, 20);
  for (Layer* l : {&gM.ground, &gM.props, &gM.detail, &gM.shadow, &gM.water}) l->reset(E, cells);
  gM.fine.reset(E, cells * 2);
  if (real) return buildWater(gM, w);
  for (int j = 0; j + 1 < t.n; j++)
    for (int i = 0; i + 1 < t.n; i++) {
      double X = i * t.cell - E, Y = j * t.cell - E;
      V3 a{X, Y, t.at(i, j)}, b{X + t.cell, Y, t.at(i + 1, j)}, c{X, Y + t.cell, t.at(i, j + 1)},
          d{X + t.cell, Y + t.cell, t.at(i + 1, j + 1)};
      auto T = [&](V3 p, V3 q, V3 r, int k) {
        Color3 c = t.col[(size_t(j) * (t.n - 1) + i) * 2 + k];
        V3 n = norm(cross(q - p, r - p));
        Mesh& m = gM.ground.at(X, Y);
        m.surface(groundMat(c, n), {0, 0, 1});
        m.tri(p, q, r, lit(c, n));
      };
      T(a, b, d, 0);
      T(a, d, c, 1);
    }
  for (auto& P : w.paths)
    for (size_t i = 0; i + 3 < P.p.size(); i += 2) {
      double k = 0.95 + 0.1 * hash01((uint32_t)i, 7, 7);
      Color3 c{u8(P.col.r * k), u8(P.col.g * k), u8(P.col.b * k)};
      drape(w, {P.p[i], P.p[i + 1], P.p[i + 3], P.p[i + 2]}, [&](const std::vector<V3>& r, V3 n, Color3) {
        Mesh& m = gM.shadow.at(r[0].x, r[0].y);
        m.surface(pathMat(P.col), {0, 0, 1});
        emit(m, w, r, lit(c, n), 0.008);
      });
    }
  const Openness open_(w);
  constexpr double kFoot = 0.45, kDirty = 1.8;  // metres above the ground
  Shadows shadows;
  for (auto& s : w.solids) {
    const V3 e = s.hi - s.lo;
    shadows.add(s.hard && std::max({e.x, e.y, e.z}) > 0.35 ? shadowOutline(w, s) : std::vector<V3>{});
  }
  const std::vector<char> hidden = w.buried();
  const std::vector<int> round = w.roundOf();
  for (auto& s : w.solids) {
    const int rd = round[size_t(&s - w.solids.data())];
    V3 mid = (s.lo + s.hi) * 0.5;
    const size_t si = size_t(&s - w.solids.data());
    const bool tiny = w.isFine(si);
    Mesh& M = (tiny ? gM.fine : s.hard ? gM.props : gM.detail).at(mid.x, mid.y);
    const bool open = !closed(w, s);
    for (int f = 0; f < s.nf; f++) {
      auto& F = w.faces[s.f0 + f];
      if (s.hard && !open && hidden[s.f0 + f]) continue;
      const Color3 own = s.hard ? toned(w, si, F) : F.c;
      Color3 c = lit(own, F.n);
      Mat mt = s.hard ? materialOf(F) : kPlain;
      V3 along;  // planks and floor patterns follow the longest edge, walls stay level
      if (mt == kPlanks || std::fabs(F.n.z) > 0.985)
        for (int k = 0; k < F.nv; k++) {
          V3 e = w.verts[F.v0 + (k + 1) % F.nv] - w.verts[F.v0 + k];
          if (dot(e, e) > dot(along, along) * 1.02) along = e;
        }
      M.surface(mt, F.n, along);
      if (mt == kPlanks) {  // a thin beam is one plank, not a cut across several
        double a = 1e9, b = -1e9;
        for (int k = 0; k < F.nv; k++) {
          double t = dot(w.verts[F.v0 + k], M.v);
          a = std::min(a, t), b = std::max(b, t);
        }
        if (b - a < 0.16) {
          double mid = (a + b) / 2;
          M.ov = std::floor(mid * 6) / 6 + 1 / 12. - mid;
          // tri() removes whole tiles afterwards, so the shift stays exact
        }
      }
      const bool stands = s.hard && mt != kLeaf && mt != kRock;
      auto shade = [&](V3 v) {  // darker and dirtier close to the ground, and where little of the sky is seen
        const double h = v.z - w.ground(v.x, v.y);
        if (!stands) return s.hard ? 0.80 + 0.20 * clampv(h / 1.6, 0.0, 1.0) : 1.0;
        const double foot = h < kFoot ? 0.62 + 0.18 * std::max(h, 0.0) / kFoot : 0.80 + 0.20 * std::min((h - kFoot) / (kDirty - kFoot), 1.0);
        const V3 at = v + F.n * 1.2;
        return foot * (1 + (open_.at(at.x, at.y) - 1) * clampv(1.1 - h / 12, 0.0, 1.0));
      };
      if (stands && rd < 0 && !open && std::fabs(F.n.z) < 0.5) {  // a wall in strips, so that only its foot is dark
        std::vector<V3> rest(w.verts.begin() + F.v0, w.verts.begin() + F.v0 + F.nv);
        V3 m;
        double lo = 1e9, hi = -1e9;
        for (auto& v : rest) m += v * (1.0 / F.nv), lo = std::min(lo, v.z), hi = std::max(hi, v.z);
        const double g = w.ground(m.x, m.y);
        if (lo < g + 0.3 && hi > g + 1) {
          for (double z : {g + kFoot, g + kDirty, 1e9}) {
            std::vector<V3> part, above;
            for (size_t k = 0; k < rest.size(); k++) {
              const V3 A = rest[k], B = rest[(k + 1) % rest.size()];
              (A.z <= z ? part : above).push_back(A);
              if ((A.z <= z) != (B.z <= z)) part.push_back(A + (B - A) * ((z - A.z) / (B.z - A.z))), above.push_back(part.back());
            }
            for (size_t k = 1; k + 1 < part.size(); k++) {
              V3 A = part[0], B = part[k], C = part[k + 1];
              if (dot(cross(B - A, C - A), F.n) < 0) std::swap(B, C);
              const double q[3] = {shade(A), shade(B), shade(C)};
              M.tri(A, B, C, c, 255, q);
            }
            rest = std::move(above);
            if (rest.size() < 3) break;
          }
          continue;
        }
      }
      double dark[256];
      for (int k = 0; k < F.nv && k < 256; k++) dark[k] = shade(w.verts[F.v0 + k]);
      if (rd >= 0 && mt != kLeaf && mt != kRock) {  // light runs smoothly around what is round
        const Round& q = w.rounds[size_t(rd)];
        const V3 z = norm(q.b - q.a);
        const double lum = c.r + c.g + c.b + 1.0;
        if (std::fabs(dot(F.n, z)) < 0.98)
          for (int k = 0; k < F.nv && k < 256; k++) {
            const V3 o = w.verts[F.v0 + k] - q.a, out = norm(o - z * dot(o, z));
            const Color3 e = lit(own, norm(out + z * ((q.r0 - q.r1) / len(q.b - q.a))));
            dark[k] *= (e.r + e.g + e.b + 1.0) / lum;
          }
      }
      for (int k = 1; k + 1 < F.nv && k < 255; k++) {
        double q[3] = {dark[0], dark[k], dark[k + 1]};
        V3 A = w.verts[F.v0], B = w.verts[F.v0 + k], C = w.verts[F.v0 + k + 1];
        if (dot(cross(B - A, C - A), F.n) < 0) std::swap(B, C), std::swap(q[1], q[2]);
        M.tri(A, B, C, c, 255, q);
        if (open) std::swap(q[1], q[2]), M.tri(A, C, B, c, 255, q);
      }
    }
    if (!tiny) castShadow(w, shadows, int(si), gM.shadow.at(mid.x, mid.y));
  }
  for (Layer* l : {&gM.ground, &gM.shadow})
    for (auto& m : l->m)
      for (auto& part : m.part)
        for (auto& v : part) {
          const double k = open_.at(v.p[0], v.p[1]);
          for (int i = 0; i < 3; i++) v.c[i] = u8(v.c[i] * k);
        }
  buildWater(gM, w);
  gM.back.surface(kPlain, {});
  // Backdrop: two rows of distant peaks and a few clouds.
  if (w.theme.peaks > 0)
    for (int layer = 0; layer < 2; layer++) {
      const int N = 44;
      double R = layer ? 900 : 1150, H = (layer ? 130 : 230) * w.theme.peaks;
      auto h = [&](int i) { return H * (0.45 + 0.75 * hash01(i % N, layer, 21)); };
      auto P = [&](double i, double r, double z) { return V3{r * std::cos(i * 2 * kPi / N), r * std::sin(i * 2 * kPi / N), z}; };
      for (int i = 0; i < N; i++) {
        V3 a = P(i, R, -40), b = P(i + 1, R, -40), m = P(i + 0.5, R * 0.93, h(i) * 0.35),
           p = P(i + 0.2 + 0.6 * hash01(i, layer, 3), R, h(i)), l = P(i, R, h(i + N - 1) * 0.4),
           r = P(i + 1, R, h(i) * 0.4 + 0 * H);
        Color3 k = w.theme.peak, f = w.theme.fog;
        double t2 = layer ? 0.25 : 0.55;
        Color3 c{u8(k.r + (f.r - k.r) * t2), u8(k.g + (f.g - k.g) * t2), u8(k.b + (f.b - k.b) * t2)};
        auto T = [&](V3 x, V3 y, V3 z) {
          V3 n = norm(cross(y - x, z - x));
          if (dot(n, x) > 0) n = -n;
          double q = 0.88 + 0.22 * dot(n, gSun);
          gM.back.surface(kRock, n);
          gM.back.u = gM.back.u * 0.045, gM.back.v = gM.back.v * 0.045;  // whole cliffs, not pebbles
          gM.back.tri(x, y, z, {u8(c.r * q), u8(c.g * q), u8(c.b * q)});
        };
        T(a, b, m);
        T(a, m, l);
        T(b, r, m);
        T(l, m, p);
        T(m, r, p);
        if (h(i) > H * 0.8) {
          double s = 0.72;
          V3 u = l + (p - l) * s, v = m + (p - m) * s, x = r + (p - r) * s, in = P(i + 0.5, -3, 0);
          gM.back.tri(u + in, v + in, p + in, {240, 244, 250});
          gM.back.tri(v + in, x + in, p + in, {222, 230, 242});
        }
      }
    }
  gM.back.surface(kPlain, {});
  World sky;
  for (int i = 0; i < 16; i++) {
    double a = i * 2.4 + 0.5, d = 260 + 420 * hash01(i, 1, 8);
    for (int k = 0; k < 4; k++) {
      PropDef p;
      p.type = "cloud";
      p.seed = i * 10 + k + 1;
      p.scale = 20 + 16 * hash01(i, k, 9);
      p.pos = {d * std::cos(a) + (k - 1.5) * 26, d * std::sin(a) + 14 * hash01(i, k, 4), 170 + 90 * hash01(i, 2, 8)};
      addProp(sky, p);
    }
  }
  for (auto& F : sky.faces) {
    double q = 0.86 + 0.14 * F.n.z;
    for (int k = 1; k + 1 < F.nv; k++)
      gM.back.tri(sky.verts[F.v0], sky.verts[F.v0 + k], sky.verts[F.v0 + k + 1], {u8(250 * q), u8(250 * q), u8(255 * q)});
  }
  buildSky(gM, w.theme);
}
// Puts them on the graphics card, piece by piece, and then in the place of the old ones.
static void classicMake(const World& w, bool real, const Upload& up) {
  auto n = std::make_shared<ClassicMap>();
  if (!up.p) gW.free();
  if (up.p) {
    auto before = up.p->undo;
    up.p->undo = [n, before] {
      n->free();
      if (before) before();
    };
  }
  classicMeshes(*n, w, real);
  for (Layer ClassicMap::* l : {&ClassicMap::ground, &ClassicMap::props, &ClassicMap::fine, &ClassicMap::detail, &ClassicMap::shadow, &ClassicMap::water}) {
    (*n.*l).bounds();
    for (size_t i = 0; i < (*n.*l).m.size(); i++)
      if (!(*n.*l).m[i].empty()) up([n, l, i] { (*n.*l).m[i].upload(); });
  }
  up([n] { n->back.upload(); });
  if (!real) up([n] { n->sky.upload(); });
  up.take([n, uid = w.uid, real] {
    if (real) std::swap(n->sky, gW.sky);
    gW.free();
    static_cast<ClassicMap&>(gW) = std::move(*n);
    *n = {};
    gW.uid = uid;
  });
}
WorldStats worldStats() {
  return {gW.ground.triangles(), gW.props.triangles() + gW.detail.triangles(), gW.shadow.triangles(), gW.drawn};
}

static const World* gCur = nullptr;
SceneHooks gHooks;
static bool gHooked = false;
static void lookFrom(const Camera& c, double w, double h) {
  rlMatrixMode(RL_PROJECTION);
  rlLoadIdentity();
  const double n = 0.03, far = 1700, t = n * std::tan(c.fovY * kPi / 360), r = t * w / h;
  gTan = t / n, gWide = w / h;
  rlFrustum(-r, r, -t, t, n, far);
  V3 f = c.q.rot({1, 0, 0}), l = c.q.rot({0, 1, 0}), u = c.q.rot({0, 0, 1});
  float m[16] = {(float)-l.x, (float)u.x, (float)-f.x, 0, (float)-l.y, (float)u.y, (float)-f.y, 0,
                 (float)-l.z, (float)u.z, (float)-f.z, 0, 0,           0,          0,           1};
  rlMatrixMode(RL_MODELVIEW);
  rlLoadIdentity();
  rlMultMatrixf(m);
  float p[16] = {(float)(n / r),
                 0,
                 0,
                 0,
                 0,
                 (float)(n / t),
                 0,
                 0,
                 0,
                 0,
                 (float)(-(far + n) / (far - n)),
                 -1,
                 0,
                 0,
                 (float)(-2 * far * n / (far - n)),
                 0};
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 4; j++) {
      gMvp[i * 4 + j] = 0;
      for (int k = 0; k < 4; k++) gMvp[i * 4 + j] += m[i * 4 + k] * p[k * 4 + j];
    }
}
static bool visible(V3 lo, V3 hi);
}  // namespace fpv
#include "scene_real.h"
namespace fpv {
static World gOwn;
static uint32_t gOwnOf = 0;
static const World& painted(const World& w) {  // kept until another map or the other look is wanted
  World& own = gOwn;
  gOpt.game = gameLooked(w);
  uint32_t& of = gOwnOf;
  if (!gOpt.game || w.light.empty()) {
    if (of) own = {}, of = 0;
    return w;
  }
  if (of != w.uid) own = gameLook(w), of = w.uid;
  return own;
}
std::shared_ptr<ScenePrep> newScene() {
  if (gHooks.prepare)
    if (auto p = gHooks.prepare()) return p;
  auto p = std::make_shared<ScenePrep>();
  p->work = [](ScenePrep& s, const World& w) {
    const bool game = gameLooked(w);
    const Upload up{&s};
    auto look = game && !w.light.empty() ? std::make_shared<World>(gameLook(w)) : nullptr;
    const World& v = look ? *look : w;
    const bool real = lowMake(v, game, up);
    if (s.stop) return;
    real || v.light.empty() ? classicMake(v, real, up) : classicMake(gameLook(v), false, up);
    up.take([look, uid = w.uid, own = v.uid] {
      if (look) gOwn = std::move(*look), gOwnOf = uid;
      gW.uid = own;
    });
  };
  return p;
}
void keepPainted(World&& own, uint32_t of) { gOwn = std::move(own), gOwnOf = of; }
bool uploadScene(ScenePrep& p, double ms, bool take) {
  if (p.at < p.gl.size() || (take && !p.last.empty())) {
    rlDrawRenderBatchActive();
    if (!gW.shader) loadShader();
    const auto t0 = std::chrono::steady_clock::now();
    while (p.at < p.gl.size()) {
      p.gl[p.at](), p.gl[p.at] = {}, p.at++;
      if (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() >= ms) break;
    }
    if (take && p.at == p.gl.size()) {
      for (auto& f : p.last) f();
      p.last.clear(), p.undo = {};
    }
    rlDisableVertexArray(), rlDisableVertexBuffer(), rlActiveTextureSlot(0), rlDisableTexture();
    rlDisableShader(), rlEnableColorBlend(), rlDisableDepthTest();
  }
  return p.at == p.gl.size();
}
bool sceneHas(const World& w) {
  const World& v = painted(w);
  return gHooks.prepare ? gHooks.has(v) : gW.uid == v.uid;
}
void dropScene(ScenePrep& p) {
  p.stop = true;
  if (p.undo) p.undo();
  p.undo = {}, p.gl.clear(), p.last.clear(), p.at = 0;
}
void beginScene(const Camera& c, int w, int h, const World& real) {
  const World& world = painted(real);
  if (gHooks.begin) rlDrawRenderBatchActive();
  gHooked = gHooks.begin && gHooks.begin(c, w, h, world);
  if (!gW.shader) loadShader();
  if (gW.uid != world.uid && !gHooked) {
    const Upload now;
    // Without its pictures a photographic map gets the game look.
    const bool real = lowMake(world, gOpt.game, now);
    real || world.light.empty() ? classicMake(world, real, now) : classicMake(gameLook(world), false, now);
    gW.uid = world.uid;
  }
  gSun = world.theme.sun;
  gCur = &world;
  gEye = c.pos;
  auto& T = world.theme;
  rlViewport(0, 0, w, h);
  rlClearColor(T.fog.r, T.fog.g, T.fog.b, 255);
  rlClearScreenBuffers();
  rlEnableDepthTest();
  rlDisableBackfaceCulling();
  rlSetTexture(rlGetTextureIdDefault());
  lookFrom(c, w, h);
}
static void setMaterial(double fogDist, double fogMax, double bias, double drift = 0, bool sky = false) {
  rlEnableShader(gW.shader);
  Matrix M{};
  float* d = gMvp;
  M.m0 = d[0], M.m1 = d[1], M.m2 = d[2], M.m3 = d[3], M.m4 = d[4], M.m5 = d[5], M.m6 = d[6], M.m7 = d[7];
  M.m8 = d[8], M.m9 = d[9], M.m10 = d[10], M.m11 = d[11], M.m12 = d[12], M.m13 = d[13], M.m14 = d[14], M.m15 = d[15];
  rlSetUniformMatrix(gW.mvp, M);
  float e[3] = {(float)gEye.x, (float)gEye.y, (float)gEye.z};
  if (sky) e[0] = e[1] = e[2] = 0;  // always around the viewer
  float p[4] = {(float)fogDist, (float)fogMax, (float)bias, (float)drift};
  auto& F = gCur->theme.fog;
  float f[4] = {F.r / 255.f, F.g / 255.f, F.b / 255.f, gOpt.textures ? 1.15f : 0.f};
  rlSetUniform(gW.eye, e, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform(gW.fog, f, RL_SHADER_UNIFORM_VEC4, 1);
  rlSetUniform(gW.params, p, RL_SHADER_UNIFORM_VEC4, 1);
  float s[3] = {(float)gSun.x, (float)gSun.y, (float)gSun.z};
  rlSetUniform(gW.sun, s, RL_SHADER_UNIFORM_VEC3, 1);
}
static bool visible(V3 lo, V3 hi) {  // box against the view frustum, in camera-relative coordinates
  lo = lo - gEye;
  hi = hi - gEye;
  const float* m = gMvp;
  for (int ax = 0; ax < 2; ax++)
    for (int s = -1; s <= 1; s += 2) {
      double a[4];
      for (int i = 0; i < 4; i++) a[i] = m[i * 4 + 3] + s * m[i * 4 + ax];
      if (a[0] * (a[0] > 0 ? hi.x : lo.x) + a[1] * (a[1] > 0 ? hi.y : lo.y) + a[2] * (a[2] > 0 ? hi.z : lo.z) + a[3] < 0)
        return false;
    }
  const double w[3] = {m[3], m[7], m[11]};
  return w[0] * (w[0] > 0 ? hi.x : lo.x) + w[1] * (w[1] > 0 ? hi.y : lo.y) + w[2] * (w[2] > 0 ? hi.z : lo.z) > 0;
}
static void drawLayer(Layer& l, double range = 1e9) {
  static std::vector<size_t> show;
  show.clear();
  for (size_t i = 0; i < l.m.size(); i++) {
    if (!l.m[i].count || !visible(l.lo[i], l.hi[i])) continue;
    double dx = std::max({l.lo[i].x - gEye.x, gEye.x - l.hi[i].x, 0.0}),
           dy = std::max({l.lo[i].y - gEye.y, gEye.y - l.hi[i].y, 0.0});
    if (dx * dx + dy * dy > range * range) continue;
    show.push_back(i);
    gW.drawn += l.m[i].count / 3;
  }
  auto away = [&](size_t i) {  // near ones first: what they hide is never painted
    return std::hypot(std::max({l.lo[i].x - gEye.x, gEye.x - l.hi[i].x, 0.0}),
                      std::max({l.lo[i].y - gEye.y, gEye.y - l.hi[i].y, 0.0}));
  };
  std::sort(show.begin(), show.end(), [&](size_t a, size_t b) { return away(a) < away(b); });
  rlActiveTextureSlot(0);
  for (int t = 0; t < 3; t++) {
    rlEnableTexture(gW.tex[t]);
    for (size_t i : show) l.m[i].draw(t);
  }
}
static double gClockAt = -1;
void sceneClockAt(double s) { gClockAt = s; }
double sceneClock() {
  static const auto t0 = std::chrono::steady_clock::now();
  return gClockAt >= 0 ? gClockAt : std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}
static double seconds() { return sceneClock(); }
static void drawLowWater(const World& w) {
  setMaterial(w.theme.fogDist, 0.95, 0, std::fmod(seconds() * 0.012, 5.0));
  for (int t = 0; t < 3; t++) rlEnableTexture(gW.tex[t]), gW.back.draw(t);
  drawLayer(gW.water);
  rlDisableTexture();
  rlDisableShader();
}
void drawWorld(const Gate* gate) {
  const World& w = *gCur;
  if (gHooked) {
    gHooks.draw();
    if (gate) drawCheckpoint(*gate, 1);
    return;
  }
  rlDrawRenderBatchActive();
  double fd = w.theme.fogDist;
  gW.drawn = 0;
  if (gR.ok && gR.uid == w.uid) {
    lowDraw(w);
    if (w.waterZ > -1e8) drawLowWater(w);
    if (gate) drawCheckpoint(*gate, 1);
    return;
  }
  setMaterial(fd, 0.92, 0);
  rlEnableBackfaceCulling();
  drawLayer(gW.props, gOpt.range < 1 ? 700 * gOpt.range : 1e9);
  drawLayer(gW.fine, 28);
  if (gOpt.detail) drawLayer(gW.detail, 55 * gOpt.range);
  rlDisableBackfaceCulling();
  setMaterial(fd, 0.92, 2.5e-6);
  if (gOpt.shadows) drawLayer(gW.shadow, 330 * gOpt.range);  // with the paths, on top of the ground, so before it
  setMaterial(fd, 0.92, 0);
  drawLayer(gW.ground);
  setMaterial(2500, 0.6, 0);
  for (int t = 0; t < 3; t++) {
    rlEnableTexture(gW.tex[t]);
    gW.back.draw(t);
  }
  setMaterial(1, 0, 0, 0, true);  // the sky last, only where nothing else is
  gW.sky.draw(0);
  setMaterial(fd, 0.95, 0, w.waterZ > -1e8 ? std::fmod(seconds() * 0.012, 5.0) : 0);  // ripples drift slowly
  drawLayer(gW.water);
  rlDisableTexture();
  rlDisableShader();
  if (gate) drawCheckpoint(*gate, 1);
}
// Panes and arrows are smooth shapes computed per pixel, so they stay clean at any size.
static struct {
  unsigned id = 0;
  int locs[32], box = -1;
} gGlow;
static void glowShader(float hy, float hz, float mode, float time) {
  if (!gGlow.id) {
    bool es = rlGetVersion() == RL_OPENGL_ES_20 || rlGetVersion() == RL_OPENGL_ES_30;
    std::string v = es ? "#version 100\nprecision highp float;\n#define IN attribute\n#define OUT varying\n"
                       : "#version 330\n#define IN in\n#define OUT out\n";
    std::string f =
        es ? "#version 100\n#extension GL_OES_standard_derivatives : enable\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp "
             "float;\n#else\nprecision mediump float;\n#endif\n#define IN varying\n#define COL gl_FragColor\n"
           : "#version 330\n#define IN in\nout vec4 COL;\n#define SMOOTH\n";
    v += "IN vec3 vertexPosition;IN vec2 vertexTexCoord;IN vec4 vertexColor;uniform mat4 mvp;OUT vec2 t;OUT vec4 c;"
         "void main(){t=vertexTexCoord;c=vertexColor;gl_Position=mvp*vec4(vertexPosition,1.0);}";
    f += R"(IN vec2 t;IN vec4 c;uniform vec4 box;
float seg(vec2 p,vec2 a,vec2 b){vec2 d=b-a;return length(p-a-d*clamp(dot(p-a,d)/dot(d,d),0.0,1.0));}
float wide(float d){
#if defined(SMOOTH) || defined(GL_OES_standard_derivatives)
return max(fwidth(d),1e-4);
#else
return 0.03;
#endif
}
void main(){
 if(box.z>3.5){ // pane in the shape of its opening: t.x is the distance to the edge, below 0 inside
  float u=box.x,d=t.x,line=u*0.022,e=abs(d+line)-line,w=wide(e);
  float frame=smoothstep(w,-w,e),inside=smoothstep(w,-w,d),glow=exp(-abs(d+line)*7.0/u)*(d<0.0?0.42:0.22);
  float sweep=0.07*pow(0.5+0.5*sin((t.y/u)*2.2-box.w*2.4),6.0);
  COL=vec4(mix(c.rgb,vec3(1.0),frame*0.45),c.a*max(frame,inside*(0.085+sweep)+glow)*(1.0-smoothstep(0.1,0.24,d/u)));
 }else if(box.z>2.5){ // a ball of light
  float r=length(t),a=exp(-r*r*5.0)*(1.0-smoothstep(0.6,1.0,r));
  COL=vec4(mix(c.rgb,vec3(1.0),a*a*0.6),c.a*a);
 }else if(box.z>1.5){ // dot with a dark rim, readable against the sky as well
  float r=length(t),w=wide(r),a=1.0-smoothstep(1.0-w,1.0,r),b=1.0-smoothstep(0.72-w,0.72+w,r);
  COL=vec4(c.rgb*b,c.a*a*mix(0.45,1.0,b));
 }else if(box.z<0.5){ // arrow: a rounded chevron, bright at the tip and fading along its wings
  vec2 p=vec2(abs(t.x),t.y);
  float d=seg(p,vec2(0.0,0.42),vec2(0.62,-0.20))-0.115,w=wide(d);
  float body=smoothstep(w,-w,d),halo=exp(-max(d,0.0)*7.0)*0.34*smoothstep(1.0,0.55,length(t));
  float along=smoothstep(-0.36,0.5,t.y);
  vec3 k=mix(c.rgb,vec3(1.0),body*(0.15+0.45*along)*smoothstep(0.0,-0.115,d));
  COL=vec4(k,c.a*max(body*mix(0.55,1.0,along),halo));
 }else{ // pane: rounded frame of light, a faint fill and a slow sweep
  vec2 h=box.xy;float r=min(h.x,h.y)*0.12,u=min(h.x,h.y);
  vec2 q=abs(t)-h+r;float d=length(max(q,0.0))+min(max(q.x,q.y),0.0)-r;
  float line=u*0.022,e=abs(d+line)-line,w=wide(e);
  float frame=smoothstep(w,-w,e),inside=smoothstep(w,-w,d);
  float glow=exp(-abs(d+line)*7.0/u)*(d<0.0?0.42:0.22);
  float sweep=0.07*pow(0.5+0.5*sin((t.y/u)*2.2-box.w*2.4),6.0);
  float a=max(frame,inside*(0.085+sweep)+glow);
  COL=vec4(mix(c.rgb,vec3(1.0),frame*0.45),c.a*a);
 }})";
    gGlow.id = rlLoadShaderCode(v.c_str(), f.c_str());
    for (int& l : gGlow.locs) l = -1;
    gGlow.locs[RL_SHADER_LOC_VERTEX_POSITION] = rlGetLocationAttrib(gGlow.id, "vertexPosition");
    gGlow.locs[RL_SHADER_LOC_VERTEX_TEXCOORD01] = rlGetLocationAttrib(gGlow.id, "vertexTexCoord");
    gGlow.locs[RL_SHADER_LOC_VERTEX_COLOR] = rlGetLocationAttrib(gGlow.id, "vertexColor");
    gGlow.locs[RL_SHADER_LOC_MATRIX_MVP] = rlGetLocationUniform(gGlow.id, "mvp");
    gGlow.box = rlGetLocationUniform(gGlow.id, "box");
  }
  rlDrawRenderBatchActive();
  rlDisableDepthMask();
  rlDisableBackfaceCulling();
  rlSetShader(gGlow.id, gGlow.locs);
  rlEnableShader(gGlow.id);
  float b[4] = {hy, hz, mode, time};
  rlSetUniform(gGlow.box, b, RL_SHADER_UNIFORM_VEC4, 1);
}
static void glowDone() {
  rlDrawRenderBatchActive();
  rlSetShader(rlGetShaderIdDefault(), rlGetShaderLocsDefault());
  rlEnableBackfaceCulling();
  rlEnableDepthMask();
}
static void glowQuad(V3 c, V3 x, V3 y, float tx, float ty, Color3 k, float al) {
  static const float q[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
  rlCheckRenderBatchLimit(6);
  rlBegin(RL_TRIANGLES);
  for (auto& v : q) {
    col(k, al);
    rlTexCoord2f(v[0] * tx, v[1] * ty);
    vtx(c + x * v[0] + y * v[1]);
  }
  rlEnd();
}
static const Color3 kGo{44, 255, 104};
// A pane of green light in the opening. strength fades it, grow opens it up when it was just passed.
// Rings from the middle to a little outside of the rim, each corner with its distance to the edge.
struct RimMesh {
  static constexpr int kRings = 10;
  std::vector<std::array<float, 2>> rim;
  std::vector<std::array<float, 3>> v;  // side, up, distance; ring after ring
  float half = 1;
};
static const RimMesh& rimMesh(const Gate& g) {
  static RimMesh keep[6];
  static int next = 0;
  for (auto& k : keep)
    if (k.rim == g.rim) return k;
  RimMesh& m = keep[next++ % 6];
  m.rim = g.rim, m.v.clear();
  static const float at[RimMesh::kRings] = {0, .3f, .55f, .74f, .86f, .93f, .97f, 1, 1.08f, 1.25f};
  auto edge = [&](float x, float y) {
    float d = 1e9f;
    for (size_t i = 0, j = m.rim.size() - 1; i < m.rim.size(); j = i++) {
      const float ax = m.rim[j][0], ay = m.rim[j][1], ex = m.rim[i][0] - ax, ey = m.rim[i][1] - ay;
      const float k = clampv(((x - ax) * ex + (y - ay) * ey) / std::max(ex * ex + ey * ey, 1e-9f), 0.f, 1.f);
      d = std::min(d, std::hypot(x - ax - ex * k, y - ay - ey * k));
    }
    return d;
  };
  m.half = std::min(edge(0, 0), 4.f);
  // Long straight edges get points in between, so that the distance is right along them as well.
  std::vector<std::array<float, 2>> p;
  for (size_t i = 0; i < m.rim.size(); i++) {
    const auto &a = m.rim[i], &b = m.rim[(i + 1) % m.rim.size()];
    const int n = std::max(1, (int)std::ceil(std::hypot(b[0] - a[0], b[1] - a[1]) / (m.half * .35f)));
    for (int k = 0; k < n; k++) p.push_back({a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n});
  }
  for (int q = 0; q < RimMesh::kRings; q++)
    for (auto& c : p) {
      const float x = c[0] * at[q], y = c[1] * at[q];
      m.v.push_back({x, y, q == 7 ? 0.f : edge(x, y) * (q < 7 ? -1.f : 1.f)});
    }
  return m;
}
void drawCheckpoint(const Gate& g, float strength, float grow) {
  if (!g.rim.empty()) {
    const RimMesh& m = rimMesh(g);
    const int n = int(m.v.size()) / RimMesh::kRings;
    const V3 o = g.c + g.dir() * g.deep, x = g.side() * (1 + grow), y = g.up() * (1 + grow);
    glowShader(m.half, m.half, 4, (float)std::fmod(seconds(), 1000.0));
    for (int q = 0; q + 1 < RimMesh::kRings; q++)
      for (int i = 0; i < n; i++) {
        const int j = (i + 1) % n, a = q * n + i, b = q * n + j, c = b + n, d = a + n;
        rlCheckRenderBatchLimit(6);
        rlBegin(RL_TRIANGLES);
        for (int k : {a, b, c, a, c, d}) {
          col(kGo, strength);
          rlTexCoord2f(m.v[k][2], m.v[k][1]);
          vtx(o + x * m.v[k][0] + y * m.v[k][1]);
        }
        rlEnd();
      }
    return glowDone();
  }
  const double y = g.w / 2 * (1 + grow), z = g.h / 2 * (1 + grow), m = 1.25;
  glowShader((float)y, (float)z, 1, (float)std::fmod(seconds(), 1000.0));
  glowQuad(g.c, g.side() * (y * m), g.up() * (z * m), float(y * m), float(z * m), kGo, strength);
  glowDone();
}
void drawBeacons(const std::vector<V3>& at, double pixel) {
  glowShader(1, 1, 2, 0);
  rlDisableDepthTest();
  for (auto& p : at) {
    const V3 e = p - gEye;
    const double away = len(e), size = std::max(0.24, away * pixel * 6.5), al = clampv((away - 3) / 4, 0.0, 1.0);
    if (al <= 0) continue;
    const V3 v = e * (1 / away);
    V3 x = cross(v, V3{0, 0, 1});
    x = len(x) > 1e-3 ? norm(x) : V3{1, 0, 0};
    glowQuad(p, x * size, cross(x, v) * size, 1, 1, {255, 255, 255}, float(al * 0.92));
  }
  glowDone();
  rlEnableDepthTest();
}
void drawGlows(const std::vector<Glow>& v) {
  if (v.empty()) return;
  glowShader(1, 1, 3, 0);
  for (auto& g : v) {
    const V3 e = g.p - gEye;
    V3 x = cross(e, V3{0, 0, 1});
    x = len(x) > 1e-3 ? norm(x) : V3{1, 0, 0};
    glowQuad(g.p, x * g.size, norm(cross(x, e)) * g.size, 1, 1, g.c, g.a);
  }
  glowDone();
}
// Chevrons drifting along the flying line, always turned so that the pilot can read them. They run
// on through the checkpoint, fainter, to show where the course goes next. gate: length of the first leg.
void drawArrows(const std::vector<V3>& line, const V3& pos, double spacing, double reach, double gate, double scale) {
  if (line.size() < 2) return;
  size_t at = 0;
  double bd = 1e18, s = 0;
  std::vector<double> way{0};
  for (size_t i = 1; i < line.size(); i++) way.push_back(way.back() + len(line[i] - line[i - 1]));
  for (size_t i = 0; i < line.size() && way[i] <= gate; i++) {
    V3 d = line[i] - pos;
    if (dot(d, d) < bd) bd = dot(d, d), at = i;
  }
  s = way[at];
  const double s0 = s, end = std::max(s0 + reach, gate + spacing * 9);
  double next = (std::ceil(s0 / spacing) + std::fmod(seconds() * 0.8, 1.0) - 1) * spacing;
  while (next < s0) next += spacing;
  // Once faintly through walls, then in full where nothing is in the way.
  const size_t at0 = at;
  const double next0 = next;
  for (int through = 1; through >= 0; through--) {
    next = next0, s = s0;
    glowShader(1, 1, 0, 0);
    if (through) rlDisableDepthTest();
    for (size_t i = at0 + 1; i < line.size() && s < end; i++) {
      V3 a = line[i - 1], d = line[i] - a;
      double l = way[i] - way[i - 1];
      if (l < 1e-6) continue;
      for (; next < way[i]; next += spacing) {
        V3 c = a + d * ((next - way[i - 1]) / l), e = c - gEye;
        double away = len(e), size = std::min(spacing * 0.14, std::max(spacing * 0.055, away * 0.010)) * scale;
        double al = clampv((away - spacing * 0.5) / (spacing * 0.6), 0.0, 1.0) * clampv((end - next) / (spacing * 3), 0.0, 1.0);
        al *= clampv(0.75 + away / 40, 0.0, 1.0) * (through ? 0.28 : 1.0);
        const double lightUp = clampv((away - 8) / 50, 0.0, 0.5);  // far ones glow brighter
        if (al <= 0.02 || away < 0.01) continue;
        V3 v = e * (1 / away), dir = d * (1 / l), t = dir - v * dot(dir, v), up = V3{0, 0, 1} - v * v.z;
        t += up * (dot(dir, v) >= 0 ? 0.4 : -0.4);  // straight ahead reads as up
        if (len(t) < 1e-6) continue;
        t = norm(t);
        glowQuad(c, cross(v, t) * size, t * size, 1, 1,
                 {u8(kGo.r + (255 - kGo.r) * lightUp), 255, u8(kGo.b + (255 - kGo.b) * lightUp)}, (float)al);
      }
      s = way[i];
    }
    glowDone();
    rlEnableDepthTest();
  }
}
void drawTrail(const std::deque<TrailPoint>& v, float now, float life, double width, Color3 k) {
  if (v.size() < 2) return;
  rlDrawRenderBatchActive();
  rlDisableTexture();
  rlSetTexture(rlGetTextureIdDefault());
  rlDisableDepthMask();
  rlDisableBackfaceCulling();
  V3 pl, pr;
  float pa = 0;
  bool have = false;
  for (size_t i = 0; i < v.size(); i++) {
    const V3 d = v[std::min(i + 1, v.size() - 1)].p - v[i ? i - 1 : 0].p, e = v[i].p - gEye;
    const double away = len(e);
    V3 side = cross(d, e);
    const double l = len(side);
    if (l < 1e-6 * std::max(1.0, away) || len(d) > 20) {  // seen end on, or a new start
      have = false;
      continue;
    }
    // Never thinner than about a pixel and a half, so that it can be followed from afar.
    side = side * (std::max(width, away * 0.0016) / l);
    const float age = clampv((now - v[i].t) / life, 0.f, 1.f);
    const float a = 0.42f * (1 - age) * (1 - age) * (float)clampv((away - 0.8) / 2, 0.0, 1.0);
    const V3 L = v[i].p + side, R = v[i].p - side;
    if (have) {
      rlCheckRenderBatchLimit(6);
      rlBegin(RL_TRIANGLES);
      col(k, pa), vtx(pl), vtx(pr);
      col(k, a), vtx(L);
      vtx(L);
      col(k, pa), vtx(pr);
      col(k, a), vtx(R);
      rlEnd();
    }
    pl = L, pr = R, pa = a, have = true;
  }
  rlDrawRenderBatchActive();
  rlEnableBackfaceCulling();
  rlEnableDepthMask();
}
bool toScreen(const Camera& c, const V3& p, int w, int h, float& x, float& y) {
  const V3 r = c.q.conj().rot(p - c.pos);
  if (r.x < 0.05) return false;
  const double f = h / 2.0 / std::tan(c.fovY * kPi / 360);
  x = float(w / 2.0 - r.y / r.x * f), y = float(h / 2.0 - r.z / r.x * f);
  return x > -w && x < 2 * w && y > -h && y < 2 * h;
}
void drawGroundShadow(const V3& p, double r) {  // small shadow below a quad, helps to judge height
  const World& w = *gCur;
  double g = w.ground(p.x, p.y), h = p.z - g;
  if (h > 25 || g < w.waterZ) return;
  double al = 0.42 * (1 - h / 25), R = r * (1 + h * 0.05);
  V3 c = p - gSun * (std::max(h, 0.0) / gSun.z);
  rlDrawRenderBatchActive();
  rlDisableDepthMask();
  rlCheckRenderBatchLimit(48);
  rlBegin(RL_TRIANGLES);
  col({20, 28, 40}, (float)al);
  auto P = [&](double x, double y) { return V3{x, y, w.ground(x, y) + 0.02 + 0.002 * len(p - gEye)}; };
  for (int i = 0; i < 12; i++) {
    double a = i * kPi / 6, b = (i + 1) * kPi / 6;
    vtx(P(c.x, c.y));
    vtx(P(c.x + R * std::cos(a), c.y + R * std::sin(a)));
    vtx(P(c.x + R * std::cos(b), c.y + R * std::sin(b)));
  }
  rlEnd();
  rlDrawRenderBatchActive();
  rlEnableDepthMask();
}
static struct {
  unsigned id = 0;
  int mvp, model, sun, top, low, fog, scale, fade, edge, shift;
} gQ;
static void loadQuadShader() {
  bool es = rlGetVersion() == RL_OPENGL_ES_20 || rlGetVersion() == RL_OPENGL_ES_30;
  std::string v = es ? "#version 100\nprecision highp float;\n#define IN attribute\n#define OUT varying\n"
                     : "#version 330\n#define IN in\n#define OUT out\n";
  std::string f = es ? "#version 100\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump "
                       "float;\n#endif\n#define IN varying\n#define COL gl_FragColor\n"
                     : "#version 330\n#define IN in\nout vec4 COL;\n";
  v += R"(IN vec3 vertexPosition;IN vec2 vertexTexCoord;IN vec3 vertexNormal;IN vec4 vertexColor;IN vec4 vertexTangent;
uniform mat4 mvp;uniform mat4 model;uniform vec2 shift;OUT vec4 c;OUT vec4 m;OUT vec2 t;OUT vec3 n;OUT vec3 d;
void main(){vec4 p=model*vec4(vertexPosition,1.0);d=p.xyz;n=(model*vec4(vertexNormal,0.0)).xyz;c=vertexColor;m=vertexTangent;
t=vertexTexCoord*1000.0;gl_Position=mvp*p;gl_Position.xy+=shift*gl_Position.w;})";
  // Reflections come from the sky gradient and the sun, so parts light up as the quad turns.
  f +=
      R"(IN vec4 c;IN vec4 m;IN vec2 t;IN vec3 n;IN vec3 d;uniform vec3 sun;uniform vec3 top;uniform vec3 low;uniform vec4 fog;uniform float scale;uniform float show;uniform vec4 edge;
vec3 sky(vec3 r,float g){float w=mix(0.55,0.06,g);vec3 up=mix(low,top,clamp(r.z*1.6,0.0,1.0));vec3 gr=vec3(0.23,0.25,0.17)+0.12*low;
return mix(gr*(1.0+0.4*r.z),up,smoothstep(-w,w,r.z));}
void main(){if(edge.a>0.0){COL=edge;return;}vec3 N=normalize(n),V=normalize(-d);if(dot(N,V)<0.0)N=-N;vec3 b=c.rgb;float me=m.x,g=m.y,dist=length(d);
float fade=clamp(1.6-dist/scale,0.0,1.0);
if(m.z>0.15&&m.z<0.35){vec2 q=t/1.5;float k=mod(floor(q.x)+floor(q.y),4.0);float w=k<2.0?1.0:0.0;vec2 e=fract(q)-0.5;
float r=w>0.5?e.y:e.x;float s=w>0.5?abs(V.x+N.x*0.3):abs(V.y+N.y*0.3);b*=mix(1.0,(0.62+0.75*w)*(1.25-1.8*r*r)*(0.75+0.7*s),fade);g*=mix(1.0,0.9+0.1*w,fade);}
else if(m.z>0.35&&m.z<0.4){float s=abs(fract((t.x+t.y)/22.0)-0.5)*22.0;b*=mix(1.0,mix(0.07,1.0,smoothstep(5.0,5.4,s)),fade);}
else if(m.z>0.4&&m.z<0.6){float s=sin(t.x*3.0+t.y*2.0)*sin(t.y*3.0-t.x*2.0);b*=1.0+0.35*s*fade;}
else if(m.z>0.7){b*=1.0+0.10*sin(d.z*9000.0)*fade;}
vec3 R=reflect(-V,N);float nl=max(dot(N,sun),0.0),nv=max(dot(N,V),0.0),rl=max(dot(R,sun),0.0);
float ao=m.w*m.w*0.35+m.w*0.65;vec3 amb=mix(vec3(0.30,0.31,0.28),low*0.45+top*0.35,0.5+0.5*N.z)*ao;nl*=smoothstep(0.02,0.55,m.w);rl*=smoothstep(0.1,0.6,m.w);
vec3 F0=mix(vec3(0.045),b,me);vec3 F=F0+(vec3(1.0)-F0)*pow(1.0-nv,5.0)*g*0.8;
float sh=mix(10.0,420.0,g*g*g);vec3 S=F*sky(R,g)*(0.35+0.95*g)*(0.15+0.85*ao)+(F+0.05)*pow(rl,sh)*(0.4+5.0*g*g)*step(0.001,nl);
vec3 o=b*(1.0-0.85*me)*(amb+vec3(1.02,0.96,0.86)*nl)+S*vec3(1.05,1.02,0.98);
float x=dist/fog.w;x=(1.0-exp(-x*x))*0.92;
COL=vec4(mix(o,fog.rgb,x),clamp(c.a+dot(S,vec3(0.4))*step(c.a,0.99),0.0,1.0)*show);})";
  gQ.id = rlLoadShaderCode(v.c_str(), f.c_str());
  auto L = [](const char* n) { return rlGetLocationUniform(gQ.id, n); };
  gQ.mvp = L("mvp"), gQ.model = L("model"), gQ.sun = L("sun"), gQ.top = L("top"), gQ.low = L("low"), gQ.fog = L("fog"),
  gQ.scale = L("scale"), gQ.fade = L("show"), gQ.edge = L("edge"), gQ.shift = L("shift");
}
static Matrix toMatrix(const float* d) {
  Matrix M{};
  M.m0 = d[0], M.m1 = d[1], M.m2 = d[2], M.m3 = d[3], M.m4 = d[4], M.m5 = d[5], M.m6 = d[6], M.m7 = d[7];
  M.m8 = d[8], M.m9 = d[9], M.m10 = d[10], M.m11 = d[11], M.m12 = d[12], M.m13 = d[13], M.m14 = d[14], M.m15 = d[15];
  return M;
}
static void modelAt(V3 pos, Quat q, double k = 1) {
  V3 x = q.rot({k, 0, 0}), y = q.rot({0, k, 0}), z = q.rot({0, 0, k}), p = pos - gEye;
  float m[16] = {(float)x.x, (float)x.y, (float)x.z, 0, (float)y.x, (float)y.y, (float)y.z, 0,
                 (float)z.x, (float)z.y, (float)z.z, 0, (float)p.x, (float)p.y, (float)p.z, 1};
  rlSetUniformMatrix(gQ.model, toMatrix(m));
}
// While one picture is exposed a fast blade passes several times and becomes a veil.
static double blurred(double w) { return clampv((w - 110) / 330, 0.0, 1.0); }
// The veil has the density that the blades really cover at each distance from the hub, and is brighter where they catch the
// light.
static void rotorDisc(const DrawQuad& d, int i, V3 c, Quat q, int level, double size) {
  const QuadParams& p = *d.p;
  const int left = p.blades - d.bladesLost[i], n = level == 0 ? 32 : level == 1 ? 18 : 10;
  const double k = blurred(d.rotorW[i]), R = p.propD / 2 * size;
  if (k <= .01 || left <= 0) return;
  static const double at[5] = {.13, .30, .55, .85, 1};
  const Color3 tone = lit(painted(p.config, 3, propSold(p)), {0, 0, 1});
  const V3 v = q.conj().rot(gEye - c);
  const double glint = std::atan2(v.y, v.x) + kPi / 2;
  rlDrawRenderBatchActive();
  auto P = [&](int r, int s) {
    const double a = 2 * kPi * s / n, x = at[r], cover = left * chordAt(x, p.frame.ducted) / (2 * kPi * x);
    const double g = std::pow(std::fabs(std::cos(a - glint)), 6);
    const Color3 b{u8(tone.r + (255 - tone.r) * g * .4), u8(tone.g + (255 - tone.g) * g * .4),
                   u8(tone.b + (255 - tone.b) * g * .4)};
    col(b, (d.ghost > 0 ? d.ghost : 1) * float(k * std::min(.42, cover * .62) * (r == 4 ? .5 : 1) * (.85 + .5 * g)));
    vtx(c + q.rot({R * x * std::cos(a), R * x * std::sin(a), R * x * .03}));
  };
  for (int r = 0; r + 1 < (level == 2 ? 5 : 5); r++) {
    rlCheckRenderBatchLimit(6 * n);
    rlBegin(RL_TRIANGLES);
    for (int s = 0; s < n; s++) P(r, s), P(r + 1, s), P(r + 1, s + 1), P(r, s), P(r + 1, s + 1), P(r, s + 1);
    rlEnd();
  }
  rlDrawRenderBatchActive();
}
static QuadModel& modelOf(const QuadParams& p, int level) {
  static std::map<std::string, QuadModel> cache;
  std::string key = p.config.frame + "/" + p.config.motor + "/" + p.config.prop + "/" + p.config.battery + "/" +
                    std::to_string((int)p.config.cameraTilt) + "/" + std::to_string(level);
  for (int k : p.config.paint) key += "/" + std::to_string(k);
  auto it = cache.find(key);
  if (it != cache.end()) return it->second;
  if (cache.size() > 30) {
    for (auto& [k, m] : cache)
      for (auto* x : {&m.body, &m.arm[0], &m.arm[1], &m.arm[2], &m.arm[3], &m.bell, &m.blade[0], &m.blade[1], &m.hub, &m.shape}) x->free();
    cache.clear();
  }
  static const double fine[3] = {1, .5, .25};
  buildModel(cache[key], p, fine[level]);
  return cache[key];
}
static bool gClose = false;  // the preview shows every screw on every graphics level
void drawQuadModel(const DrawQuad& d) {
  const QuadParams& p = *d.p;
  // Width of the edge: about a pixel and a half at 720 lines. One that is so small that it would be a dot grows up to twice.
  const double far = len(d.pos - gEye), tall = far * gTan, px = .0042;
  const double size = d.line > 0 ? clampv(.022 * tall / p.radius, 1., 2.) : 1;
  const double away = far / (p.radius * size);  // three models: close, across the room, a dot in the sky
  const int level = away > 45 ? 2 : away > 11 || (!gHooked && !gClose) ? 1 : 0;
  if (!gQ.id) loadQuadShader();
  QuadModel& M = modelOf(p, level);
  QuadModel* shape = d.line > 0 ? &modelOf(p, 2) : nullptr;
  rlDrawRenderBatchActive();
  rlEnableShader(gQ.id);
  rlSetUniformMatrix(gQ.mvp, toMatrix(gMvp));
  auto& th = gCur->theme;
  auto rgb = [](int loc, Color3 c) {
    float v[3] = {c.r / 255.f, c.g / 255.f, c.b / 255.f};
    rlSetUniform(loc, v, RL_SHADER_UNIFORM_VEC3, 1);
  };
  auto fade = [](float f) { rlSetUniform(gQ.fade, &f, RL_SHADER_UNIFORM_FLOAT, 1); };
  float sun[3] = {(float)gSun.x, (float)gSun.y, (float)gSun.z},
        fog[4] = {th.fog.r / 255.f, th.fog.g / 255.f, th.fog.b / 255.f, (float)th.fogDist}, sc = float(p.radius * 7);
  if (d.ghost > 0) fog[0] = 0.30f, fog[1] = 0.86f, fog[2] = 1, fog[3] = std::max(0.05f, (float)far / .85f);
  rlSetUniform(gQ.sun, sun, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform(gQ.fog, fog, RL_SHADER_UNIFORM_VEC4, 1);
  rlSetUniform(gQ.scale, &sc, RL_SHADER_UNIFORM_FLOAT, 1);
  rgb(gQ.top, th.skyTop), rgb(gQ.low, th.skyLow);
  const V3 o = -p.com, O = d.pos + d.q.rot(o * size);
  Quat aq[4];
  double D[4];
  for (int i = 0; i < 4; i++) {
    const V3 m = p.motorPos[i];
    D[i] = std::hypot(m.x - o.x, m.y - o.y);
    D[i] *= size;
    aq[i] = d.q * Quat::axis({0, 0, 1}, std::atan2(m.y - o.y, m.x - o.x)) * Quat::axis({0, 1, 0}, d.armBend[i] * 0.18);
  }
  if (shape) {  // its silhouette, a little to every side, and then the quad itself on top
    const float e[4] = {d.lineColor.r / 255.f, d.lineColor.g / 255.f, d.lineColor.b / 255.f, 1}, none[4] = {};
    rlSetUniform(gQ.edge, e, RL_SHADER_UNIFORM_VEC4, 1);
    rlDisableDepthMask();
    for (int k = 0; k < 6; k++) {
      const double a = (k + .5) * kPi / 3;
      const float by[2] = {float(px * std::cos(a) * 1 / gWide), float(px * std::sin(a))};
      rlSetUniform(gQ.shift, by, RL_SHADER_UNIFORM_VEC2, 1);
      modelAt(O, d.q, size);
      if (!d.armGone) {
        shape->shape.draw(false);
        continue;
      }
      shape->body.draw(false), shape->body.draw(true);
      for (int i2 = 0; i2 < 4; i2++)
        if (!(d.armGone >> i2 & 1)) modelAt(O, aq[i2], size), shape->arm[i2].draw(false), shape->arm[i2].draw(true);
    }
    const float zero[2] = {};
    rlSetUniform(gQ.shift, zero, RL_SHADER_UNIFORM_VEC2, 1);
    rlSetUniform(gQ.edge, none, RL_SHADER_UNIFORM_VEC4, 1);
    rlEnableDepthMask();
  }
  // Solid parts first. Then the see-through ones: depth only, and after that just the surface nearest to the eye, so that
  // the walls behind it do not shine through one by one.
  auto part = [&](auto& m, bool see) {
    m.draw(see);
    if (d.ghost > 0) m.draw(false);
  };
  for (int pass = 0; pass < 3; pass++) {
    const bool see = pass > 0;
    if (d.ghost > 0 && !pass) continue;
    fade(d.ghost > 0 ? d.ghost : 1);
    if (pass == 1) rlColorMask(false, false, false, false);
    if (pass == 2) rlColorMask(true, true, true, true);
    for (int i = 0; i < 4; i++) {
      if (d.armGone >> i & 1) continue;
      modelAt(O, aq[i], size);
      part(M.arm[i], see);
      const Quat r = aq[i] * Quat::axis({0, 0, 1}, p.spin[i] * d.rotorAngle[i]);
      modelAt(O + aq[i].rot({D[i], 0, M.bellZ * size}), r, size), part(M.bell, see);
      modelAt(O + aq[i].rot({D[i], 0, M.propZ * size}), r, size), part(M.hub, see);
    }
    modelAt(O, d.q, size);
    part(M.body, see);
  }
  rlDisableDepthMask();
  for (int i = 0; i < 4; i++) {
    const float still = 1 - (float)blurred(d.rotorW[i]);
    if (d.armGone >> i & 1 || still < .02f) continue;
    fade(d.ghost > 0 ? still * d.ghost : still);
    const V3 c = O + aq[i].rot({D[i], 0, M.propZ * size});
    for (int b = d.bladesLost[i]; b < p.blades; b++) {
      modelAt(c, aq[i] * Quat::axis({0, 0, 1}, p.spin[i] * d.rotorAngle[i] + 2 * kPi * b / p.blades), size);
      M.blade[p.spin[i] > 0 ? 0 : 1].draw(true);
    }
  }
  rlDisableShader();
  for (int i = 0; i < 4; i++)
    if (!(d.armGone >> i & 1)) rotorDisc(d, i, O + aq[i].rot({D[i], 0, M.propZ * size}), aq[i], level, size);
  rlDrawRenderBatchActive();
  rlEnableDepthMask();
}
void drawBits(const std::vector<Bit>& v) {
  for (auto& b : v) box(Frame3{b.p, b.q}, {}, b.size * 0.5, b.c);
}
void endScene() {
  rlDrawRenderBatchActive();
  if (gHooked) gHooks.end();
  gHooked = false;
  gCur = nullptr;  // the map may be gone before the next picture
}
void drawQuadPreview(const DrawQuad& d, const Camera& c, const World& world, int x, int y, int w, int h, int windowH,
                     Color3 back, bool keep) {
  rlDrawRenderBatchActive();
  const V3 sun = gSun, eye = gEye;
  const World* cur = gCur;
  gSun = norm(V3{-0.5, 0.45, 0.75}), gEye = c.pos, gCur = &world;
  rlEnableScissorTest();
  rlScissor(x, windowH - y - h, w, h);
  rlViewport(x, windowH - y - h, w, h);
  rlClearColor(back.r, back.g, back.b, 255);
  if (keep) rlColorMask(false, false, false, false);
  rlClearScreenBuffers();
  if (keep) rlColorMask(true, true, true, true);
  rlEnableDepthTest();
  rlDisableBackfaceCulling();
  rlSetTexture(rlGetTextureIdDefault());
  lookFrom(c, w, h);
  gClose = true;
  drawQuadModel(d);
  gClose = false;
  rlDrawRenderBatchActive();
  rlDisableScissorTest();
  gSun = sun, gEye = eye, gCur = cur;
}
void beginOverlay(int w, int h) {
  rlDrawRenderBatchActive();
  rlDisableDepthTest();
  rlDisableBackfaceCulling();  // flat things have no back, and a mirror pass leaves the sides swapped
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
    float cx = x, o = pass ? p * 0.14f : p * 0.72f;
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
static void line2(float ax, float ay, float bx, float by, float t, Color3 c, float al = 1) {
  float dx = bx - ax, dy = by - ay, l = std::hypot(dx, dy);
  if (l < 1e-4f) return;
  dx *= t / 2 / l, dy *= t / 2 / l;
  rlCheckRenderBatchLimit(6);
  rlBegin(RL_TRIANGLES);
  col(c, al);
  tri2(ax - dy, ay + dx, bx - dy, by + dx, bx + dy, by - dx);
  tri2(ax - dy, ay + dx, bx + dy, by - dx, ax + dy, ay - dx);
  rlEnd();
}
static void disc2(float x, float y, float r0, float r1, Color3 c, float al = 1, float from = 0, float part = 1) {
  const int n = 24;
  rlCheckRenderBatchLimit(n * 6);
  rlBegin(RL_TRIANGLES);
  col(c, al);
  for (int i = 0; i < n * part - 0.01f; i++) {
    float a = from + i * 6.28319f / n, b = from + (i + 1) * 6.28319f / n, ca = std::cos(a), sa = std::sin(a), cb = std::cos(b),
          sb = std::sin(b);
    tri2(x + r1 * cb, y + r1 * sb, x + r1 * ca, y + r1 * sa, x + r0 * cb, y + r0 * sb);  // this way round, or it is culled
    if (r0 > 0) tri2(x + r0 * cb, y + r0 * sb, x + r1 * ca, y + r1 * sa, x + r0 * ca, y + r0 * sa);
  }
  rlEnd();
}
static Color3 damageTone(float l) {  // pale when whole, then yellow, orange and deeper and deeper red
  static const float at[6] = {0, 0.04f, 0.25f, 0.5f, 0.8f, 1};
  static const Color3 c[6] = {{214, 222, 226}, {250, 226, 110}, {255, 158, 52}, {250, 84, 40}, {216, 20, 24}, {130, 0, 10}};
  l = clampv(l, 0.f, 1.f);
  int i = 0;
  while (i < 4 && l > at[i + 1]) i++;
  float k = (l - at[i]) / (at[i + 1] - at[i]);
  return {u8(c[i].r + (c[i + 1].r - c[i].r) * k), u8(c[i].g + (c[i + 1].g - c[i].g) * k), u8(c[i].b + (c[i + 1].b - c[i].b) * k)};
}
// Plan of the quad from above, nose up. Every part takes the colour of its own damage.
static void damagePicture(const OsdData& o, float x, float y, float s) {
  const Color3 edge{10, 12, 14};
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < 4; i++) {  // Betaflight order RR, FR, RL, FL
      float dx = i < 2 ? 1.f : -1.f, dy = i & 1 ? -1.f : 1.f, mx = x + dx * s, my = y + dy * s * .86f;
      if (o.armLoss[i] >= 1) {  // torn off: a stump and a faint outline of what is missing
        if (pass) line2(x, y, x + dx * s * .34f, y + dy * s * .29f, s * .16f, damageTone(1));
        if (pass)
          for (int k = 0; k < 6; k++) disc2(mx, my, s * .52f, s * .57f, damageTone(1), .55f, k * 1.0472f, 1 / 12.f);
        continue;
      }
      float a = damageTone(0).r ? o.armLoss[i] : 0, p = o.propLoss[i];
      if (!pass) {
        line2(x, y, mx, my, s * .29f, edge, .75f);
        disc2(mx, my, 0, s * .27f, edge, .75f);
        continue;
      }
      disc2(mx, my, 0, s * .58f, damageTone(p), .20f + .22f * p);  // swept area
      int blades = 3, lost = p > .95f ? 3 : p > .6f ? 2 : p > .3f ? 1 : 0;
      for (int b = lost; b < blades; b++) {
        float t = b * 2.0944f + i * .7f;
        line2(mx, my, mx + std::cos(t) * s * .56f, my + std::sin(t) * s * .56f, s * .13f, damageTone(p));
      }
      line2(x, y, mx, my, s * .19f, damageTone(a));
      if (a > .4f) {  // crack across the arm
        float cx = x + dx * s * .55f, cy = y + dy * s * .47f;
        line2(cx - dy * s * .14f, cy + dx * s * .14f, cx + dy * s * .02f, cy, s * .05f, edge);
        line2(cx + dy * s * .02f, cy, cx + dy * s * .12f, cy - dx * s * .15f, s * .05f, edge);
      }
      disc2(mx, my, 0, s * .19f, damageTone(std::max(a, p * .6f)));
      disc2(mx, my, 0, s * .07f, edge);
    }
  Color3 b = damageTone(o.hullLoss);
  drawRect(x - s * .27f, y - s * .66f, s * .54f, s * 1.32f, edge, .8f);
  drawRect(x - s * .21f, y - s * .60f, s * .42f, s * 1.20f, b);
  drawRect(x - s * .12f, y - s * .52f, s * .24f, s * .16f, edge, .85f);  // camera
  drawRect(x - s * .15f, y - s * .20f, s * .30f, s * .56f, edge, .35f);  // battery
}
// Both sticks as they fly the quad now, whatever moves them: a controller, keys or the mouse. Left: throttle and yaw.
static void drawSticks(const OsdData& o, int w, int h) {
  const float g = std::max(1.f, h / 45.f * o.textSize), s = g * 2.2f, y = h - h * .05f - g * 3.2f - s;
  for (int k = 0; k < 2; k++) {
    const float x = w / 2.f + (k ? 1 : -1) * s * 1.25f;
    const float a = clampv(k ? o.stick[0] : o.stick[3], -1.f, 1.f), b = clampv(k ? o.stick[1] : o.stick[2] * 2 - 1, -1.f, 1.f);
    const float x1 = x + a * s * .88f, y1 = y - b * s * .88f, y0 = k ? y : y + s * .88f;
    const Color3 ink{240, 246, 248}, mark{255, 122, 26};
    drawRect(x - s, y - s, 2 * s, 2 * s, {8, 12, 16}, 0.45f);
    drawRect(x - s, y - .5f, 2 * s, 1, ink, 0.35f);
    drawRect(x - .5f, y - s, 1, 2 * s, ink, 0.35f);
    line2(x, y0, x1, y1, std::max(1.f, g * .16f), mark, .7f);
    disc2(x1, y1, 0, g * .42f, mark);
  }
}
// The picture as an analogue receiver shows it. Every line carries its own timing, brightness and colour,
// so each effect works on whole lines: jitter and tearing move them, weak colour bursts turn them grey, and
// the clicks of an FM receiver below its threshold leave short bright or dark dashes with a tail.
void drawVideo(unsigned tex, int w, int h, float snow, float look, double time) {
  static struct {
    unsigned id = 0;
    int locs[32], k = -1, r = -1;
  } V;
  if (!V.id) {
    const bool es = rlGetVersion() == RL_OPENGL_ES_20 || rlGetVersion() == RL_OPENGL_ES_30;
    std::string v = es ? "#version 100\nprecision highp float;\n#define IN attribute\n#define OUT varying\n"
                       : "#version 330\n#define IN in\n#define OUT out\n";
    std::string f = es ? "#version 100\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump "
                         "float;\n#endif\n#define IN varying\n#define COL gl_FragColor\n#define texture texture2D\n"
                       : "#version 330\n#define IN in\nout vec4 COL;\n";
    v += "IN vec3 vertexPosition;IN vec2 vertexTexCoord;uniform mat4 mvp;OUT vec2 t;"
         "void main(){t=vertexTexCoord;gl_Position=mvp*vec4(vertexPosition,1.0);}";
    f += R"(IN vec2 t;uniform sampler2D texture0;uniform vec4 k;uniform vec4 r; // k: snow, look, field; r: size
float h(vec2 p){vec3 q=fract(vec3(p.xyx)*0.1031);q+=dot(q,q.yzx+33.33);return fract((q.x+q.y)*q.z);}
float vn(float x,float s){float i=floor(x),f=x-i;f=f*f*(3.0-2.0*f);return mix(h(vec2(i,s)),h(vec2(i+1.0,s)),f);}
float clicks(float x,float n,float line,float fr,float p){ // FM clicks: a hard edge and a ringing tail
  x=x*n+h(vec2(line,fr+3.0))*17.0;float c=floor(x),d=x-c-h(vec2(c+line*3.0,fr+11.0))*0.6;
  float g=h(vec2(c*7.0+line,fr+23.0));if(g>p||d<0.0)return 0.0;
  return (g<p*0.55?1.0:-0.8)*exp(-d*(7.0+10.0*h(vec2(line,c))))*(0.75+0.25*cos(d*55.0));}
vec3 pic(float x,float y){return texture(texture0,vec2(clamp(x,0.0,1.0),1.0-y)).rgb;}
float luma(vec3 c){return dot(c,vec3(0.299,0.587,0.114));}
void main(){
 float s=k.x,fr=k.z,y=t.y,line=floor(t.y*288.0),pl=floor(y*288.0);
 float jit=(h(vec2(line,fr))-0.5)*(0.0009+0.035*s*s*s);
 float torn=smoothstep(1.0-0.62*s*s,1.02,vn(y*6.0+fr*0.61,2.0))*step(0.12,s);
 float x=t.x+jit+torn*(vn(line*0.11,fr+7.0)-0.35)*0.34*(0.3+s)+exp(-y*20.0)*s*0.09*(vn(fr*0.13,3.0)-0.3);
 float px=1.0/430.0;
 vec3 a=pic(x,y),b=pic(x-px,y),c=pic(x+px,y),g=pic(x-0.021,y);
 float l=luma(a)*0.5+luma(b)*0.25+luma(c)*0.25;
 l+=(l-luma(pic(x-px*2.6,y)))*0.28;                               // the edges ring a little
 l+=(luma(g)-l)*0.16*smoothstep(0.08,0.4,s)*(0.4+0.6*vn(fr*0.21,5.0)); // echo from a wall
 float cx=x-px*2.0;
 vec3 m=(pic(cx-px*4.5,y)+pic(cx-px*1.5,y)+pic(cx+px*1.5,y)+pic(cx+px*4.5,y))*0.25; // colour is far less sharp
 float ml=luma(m);vec2 uv=vec2(m.b-ml,m.r-ml)*1.06;
 float seg=floor(x*46.0+h(vec2(pl,fr))*3.0);
 uv+=(vec2(h(vec2(seg+pl*5.0,fr+31.0)),h(vec2(seg+pl*5.0,fr+47.0)))-0.5)*(0.006+0.48*s);
 float turn=(vn(pl*0.09+fr*0.7,13.0)-0.5)*3.6*s*s;uv=mat2(cos(turn),sin(turn),-sin(turn),cos(turn))*uv;
 uv*=1.0-smoothstep(0.50,0.86,s+(vn(pl*0.05+fr*0.31,17.0)-0.5)*0.42);   // colour killer, in bands
 float grain=h(vec2(floor(t.x*420.0+h(vec2(line,fr+5.0))*9.0),line+fr*1.7))+h(vec2(floor(t.x*210.0),line*1.3+fr*2.3))-1.0;
 l=mix(l,smoothstep(0.0,1.0,l),0.22)+grain*(0.009+0.44*s*s);
 float p=smoothstep(0.07,1.0,s);
 l+=clicks(t.x,16.0,line,fr,p*0.8)+0.8*clicks(t.x,41.0,line,fr+101.0,p*p*0.75);
 float dead=smoothstep(0.72,1.0,s);l=mix(l,0.40+grain*0.55,dead);uv*=1.0-dead;
 float off=step(1.0,x)+step(x,0.0);l=mix(l,0.02+0.1*abs(grain),min(off,1.0)*(1.0-dead));uv*=1.0-min(off,1.0);
 l*=1.0-0.05*smoothstep(560.0,1000.0,r.y)*(0.5+0.5*cos(6.2831853*t.y*288.0));
 vec3 o=vec3(l+uv.y,l-0.194*uv.x-0.509*uv.y,l+uv.x);
 COL=vec4(mix(pic(t.x,t.y),clamp(o,0.0,1.0),k.y),1.0);
})";
    V.id = rlLoadShaderCode(v.c_str(), f.c_str());
    for (int& l : V.locs) l = -1;
    V.locs[RL_SHADER_LOC_VERTEX_POSITION] = rlGetLocationAttrib(V.id, "vertexPosition");
    V.locs[RL_SHADER_LOC_VERTEX_TEXCOORD01] = rlGetLocationAttrib(V.id, "vertexTexCoord");
    V.locs[RL_SHADER_LOC_MATRIX_MVP] = rlGetLocationUniform(V.id, "mvp");
    V.locs[RL_SHADER_LOC_MAP_DIFFUSE] = rlGetLocationUniform(V.id, "texture0");
    V.k = rlGetLocationUniform(V.id, "k"), V.r = rlGetLocationUniform(V.id, "r");
  }
  rlDrawRenderBatchActive();
  rlDisableBackfaceCulling();
  rlSetShader(V.id, V.locs);
  rlEnableShader(V.id);
  const float k[4] = {snow, look, (float)std::floor(std::fmod(time * 50, 997.0)), 0}, r[4] = {(float)w, (float)h, 0, 0};
  rlSetUniform(V.k, k, RL_SHADER_UNIFORM_VEC4, 1);
  rlSetUniform(V.r, r, RL_SHADER_UNIFORM_VEC4, 1);
  rlSetTexture(tex);
  rlBegin(RL_QUADS);
  rlColor4ub(255, 255, 255, 255);
  rlTexCoord2f(0, 0), rlVertex2f(0, 0);
  rlTexCoord2f(0, 1), rlVertex2f(0, (float)h);
  rlTexCoord2f(1, 1), rlVertex2f((float)w, (float)h);
  rlTexCoord2f(1, 0), rlVertex2f((float)w, 0);
  rlEnd();
  rlDrawRenderBatchActive();
  rlSetShader(rlGetShaderIdDefault(), rlGetShaderLocsDefault());
  rlSetTexture(rlGetTextureIdDefault());
}
void drawOsd(const OsdData& o, int w, int h) {
  if (o.showSticks) drawSticks(o, w, h);  // also with everything else switched off
  if (o.hide & kHideAll) return;
  static const Color3 tones[4] = {{245, 245, 245}, {120, 255, 140}, {255, 200, 80}, {130, 230, 255}};
  const Color3 ink = tones[clampv(o.color, 0, 3)], red{255, 84, 64};
  const float g = std::min(w / 64.f, h / 36.f) * (o.textSize > 0 ? o.textSize : 1), lh = g * 1.45f,
              area = o.area > 0 ? o.area : 1;
  const float mx = w * (1 - area) / 2 + std::min(w, h) * 0.035f, my = h * (1 - area) / 2 + std::min(w, h) * 0.035f, cx = w / 2.f,
              cy = h / 2.f;
  for (auto& c : layoutOsd(o)) {
    const float g1 = g * c.size;
    float tw = textWidth(c.text, g1), x = 0, y = 0;
    switch (c.at) {
      case kTopLeft:
        x = mx, y = my + c.line * lh;
        break;
      case kTopRight:
        x = w - mx - tw, y = my + c.line * lh;
        break;
      case kTopMid:
        x = cx - tw / 2, y = my + c.line * lh;
        break;
      case kLowLeft:
        x = mx, y = h - my - g - c.line * lh;
        break;
      case kLowRight:
        x = w - mx - tw, y = h - my - g - c.line * lh;
        break;
      case kLowMid:
        x = cx - tw / 2, y = h - my - g - c.line * lh;
        break;
      case kMiddle:
        x = cx - tw / 2, y = h * 0.64f + c.line * lh;
        break;
    }
    drawText(std::round(x), std::round(y), g1, c.text, c.warn ? red : c.good ? Color3{120, 255, 140} : ink);
  }
  if (!(o.hide & kHideDamage)) {
    float any = o.hullLoss, s = g * 2.1f;
    for (int i = 0; i < 4; i++) any = std::max({any, o.propLoss[i], o.armLoss[i]});
    if (any > 0.01f || o.fate == 1) damagePicture(o, w - mx - s * 1.65f, cy + s * .2f, s);
  }
  // Artificial horizon: turns and moves with the quad. The pointer in the centre stands still.
  const float t = std::max(1.f, std::round(h / 420.f));
  if (!(o.hide & kHideHorizon) && o.style != 1) {
    float ppd = h / (o.fovY > 0 ? o.fovY : 95.0f), rr = o.roll * (float)kPi / 180,
          off = clampv(o.pitch * ppd, -h * .28f, h * .28f), ca = std::cos(rr), sa = std::sin(rr),
          R = h * (o.horizon == 1 ? .24f : .085f);
    auto dash = [&](float x0, float x1) {
      line2(cx + x0 * ca + off * sa, cy - x0 * sa + off * ca, cx + x1 * ca + off * sa, cy - x1 * sa + off * ca, t * 1.4f, ink,
            .9f);
    };
    if (o.horizon == 2)  // two solid wings
      dash(-R, -R * .35f), dash(R * .35f, R);
    else
      for (int i = -4; i <= 4; i++)
        if (i) dash((i - .28f) * R / 4, (i + .28f) * R / 4);
  }
  const float k = h / 90.f;  // pointer size
  auto L = [&](float ax, float ay, float bx, float by) {
    line2(cx + ax * k, cy + ay * k, cx + bx * k, cy + by * k, t * 2.0f + 2, {0, 0, 0}, .45f);
    line2(cx + ax * k, cy + ay * k, cx + bx * k, cy + by * k, t * 2.0f, ink);
  };
  switch (o.pointer) {
    case 0:  // classic Betaflight: dash, plus, dash
      L(-1.9f, 0, -1.0f, 0), L(1.0f, 0, 1.9f, 0), L(-.45f, 0, .45f, 0), L(0, -.45f, 0, .45f);
      break;
    case 1:  // dot
      disc2(cx, cy, 0, k * .32f + 1, {0, 0, 0}, .45f), disc2(cx, cy, 0, k * .32f, ink);
      break;
    case 2:  // plain cross
      L(-.9f, 0, .9f, 0), L(0, -.9f, 0, .9f);
      break;
    case 3:  // gap cross
      L(-1.2f, 0, -.45f, 0), L(.45f, 0, 1.2f, 0), L(0, -1.2f, 0, -.45f), L(0, .45f, 0, 1.2f);
      break;
    case 4:  // aircraft wings
      L(-2.2f, 0, -.9f, 0), L(-.9f, 0, -.45f, .55f), L(-.45f, .55f, 0, 0), L(0, 0, .45f, .55f), L(.45f, .55f, .9f, 0),
          L(.9f, 0, 2.2f, 0);
      break;
    case 5:  // circle
      disc2(cx, cy, k * .95f, k * .95f + t * 2.0f, ink), disc2(cx, cy, 0, t, ink);
      break;
    case 6:  // chevron
      L(-.9f, .8f, 0, 0), L(0, 0, .9f, .8f);
      break;
    default:
      break;
  }
}
}  // namespace fpv
