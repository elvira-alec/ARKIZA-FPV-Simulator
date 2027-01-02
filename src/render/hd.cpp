#include "hd.h"
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <stdexcept>
#include <thread>
#include "external/glad.h"
#include "hd_plants.h"
#include "hd_shaders.h"
#include "photograph.h"
#include "real.h"
#include "raylib.h"
#include "rlgl.h"
#include "textures.h"
namespace fpv {
using hd::Vtx;
namespace {
struct Mat4 {
  float m[16] = {};
};
double valueNoise(double x, double y, uint32_t seed) {  // 0 to 1
  int i = (int)std::floor(x), j = (int)std::floor(y);
  double u = x - i, v = y - j;
  u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
  auto h = [&](int a, int b) { return hash01(uint32_t(a), uint32_t(b), seed); };
  return (h(i, j) * (1 - u) + h(i + 1, j) * u) * (1 - v) + (h(i, j + 1) * (1 - u) + h(i + 1, j + 1) * u) * v;
}
Mat4 mul(const Mat4& a, const Mat4& b) {
  Mat4 r;
  for (int c = 0; c < 4; c++)
    for (int i = 0; i < 4; i++)
      for (int k = 0; k < 4; k++) r.m[c * 4 + i] += a.m[k * 4 + i] * b.m[c * 4 + k];
  return r;
}
struct FrameData {  // std140, same order as in the shaders
  Mat4 vp, ivp, pvp, sm[2];
  float eye[4], peye[4], sun[4], sunCol[4], skyTop[4], skyLow[4], fogCol[4], waterCol[4], res[4], clip[4], terr[4], o1[4], o2[4],
      o3[4], smr[4], o4[4], o5[4];
};
struct Prog {
  GLuint id = 0;
  std::map<std::string, GLint> loc;
  GLint at(const char* n) {
    auto i = loc.find(n);
    if (i == loc.end()) i = loc.emplace(n, glGetUniformLocation(id, n)).first;
    return i->second;
  }
  void use() { glUseProgram(id); }
  void f(const char* n, float a) { glUniform1f(at(n), a); }
  void f(const char* n, float a, float b) { glUniform2f(at(n), a, b); }
  void f(const char* n, float a, float b, float c, float d) { glUniform4f(at(n), a, b, c, d); }
  void m(const char* n, const Mat4& a) { glUniformMatrix4fv(at(n), 1, false, a.m); }
  void tex(const char* n, int unit, GLuint t) {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, t);
    glUniform1i(at(n), unit);
  }
};
struct Buf {
  GLuint vao = 0, vbo = 0;
  int n = 0;
  V3 lo{1e9, 1e9, 1e9}, hi{-1e9, -1e9, -1e9};
  void free() {
    if (vbo) glDeleteBuffers(1, &vbo), glDeleteVertexArrays(1, &vao);
    *this = {};
  }
};
void attribs() {
  const int s = sizeof(Vtx);
  glVertexAttribPointer(0, 3, GL_FLOAT, false, s, (void*)0);
  glVertexAttribPointer(1, 3, GL_FLOAT, false, s, (void*)12);
  glVertexAttribPointer(2, 3, GL_BYTE, true, s, (void*)24);
  glVertexAttribPointer(3, 3, GL_BYTE, true, s, (void*)28);
  glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, true, s, (void*)32);
  glVertexAttribPointer(5, 4, GL_UNSIGNED_BYTE, true, s, (void*)36);
  for (int i = 0; i < 6; i++) glEnableVertexAttribArray(i);
}
Buf upload(const std::vector<Vtx>& v) {
  Buf b;
  if (v.empty()) return b;
  b.n = (int)v.size();
  for (auto& x : v)
    for (int a = 0; a < 3; a++) b.lo[a] = std::min(b.lo[a], (double)x.p[a]), b.hi[a] = std::max(b.hi[a], (double)x.p[a]);
  glGenVertexArrays(1, &b.vao);
  glBindVertexArray(b.vao);
  glGenBuffers(1, &b.vbo);
  glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(Vtx)), v.data(), GL_STATIC_DRAW);
  attribs();
  glBindVertexArray(0);
  return b;
}
struct Inst {
  float p[4], s[4], c[4];
};
struct Tex {
  GLuint id = 0;
  int w = 0, h = 0;
};
enum { kLayers = 21, kProbe = 96, kProbeZ = 8 };
struct Gi {  // baked bounce light; the thread only touches this block
  std::atomic<bool> stop{false}, done{false};
  std::atomic<int> rows{0};
  std::vector<float> d[3];
  int n = kProbe;
  std::vector<std::thread> t;
  ~Gi() {
    stop = true;
    for (auto& x : t)
      if (x.joinable()) x.join();
  }
};
struct Plant {
  Inst i;
  char kind;
  int variant;
  V3 lo, hi;
};
struct MapGL {  // what lies on the graphics card for one map
  Tex height, splat, flow;
  std::vector<Buf> chunks, peaks, ground, waterB, fineB;  // fineB: small parts
  std::vector<Plant> trees;
  bool snow = false;
  void free();
};
struct State : MapGL {
  bool soft = false;   // o is a lighter choice, because the map is only flown over behind the menu
  HdOptions o, asked;  // asked: what the pilot chose
  bool stand = false;  // o stands in for it, because nothing is painted on this map
  bool on = false, ready = false, active = false;
  bool traced = false;  // this picture is painted for the passes of hd_trace.h
  std::string why;
  Prog mat, noise, stat, terr, plant, sOnly, sDepth, pDepth, grass, sky, water, ao, rays, blur, down, resolve, steady, final_;
  GLuint ubo = 0, empty = 0, instBuf = 0, raw = 0;
  Tex noiseT, col, dep, col2, dep2, ldr, refl, reflD, aoT[2], raysT[2], bloom[5], hist[2];
  int turn = 0;  // which of the two holds the last picture
  float aside[2] = {};
  double dt = 0;
  GLuint fCol = 0, fCopy = 0, fLdr = 0, fRefl = 0, fAny = 0;
  GLuint matA = 0, matB = 0, sm = 0, fSm = 0, g[3] = {};
  int matSize = 0, smSize = 0, smLayers = 0;
  uint32_t uid = 0;
  int builtKey = -1;  // trees, grass
  Buf grassB;
  GLuint seen = 0;  // asks whether any water is to be seen
  GLuint grassPts = 0;
  int grassN = 0, grassQ = -1;
  std::map<int, Buf> plants;  // kind, variant, lod
  int plantQ = -1;
  FrameData fr{};
  Mat4 full;  // world to clip, for culling
  V3 eye, prevEye;
  Mat4 prevVp;
  bool hasPrev = false;
  int frames = 0;  // since the last time everything changed
  int w = 0, h = 0, rq = -1;
  GLint out = 0;
  V3 smC[2];
  bool smOk[2] = {};
  int smState = -1;
  std::unique_ptr<Gi> gi;
  std::shared_ptr<World> giWorld;  // its own copy, made beforehand
  double giMix = 0, lastT = 0, giHalf = 100;
  int giQ = -1;
  const World* world = nullptr;  // only from begin() to end(): online the map goes with the connection
  int photo = -1;                // what the last one was: 1 a photographic map, 0 not, -1 nothing drawn yet
} S;
double now() { return sceneClock(); }
GLuint compile(GLenum kind, const std::string& s) {
  GLuint id = glCreateShader(kind);
  const char* p = s.c_str();
  glShaderSource(id, 1, &p, nullptr);
  glCompileShader(id);
  GLint ok = 0;
  glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[2000] = "";
    glGetShaderInfoLog(id, sizeof log, nullptr, log);
    throw std::runtime_error(std::string("shader: ") + log);
  }
  return id;
}
Prog link(const std::string& v, const std::string& f) {
#ifdef FPV_COUNT  // for tools: every shader as a file, to be checked by glslangValidator
  static int number = 0;
  if (const char* d = getenv("FPV_SHADERS")) {
    std::ofstream(std::string(d) + "/" + std::to_string(number) + ".vert") << v;
    std::ofstream(std::string(d) + "/" + std::to_string(number++) + ".frag") << f;
  }
#endif
  Prog p;
  p.id = glCreateProgram();
  GLuint a = compile(GL_VERTEX_SHADER, v), b = compile(GL_FRAGMENT_SHADER, f);
  glAttachShader(p.id, a), glAttachShader(p.id, b);
  glBindFragDataLocation(p.id, 0, "o");  // the picture itself, where a shader writes several
  glLinkProgram(p.id);
  glDeleteShader(a), glDeleteShader(b);
  GLint ok = 0;
  glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
  if (!ok) {
    char log[2000] = "";
    glGetProgramInfoLog(p.id, sizeof log, nullptr, log);
    throw std::runtime_error(std::string("shader link: ") + log);
  }
  GLuint u = glGetUniformBlockIndex(p.id, "Frame");
  if (u != GL_INVALID_INDEX) glUniformBlockBinding(p.id, u, 0);
  p.use();  // fixed texture units for everything shared
  const char* n[] = {"uA", "uB", "uNoise", "uHeight", "uSplat", "uSm", "uSmRaw", "uG0", "uG1", "uG2"};
  for (int i = 0; i < 10; i++)
    if (GLint l = glGetUniformLocation(p.id, n[i]); l >= 0) glUniform1i(l, 4 + i);
  return p;
}
Tex tex(int w, int h, GLint in, GLenum fmt, GLenum type, const void* d, bool linear, bool repeat) {
  Tex t{0, w, h};
  glGenTextures(1, &t.id);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, t.id);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage2D(GL_TEXTURE_2D, 0, in, w, h, 0, fmt, type, d);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  return t;
}
void drop(Tex& t) {
  if (t.id) glDeleteTextures(1, &t.id);
  t = {};
}
void MapGL::free() {
  for (Tex* t : {&height, &splat, &flow}) drop(*t);
  for (auto* l : {&chunks, &peaks, &ground, &waterB, &fineB}) {
    for (auto& b : *l) b.free();
    l->clear();
  }
  trees.clear();
}
void full() {
  glBindVertexArray(S.empty);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}
void target(GLuint f, GLuint c, int w, int h, GLuint d = 0) {
  glBindFramebuffer(GL_FRAMEBUFFER, f);
  if (c) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c, 0);
  if (d) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, d, 0);
  glViewport(0, 0, w, h);
}
void materials(int n) {
  if (S.matSize == n) return;
  S.matSize = n;
  if (S.matA) glDeleteTextures(1, &S.matA), glDeleteTextures(1, &S.matB);
  for (GLuint* t : {&S.matA, &S.matB}) {
    glGenTextures(1, t);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, *t);
    int mips = 1;
    while (n >> mips) mips++;
    for (int m = 0; m < mips; m++)
      glTexImage3D(GL_TEXTURE_2D_ARRAY, m, GL_RGBA8, std::max(1, n >> m), std::max(1, n >> m), kLayers, 0, GL_RGBA,
                   GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    GLfloat most = 1;
    const char* gpu = (const char*)glGetString(GL_RENDERER);  // Mesa's software driver returns stray pixels with it
    const bool software = gpu && (strstr(gpu, "llvmpipe") || strstr(gpu, "softpipe"));
    glGetFloatv(0x84FF, &most);  // anisotropic filtering where the driver has it
    if (glGetError() == GL_NO_ERROR && most > 1 && !software) glTexParameterf(GL_TEXTURE_2D_ARRAY, 0x84FE, std::min(8.f, most));
  }
  GLuint f;
  glGenFramebuffers(1, &f);
  glBindFramebuffer(GL_FRAMEBUFFER, f);
  GLenum two[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
  glDisable(GL_BLEND), glDisable(GL_DEPTH_TEST);
  glViewport(0, 0, n, n);
  S.mat.use();
  S.mat.f("px", 1.f / n);
  for (int l = 0; l < kLayers; l++) {
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, S.matA, 0, l);
    glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, S.matB, 0, l);
    glDrawBuffers(2, two);
    glUniform1i(S.mat.at("L"), l);
    full();
  }
  glDeleteFramebuffers(1, &f);
  for (GLuint t : {S.matA, S.matB}) glBindTexture(GL_TEXTURE_2D_ARRAY, t), glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
}
// ---- world to meshes ----
int groundKind(Color3 c, V3 n) {  // 0 grass, 1 earth, 2 rock, 3 snow, 4 sand
  int hi = std::max({c.r, c.g, c.b}), lo = std::min({c.r, c.g, c.b});
  if (lo > 200) return 3;
  if (c.g * 1.1 >= c.r && c.g > c.b * 1.35) return 0;
  if (c.g * 1.2 >= c.r && c.b < c.g * 0.6) return 0;  // dry grass
  if (hi - lo < hi * 0.22 || n.z < 0.75) return 2;
  return hi > 196 ? 4 : 1;
}
Vtx vertex(V3 p, V3 n, V3 t, float u, float v, float edge, Color3 c, int mat, uint8_t a = 255) {
  Vtx x{{(float)p.x, (float)p.y, (float)p.z}, {u, v, edge}, {}, {}, {c.r, c.g, c.b, a}, {(uint8_t)mat, 0, 0, 0}};
  hd::pack(x.n, n), hd::pack(x.t, t);
  return x;
}
using Made = std::shared_ptr<MapGL>;
void put(const Upload& up, const Made& to, std::vector<Buf> MapGL::*l, std::vector<Vtx> v) {
  up([to, l, v = std::move(v)] { ((*to).*l).push_back(upload(v)); });
}
void buildGround(const World& w, const Made& to, const Upload& up) {
  const Terrain& t = w.terrain;
  std::vector<V3> nr(size_t(t.n) * t.n);
  std::vector<Color3> cl(nr.size());
  auto I = [&](int i, int j) { return size_t(clampv(j, 0, t.n - 1)) * t.n + clampv(i, 0, t.n - 1); };
  for (int j = 0; j < t.n; j++)
    for (int i = 0; i < t.n; i++) {
      V3 n =
          norm(V3{(t.h[I(i - 1, j)] - t.h[I(i + 1, j)]) / (2 * t.cell), (t.h[I(i, j - 1)] - t.h[I(i, j + 1)]) / (2 * t.cell), 1});
      nr[I(i, j)] = n;
      double r = 0, g = 0, b = 0, k = 0;
      for (int b2 = -1; b2 <= 0; b2++)
        for (int a = -1; a <= 0; a++) {
          int x = i + a, y = j + b2;
          if (x < 0 || y < 0 || x >= t.n - 1 || y >= t.n - 1) continue;
          for (int q = 0; q < 2; q++) {
            Color3 c = t.col[(size_t(y) * (t.n - 1) + x) * 2 + q];
            r += c.r, g += c.g, b += c.b, k++;
          }
        }
      cl[I(i, j)] = {uint8_t(r / k), uint8_t(g / k), uint8_t(b / k)};
    }
  const int step = std::max(8, t.n / 14);
  for (int J = 0; J < t.n - 1; J += step)
    for (int K = 0; K < t.n - 1; K += step) {
      std::vector<Vtx> v;
      for (int j = J; j < std::min(J + step, t.n - 1); j++)
        for (int i = K; i < std::min(K + step, t.n - 1); i++) {
          auto V = [&](int a, int b) {
            size_t q = I(i + a, j + b);
            v.push_back(
                vertex({(i + a) * t.cell - t.half, (j + b) * t.cell - t.half, t.h[q]}, nr[q], {1, 0, 0}, 0, 0, 999, cl[q], 0));
          };
          V(0, 0), V(1, 0), V(1, 1), V(0, 0), V(1, 1), V(0, 1);
        }
      put(up, to, &MapGL::ground, std::move(v));
    }
  std::vector<float> hc(nr.size() * 4);  // height with the ground colour, which the grass takes over
  for (size_t i = 0; i < nr.size(); i++)
    hc[i * 4] = t.h[i], hc[i * 4 + 1] = cl[i].r / 255.f, hc[i * 4 + 2] = cl[i].g / 255.f, hc[i * 4 + 3] = cl[i].b / 255.f;
  up([to, n = t.n, hc = std::move(hc)] { to->height = tex(n, n, GL_RGBA32F, GL_RGBA, GL_FLOAT, hc.data(), false, false); });
  if (up.stopped()) return;
  // Splat map: earth is what is left when path, grass, rock and snow or sand have taken their share.
  const int N = t.half > 160 ? 2048 : 1024;
  std::vector<uint8_t> px(size_t(N) * N * 4), tmp;
  int snow = 0, sand = 0;
  const std::vector<uint8_t> cover = w.light.empty() ? std::vector<uint8_t>{} : groundCover(w, N);
  for (int y = 0; y < N; y++)
    for (int x = 0; x < N; x++) {
      double X = (x + .5) / N * 2 * t.half - t.half, Y = (y + .5) / N * 2 * t.half - t.half, a = t.cell * .55;
      X += (valueNoise(X * .5, Y * .5, 5) - .5 + .5 * (valueNoise(X * 1.7, Y * 1.7, 9) - .5)) * a * 1.6;
      Y += (valueNoise(X * .5, Y * .5, 6) - .5 + .5 * (valueNoise(X * 1.7, Y * 1.7, 8) - .5)) * a * 1.6;
      double u = clampv((X + t.half) / t.cell, 0.0, t.n - 1.001), q = clampv((Y + t.half) / t.cell, 0.0, t.n - 1.001);
      int i = (int)u, j = (int)q;
      Color3 c = t.col[(size_t(j) * (t.n - 1) + i) * 2 + (q - j > u - i ? 1 : 0)];
      int k = groundKind(c, nr[I(i, j)]);
      snow += k == 3, sand += k == 4;
      uint8_t* o = &px[(size_t(y) * N + x) * 4];
      o[1] = !cover.empty() ? cover[(size_t(y) * N + x) * 4 + 2]
             : k == 0       ? 255
                            : 0,
      o[2] = k == 2 ? 255 : 0, o[3] = k >= 3 ? 255 : 0;
    }
  to->snow = snow > sand;
  auto fill = [&](const std::vector<V3>& p, int ch, uint8_t val, double grow) {  // convex polygon
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    V3 m;
    for (auto& a : p)
      x0 = std::min(x0, a.x), x1 = std::max(x1, a.x), y0 = std::min(y0, a.y), y1 = std::max(y1, a.y), m += a * (1.0 / p.size());
    auto T = [&](double q) { return clampv(int((q + t.half) / (2 * t.half) * N), 0, N - 1); };
    for (int y = T(y0 - grow); y <= T(y1 + grow); y++)
      for (int x = T(x0 - grow); x <= T(x1 + grow); x++) {
        V3 q{(x + .5) / N * 2 * t.half - t.half, (y + .5) / N * 2 * t.half - t.half, 0};
        bool in = true;
        for (size_t k = 0; k < p.size() && in; k++) {
          V3 a = p[k], e = p[(k + 1) % p.size()] - a;
          double c = e.x * (q.y - a.y) - e.y * (q.x - a.x), c0 = e.x * (m.y - a.y) - e.y * (m.x - a.x), l = std::hypot(e.x, e.y);
          if (l > 1e-6) in = (c0 > 0 ? c : -c) >= -grow * l;
        }
        if (in) px[(size_t(y) * N + x) * 4 + ch] = val;
      }
  };
  for (auto& P : w.paths)
    for (size_t i = 0; i + 3 < P.p.size(); i += 2) fill({P.p[i], P.p[i + 1], P.p[i + 3], P.p[i + 2]}, 0, 255, 0);
  for (auto& s : w.solids) {  // no grass under floors and walls
    V3 m = (s.lo + s.hi) * .5;
    if (!s.hard || s.lo.z > w.ground(m.x, m.y) + .5 || s.hi.x - s.lo.x < .3 || s.hi.y - s.lo.y < .3) continue;
    for (int f = 0; f < s.nf; f++) {
      auto& F = w.faces[s.f0 + f];
      if (std::fabs(F.n.z) < .9) continue;
      fill({w.verts.begin() + F.v0, w.verts.begin() + F.v0 + F.nv}, 1, 0, .25);
      break;
    }
  }
  std::vector<float> dirt(size_t(N) * N, 0);  // gathers where walls stand
  for (auto& s : w.solids) {
    const V3 m = (s.lo + s.hi) * .5;
    if (!s.hard || s.lo.z > w.ground(m.x, m.y) + .4 || s.hi.z - s.lo.z < .35 || std::max(s.hi.x - s.lo.x, s.hi.y - s.lo.y) < .3) continue;
    for (int f = 0; f < s.nf; f++) {
      auto& F = w.faces[s.f0 + f];
      if (std::fabs(F.n.z) < .9) continue;
      const double grow = std::min(1.1, .4 + .25 * (s.hi.z - s.lo.z));
      auto T = [&](double q) { return clampv(int((q + t.half) / (2 * t.half) * N), 0, N - 1); };
      for (int y = T(s.lo.y - grow); y <= T(s.hi.y + grow); y++)
        for (int x = T(s.lo.x - grow); x <= T(s.hi.x + grow); x++) {
          const V3 q{(x + .5) / N * 2 * t.half - t.half, (y + .5) / N * 2 * t.half - t.half, 0};
          double away = -1e9;  // from the outline
          for (int k = 0; k < F.nv; k++) {
            const V3 a = w.verts[F.v0 + k], e = w.verts[F.v0 + (k + 1) % F.nv] - a;
            const double l = std::hypot(e.x, e.y), in = e.x * (m.y - a.y) - e.y * (m.x - a.x), c = e.x * (q.y - a.y) - e.y * (q.x - a.x);
            if (l > 1e-6) away = std::max(away, (in > 0 ? -c : c) / l);
          }
          const double n = valueNoise(q.x * 1.3, q.y * 1.3, 3) * .6 + valueNoise(q.x * 4, q.y * 4, 4) * .4;
          float& o = dirt[size_t(y) * N + x];
          o = std::max(o, (float)clampv(1.2 - away / grow * (.7 + 1.2 * n), 0., 1.));
        }
      break;
    }
  }
  for (size_t i = 0; i < dirt.size(); i++)
    for (int c = 0; c < 3; c++) px[i * 4 + c] = uint8_t(px[i * 4 + c] * (1 - .8 * dirt[i]));
  for (int pass = 0; pass < 2; pass++) {
    tmp = px;
    for (int y = 1; y < N - 1; y++)
      for (int x = 1; x < N - 1; x++)
        for (int c = 0; c < 4; c++) {
          int s = 0;
          for (int b = -1; b <= 1; b++)
            for (int a = -1; a <= 1; a++) s += tmp[(size_t(y + b) * N + x + a) * 4 + c];
          px[(size_t(y) * N + x) * 4 + c] = uint8_t(s / 9);
        }
  }
  up([to, N, px = std::move(px)] { to->splat = tex(N, N, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, px.data(), true, false); });
  if (w.waterZ < -1e8) return;
  const int M = 256;  // flow map: along the shore, stirred by slow eddies
  std::vector<uint8_t> fl(size_t(M) * M * 4);
  for (int y = 0; y < M; y++)
    for (int x = 0; x < M; x++) {
      double X = (x + .5) / M * 2 * t.half - t.half, Y = (y + .5) / M * 2 * t.half - t.half, e = std::max(4.0, t.cell);
      double g = w.ground(X, Y), gx = (w.ground(X + e, Y) - w.ground(X - e, Y)) / (2 * e),
             gy = (w.ground(X, Y + e) - w.ground(X, Y - e)) / (2 * e);
      double near_ = clampv(1 - (w.waterZ - g) / 8, 0.0, 1.0), l = std::hypot(gx, gy) + .05;
      auto P = [&](double a, double b) { return valueNoise(a / 38, b / 38, 77) + .5 * valueNoise(a / 15, b / 15, 78); };
      double cx = (P(X, Y + 2) - P(X, Y - 2)) * 7, cy = -(P(X + 2, Y) - P(X - 2, Y)) * 7;
      double fx = -gy / l * near_ * .6 + cx + .15, fy = gx / l * near_ * .6 + cy + .08;
      uint8_t* o = &fl[(size_t(y) * M + x) * 4];
      o[0] = uint8_t(clampv(fx * .5 + .5, 0.0, 1.0) * 255), o[1] = uint8_t(clampv(fy * .5 + .5, 0.0, 1.0) * 255), o[3] = 255;
    }
  up([to, fl = std::move(fl)] { to->flow = tex(M, M, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, fl.data(), true, false); });
  // The lowest point decides whether there is any water to see at all.
  if (*std::min_element(t.h.begin(), t.h.end()) > w.waterZ) return;
  std::map<std::pair<int, int>, std::vector<Vtx>> tiles;
  const bool sea = w.ground(-t.half, -t.half) < w.waterZ;
  const double E = sea ? 1500 : t.half, fine = 2.5;
  for (double y = -E; y < E;) {
    double sy = std::fabs(y) < t.half ? std::max(fine, t.half / 90) : 90;
    if (y < -t.half) sy = std::min(sy, -t.half - y);
    for (double x = -E; x < E;) {
      double sx = std::fabs(x) < t.half ? std::max(fine, t.half / 90) : 90;
      if (x < -t.half) sx = std::min(sx, -t.half - x);
      double low = std::fabs(x) < t.half && std::fabs(y) < t.half ? 1e9 : -1e9;
      if (low > 0)
        for (int b = 0; b < 3; b++)
          for (int a = 0; a < 3; a++) low = std::min(low, w.ground(x + a * sx / 2, y + b * sy / 2));
      if (low < w.waterZ + .2) {
        auto& q = tiles[{(int)std::floor(x / 60), (int)std::floor(y / 60)}];
        auto V = [&](double a, double b) {
          q.push_back(vertex({x + a * sx, y + b * sy, w.waterZ}, {0, 0, 1}, {1, 0, 0}, 0, 0, 0, {}, 0));
        };
        V(0, 0), V(1, 0), V(1, 1), V(0, 0), V(1, 1), V(0, 1);
      }
      x += std::max(sx, .5);
    }
    y += std::max(sy, .5);
  }
  for (auto& [k, q] : tiles) put(up, to, &MapGL::waterB, std::move(q));
}
int thingsKey(const HdOptions& o) { return (o.trees > 0 && o.masks) * 2 + (o.masks && o.grass); }
void buildThings(const World& w, const HdOptions& opt, const Made& to, const Upload& up) {
  const bool grow = opt.trees > 0 && opt.masks;
  std::vector<char> skip(w.solids.size(), 0);
  for (auto& p : w.plants) {
    if (p.kind == 'g' ? !(opt.masks && opt.grass) : !grow) continue;
    for (uint32_t i = p.s0; i < p.s1 && i < skip.size(); i++) skip[i] = 1;
    if (p.kind == 'g') continue;
    Plant t{};
    t.kind = p.kind;
    t.variant = int(hash01(p.seed, 3, 3) * 4) & 3;
    double z = w.ground(p.pos.x, p.pos.y), h = p.hi.z - std::max(p.lo.z, p.pos.z - .5),
           r = std::max(p.hi.x - p.lo.x, p.hi.y - p.lo.y) / 2;
    if (p.kind == 'm') r *= .95;
    (void)z;
    t.i = {{(float)p.pos.x, (float)p.pos.y, (float)p.pos.z, float(hash01(p.seed, 4, 4) * 6.28)},
           {float(r * 1.06), float(h * 1.03), (float)hash01(p.seed, 5, 5), 0},
           {p.leaf.r / 255.f, p.leaf.g / 255.f, p.leaf.b / 255.f, 1}};
    if (w.photoTrees) {  // real leaves are far less bright than painted ones
      const float l = .3f * t.i.c[0] + .6f * t.i.c[1] + .1f * t.i.c[2], own[3] = {.86f, 1, .55f};
      for (int k = 0; k < 3; k++) t.i.c[k] = (l * own[k] * .6f + t.i.c[k] * .4f) * .72f;
    }
    for (double k : {.45, .7, .95}) {  // does a house or another tree keep the sun away
      double far_;
      V3 n;
      Color3 c;
      t.i.s[3] += w.raycast(p.pos + V3{0, 0, h * k} + w.theme.sun * (std::max(r, h * .5) * 1.4), w.theme.sun, 160, far_, n, c)
                      ? 0.f
                      : 1 / 3.f;
    }
    double R = r * 1.5;
    t.lo = p.pos - V3{R, R, .5}, t.hi = p.pos + V3{R, R, h * 1.1};
    to->trees.push_back(t);
  }
  const double E = w.terrain.half;
  const int C = clampv(int(2 * E / 45), 4, 20);
  std::vector<std::vector<Vtx>> v(size_t(C) * C);
  const int CF = C * 3;
  std::vector<std::vector<Vtx>> vf(size_t(CF) * CF);
  const std::vector<char> hidden = w.buried();
  const std::vector<int> round = w.roundOf();
  for (size_t si = 0; si < w.solids.size(); si++) {
    if (!(si & 255) && up.stopped()) return;
    if (skip[si] || photographed(w.faces[w.solids[si].f0].mat)) continue;
    auto& s = w.solids[si];
    if (round[si] >= 0) {
      const Round& q = w.rounds[round[si]];
      const V3 m2 = (s.lo + s.hi) * .5, d = q.b - q.a;
      auto ce = [&](double v) { return clampv(int((v + E) / (2 * E) * C), 0, C - 1); };
      auto& o = v[size_t(ce(m2.y)) * C + ce(m2.x)];
      const double L = len(d), R = std::max(q.r0, q.r1), k = (q.r0 - q.r1) / L;
      const V3 z = d * (1 / L), x = norm(std::fabs(z.z) < .9 ? cross({0, 0, 1}, z) : cross({1, 0, 0}, z)), y = cross(z, x);
      const int n = roundSides(R, S.o.fine ? .005 : .012, S.o.fine ? 48 : 24),
                rows = R > .1 ? 3 : 1;  // no worn edge on a thin pole
      const Face& F0 = w.faces[s.f0];
      const int mt = materialOf(F0), id = mt == kPlain ? 19 : mt;
      const bool wood = mt == kPlanks;
      const double tile = mt == kPlain ? 3 : kTile[mt], turns = std::max(1., std::round(2 * kPi * R / tile)),
                   lip = std::min(.12, L * .3);
      const double at[4] = {0, rows > 1 ? lip : L, L - lip, L};
      auto P = [&](int i, int j) {
        const double a = 2 * kPi * i / n, r = q.r0 + (q.r1 - q.r0) * at[j] / L;
        const V3 o2 = x * std::cos(a) + y * std::sin(a), t = y * std::cos(a) - x * std::sin(a);
        const double U = turns * i / n, V = at[j] / tile;
        return vertex(q.a + z * at[j] + o2 * r, norm(o2 + z * k), wood ? z : t, float(wood ? V : U), float(wood ? U : V),
                      rows > 1 ? float(std::min(at[j], L - at[j])) : 9.f, F0.c, id);
      };
      for (int i = 0; i < n; i++)
        for (int j = 0; j < rows; j++) {
          const Vtx a = P(i, j), b = P(i + 1, j), c = P(i + 1, j + 1), e = P(i, j + 1);
          for (auto& t : {a, b, c, a, c, e}) o.push_back(t);
        }
      for (int e = 0; e < 2; e++) {
        const double r = e ? q.r1 : q.r0;
        const V3 c = e ? q.b : q.a, nn = e ? z : -z;
        const int cm = materialOf(w.faces[s.f0 + s.nf - 1]), ci = cm == kPlain ? 19 : cm;
        const double ct = cm == kPlain ? 3 : kTile[cm];
        auto K = [&](int i) {
          const double a = 2 * kPi * i / n;
          return vertex(c + (x * std::cos(a) + y * std::sin(a)) * r, nn, x, float(std::cos(a) * r / ct),
                        float(std::sin(a) * r / ct), 0, w.faces[s.f0 + s.nf - 1].c, ci);
        };
        for (int i = 0; i < n && r > .02; i++)
          o.push_back(vertex(c, nn, x, 0, 0, float(r), w.faces[s.f0 + s.nf - 1].c, ci)), o.push_back(K(e ? i : i + 1)),
              o.push_back(K(e ? i + 1 : i));
      }
      continue;
    }
    const bool open = !closed(w, s);
    V3 mid = (s.lo + s.hi) * .5;
    auto cell = [&](double q) { return clampv(int((q + E) / (2 * E) * C), 0, C - 1); };
    auto cf = [&](double q) { return clampv(int((q + E) / (2 * E) * CF), 0, CF - 1); };
    const bool tiny = w.isFine(si);
    auto& o = tiny ? vf[size_t(cf(mid.y)) * CF + cf(mid.x)] : v[size_t(cell(mid.y)) * C + cell(mid.x)];
    std::vector<std::pair<V3, V3>> soft;  // rounded shading for rocks and leaves
    bool round = false;
    for (int f = 0; f < s.nf; f++) {
      auto m = s.hard ? materialOf(w.faces[s.f0 + f]) : kPlain;
      round = round || m == kRock || m == kLeaf;
    }
    if (round)
      for (int f = 0; f < s.nf; f++) {
        auto& F = w.faces[s.f0 + f];
        for (int k = 0; k < F.nv; k++) {
          V3 p = w.verts[F.v0 + k];
          bool hit = false;
          for (auto& q : soft)
            if (dot(q.first - p, q.first - p) < 1e-6) q.second += F.n, hit = true;
          if (!hit) soft.push_back({p, F.n});
        }
      }
    for (int f = 0; f < s.nf; f++) {
      auto& F = w.faces[s.f0 + f];
      if (s.hard && !open && hidden[s.f0 + f]) continue;
      const Color3 tone = s.hard ? toned(w, si, F) : F.c, q0 = F.c;  // the colour of window glass
      const bool pane =
          s.hard && q0.r > 70 && q0.r < 106 && q0.g > 104 && q0.g < 148 && q0.b > q0.g + 8 && q0.b < 170 && q0.b > q0.r + 40;
      int mt = s.hard && !pane ? materialOf(F) : kPlain;
      V3 along;
      if (mt == kPlanks || std::fabs(F.n.z) > .985)
        for (int k = 0; k < F.nv; k++) {
          V3 e = w.verts[F.v0 + (k + 1) % F.nv] - w.verts[F.v0 + k];
          if (dot(e, e) > dot(along, along) * 1.02) along = e;
        }
      V3 U = len(along) > 0            ? norm(along)
             : std::fabs(F.n.z) > .985 ? V3{1, 0, 0}
                                       : norm(cross({0, 0, 1}, F.n)),
         W = cross(F.n, U), c;
      double tile = mt == kPlain ? 3 : kTile[mt], ov = 0, a = 1e9, b = -1e9;
      for (int k = 0; k < F.nv; k++) {
        V3 p = w.verts[F.v0 + k];
        c += p * (1.0 / F.nv);
        a = std::min(a, dot(p, W) / tile), b = std::max(b, dot(p, W) / tile);
      }
      if (mt == kPlanks && b - a < .16) ov = std::floor((a + b) * 3) / 6 + 1 / 12. - (a + b) / 2;
      double u0 = std::floor(dot(c, U) / tile), w0 = std::floor(dot(c, W) / tile);
      auto N = [&](V3 p) {
        if (round)
          for (auto& q : soft)
            if (dot(q.first - p, q.first - p) < 1e-6) return norm(norm(q.second) * .75 + F.n * .25);
        return F.n;
      };
      auto V = [&](V3 p, double e) {
        o.push_back(vertex(p, N(p), U, float(dot(p, U) / tile - u0), float(dot(p, W) / tile - w0 + ov), (float)e, tone,
                           mt == kPlain ? 19 : mt));
        if (pane) o.back().m[2] = 255;
      };
      for (int k = 0; k < F.nv; k++) {  // fan around the middle, so that the distance to the edge is known everywhere
        V3 A = w.verts[F.v0 + k], B = w.verts[F.v0 + (k + 1) % F.nv], e = B - A;
        double h = len(e) > 1e-6 ? len(cross(e, c - A)) / len(e) : 0;
        if (F.nv == 3 || round) h = 999;
        const bool turned = dot(cross(A - c, B - c), F.n) < 0;
        const double rim = round ? 999 : 0;
        for (int side = 0; side < (open ? 2 : 1); side++)
          if (turned == !side)
            V(c, h), V(B, rim), V(A, rim);
          else
            V(c, h), V(A, rim), V(B, rim);
      }
    }
  }
  if (w.theme.peaks > 0) {  // distant mountains from ridged noise
    const int N = 160, R = 9;
    auto P = [&](int i, int r) {
      double a = i * 2 * kPi / N, d = 860 + r * 62, x = std::cos(a) * 4, y = std::sin(a) * 4, n = 0, k = .5, q = 1;
      for (int z = 0; z < 5; z++)
        n += k * (1 - std::fabs(2 * valueNoise((x + 9) * q + r * .11 * q, (y + 9) * q, 31 + z) - 1)), k *= .5, q *= 2.1;
      double up = std::sin(kPi * std::min(1.0, r / 5.0) * .5);
      return V3{d * std::cos(a), d * std::sin(a), -45 + up * w.theme.peaks * (60 + 330 * n * n)};
    };
    std::vector<Vtx> m;
    for (int r = 0; r + 1 < R; r++)
      for (int i = 0; i < N; i++) {
        V3 q[4] = {P(i, r), P(i + 1, r), P(i + 1, r + 1), P(i, r + 1)};
        for (int k : {0, 1, 2, 0, 2, 3}) {
          int a = i + (k == 1 || k == 2), b = r + (k >= 2);
          V3 n = norm(cross(P(a + 1, b) - P(a - 1 + N, b), P(a, b + 1) - P(a, std::max(0, b - 1))));
          if (n.z < 0) n = -n;
          double s = clampv((q[k].z - 120 * w.theme.peaks + 60 * n.z) / 40, 0.0, 1.0);
          Color3 c = w.theme.peak;
          m.push_back(vertex(q[k], n, {1, 0, 0}, float((i + (k == 1 || k == 2)) * .5), float(b * .8), 999,
                             {uint8_t(c.r * .8 * (1 - s) + 240 * s), uint8_t(c.g * .8 * (1 - s) + 244 * s),
                              uint8_t(c.b * .76 * (1 - s) + 250 * s)},
                             2));
        }
      }
    put(up, to, &MapGL::peaks, std::move(m));
  }
  for (auto& x : v) put(up, to, &MapGL::chunks, std::move(x));
  for (auto& x : vf)
    if (!x.empty()) put(up, to, &MapGL::fineB, std::move(x));
}
Color3 pathColor(const World& w, int& layer) {
  Color3 c = w.paths.empty() ? Color3{} : w.paths[0].col;
  layer = std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}) < 24 ? 10 : 1;
  return c;
}
double lin(double v) { return std::pow(v / 255, 2.2); }
// Bounce light: rays from a grid of points, each hit sends back what sun and sky give it.
void bake(const World& w) {
  S.gi.reset();
  S.giMix = 0;
  S.giQ = S.o.gi;
  if (!S.o.gi) return;
  S.gi = std::make_unique<Gi>();
  Gi* g = S.gi.get();
  g->n = S.o.gi > 2 ? 176 : S.o.gi > 1 ? 128 : 80;
  for (auto& d : g->d) d.assign(size_t(g->n) * g->n * kProbeZ * 4, 0);
  S.giHalf = std::min(w.terrain.half, w.size * 1.05);
  const double half = S.giHalf;
  auto W = S.giWorld ? std::move(S.giWorld) : std::make_shared<World>(w);
  S.giWorld.reset();
  auto valid = std::make_shared<std::vector<uint8_t>>(size_t(g->n) * g->n * kProbeZ, 0);
  auto left = std::make_shared<std::atomic<int>>(0);
  const int rays = S.o.gi > 2 ? 128 : S.o.gi > 1 ? 96 : 48, T = clampv((int)std::thread::hardware_concurrency() - 2, 1, 12);
  *left = T;
  std::array<double, 12> k;  // sun, sky top, sky low, ground colours in linear light
  for (int i = 0; i < 3; i++)
    k[i] = S.fr.sunCol[i], k[3 + i] = S.fr.skyTop[i], k[6 + i] = S.fr.skyLow[i], k[9 + i] = S.fr.fogCol[i];
  for (int id = 0; id < T; id++)
    g->t.emplace_back([=] {
      calmDown();
      const int n = g->n;
      V3 sun = W->theme.sun;
      for (int y; (y = g->rows++) < n && !g->stop;)
        for (int x = 0; x < n && !g->stop; x++) {
          double X = ((x + .5) / n * 2 - 1) * half, Y = ((y + .5) / n * 2 - 1) * half, gz = W->ground(X, Y);
          for (int z = 0; z < kProbeZ; z++) {
            V3 p{X, Y, gz + std::pow(2.0, z * .7) - .7}, nn;
            double dd;
            size_t q = (size_t(z) * n + y) * n + x;
            if (W->contact(p, .04, nn, dd)) continue;
            (*valid)[q] = 1;
            double sh[3][4] = {};
            for (int r = 0; r < rays; r++) {
              double c = 1 - 2 * (r + .5) / rays, a = r * 2.39996 + (x * 7 + y * 13 + z * 5) * .61, s = std::sqrt(1 - c * c);
              V3 d{s * std::cos(a), s * std::sin(a), c}, hn;
              Color3 hc;
              double t, L[3];
              if (W->raycast(p, d, 90, t, hn, hc)) {
                V3 h = p + d * t + hn * .02, n2;
                Color3 c2;
                double t2, nl = dot(hn, sun), v = nl > 0 && !W->raycast(h, sun, 160, t2, n2, c2) ? nl : 0,
                           sky = (.5 + .5 * hn.z) * .55;
                double al[3] = {lin(hc.r), lin(hc.g), lin(hc.b)};
                for (int i = 0; i < 3; i++) L[i] = al[i] * (k[i] * v + sky * (k[3 + i] + k[6 + i]) * .5);
              } else {
                double u = std::pow(std::max(d.z, 0.0), .55);
                for (int i = 0; i < 3; i++) L[i] = d.z > 0 ? k[6 + i] + (k[3 + i] - k[6 + i]) * u : k[9 + i] * .3;
              }
              for (int i = 0; i < 3; i++)
                sh[i][0] += L[i] * .4886 * d.x, sh[i][1] += L[i] * .4886 * d.y, sh[i][2] += L[i] * .4886 * d.z,
                    sh[i][3] += L[i] * .2821;
            }
            for (int i = 0; i < 3; i++)
              for (int j = 0; j < 4; j++) g->d[i][q * 4 + j] = float(sh[i][j] * 4 * kPi / rays);
          }
        }
      if (--*left || g->stop) return;
      for (int pass = 0; pass < 4; pass++) {  // points inside walls take the light of their neighbours
        auto old = *valid;
        for (int z = 0; z < kProbeZ; z++)
          for (int y = 0; y < n; y++)
            for (int x = 0; x < n; x++) {
              size_t q = (size_t(z) * n + y) * n + x;
              if (old[q]) continue;
              float a[12] = {};
              int c = 0;
              for (int k2 = 0; k2 < 6; k2++) {
                int X = x + (k2 == 0) - (k2 == 1), Y = y + (k2 == 2) - (k2 == 3), Z = z + (k2 == 4) - (k2 == 5);
                if (X < 0 || Y < 0 || Z < 0 || X >= n || Y >= n || Z >= kProbeZ) continue;
                size_t o = (size_t(Z) * n + Y) * n + X;
                if (!old[o]) continue;
                for (int i = 0; i < 12; i++) a[i] += g->d[i / 4][o * 4 + i % 4];
                c++;
              }
              if (!c) continue;
              for (int i = 0; i < 12; i++) g->d[i / 4][q * 4 + i % 4] = a[i] / c;
              (*valid)[q] = 1;
            }
      }
      g->done = true;
    });
}
void giUpload() {
  if (!S.gi || !S.gi->done || S.giMix > 0) return;
  for (int i = 0; i < 3; i++) {
    if (!S.g[i]) glGenTextures(1, &S.g[i]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_3D, S.g[i]);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16F, S.gi->n, S.gi->n, kProbeZ, 0, GL_RGBA, GL_FLOAT, S.gi->d[i].data());
    for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_3D, p, GL_LINEAR);
    for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
      glTexParameteri(GL_TEXTURE_3D, p, GL_CLAMP_TO_EDGE);
  }
  S.giMix = 1e-3;
}
bool steady() { return S.o.fxaa && (S.o.fine > 1 || S.o.frozen); }
void sizes(int w, int h) {
  if (S.w == w && S.h == h && S.rq == S.o.reflections * 2 + (S.o.ao > 3) + steady() * 8) return;
  S.w = w, S.h = h, S.rq = S.o.reflections * 2 + (S.o.ao > 3) + steady() * 8;
  S.hasPrev = false;
  for (Tex* t : {&S.col, &S.dep, &S.col2, &S.dep2, &S.ldr, &S.refl, &S.reflD, &S.aoT[0], &S.aoT[1], &S.raysT[0], &S.raysT[1]})
    drop(*t);
  for (auto& t : S.bloom) drop(t);
  for (auto& t : S.hist) {
    drop(t);
    if (steady()) t = tex(w, h, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, nullptr, true, false);
  }
  const int a = std::max(1, w / 2), b = std::max(1, h / 2), rw = S.o.reflections > 1 ? w : a, rh = S.o.reflections > 1 ? h : b;
  auto hdr = [](int x, int y) { return tex(x, y, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, nullptr, true, false); };
  auto dp = [](int x, int y) {
    return tex(x, y, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr, false, false);
  };
  S.col = hdr(w, h), S.dep = dp(w, h), S.col2 = hdr(w, h), S.dep2 = dp(w, h);
  S.ldr = tex(w, h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, true, false);
  S.refl = hdr(rw, rh), S.reflD = dp(rw, rh);
  for (auto& t : S.aoT)
    t = tex(S.o.ao > 3 ? w : a, S.o.ao > 3 ? h : b, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, true, false);
  for (auto& t : S.raysT) t = hdr(a, b);
  for (int i = 0; i < 5; i++)
    S.bloom[i] =
        tex(std::max(1, w >> (i + 1)), std::max(1, h >> (i + 1)), GL_R11F_G11F_B10F, GL_RGB, GL_HALF_FLOAT, nullptr, true,
            false);  // half the memory traffic of four channels
  target(S.fCol, S.col.id, w, h, S.dep.id);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    throw std::runtime_error("this graphics driver has no 16-bit colour targets");
  target(S.fCopy, S.col2.id, w, h, S.dep2.id);
  target(S.fLdr, S.ldr.id, w, h, S.dep.id);
  target(S.fRefl, S.refl.id, rw, rh, S.reflD.id);
}
void shadowMap() {
  const int layers = S.traced && S.o.rayShadows ? 4 : 2;  // with rays: again without what the rays find themselves
  if (S.smSize == S.o.shadowSize && S.smLayers == layers) return;
  S.smSize = S.o.shadowSize, S.smLayers = layers;
  if (S.sm) glDeleteTextures(1, &S.sm);
  glGenTextures(1, &S.sm);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D_ARRAY, S.sm);
  glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, S.smSize, S.smSize, layers, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT,
               nullptr);
  for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D_ARRAY, p, GL_LINEAR);
  for (GLenum p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D_ARRAY, p, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  S.smOk[0] = S.smOk[1] = false;
}
void bindShared() {
  auto b = [](int u, GLenum k, GLuint t) { glActiveTexture(GL_TEXTURE0 + u), glBindTexture(k, t); };
  b(4, GL_TEXTURE_2D_ARRAY, S.matA), b(5, GL_TEXTURE_2D_ARRAY, S.matB), b(6, GL_TEXTURE_2D, S.noiseT.id),
      b(7, GL_TEXTURE_2D, S.height.id);
  b(8, GL_TEXTURE_2D, S.splat.id), b(9, GL_TEXTURE_2D_ARRAY, S.sm), b(10, GL_TEXTURE_2D_ARRAY, S.sm);
  glBindSampler(10, S.raw);
  for (int i = 0; i < 3; i++) b(11 + i, GL_TEXTURE_3D, S.g[i]);
}
bool inside(const Mat4& a, V3 lo, V3 hi, bool persp) {
  const float* m = a.m;
  for (int ax = 0; ax < 2; ax++)
    for (int s = -1; s <= 1; s += 2) {
      double p[4];
      for (int i = 0; i < 4; i++) p[i] = m[i * 4 + 3] + s * m[i * 4 + ax];
      if (p[0] * (p[0] > 0 ? hi.x : lo.x) + p[1] * (p[1] > 0 ? hi.y : lo.y) + p[2] * (p[2] > 0 ? hi.z : lo.z) + p[3] < 0)
        return false;
    }
  if (!persp) return true;
  return m[3] * (m[3] > 0 ? hi.x : lo.x) + m[7] * (m[7] > 0 ? hi.y : lo.y) + m[11] * (m[11] > 0 ? hi.z : lo.z) + m[15] > 0;
}
void drawPlants(Prog& pr, const Mat4& cull, bool persp, bool mirror, int lodBias, double reach) {
  if (S.trees.empty()) return;
  static std::map<int, std::vector<Inst>> list;
  for (auto& l : list) l.second.clear();
  const double wz = S.fr.sun[3];
  for (auto& t : S.trees) {
    V3 lo = t.lo, hi = t.hi;
    if (mirror) lo.z = 2 * wz - t.hi.z, hi.z = 2 * wz - t.lo.z;
    if (!inside(cull, lo, hi, persp)) continue;
    double d = std::hypot(t.i.p[0] - S.eye.x, t.i.p[1] - S.eye.y) / S.o.range / (S.o.trees > 2 ? 2.6 : S.o.trees > 1 ? 1.5 : 1);
    if (d > reach) continue;
    int lod = std::min(2, (d < 32 ? 0 : d < 95 ? 1 : 2) + lodBias);
    list[t.kind * 100 + t.variant * 10 + lod].push_back(t.i);
  }
  for (auto& [key, v] : list) {
    if (v.empty()) continue;
    if (persp) {
      auto d = [](const Inst& i) { return std::hypot(i.p[0] - S.eye.x, i.p[1] - S.eye.y); };
      std::sort(v.begin(), v.end(), [&](const Inst& a, const Inst& b) { return d(a) < d(b); });
    }
    auto it = S.plants.find(key);
    if (it == S.plants.end())
      it = S.plants.emplace(key, upload(hd::plant(char(key / 100), key / 10 % 10, key % 10, std::min(S.o.trees, 2)))).first;
    pr.f("crown", float(it->second.lo.z * .4 + it->second.hi.z * .6),
         float(std::max({it->second.hi.x, it->second.hi.y, (it->second.hi.z - it->second.lo.z) * .45, .05})));
    glBindVertexArray(it->second.vao);
    glBindBuffer(GL_ARRAY_BUFFER, S.instBuf);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(Inst)), v.data(), GL_STREAM_DRAW);
    for (int i = 0; i < 3; i++) {
      glEnableVertexAttribArray(6 + i);
      glVertexAttribPointer(6 + i, 4, GL_FLOAT, false, sizeof(Inst), (void*)(size_t)(i * 16));
      glVertexAttribDivisor(6 + i, 1);
    }
    glDrawArraysInstanced(GL_TRIANGLES, 0, it->second.n, (GLsizei)v.size());
  }
}
double away(V3 lo, V3 hi) {
  const V3 d{std::max({lo.x - S.eye.x, S.eye.x - hi.x, 0.0}), std::max({lo.y - S.eye.y, S.eye.y - hi.y, 0.0}), 0};
  return dot(d, d);
}
constexpr double kFineReach = 45;  // metres to the small parts of houses
// The nearest come first, so that what they hide is never painted.
void drawBufs(const std::vector<Buf>& v, const Mat4& cull, bool persp, bool mirror, double reach = 1e9) {
  static std::vector<std::pair<double, const Buf*>> show;
  show.clear();
  for (auto& b : v) {
    if (!b.n) continue;
    V3 lo = b.lo, hi = b.hi;
    if (mirror) lo.z = 2 * S.fr.sun[3] - b.hi.z, hi.z = 2 * S.fr.sun[3] - b.lo.z;
    if (const double d = away(lo, hi); d < reach * reach && inside(cull, lo, hi, persp)) show.push_back({d, &b});
  }
  std::sort(show.begin(), show.end());
  for (auto& [d, b] : show) {
    glBindVertexArray(b->vao);
    glDrawArrays(GL_TRIANGLES, 0, b->n);
  }
}
}  // namespace
}  // namespace fpv
namespace {
struct Loading {
  GLuint fbo = 0;
  int w = 0, h = 0;
  bool done = false;
  double since = 0, last = 0, from = 0, to = 1, far_ = 0;
} L_;
void loadStep(double x) {  // 0 to 1
  if (!L_.fbo) return;
  const double t = GetTime();
  if (t - L_.since < .3 || t - L_.last < .05) return;
  x = L_.far_ = std::max(L_.far_, L_.from + (L_.to - L_.from) * std::min(x, 1.));  // it never goes back
  GLint draw_, read, view[4];
  GLfloat clear[4];
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_), glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
  glGetIntegerv(GL_VIEWPORT, view), glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
  const bool cut = glIsEnabled(GL_SCISSOR_TEST);
  GLint box[4];
  glGetIntegerv(GL_SCISSOR_BOX, box);
  glDisable(GL_SCISSOR_TEST);
  glBindFramebuffer(GL_READ_FRAMEBUFFER, L_.fbo), glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
  glBlitFramebuffer(0, 0, L_.w, L_.h, 0, 0, L_.w, L_.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  glEnable(GL_SCISSOR_TEST);
  auto bar = [&](double k, float r, float g, float b) {
    const int W = std::max(120, L_.w / 6), H = std::max(3, L_.h / 180);
    glScissor((L_.w - W) / 2, L_.h * 9 / 100, int(W * k), H), glClearColor(r, g, b, 1), glClear(GL_COLOR_BUFFER_BIT);
  };
  bar(1, .17f, .22f, .26f), bar(x, .88f, .48f, .16f);
  glScissor(box[0], box[1], box[2], box[3]);
  if (!cut) glDisable(GL_SCISSOR_TEST);
  SwapScreenBuffer();
  PollInputEvents();  // or the system believes that the program hangs
  glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw_), glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
  glViewport(view[0], view[1], view[2], view[3]), glClearColor(clear[0], clear[1], clear[2], clear[3]);
  L_.last = GetTime();
}
}  // namespace
#include "hd_real.h"
#include "hd_trace.h"
namespace fpv {
namespace {
void shadows(V3 fwd) {
  if (!S.o.shadows) return;
  shadowMap();
  const V3 L = S.world->theme.sun, X = norm(cross({0, 0, 1}, L)), Y = cross(L, X);
  const double R[2] = {28, std::min(180.0, S.world->terrain.half)};
  bool drawn = false;
  for (int c = 0; c < 2; c++) {
    V3 want = S.eye + V3{fwd.x, fwd.y, 0} * (R[c] * .5);
    double st = R[c] * (c ? .12 : .16), a = std::round(dot(want, X) / st) * st, b = std::round(dot(want, Y) / st) * st,
           z = std::round(dot(want, L) / 40) * 40;
    V3 C = X * a + Y * b + L * z;
    if (S.smOk[c]) {  // stays until the view is clearly beyond it, and the far one waits for the next picture
      const V3 off = want - S.smC[c];
      const double most = std::max({std::fabs(dot(off, X)) / st, std::fabs(dot(off, Y)) / st, std::fabs(dot(off, L)) / 40});
      if (most < .9 || (drawn && most < 1.8)) continue;
    }
    drawn = true;
    S.smOk[c] = true, S.smC[c] = C;
    Mat4 m;
    for (int i = 0; i < 3; i++)
      m.m[i * 4] = float(X[i] / R[c]), m.m[i * 4 + 1] = float(Y[i] / R[c]), m.m[i * 4 + 2] = float(-L[i] / 200);
    m.m[12] = float(-dot(C, X) / R[c]), m.m[13] = float(-dot(C, Y) / R[c]), m.m[14] = float(dot(C, L) / 200), m.m[15] = 1;
    S.fr.sm[c] = m;
    glBindFramebuffer(GL_FRAMEBUFFER, S.fSm);
    for (int only = 0; only < S.smLayers / 2; only++) {
      glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, S.sm, 0, c + only * 2);
      glDrawBuffer(GL_NONE);
      glReadBuffer(GL_NONE);
      glViewport(0, 0, S.smSize, S.smSize);
      glDepthMask(true);
      glClear(GL_DEPTH_BUFFER_BIT);
      glEnable(GL_DEPTH_TEST);
      glEnable(GL_POLYGON_OFFSET_FILL);
      glPolygonOffset(1.5f, 3);
      S.sDepth.use(), S.sDepth.f("depthPass", 1), S.sDepth.m("lm", m);
      if (!only) {
        drawBufs(S.chunks, m, false, false);
        if (realMap(*S.world)) realDepth(m, false, c ? 0 : reliefReach());
      }
      drawBufs(S.peaks, m, false, false);
      drawBufs(S.ground, m, false, false);
      S.pDepth.use(), S.pDepth.f("depthPass", 1), S.pDepth.m("lm", m);
      drawPlants(S.pDepth, m, false, false, c, 1e9);
      glDisable(GL_POLYGON_OFFSET_FILL);
    }
  }
}
void sendFrame();
void sendFrame() {
  glBindBuffer(GL_UNIFORM_BUFFER, S.ubo);
  glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameData), &S.fr, GL_STREAM_DRAW);
  glBindBufferBase(GL_UNIFORM_BUFFER, 0, S.ubo);
}
}  // namespace
}  // namespace fpv
#include "hd_frozen.h"
namespace fpv {
namespace {
void opaque(bool mirror) {
  glEnable(GL_DEPTH_TEST);
  glDepthMask(true);
  glDepthFunc(GL_LEQUAL);
  glDisable(GL_BLEND);
  glDisable(GL_CULL_FACE);
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_CULL_FACE), glCullFace(mirror ? GL_FRONT : GL_BACK);
  if (!mirror &&
      !frozen()) {  // first only how far away everything is, which costs next to nothing, then every pixel is painted once
    glColorMask(false, false, false, false);
    S.sOnly.use(), S.sOnly.f("depthPass", 0);
    drawBufs(S.chunks, S.full, true, false), drawBufs(S.fineB, S.full, true, false, kFineReach);
    if (realMap(*S.world)) realDepth(S.full, true, reliefReach());
    glColorMask(true, true, true, true);
  }
  Prog &stat = S.traced ? T.stat : S.stat, &plant = S.traced ? T.plant : S.plant, &terr = S.traced ? T.terr : S.terr;
  stat.use(), stat.f("depthPass", 0);
  drawBufs(S.chunks, S.full, true, mirror);
  if (!mirror) drawBufs(S.fineB, S.full, true, false, kFineReach);
  glDisable(GL_CULL_FACE);
  drawBufs(S.peaks, S.full, true, mirror);
  plant.use(), plant.f("depthPass", 0);
  drawPlants(plant, S.full, true, mirror, mirror ? 1 : 0, mirror ? 180 : 1e9);
  if (frozen())
    frozenDraw();
  else if (realMap(*S.world))
    realDraw();
  else {
    terr.use(), terr.f("depthPass", 0);
    drawBufs(S.ground, S.full, true, mirror);
  }
  if (!mirror && S.o.grass && S.o.masks) {
    if (S.grassQ != S.o.grass) {
      S.grassQ = S.o.grass;
      static const double gap[7] = {1, .85, .60, .44, .33, .26, .215};
      auto p = hd::poissonDisk(12, gap[S.o.grass], 11);
      std::vector<float> f;
      for (auto& q : p) f.insert(f.end(), {(float)q.x, (float)q.y, (float)q.z, float(hash01((uint32_t)f.size(), 2, 2) * 6.28)});
      S.grassN = (int)p.size();
      if (!S.grassPts) glGenBuffers(1, &S.grassPts);
      if (!S.grassB.n) {
        hd::Plantlet g;
        for (int i = 0; i < 3; i++) {
          double a = i * kPi / 3;
          V3 x{std::cos(a) * .36, std::sin(a) * .36, 0};
          g.card(V3{-x.y * .25, x.x * .25, .21}, x, {0, 0, .21}, {0, 0, 1}, 1, 15, 1);
        }
        S.grassB = upload(g.v);
      }
      glBindVertexArray(S.grassB.vao);
      glBindBuffer(GL_ARRAY_BUFFER, S.grassPts);
      glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(f.size() * 4), f.data(), GL_STATIC_DRAW);
      glEnableVertexAttribArray(6);
      glVertexAttribPointer(6, 4, GL_FLOAT, false, 16, nullptr);
      glVertexAttribDivisor(6, 1);
    }
    static const double far_[7] = {0, 26, 38, 52, 72, 105, 105};
    const double R = far_[S.o.grass] * S.o.range;
    Prog& blades = realMap(*S.world) ? realGrass() : S.traced ? T.grass : S.grass;
    blades.use();
    if (S.traced) traceWash(blades);
    glBindVertexArray(S.grassB.vao);
    const World& w = *S.world;
    for (int j = (int)std::floor((S.eye.y - R) / 12); j * 12 < S.eye.y + R; j++)
      for (int i = (int)std::floor((S.eye.x - R) / 12); i * 12 < S.eye.x + R; i++) {
        double x = i * 12, y = j * 12, g = w.ground(x + 6, y + 6);
        if (std::max(std::fabs(x + 6), std::fabs(y + 6)) > w.terrain.half - 8 || std::fabs(S.eye.z - g) > R + 20) continue;
        if (!inside(S.full, {x, y, g - 12}, {x + 12, y + 12, g + 12}, true)) continue;
        blades.f("tile", (float)x, (float)y, (float)R, 0);
        glDrawArraysInstanced(GL_TRIANGLES, 0, S.grassB.n, S.grassN);
      }
  }
  if (realMap(*S.world)) return realSky();
  S.sky.use();
  full();
}
}  // namespace
// The programs one after the other, so that the start screen can move in between.
static std::string gHead, gHeadV;
static size_t gStarted = 0;
static const std::vector<std::function<void()>>& starters() {
  using namespace glsl;
  static const std::vector<std::function<void()>> all{
      [] {
        gHead = kCommon, gHeadV = gHead;  // the shared helpers name the pixel position, which vertex shaders do not have
        for (size_t q; (q = gHeadV.find("gl_FragCoord")) != std::string::npos;) gHeadV.replace(q, 12, "vec4(0.)");
        S.mat = link(kFull, kMaterials);
      },
      [] { S.noise = link(kFull, kNoise); },
      [] { S.stat = link(gHeadV + kStaticV, gHead + kSurfaceF); },
      [] { S.terr = link(gHeadV + kStaticV, gHead + "#define TERRAIN\n" + kSurfaceF); },
      [] { S.plant = link(gHeadV + kPlantV, gHead + "#define PLANT\n" + kSurfaceF); },
      [] { S.grass = link(gHeadV + kGrassV, gHead + kSurfaceF); },
      [] { S.sOnly = link(gHeadV + kStaticV, gHead + "void main(){}"), S.sDepth = link(gHeadV + kStaticV, gHead + kDepthF); },
      [] { S.pDepth = link(gHeadV + kPlantV, gHead + kDepthF); },
      [] { S.sky = link(kFull, gHead + kSkyF); },
      [] { S.water = link(gHeadV + kWaterV, gHead + kWaterF); },
      [] { S.ao = link(kFull, gHead + kAoF), S.rays = link(kFull, gHead + kRaysF); },
      [] { S.blur = link(kFull, gHead + kBlurF), S.down = link(kFull, gHead + kDownF); },
      [] { S.resolve = link(gHeadV + kGlareV, gHead + kResolveF); },
      [] { S.final_ = link(kFull, gHead + kFinalF), S.steady = link(kFull, gHead + kSteadyF); },
      [] {
        glGenBuffers(1, &S.ubo), glGenBuffers(1, &S.instBuf), glGenVertexArrays(1, &S.empty);
        for (GLuint* f : {&S.fCol, &S.fCopy, &S.fLdr, &S.fRefl, &S.fAny, &S.fSm}) glGenFramebuffers(1, f);
        glGenSamplers(1, &S.raw);
        glSamplerParameteri(S.raw, GL_TEXTURE_COMPARE_MODE, GL_NONE);
        for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glSamplerParameteri(S.raw, p, GL_NEAREST);
        GLint out, view[4];
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &out), glGetIntegerv(GL_VIEWPORT, view);
        S.noiseT = tex(256, 256, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, nullptr, true, true);
        target(S.fAny, S.noiseT.id, 256, 256);
        glDisable(GL_BLEND), glDisable(GL_DEPTH_TEST);
        S.noise.use();
        full();
        glBindTexture(GL_TEXTURE_2D, S.noiseT.id);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)out), glViewport(view[0], view[1], view[2], view[3]);
        S.ready = true;
      }};
  return all;
}
bool hdStarting(double ms) {
  if (S.ready || !S.why.empty()) return false;
  if (rlGetVersion() != RL_OPENGL_33 && rlGetVersion() != RL_OPENGL_43) return S.why = "needs OpenGL 3.3", false;
  rlDrawRenderBatchActive();
  const double t0 = now();
  try {
    do starters()[gStarted++]();
    while (gStarted < starters().size() && (now() - t0) * 1000 < ms);
  } catch (std::exception& e) {
    S.why = e.what();
    fprintf(stderr, "enhanced graphics are not available: %s\n", e.what());
  }
  glUseProgram(0), glBindVertexArray(0), glEnable(GL_BLEND), glActiveTexture(GL_TEXTURE0), glBindTexture(GL_TEXTURE_2D, 0);
  return !S.ready && S.why.empty();
}
const char* hdStart() {
  while (hdStarting(1e9)) {}
  return S.ready ? nullptr : S.why.c_str();
}
// The game look keeps its bright colours on Extreme too: no film response, no weathering, no lens.
static bool photoLook() { return S.o.photo && !renderOptions().game; }
// Under a roof the picture gets lighter in the game look. One ray a frame feels whether there is one.
static float gameEye(const World& w, double dt) {
  static double roof = 0;
  static int n = 0;
  if (!renderOptions().game) return 1;
  const double a = ++n * 2.39996, z = .5 + .5 * std::fmod(n * .618034, 1.0), r = std::sqrt(1 - z * z);
  double d;
  V3 nn;
  Color3 c;
  const bool hit = w.raycast(S.eye, {r * std::cos(a), r * std::sin(a), z}, 25, d, nn, c);
  roof += (hit - roof) * std::min(1.0, clampv(dt, 0.0, .1) * 1.6);
  return float(1 + .75 * clampv((roof - .2) / .5, 0.0, 1.0));
}
static bool begin(const Camera& c, int w, int h, const World& world) {
  S.active = false;
  if (!S.on || hdStart()) return false;
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &S.out);
  try {
    sizes(w, h);
  } catch (std::exception& e) {
    S.ready = false, S.why = e.what();
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)S.out);
    return false;
  }
  S.world = &world, S.photo = realMap(world);
  if (S.asked.frozen && (I.broken || !realMap(world)) != S.stand) hdSet(S.asked, S.on);
  S.eye = c.pos;
  const double t = now(), dt = clampv(t - S.lastT, 0.0, 0.1);
  S.lastT = t;
  auto& fr = S.fr;
  auto& T = world.theme;
  auto put = [&](float* o, Color3 k, double s) {
    o[0] = float(lin(k.r) * s), o[1] = float(lin(k.g) * s), o[2] = float(lin(k.b) * s);
  };
  int layer;
  Color3 pc = pathColor(world, layer);
  double low = clampv((T.sun.z / len(T.sun) - .2) / .5, 0.0, 1.0);  // a low sun is warmer
  const float sc[3] = {3.1f, float(2.45 + .4 * low), float(1.75 + .75 * low)};
  for (int i = 0; i < 3; i++) fr.sunCol[i] = sc[i];
  put(fr.skyTop, T.skyTop, 1.0), put(fr.skyLow, T.skyLow, .95), put(fr.fogCol, T.fog, .95), put(fr.waterCol, T.water, .8);
  if (photoLook()) {  // a stronger sun against a paler sky, as the eye sees it at noon
    for (int i = 0; i < 3; i++) fr.sunCol[i] *= i == 2 ? 1.12f : i ? 1.2f : 1.22f;
    auto pale = [](float* c, float k, float s) {
      const float l = c[0] * .2126f + c[1] * .7152f + c[2] * .0722f;
      for (int i = 0; i < 3; i++) c[i] = (l + (c[i] - l) * k) * s;
    };
    pale(fr.skyTop, .82f, .80f), pale(fr.skyLow, .62f, .95f), pale(fr.fogCol, .55f, .95f), pale(fr.waterCol, .7f, .7f);
  }
  fr.fogCol[3] = pc.r / 255.f, fr.skyLow[3] = pc.g / 255.f, fr.skyTop[3] = pc.b / 255.f, fr.waterCol[3] = (float)layer;
  V3 sun = norm(T.sun);
  for (int i = 0; i < 3; i++) fr.sun[i] = (float)sun[i], fr.eye[i] = (float)c.pos[i], fr.peye[i] = (float)S.prevEye[i];
  fr.sun[3] = (float)world.waterZ, fr.eye[3] = (float)std::fmod(t, 3600.0), fr.peye[3] = steady() ? float(S.frames % 8) : 0;
  const double n = .03, far_ = 1700, y = std::tan(c.fovY * kPi / 360), x = y * w / h;
  V3 f = c.q.rot({1, 0, 0}), l = c.q.rot({0, 1, 0}), u = c.q.rot({0, 0, 1});
  Mat4 V, P, I;
  for (int i = 0; i < 3; i++) V.m[i * 4] = float(-l[i]), V.m[i * 4 + 1] = float(u[i]), V.m[i * 4 + 2] = float(-f[i]);
  V.m[15] = 1;
  P.m[0] = float(1 / x), P.m[5] = float(1 / y), P.m[10] = float(-(far_ + n) / (far_ - n)), P.m[11] = -1,
  P.m[14] = float(-2 * far_ * n / (far_ - n));
  fr.vp = mul(P, V);
  Mat4 still = fr.vp;
  S.aside[0] = S.aside[1] = 0;
  if (steady()) {
    static const float at[8][2] = {{.5f, .333f},   {.25f, .667f},  {.75f, .111f},  {.125f, .444f},
                                   {.625f, .778f}, {.375f, .222f}, {.875f, .556f}, {.0625f, .889f}};
    static int n8 = 0;
    n8 = (n8 + 1) % 8;
    S.aside[0] = (at[n8][0] * 2 - 1) / w, S.aside[1] = (at[n8][1] * 2 - 1) / h;
    P.m[8] = -S.aside[0], P.m[9] = -S.aside[1];
    fr.vp = mul(P, V);
  }
  Mat4 iv, ip;  // exact inverses, a general one would lose too much precision
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 3; j++) iv.m[i * 4 + j] = V.m[j * 4 + i];
  iv.m[15] = 1;
  ip.m[12] = float(-x * S.aside[0]), ip.m[13] = float(-y * S.aside[1]);
  ip.m[0] = float(x), ip.m[5] = float(y), ip.m[14] = -1, ip.m[11] = float(-(far_ - n) / (2 * far_ * n)),
  ip.m[15] = float((far_ + n) / (2 * far_ * n));
  fr.ivp = mul(iv, ip);
  fr.pvp = S.hasPrev ? S.prevVp : still;
  if (!S.hasPrev)
    for (int i = 0; i < 3; i++) fr.peye[i] = fr.eye[i];
  Mat4 tr;
  for (int i = 0; i < 4; i++) tr.m[i * 5] = 1;
  for (int i = 0; i < 3; i++) tr.m[12 + i] = float(-c.pos[i]);
  S.full = mul(fr.vp, tr);
  S.frames = S.hasPrev ? S.frames + 1 : 0;
  S.prevVp = still, S.prevEye = c.pos, S.hasPrev = true;
  glBindVertexArray(0);
  materials(S.o.texSize);
  const int key = thingsKey(S.o);
  L_.from = 0, L_.to = realMap(world) && iceBudget() ? .35 : 1;  // the painting takes longer than all the rest
  loadStep(.05);
  if (S.uid != world.uid || S.builtKey != key) {
    const auto n = std::make_shared<MapGL>();
    const Upload now_;
    if (S.uid != world.uid) {
      S.MapGL::free();
      buildGround(world, n, now_), S.giQ = -1, S.giWorld.reset();
    } else
      std::swap(n->height, S.height), std::swap(n->splat, S.splat), std::swap(n->flow, S.flow), std::swap(n->ground, S.ground),
          std::swap(n->waterB, S.waterB), n->snow = S.snow;
    loadStep(.2);
    buildThings(world, S.o, n, now_);
    S.MapGL::free();
    static_cast<MapGL&>(S) = std::move(*n);
    S.builtKey = key, S.smOk[0] = S.smOk[1] = false;
  }
  S.fr.sunCol[3] = S.snow;
  if (S.plantQ != S.o.trees) {
    for (auto& b : S.plants) b.second.free();
    S.plants.clear();
    S.plantQ = S.o.trees;
    S.smOk[0] = S.smOk[1] = false;
  }
  S.uid = world.uid;
  loadStep(.4);
  if (realMap(world)) {
    glGetError();
    realBuild(world), realFrame(fr);
  } else if (renderOptions().game)
    realFree();
  if (S.giQ != S.o.gi) bake(world);
  loadStep(1);
  giUpload();
  if (S.giMix > 0) S.giMix = std::min(1.0, S.giMix + dt * .7);
  auto& t4 = world.terrain;
  auto set = [](float* o, double a, double b, double c2, double d) {
    o[0] = (float)a, o[1] = (float)b, o[2] = (float)c2, o[3] = (float)d;
  };
  set(fr.res, w, h, 1.0 / w, 1.0 / h);
  set(fr.clip, realMap(world) && T.night, T.fogDist * 1.15, n, far_);
  set(fr.terr, t4.half, t4.cell, t4.n, S.giHalf);
  set(fr.o1, S.o.shadows,
      S.o.textures ? (S.o.displacement == 0   ? 0
                      : S.o.displacement == 1 ? 14
                      : S.o.displacement == 2 ? 30
                                              : 56)
                   : 0,
      S.o.splat, S.o.wear);
  set(fr.o2, S.o.sss, S.o.gi ? S.giMix : 0, S.o.water, S.o.clouds);
  set(fr.o3, S.o.textures, S.o.wind ? 1 : 0, 0, S.o.clouds ? 1 : 0);
  set(fr.smr, 28, std::min(180.0, t4.half), 1.0 / std::max(1, S.o.shadowSize), S.o.shadows > 2);
  set(fr.o4, photoLook(), 1.95, 0, S.o.fine);
  if (realMap(world)) fr.o4[0] = 1, fr.o4[1] = S.o.fine ? 1.95f : 1.75f, fr.o4[2] = 1, fr.o3[3] = 0;
  L_.done = true;
  S.dt = dt;
  S.traced = traceBegin(world, w, h);
  if (S.traced)
    set(fr.o5, S.o.rayShadows ? 2 : 0, S.o.mist * .01, S.o.rayMirrors ? S.o.rain * .01 : 0, S.o.rayMirrors),
        fr.o3[3] = S.o.cloudShadows;
  else
    set(fr.o5, 0, 0, 0, 0);
  S.active = true;
  return true;
}
static void draw() {
  if (!S.active) return;
  const int w = S.w, h = S.h;
  const V3 fwd{-S.fr.vp.m[2], -S.fr.vp.m[6], 0};
  double fl = std::max(1e-6, std::hypot(fwd.x, fwd.y));
  if (toFreeze() && (L_.fbo || ++I.wait > 3)) {  // a few pictures first, so that the pilot can read what is going on
    L_.from = .35, L_.to = 1;
    I.wait = 0, freezeMap(), R.iced = R.ice != 0;
    S.hasPrev = false;
  }
  sendFrame();
  bindShared();
  shadows(V3{fwd.x / fl, fwd.y / fl, 0});
  shadowMap();
  bindShared();
  bool wet = false;  // water in the direction of the view
  for (auto& b : S.waterB) wet = wet || inside(S.full, b.lo - V3{0, 0, .2}, b.hi + V3{0, 0, .2}, true);
  const bool mirror = wet && S.eye.z > S.world->waterZ + .02 && S.o.reflections;
  sendFrame();
  glBindFramebuffer(GL_FRAMEBUFFER, S.traced ? T.fG : S.fCol);
  glViewport(0, 0, w, h);
  opaque(false);
  if (S.traced) traceLight(), glBindFramebuffer(GL_FRAMEBUFFER, S.fCol), glViewport(0, 0, w, h);
  if (wet) {  // and hidden by nothing: the graphics card finds out and leaves out the mirror picture and the copy otherwise
    if (!S.seen) glGenQueries(1, &S.seen);
    glBeginQuery(GL_SAMPLES_PASSED, S.seen);
    glColorMask(false, false, false, false), glDepthMask(false);
    glEnable(GL_POLYGON_OFFSET_FILL), glPolygonOffset(-4, -64);
    S.sDepth.use(), S.sDepth.f("depthPass", 0);
    drawBufs(S.waterB, S.full, true, false);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glColorMask(true, true, true, true), glDepthMask(true);
    glEndQuery(GL_SAMPLES_PASSED);
    glBeginConditionalRender(S.seen, GL_QUERY_WAIT);
  }
  if (mirror) {
    float keep[4], k1[4], r[4];
    std::memcpy(keep, S.fr.o3, 16), std::memcpy(k1, S.fr.o1, 16), std::memcpy(r, S.fr.res, 16);
    S.fr.o3[2] = 1, S.fr.o1[1] = 0, S.fr.o1[0] = std::min(S.fr.o1[0], 1.f);
    S.fr.res[0] = (float)S.refl.w, S.fr.res[1] = (float)S.refl.h, S.fr.res[2] = 1.f / S.refl.w, S.fr.res[3] = 1.f / S.refl.h;
    sendFrame();
    glBindFramebuffer(GL_FRAMEBUFFER, S.fRefl);
    glViewport(0, 0, S.refl.w, S.refl.h);
    S.traced&& S.o.rayMirrors ? tracePlants() : opaque(true);
    glCullFace(GL_BACK);
    std::memcpy(S.fr.o3, keep, 16), std::memcpy(S.fr.o1, k1, 16), std::memcpy(S.fr.res, r, 16);
  }
  if (wet) {
    sendFrame();
    glViewport(0, 0, w, h);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, S.fCol);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S.fCopy);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, S.traced ? T.fG : S.fCol);
    Prog& water = S.traced ? T.water : S.water;
    water.use();
    water.tex("uCol", 0, S.col2.id), water.tex("uDep", 1, S.dep2.id), water.tex("uRef", 2, S.refl.id),
        water.tex("uFlow", 3, S.flow.id);
    water.f("hasRef", mirror);
    drawBufs(S.waterB, S.full, true, false);
    glEndConditionalRender();
  }
  glDisable(GL_DEPTH_TEST);
  glDepthMask(false);
  if (S.traced) traceMirrors();
  auto blur = [&](Tex* t) {
    S.blur.use();
    for (int i = 0; i < 2; i++) {
      target(S.fAny, t[1 - i].id, t[0].w, t[0].h);
      S.blur.tex("uTex", 0, t[i].id), S.blur.tex("uDep", 1, S.dep.id);
      S.blur.f("dir", i ? 0 : 1.f / t[0].w, i ? 1.f / t[0].h : 0);
      full();
    }
  };
  if (S.o.ao) {
    target(S.fAny, S.aoT[0].id, S.aoT[0].w, S.aoT[0].h);
    S.ao.use(), S.ao.tex("uDep", 0, S.dep.id), S.ao.f("taps", S.o.ao == 1 ? 8.f : S.o.ao == 2 ? 16.f : S.o.ao == 3 ? 32.f : 48.f);
    full();
    blur(S.aoT);
  }
  if (S.o.rays && S.o.shadows) {
    target(S.fAny, S.raysT[0].id, S.raysT[0].w, S.raysT[0].h);
    Prog& rays = S.traced ? T.rays : S.rays;
    rays.use(), rays.tex("uDep", 0, S.dep.id),
        rays.f("steps", S.o.rays == 1   ? 12.f
                        : S.o.rays == 2 ? 24.f
                        : S.o.rays == 3 ? 48.f
                                        : 80.f);
    full();
    blur(S.raysT);
  }
  if (S.o.bloom) {
    S.down.use();
    for (int i = 0; i < 5; i++) {
      const Tex& a = i ? S.bloom[i - 1] : S.col;
      target(S.fAny, S.bloom[i].id, S.bloom[i].w, S.bloom[i].h);
      S.down.tex("uTex", 0, a.id), S.down.f("k", 1.f / a.w, 1.f / a.h, i ? 0.f : S.fr.clip[0] > 0 ? .55f : 1.35f, 1);
      full();
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = 4; i > 0; i--) {
      target(S.fAny, S.bloom[i - 1].id, S.bloom[i - 1].w, S.bloom[i - 1].h);
      S.down.tex("uTex", 0, S.bloom[i].id), S.down.f("k", 1.f / S.bloom[i].w, 1.f / S.bloom[i].h, 0, 1);
      full();
    }
    glDisable(GL_BLEND);
  }
  if (realMap(*S.world)) realEye(S.dt);
  glBindFramebuffer(GL_FRAMEBUFFER, S.fAny);  // resolve without the depth buffer attached, it is being read
  target(S.fAny, S.ldr.id, w, h);
  Prog& resolve = S.traced ? T.resolve : S.resolve;
  resolve.use();
  resolve.tex("uCol", 0, S.col.id), resolve.tex("uDep", 1, S.dep.id), resolve.tex("uAo", 2, S.aoT[0].id),
      resolve.tex("uRays", 3, S.raysT[0].id);
  if (S.traced) resolve.tex("gM", 15, T.gM.id), resolve.f("lens", renderOptions().game ? 0.f : S.o.lens * .02f);
  glActiveTexture(GL_TEXTURE0 + 14);
  glBindTexture(GL_TEXTURE_2D, S.bloom[0].id);
  glUniform1i(resolve.at("uBloom"), 14);
  if (realMap(*S.world)) resolve.tex("uEye", 13, R.open.id);
  resolve.f("haze", frozen() ? 1.f : 0.f);
  resolve.f("veil", S.o.bloom * .02f), resolve.f("contact", S.o.shadows > 3);
  resolve.f("k", S.o.ao ? 1.f : 0.f, S.o.rays && S.o.shadows ? 1.f : 0.f, S.o.bloom * (S.fr.clip[0] > 0 ? .0020f : .0011f),
            S.o.exposure * .0056f * gameEye(*S.world, S.dt));
  full();
  if (steady()) {
    const int o = S.turn ^= 1;
    target(S.fAny, S.hist[o].id, w, h);
    S.steady.use(), S.steady.tex("uTex", 0, S.ldr.id), S.steady.tex("uDep", 1, S.dep.id),
        S.steady.tex("uHist", 2, S.hist[1 - o].id);
    S.steady.f("k", S.aside[0], S.aside[1], .09f, S.frames > 0);
    full();
    glBindFramebuffer(GL_READ_FRAMEBUFFER, S.fAny), glBindFramebuffer(GL_DRAW_FRAMEBUFFER, S.fLdr);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  }
  target(S.fLdr, 0, w, h);
  // hand back to rlgl as it expects things
  if (S.traced) traceDone();
  glBindSampler(10, 0);
  for (int i = 15; i >= 0; i--) glActiveTexture(GL_TEXTURE0 + i), glBindTexture(GL_TEXTURE_2D, 0);
  glBindVertexArray(0), glUseProgram(0), glBindBuffer(GL_ARRAY_BUFFER, 0);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_DEPTH_TEST);
  glDepthMask(true);
}
static void end() {
  if (!S.active) return void(S.world = nullptr);
  S.active = false;
  glDisable(GL_DEPTH_TEST), glDisable(GL_BLEND), glDepthMask(false);
  glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)S.out);
  glViewport(0, 0, S.w, S.h);
  sendFrame();
  Prog& final_ = S.traced ? T.final_ : S.final_;
  final_.use();
  final_.tex("uTex", 0, S.ldr.id), final_.tex("uDep", 1, S.dep.id);
  if (S.traced) traceMovers(final_);
  final_.f("k", S.o.fxaa && !steady(), S.o.blur * .01f, renderOptions().game ? 0.f : S.o.lens * .01f, S.o.sharpen * .01f);
  full();
  for (int i = 1; i >= 0; i--) glActiveTexture(GL_TEXTURE0 + i), glBindTexture(GL_TEXTURE_2D, 0);
  glBindVertexArray(0), glUseProgram(0);
  glEnable(GL_BLEND), glDepthMask(true);
  S.world = nullptr;
}
void hdLens(float& x, float& y, int w, int h) {
  if (!S.on || renderOptions().game || S.o.lens <= 0 || h <= 0) return;
  const float as = float(w) / h, k = .16f * S.o.lens * .01f, full_ = 1 + k * .25f * (as * as + 1);
  const float X = x / w - .5f, Y = y / h - .5f;
  float s = 1;
  for (int i = 0; i < 6; i++) s = full_ / (1 + k * s * s * (X * X * as * as + Y * Y));
  x = (.5f + X * s) * w, y = (.5f + Y * s) * h;
}
void drawSprites(const std::vector<Sprite>& v, const Camera& eye) {
  static unsigned int soft = 0;
  if (v.empty()) return;
  if (!soft) {
    std::vector<uint8_t> px(64 * 64 * 4, 255);
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) {
        double r = std::hypot(x - 31.5, y - 31.5) / 31.5, a = clampv(1 - r, 0.0, 1.0);
        px[(y * 64 + x) * 4 + 3] = uint8_t(255 * a * a * (3 - 2 * a));
      }
    soft = rlLoadTexture(px.data(), 64, 64, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    rlTextureParameters(soft, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
    rlTextureParameters(soft, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_LINEAR);
  }
  const V3 X = eye.q.rot({0, 1, 0}), Y = eye.q.rot({0, 0, 1});
  rlDrawRenderBatchActive();
  rlDisableDepthMask();
  rlDisableBackfaceCulling();
  for (int leaf = 0; leaf < 2; leaf++) {
    rlSetTexture(leaf ? rlGetTextureIdDefault() : soft);
    for (auto& s : v) {
      if ((s.turn != 0) != (leaf == 1)) continue;
      V3 x = X * s.size, y = Y * s.size;
      if (leaf) {
        Quat q = Quat::rotvec({s.turn, s.turn * .7, s.turn * 1.3});
        x = q.rot({1, 0, 0}) * s.size, y = q.rot({0, 1, 0}) * (s.size * .55);
      }
      const V3 o = s.p - eye.pos;  // the scene is drawn relative to the camera
      rlCheckRenderBatchLimit(4);
      rlBegin(RL_QUADS);
      rlColor4ub(s.c.r, s.c.g, s.c.b, (unsigned char)(255 * clampv(s.a, 0.0, 1.0)));
      V3 P[4] = {o - x - y, o + x - y, o + x + y, o - x + y};
      if (leaf) P[0] = o - x, P[1] = o - y, P[2] = o + x, P[3] = o + y;
      for (int i = 0; i < 4; i++) rlTexCoord2f(i == 1 || i == 2, i > 1), rlVertex3f((float)P[i].x, (float)P[i].y, (float)P[i].z);
      rlEnd();
    }
    rlDrawRenderBatchActive();
  }
  rlSetTexture(0);
  rlEnableDepthMask();
}
void drawAmbient(const World& w, const Camera& c, V3 quad, double radius, double wash, double dt) {
  struct Bit2 {
    V3 p, v;
    double t, life, size;
    Color3 c;
    bool leaf;
  };
  static std::vector<Bit2> b;
  static uint32_t n = 0, uid = 0;
  static double owed = 0, owedLeaf = 0, T = 0;
  if (uid != w.uid) b.clear(), uid = w.uid;
  if (!hdOn() || !S.o.particles) return b.clear();
  auto r = [&] { return hash01(++n, 5, 21); };
  const int lvl = S.o.particles;
  T += dt;
  std::vector<Sprite> out;
  // Pollen and dust hang in a box that travels with the camera and repeats, so none ever pops in.
  const double B = 16;
  const V3 f = c.q.rot({1, 0, 0});
  for (int i = 0; i < 90 * lvl; i++) {
    V3 h{hash01(i, 1, 4) * B, hash01(i, 2, 4) * B, hash01(i, 3, 4) * B}, d;
    h += V3{T * .25 + .5 * std::sin(T * .5 + i), T * .12 + .5 * std::cos(T * .4 + i * 2), .3 * std::sin(T * .7 + i * 3)};
    for (int a = 0; a < 3; a++) d[a] = std::fmod(std::fmod(h[a] - c.pos[a], B) + B, B) - B / 2;
    double l = len(d);
    if (dot(d, f) < 0 || l < .5) continue;
    V3 p = c.pos + d;
    if (p.z < std::max(w.ground(p.x, p.y), w.waterZ) + .1) continue;
    double sun = std::pow(std::max(0.0, dot(d, w.theme.sun) / l), 3.0);
    out.push_back({p,
                   .011 + .012 * hash01(i, 6, 4),
                   {255, 250, 226},
                   (realMap(*S.world) ? .16 : 1.) * (.30 + .6 * sun) * clampv((l - .5) / 1.5, 0.0, 1.0) *
                       clampv((B / 2 - l) / 3, 0.0, 1.0)});
  }
  // Leaves let go of the trees around.
  owedLeaf += dt * 5 * lvl;
  while (owedLeaf > 1 && b.size() < size_t(500 * lvl)) {
    owedLeaf--;
    if (w.plants.empty()) break;
    for (int k = 0; k < 12; k++) {
      auto& p = w.plants[size_t(r() * w.plants.size()) % w.plants.size()];
      if ((p.kind != 'o' && p.kind != 'b') || std::hypot(p.pos.x - c.pos.x, p.pos.y - c.pos.y) > 45) continue;
      V3 q{p.lo.x + (p.hi.x - p.lo.x) * r(), p.lo.y + (p.hi.y - p.lo.y) * r(), p.pos.z + (p.hi.z - p.pos.z) * (.45 + .4 * r())};
      b.push_back({q, {.6, .3, -.5}, 0, 9, .035 + .03 * r(), p.leaf, true});
      break;
    }
  }
  owedLeaf = std::min(owedLeaf, 2.0);
  // Air pushed down by the props lifts dust, leaves or spray.
  const double g = w.ground(quad.x, quad.y), fl = std::max(g, w.waterZ), h = quad.z - fl, reach = radius * 14;
  const bool wet = w.waterZ > g;
  if (h > -.1 && h < reach && wash > .25) {
    owed += dt * 130 * lvl * wash * wash * (1 - h / reach);
    Color3 gc = wet ? Color3{226, 240, 246} : [&] {
      auto& t = w.terrain;
      int i = clampv(int((quad.x + t.half) / t.cell), 0, t.n - 2), j = clampv(int((quad.y + t.half) / t.cell), 0, t.n - 2);
      Color3 k = t.col[(size_t(j) * (t.n - 1) + i) * 2];
      return Color3{uint8_t(k.r * .5 + 100), uint8_t(k.g * .5 + 92), uint8_t(k.b * .5 + 80)};
    }();
    for (; owed > 1 && b.size() < size_t(500 * lvl); owed--) {
      double a = r() * 2 * kPi, k = radius * (1 + 2 * r());
      V3 o{std::cos(a), std::sin(a), 0};
      b.push_back({V3{quad.x, quad.y, fl + .02} + o * k, o * ((2 + 5 * r()) * wash) + V3{0, 0, (wet ? 1.2 : .5) * r() * wash}, 0,
                   wet ? .7 : 1.5, radius * (.25 + .4 * r()), gc, false});
    }
  }
  owed = std::min(owed, 2.0);
  size_t k = 0;
  for (auto& e : b) {
    e.t += dt;
    if (e.t > e.life) continue;
    if (e.leaf) {
      double q = T * 2 + e.size * 900;
      e.p += V3{.5 + .7 * std::sin(q), .25 + .7 * std::cos(q * .8), -.75 - .25 * std::sin(q * 1.3)} * dt;
      if (e.p.z < w.ground(e.p.x, e.p.y) + .02) e.p.z = w.ground(e.p.x, e.p.y) + .02;
      out.push_back({e.p, e.size, e.c, clampv((e.life - e.t) / 1.5, 0.0, 1.0), 1 + q});
    } else {
      e.v = e.v * (1 - std::min(1.0, 2.2 * dt)) + V3{.2, .1, wet ? -2.5 : .15} * dt;
      e.p += e.v * dt;
      double u = e.t / e.life;
      out.push_back({e.p, e.size * (.6 + 2.2 * std::sqrt(u)), e.c, .26 * (1 - u) * std::min(1.0, e.t * 12)});
    }
    b[k++] = e;
  }
  b.resize(k);
  drawSprites(out, c);
}
// Behind the menu nothing is painted beforehand and no rays are sorted: that takes seconds and is done for the flight.
static HdOptions softer(HdOptions o) {
  if (o.frozen) {
    const HdOptions was = o;
    o = hdPreset(1), o.range = was.range, o.texSize = was.texSize, o.bloom = was.bloom, o.exposure = was.exposure,
    o.sharpen = was.sharpen, o.photo = was.photo;
  }
  o.rayShadows = o.rayLight = o.cloudShadows = false, o.rayMirrors = 0;
  return o;
}
static bool has(const World& w) { return S.on ? S.ready && S.uid == w.uid : false; }
void hdSoft(bool on) {
  if (S.soft == on) return;
  S.soft = on;
  hdSet(S.asked, S.on);
}
int hdFree() {
  static bool can = true;
  if (!can || !S.on) return 0;
  while (glGetError()) {}
  GLint left[4] = {0, 0, 0, 0};
  glGetIntegerv(0x9049, left);                                 // GL_GPU_MEMORY_INFO_CURRENT_AVAILABLE_VIDMEM_NVX
  if (glGetError()) left[0] = 0, glGetIntegerv(0x87FC, left);  // GL_TEXTURE_FREE_MEMORY_ATI
  if (glGetError()) left[0] = 0;
  can = left[0] > 0;
  return left[0] / 1024;
}
std::string hdMemory() {
  while (glGetError()) {}
  const GLenum kind[] = {GL_TEXTURE_2D, GL_TEXTURE_2D_ARRAY, GL_TEXTURE_3D};
  double tex = 0, buf = 0;
  int texs = 0, bufs = 0;
  glActiveTexture(GL_TEXTURE0);
  for (GLuint id = 1, none = 0; none < 2000 && id < 100000; id++, none++) {
    if (glIsTexture(id)) {
      none = 0, texs++;
      for (GLenum k : kind) {
        glBindTexture(k, id);
        if (glGetError()) continue;  // a texture of another kind
        for (int m = 0; m < 14; m++) {
          GLint w = 0, h = 0, d = 0, bits = 0;
          glGetTexLevelParameteriv(k, m, GL_TEXTURE_WIDTH, &w), glGetTexLevelParameteriv(k, m, GL_TEXTURE_HEIGHT, &h);
          glGetTexLevelParameteriv(k, m, GL_TEXTURE_DEPTH, &d);
          if (!w) break;
          for (GLenum c :
               {GL_TEXTURE_RED_SIZE, GL_TEXTURE_GREEN_SIZE, GL_TEXTURE_BLUE_SIZE, GL_TEXTURE_ALPHA_SIZE, GL_TEXTURE_DEPTH_SIZE}) {
            GLint b = 0;
            glGetTexLevelParameteriv(k, m, c, &b), bits += b;
          }
          tex += double(w) * h * std::max(1, d) * bits / 8;
        }
        glBindTexture(k, 0);
        break;
      }
      while (glGetError()) {}
    }
    if (glIsBuffer(id)) {
      none = 0, bufs++;
      GLint n = 0;
      glBindBuffer(GL_COPY_READ_BUFFER, id), glGetBufferParameteriv(GL_COPY_READ_BUFFER, GL_BUFFER_SIZE, &n);
      buf += n;
    }
  }
  glBindBuffer(GL_COPY_READ_BUFFER, 0);
  std::string s = std::to_string(texs) + " textures " + std::to_string(int(tex / 1048576)) + " MB, " + std::to_string(bufs) +
                  " buffers " + std::to_string(int(buf / 1048576)) + " MB";
  if (const int f = hdFree()) s += ", free " + std::to_string(f) + " MB";
  return s;
}
std::string hdGpu() {
  const char *r = (const char*)glGetString(GL_RENDERER), *v = (const char*)glGetString(GL_VERSION);
  return std::string(r ? r : "?") + ", OpenGL " + (v ? v : "?");
}
bool hdHeavy() { return S.asked.frozen || S.asked.traced(); }
bool hdPainted(const World& w) {
  return !hdHeavy() || (!S.soft && S.uid == (gameLooked(w) ? w.uid | 0x80000000u : w.uid));
}
// See ScenePrep. The options are those of a map behind the menu.
static std::shared_ptr<ScenePrep> prepare() {
  if (!S.on) return nullptr;
  auto p = std::make_shared<ScenePrep>();
  const HdOptions o = softer(S.asked);
  for (size_t i = gStarted; i < starters().size(); i++)
    p->gl.push_back([] {
      hdStarting(0);
      if (!S.why.empty()) throw std::runtime_error(S.why);
    });
  p->gl.push_back([n = o.texSize] { materials(n); });
  realPrograms([&](std::function<void()> f) { p->gl.push_back(std::move(f)); });
  p->work = [o](ScenePrep& s, const World& w) {
    const bool game = gameLooked(w);
    const Upload up{&s};
    auto look = game && !w.light.empty() ? std::make_shared<World>(gameLook(w)) : nullptr;
    const World& v = look ? *look : w;
    const auto n = std::make_shared<MapGL>();
    const auto r = std::make_shared<RealMapGL>();
    s.undo = [n, r] { n->free(), r->free(); };
    buildGround(v, n, up);
    if (s.stop) return;
    buildThings(v, o, n, up);
    if (s.stop) return;
    if (realMap(v)) realMake(v, o, false, r, up);
    if (s.stop) return;
    auto own = o.gi ? std::make_shared<World>(v) : nullptr;
    up.take([=, uid = v.uid, from = w.uid, real = realMap(v)] {  // from now on it is this one
      if (look) keepPainted(std::move(*look), from);
      S.MapGL::free();
      static_cast<MapGL&>(S) = std::move(*n);
      *n = {};
      S.uid = uid, S.builtKey = thingsKey(o), S.smOk[0] = S.smOk[1] = false;
      S.giQ = -1, S.giWorld = own, S.hasPrev = false;
      if (real) realTake(*r);
    });
  };
  return p;
}
void hdSet(const HdOptions& o, bool on) {
  if (o.shadows != S.o.shadows || o.wind != S.o.wind) S.smOk[0] = S.smOk[1] = false;
  S.o = o;
  S.asked = o;
  if (S.soft) S.o = softer(o);
  S.stand = S.o.frozen && (I.broken || S.photo == 0);
  // Nothing is painted there: this graphics card cannot keep the picture, or the map or look has none.
  if (S.stand) S.o = hdPreset(2), S.o.range = o.range;
  if (S.o.frozen)
    if (const char* e = std::getenv("FPV_FROZEN"))
      sscanf(e, "%d,%d", &S.o.frozen, &S.o.frozenPasses);  // for tests: millions of pixels, passes
  S.on = on;
  gHooks = {on ? prepare : nullptr, has, begin, draw, end};
}
bool hdOn() { return S.on && S.ready; }
bool hdPainting() { return S.on && toFreeze(); }
void hdLoading(unsigned picture, int w, int h) { L_ = {picture, w, h, false, GetTime()}; }
bool hdLoaded() { return L_.done; }
void hdLoadStep(double x) { loadStep(x); }
const char* hdInfo() {
  return S.on && S.gi && !S.gi->done ? "calculating bounce light" : S.on && T.job ? "sorting triangles for the rays" : "";
}
const char* hdTraceProblem() { return T.problem.empty() ? nullptr : T.problem.c_str(); }
bool hdTraced() { return hdOn() && S.traced && S.o.rayShadows; }
void hdDrones(const std::vector<HdDrone>& d) { T.before = std::move(T.drones), T.drones = d; }
}  // namespace fpv
