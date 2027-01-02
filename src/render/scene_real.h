// The photographic maps for weak computers: colour times light, two pictures per pixel and nothing else. Sun, sky and the
// streaks of dirt are folded into one light picture while loading. Included by scene.cpp only.
#include <cstring>
#include "things.h"
namespace fpv {
namespace {
struct LowVtx {
  float p[3], uv[2];
  uint16_t lm[2];
  uint8_t c[4];
};
struct LowMap {
  uint32_t uid = 0;
  bool ok = false;
  unsigned newThings = 0;  // its picture of objects, when it needs another one
  bool tall = false;       // with signs below
  unsigned tex[kReals] = {}, detail = 0, light = 0, ground = 0, sky = 0;
  struct Buf {
    unsigned vao = 0, vbo = 0;
    int n = 0;
    struct Cell {
      int from, n;
      V3 lo, hi;
    };
    std::vector<Cell> cells;  // neighbours lie together, so that what is out of sight is never sent
  } walls, floor, dome, things;
  int first[kReals + 1] = {}, near_ = 0;  // corners of the map itself, the land around follows
  float haze[3] = {};
  double open = 0, want = 0, look = 0, last = 0;  // how bright the view is, as a logarithm
  bool start = true;
  void free() {
    for (unsigned* t : {&detail, &light, &ground, &sky, &newThings})
      if (*t) rlUnloadTexture(*t), *t = 0;
    for (unsigned& t : tex)
      if (t) rlUnloadTexture(t), t = 0;
    for (auto* b : {&walls, &floor, &dome, &things}) {
      if (b->vbo) rlUnloadVertexBuffer(b->vbo), rlUnloadVertexArray(b->vao);
      *b = {};
    }
  }
};
static struct : LowMap {
  unsigned shader = 0, thing = 0, thingTex = 0, white = 0;
  bool thingTall = false;
  int mvp, eye, fog, params, tmvp, teye, tfog, tparams;
} gR;
constexpr double kLowLight = 5;  // brightest value of the folded light
double sunShare(int v) { return clampv((v - 18) / 225., 0., 1.); }  // JPEG leaves a little noise where there is none
double toLight(int v) { return std::pow(v / 255.0, 2.2); }
void lowLayout(unsigned vbo) {
  rlEnableVertexBuffer(vbo);
  const int st = sizeof(LowVtx);
  rlSetVertexAttribute(0, 3, RL_FLOAT, false, st, 0), rlSetVertexAttribute(1, 2, RL_FLOAT, false, st, 12);
  rlSetVertexAttribute(5, 2, 0x1403, true, st, 20), rlSetVertexAttribute(3, 4, RL_UNSIGNED_BYTE, true, st, 24);
  for (int i : {0, 1, 3, 5}) rlEnableVertexAttribute(i);
}
void lowUpload(LowMap::Buf& b, const std::vector<LowVtx>& v) {
  if (b.vbo) rlUnloadVertexBuffer(b.vbo), rlUnloadVertexArray(b.vao);
  b.n = (int)v.size();
  b.vao = rlLoadVertexArray();
  rlEnableVertexArray(b.vao);
  b.vbo = rlLoadVertexBuffer(v.data(), int(v.size() * sizeof(LowVtx)), false);
  lowLayout(b.vbo);
  rlDisableVertexArray(), rlDisableVertexBuffer();
}
// Sorts the triangles from..to by where they are, on a grid of 14 x 14 over the square of 2 x half.
void lowCells(LowMap::Buf& b, std::vector<LowVtx>& v, int from, int to, double half) {
  constexpr int N = 14;
  std::vector<std::pair<int, int>> t;
  t.reserve(size_t(to - from) / 3);
  for (int i = from; i + 2 < to; i += 3) {
    auto g = [&](int k) { return clampv(int(((v[i].p[k] + v[i + 1].p[k] + v[i + 2].p[k]) / 3 / half + 1) / 2 * N), 0, N - 1); };
    t.push_back({g(1) * N + g(0), i});
  }
  std::stable_sort(t.begin(), t.end(), [](auto& a, auto& c) { return a.first < c.first; });
  std::vector<LowVtx> o;
  o.reserve(size_t(to - from));
  int last = -1;
  for (auto& [cell, i] : t) {
    if (cell != last) b.cells.push_back({from + (int)o.size(), 0, {1e9, 1e9, 1e9}, {-1e9, -1e9, -1e9}}), last = cell;
    auto& c = b.cells.back();
    for (int k = 0; k < 3; k++) {
      const LowVtx& q = v[i + k];
      for (int m = 0; m < 3; m++) c.lo[m] = std::min(c.lo[m], (double)q.p[m]), c.hi[m] = std::max(c.hi[m], (double)q.p[m]);
      o.push_back(q);
    }
    c.n += 3;
  }
  std::copy(o.begin(), o.end(), v.begin() + from);
}
unsigned lowTexture(const Picture& p, bool repeat, bool mips) {
  const unsigned t = rlLoadTexture(p.px.data(), p.w, p.h, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8, 1);
  int n = 1;
  if (mips) rlGenTextureMipmaps(t, p.w, p.h, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8, &n);
  for (int a : {RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_T})
    rlTextureParameters(t, a, repeat ? RL_TEXTURE_WRAP_REPEAT : RL_TEXTURE_WRAP_CLAMP);
  rlTextureParameters(t, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
  rlTextureParameters(t, RL_TEXTURE_MIN_FILTER, mips ? RL_TEXTURE_FILTER_MIP_LINEAR : RL_TEXTURE_FILTER_LINEAR);
  if (mips && rlGetVersion() != RL_OPENGL_ES_20) rlTextureParameters(t, RL_TEXTURE_FILTER_ANISOTROPIC, 4);
  return t;
}
void lowShader() {
  const bool es = rlGetVersion() == RL_OPENGL_ES_20 || rlGetVersion() == RL_OPENGL_ES_30;
  std::string v = es ? "#version 100\nprecision highp float;\n#define IN attribute\n#define OUT varying\n"
                     : "#version 330\n#define IN in\n#define OUT out\n";
  std::string f = es ? "#version 100\n#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump "
                       "float;\n#endif\n#define IN varying\n#define COL gl_FragColor\n#define texture texture2D\n"
                     : "#version 330\n#define IN in\nout vec4 COL;\n";
  v += "IN vec3 vertexPosition;IN vec2 vertexTexCoord;IN vec2 vertexTexCoord2;IN vec4 vertexColor;uniform mat4 mvp;uniform vec3 "
       "eye;uniform vec4 params;OUT vec2 t;OUT vec2 l;OUT vec4 c;"
       "void main(){t=vertexTexCoord;l=vertexTexCoord2;vec3 d=vertexPosition-eye;float "
       "q=length(d)/params.x;c=vec4(vertexColor.rgb*"
       "params.y,(1.0-exp(-q*q))*params.z);gl_Position=mvp*vec4(d,1.0);}";
  // Colours are squared instead of raised to 2.2, the curve at the end answers with film-like contrast and undoes it.
  f += "IN vec2 t;IN vec2 l;IN vec4 c;uniform vec4 fog;uniform sampler2D texture0;uniform sampler2D uLight;"
       "void main(){vec3 a=texture(texture0,t).rgb,e=texture(uLight,l).rgb;vec3 x=mix(a*a*c.rgb*e*e*e,fog.rgb,c.a)*abs(fog.a);float n=step(fog.a,0.0);"
       "x=max(x-0.004,0.0);x=x*(6.2*x+0.5)/(x*(6.2*x+1.7)+0.06);"
       "float h=max(x.r,max(x.g,x.b)),s=(h-min(x.r,min(x.g,x.b)))/(h+0.02),l=dot(x,vec3(0.21,0.72,0.07));"  // as pale as life, like grade() of the other levels
       "float b=clamp((x.b-x.r)*3.0,0.0,1.0);x=mix(vec3(l)*mix(vec3(1.0),vec3(0.80,0.95,1.35),n),x,mix(max(0.55+0.36*s,0.86*b),0.70+0.35*smoothstep(0.1,0.5,h),n))*(1.0+(0.14*l+0.10*b)*(1.0-n));COL=vec4(x,1.0);}";
  gR.shader = rlLoadShaderCode(v.c_str(), f.c_str());
  gR.mvp = rlGetLocationUniform(gR.shader, "mvp"), gR.eye = rlGetLocationUniform(gR.shader, "eye");
  gR.fog = rlGetLocationUniform(gR.shader, "fog"), gR.params = rlGetLocationUniform(gR.shader, "params");
  // The same for objects and plants, which carry their light in their corners.
  auto swap = [](std::string s, const char* a, const char* b) { return s.replace(s.find(a), std::strlen(a), b); };
  v = swap(v, "vertexColor.rgb*params.y", "vertexColor.rgb*vertexColor.rgb*vertexColor.rgb*params.y");
  f = swap(f, "vec3 a=texture(texture0,t).rgb,e=texture(uLight,l).rgb;",
           "vec4 k=texture(texture0,t);if(k.a<0.42)discard;vec3 a=k.rgb,e=vec3(1.0);");
  gR.thing = rlLoadShaderCode(v.c_str(), f.c_str());
  gR.tmvp = rlGetLocationUniform(gR.thing, "mvp"), gR.teye = rlGetLocationUniform(gR.thing, "eye");
  gR.tfog = rlGetLocationUniform(gR.thing, "fog"), gR.tparams = rlGetLocationUniform(gR.thing, "params");
  const int zero = 0, one = 1;
  rlEnableShader(gR.shader);
  rlSetUniform(rlGetLocationUniform(gR.shader, "texture0"), &zero, RL_SHADER_UNIFORM_INT, 1);
  rlSetUniform(rlGetLocationUniform(gR.shader, "uLight"), &one, RL_SHADER_UNIFORM_INT, 1);
  rlDisableShader();
}
// False: this map has no pictures (any more) and is drawn like the others.
bool lowMake(const World& w, bool game, const Upload& up) {
  up.take([uid = w.uid, bare = w.light.empty(), game] {
    if (!bare) return;
    if (game) {
      gR.free();
      if (gR.thingTex) rlUnloadTexture(gR.thingTex), gR.thingTex = 0;
    }
    gR.uid = uid, gR.ok = false;
  });
  if (w.light.empty()) return false;
  auto n_ = std::make_shared<LowMap>();
  LowMap& n = *n_;
  n.uid = w.uid;
  if (up.p) {
    auto before = up.p->undo;
    up.p->undo = [n_, before] {
      n_->free();
      if (before) before();
    };
  } else
    gR.free(), gR.uid = w.uid, gR.ok = false;
  auto picture = [&](unsigned LowMap::* to, Picture p, bool repeat, bool mips) {
    up([n_, to, p = std::move(p), repeat, mips] { (*n_).*to = lowTexture(p, repeat, mips); });
  };
  auto mesh = [&](LowMap::Buf LowMap::* to, std::vector<LowVtx> v) { up([n_, to, v = std::move(v)] { lowUpload((*n_).*to, v); }); };
  const std::string dir = w.light + "/";
  Picture lp = loadPicture(dir + "light.jpg"), wp = loadPicture(dir + "way.jpg"), gl = loadPicture(dir + "ground.jpg"),
          gw = loadPicture(dir + "groundway.jpg"), sky = loadPicture(dir + "sky.jpg", 2);
  const RealLayout L = realLayout(w);
  if (!lp || !wp || !gl || !gw || !sky) return false;  // drawn like any other map then
  if (up.stopped()) return true;
  up([] { if (!gR.shader) lowShader(); });
  {
    const ThingMesh m = thingMesh(w, L, {lp, wp, gl, gw}, 1);
    std::vector<LowVtx> v(m.v.size());
    for (size_t i = 0; i < v.size(); i++) {
      const ThingVtx& a = m.v[i];
      LowVtx& o = v[i];
      const V3 n{a.n[0] / 127., a.n[1] / 127., a.n[2] / 127.};
      const double s = a.e[3] / 255. * std::max(0., dot(n, w.theme.sun)), sun[3] = {w.theme.sunLight.x, w.theme.sunLight.y, w.theme.sunLight.z};
      for (int q = 0; q < 3; q++) {
        o.p[q] = a.p[q];
        const double e = a.e[q] / 255.;
        o.c[q] = uint8_t(clampv(std::cbrt((e * e * e * 3 + .02 + sun[q] * s) / kLowLight), 0., 1.) * 255 + .5);
      }
      o.c[3] = 255, o.uv[0] = a.uv[0] / 65535.f, o.uv[1] = a.uv[1] / 65535.f, o.lm[0] = o.lm[1] = 0;
    }
    lowCells(n.things, v, 0, (int)v.size(), w.terrain.half);
    const bool any = !v.empty();
    mesh(&LowMap::things, std::move(v));
    n.tall = !w.glows.empty();
    if (any)
      if (Picture c = thingPicture(dir))
        up([n_, c = std::move(c)] {
          if (gR.thingTex && gR.thingTall == n_->tall) return;
          unsigned& to = n_->newThings;
          to = rlLoadTexture(c.px.data(), c.w, c.h, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
          int k = 1;
          rlGenTextureMipmaps(to, c.w, c.h, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, &k);
          rlTextureParameters(to, RL_TEXTURE_MAG_FILTER, RL_TEXTURE_FILTER_LINEAR);
          rlTextureParameters(to, RL_TEXTURE_MIN_FILTER, RL_TEXTURE_FILTER_MIP_LINEAR);
        });
  }
  if (lp.w != L.w || lp.h != L.h || wp.px.size() != lp.px.size()) return false;
  double cube[256], curve[4096];
  for (int i = 0; i < 256; i++) cube[i] = i / 255. * (i / 255.) * (i / 255.) * 3;
  for (int i = 0; i < 4096; i++) curve[i] = std::cbrt(i / 4095.) * 255 + .5;
  auto pack = [&](double v) { return uint8_t(curve[clampv(int(v / kLowLight * 4095), 0, 4095)]); };
  const double sunK[3] = {w.theme.sunLight.x, w.theme.sunLight.y, w.theme.sunLight.z};
  for (auto& c : L.charts) {
    if (up.stopped()) return true;
    const Face& F = w.faces[c.face];
    const double nl = std::max(0., dot(F.n, w.theme.sun));
    const int m = F.mat;
    const bool wall = std::fabs(F.n.z) < .5, dirty = m <= rBrick || m == rRoof;
    for (int y = 0; y < c.h; y++)
      for (int x = 0; x < c.w; x++) {
        uint8_t* o = &lp.px[(size_t(c.y + y) * lp.w + c.x + x) * 3];
        const double s = sunShare(wp.px[(size_t(c.y + y) * lp.w + c.x + x) * 3 + 2]) * nl;
        double k = 1, e[3] = {cube[o[0]], cube[o[1]], cube[o[2]]};
        const double l = e[0] * .21 + e[1] * .72 + e[2] * .07, h = clampv((l - .01) / .11, 0., 1.);
        for (double& q : e) q = l + (q - l) * h + .02;  // dark corners: no tint from the JPEG, never quite black
        if (dirty) {
          const V3 p = c.at(w, c.x + x, c.y + y);
          if (wall) {
            const double u = p.x + p.y, n = softNoise(u * 2.1, p.z * .11, 61) * .65 + softNoise(u * 5.5, p.z * .25, 62) * .35;
            k = 1 - w.wear * (.45 - .5 * clampv((n - .25) / .4, 0., 1.));
          } else
            k = 1 - .32 * w.wear +
                .42 * w.wear * clampv((softNoise(p.x * .6, p.y * .6, 63) * .6 + softNoise(p.x * 1.9, p.y * 1.9, 64) * .4 - .25) / .45, 0.,
                             1.);
        }
        if (!dirty) {
          const V3 p = c.at(w, c.x + x, c.y + y);
          const double u = p.x + p.y * (wall ? 1 : .3), t = wall ? p.z : p.y - p.x * .3;
          k = .80 + .40 * (softNoise(u * .45, t * .45, 67) * .6 + softNoise(u * 1.7, t * 1.7, 68) * .4);
        }
        const double st = std::fmod(c.at(w, c.x + x, c.y + y).z - .15, 3.3);
        const bool dado = w.dado && m == rOffice && wall && st < 1.34;  // the painted lower half of office walls
        const double tint[3] = {.45, .62, .56};
        for (int q = 0; q < 3; q++) o[q] = pack((e[q] + sunK[q] * s) * k * (dado ? tint[q] : 1));
      }
  }
  double mean[13][3];
  auto load = [&](const char* n, int i, int size) {
    Picture p = loadPicture(dir + n + ".jpg");
    if (p && p.w > size) p = loadPicture(dir + n + ".jpg", p.w / size);
    double s[3] = {};
    for (size_t k = 0; k + 2 < p.px.size(); k += 3 * 31)
      for (int q = 0; q < 3; q++) s[q] += p.px[k + q] / 255. * (p.px[k + q] / 255.) / double((p.px.size() + 92) / 93);
    for (int q = 0; q < 3; q++) mean[i][q] = std::max(s[q], .004);
    return p;
  };
  for (int i = 0; i < kReals; i++) {
    Picture p = load(kRealNames[i], i, 512);
    if (!p) return false;
    if (up.stopped()) return true;
    up([n_, i, p = std::move(p)] { n_->tex[i] = lowTexture(p, true, true); });
  }
  Picture as = load("asphalt", 11, 512);
  const Picture soil = w.earth ? load("rubble", 10, 512) : Picture{}, gr = load("grass", 12, 256);
  if (!as || !gr) return false;
  if (!w.earth)  // this grain lies over grass and gravel as well: the long cracks of asphalt have no business there
    for (size_t k = 0; k < as.px.size(); k++) {
      const double m = std::sqrt(mean[11][k % 3]) * 255;
      as.px[k] = uint8_t(clampv(m + (as.px[k] - m) * .6, m * .80, 255.));
    }
  picture(&LowMap::light, std::move(lp), false, false);
  const RealMesh m = realMesh(w, L);
  std::copy(m.first, m.first + kReals + 1, n.first);
  std::vector<LowVtx> v(m.v.size());
  auto put = [](LowVtx& o, V3 p, double u, double t, double lu, double lt, double r, double g, double b) {
    o = {{(float)p.x, (float)p.y, (float)p.z},
         {(float)u, (float)t},
         {uint16_t(clampv(lu, 0., 1.) * 65535 + .5), uint16_t(clampv(lt, 0., 1.) * 65535 + .5)},
         {u8(r), u8(g), u8(b), 255}};
  };
  for (size_t i = 0; i < v.size(); i++) {
    const RealVtx& a = m.v[i];
    const int k = a.m[0];
    auto c = [&](int q) { return toLight(a.c[q]) / mean[k][q] / 4 * 255; };  // the shader multiplies by four again
    put(v[i], {a.p[0], a.p[1], a.p[2]}, a.uv[0] / w.tile[k], a.uv[1] / w.tile[k], a.lm[0], a.lm[1], c(0), c(1), c(2));
  }
  for (int i = 0; i < kReals; i++) lowCells(n.walls, v, n.first[i], n.first[i + 1], std::min(w.terrain.half, w.size * 1.1));
  mesh(&LowMap::walls, std::move(v));
  if (up.stopped()) return true;
  // The ground: colour of what covers it and its light in one picture, the grain of asphalt over it.
  const int G = 1024;
  const auto cover = groundCover(w, G);
  Picture base;
  base.w = base.h = G, base.px.resize(size_t(G) * G * 3);
  const Picture gv = load("rubble", 10, 256);
  double open[3] = {};
  for (int x = 0; x < gl.w; x++)
    for (int q = 0; q < 3; q++) open[q] += cube[gl.px[(size_t(gl.h / 25) * gl.w + x) * 3 + q]] / gl.w;
  const double half = w.terrain.half;
  for (int y = 0; y < G; y++)
    for (int x = 0; x < G; x++) {
      const uint8_t* k = &cover[(size_t(y) * G + x) * 4];
      const double X = ((x + .5) / G * 2 - 1) * half, Y = ((y + .5) / G * 2 - 1) * half;
      const int lx = clampv(int((X / w.groundLight * .5 + .5) * gl.w), 0, gl.w - 1),
                ly = clampv(int((Y / w.groundLight * .5 + .5) * gl.h), 0, gl.h - 1);
      const size_t g = (size_t(ly) * gl.w + lx) * 3;
      V3 n;
      w.terrain.height(X, Y, &n);
      const double out = clampv((std::max(std::fabs(X), std::fabs(Y)) - w.groundLight + 12) / 10, 0., 1.);  // beyond the light picture: open land
      const double s = (sunShare(gw.px[g + 2]) * (1 - out) + out) * std::max(0., dot(n, w.theme.sun)), damp = 1 - .4 * k[3] / 255.;
      auto at = [&](const Picture& p, int q) { return toLight(p.px[(size_t(y * 3 % p.h) * p.w + x * 3 % p.w) * 3 + q]); };
      const double big = softNoise(X * .07, Y * .07, 65), fine = softNoise(X * .8, Y * .8, 66), L = .8 * w.lush, a[3] = {.70 - .24 * L, .68 - .02 * L, .56 - .26 * L};
      for (int q = 0; q < 3; q++) {
        const double c = k[0] / 255. * mean[11][q] * (.8 + .35 * big) + k[1] / 255. * at(gv, q) +
                         k[2] / 255. * at(gr, q) * a[q] * (.6 + .7 * big) * (.75 + .5 * fine) +
                         std::max(0., 252. - k[0] - k[1] - k[2]) / 255. * (.70 + .05 * q) * (.9 + .15 * big);
        base.px[(size_t(y) * G + x) * 3 + q] = pack((cube[gl.px[g + q]] * (1 - out) + open[q] * out + sunK[q] * s) * c * damp * 4);
      }
    }
  std::array<uint8_t, 3> rimColour;
  // Far away the last row is drawn out to the horizon, so it must have one colour.
  {
    double sum[3] = {};
    for (int i = 0; i < G; i++)
      for (int q = 0; q < 3; q++)
        sum[q] += (base.px[size_t(i) * 3 + q] + base.px[(size_t(G - 1) * G + i) * 3 + q] + base.px[size_t(i) * G * 3 + q] +
                   base.px[(size_t(i) * G + G - 1) * 3 + q]) / (4. * G);
    const int rim = G / 12;
    for (int q = 0; q < 3; q++) rimColour[q] = uint8_t(sum[q] + .5);
    for (int y = 0; y < G; y++)
      for (int x = 0; x < G; x++) {
        const int d = std::min(std::min(x, y), std::min(G - 1 - x, G - 1 - y));
        if (d >= rim || w.snowZ < 1e8) continue;  // snow and rock go on beyond the edge as they are
        const double k = d < 3 ? 0 : double(d) / rim;
        for (int q = 0; q < 3; q++) {
          uint8_t& o = base.px[(size_t(y) * G + x) * 3 + q];
          o = uint8_t(sum[q] + (o - sum[q]) * k + .5);
        }
      }
  }
  for (int y = 0; y < 2; y++)
    for (int x = 0; x < 2; x++)
      for (int q = 0; q < 3; q++) base.px[(size_t(y) * G + x) * 3 + q] = pack(4 * std::max(std::pow(rimColour[q] / 255., 3) * kLowLight, 1e-3) + 1);
  picture(&LowMap::ground, std::move(base), false, true);
  if (up.stopped()) return true;
  const int grain = w.earth ? 10 : 11;
  picture(&LowMap::detail, w.earth ? soil : as, true, true);
  const double haze[3] = {.62, .70, .76};
  double hz[3] = {}, cnt = 0;
  for (int y = int(sky.h * .84); y < int(sky.h * .88); y++)
    for (int x = 0; x < sky.w; x += 3, cnt++)
      for (int q = 0; q < 3; q++) {
        const double c = sky.px[(size_t(y) * sky.w + x) * 3 + q] / 255.;
        hz[q] += std::min(c * c * 4, 1.5);
      }
  for (int q = 0; q < 3; q++) n.haze[q] = float(cnt ? hz[q] / cnt : haze[q]);
  std::vector<LowVtx> fl;
  const Terrain& t = w.terrain;
  auto G4 = [&](V3 a, V3 b, V3 c, V3 d) {
    for (V3 p : {a, b, c, a, c, d}) {
      LowVtx o;
      // The photograph is laid down in soft waves, so its repeats do not line up in rows.
      const double wx = 3.2 * softNoise(p.x * .05, p.y * .05, 73), wy = 3.2 * softNoise(p.x * .05, p.y * .05, 74);
      put(o, p, (p.x + wx) / w.tile[grain], (p.y + wy) / w.tile[grain], p.x / half * .5 + .5, p.y / half * .5 + .5, 63.75 / 4 / mean[grain][0], 63.75 / 4 / mean[grain][1],
          63.75 / 4 / mean[grain][2]);
      fl.push_back(o);
    }
  };
  for (int j = 0; j + 1 < t.n; j++)
    for (int i = 0; i + 1 < t.n; i++) {
      auto P = [&](int a, int b) { return V3{(i + a) * t.cell - t.half, (j + b) * t.cell - t.half, t.at(i + a, j + b)}; };
      G4(P(0, 0), P(1, 0), P(1, 1), P(0, 1));
    }
  {  // the land around, with its light in its colours; its light picture is one point of the rim
    V3 rim, lamp;  // light of the ground picture there, and in the bright point hidden under the edge of the land
    const uint8_t* o = &rimColour[0];
    for (int q = 0; q < 3; q++) rim[q] = std::max(std::pow(o[q] / 255., 3) * kLowLight, 1e-3), lamp[q] = 4 * rim[q] + 1;
    n.near_ = (int)fl.size();
    for (auto& a : landMesh(w, 1)) {
      LowVtx v2;
      double c[3];
      const double nl = std::max(0., dot(a.n, w.theme.sun)), flat = std::max(.1, w.theme.sun.z);
      for (int q = 0; q < 3; q++) {
        const double own = rim[q] * (.45 + .55 * nl / flat), wild = a.c[q] * (open[q] + sunK[q] * nl) * 4;
        c[q] = (own + (wild - own) * a.wild) / lamp[q] * 63.75 / 4 / mean[grain][q];
      }
      put(v2, a.p, (a.p.x + a.p.z * .7) * .13 / w.tile[grain], (a.p.y + a.p.z * .7) * .13 / w.tile[grain], .0005, .0005, c[0], c[1], c[2]);
      fl.push_back(v2);
    }
  }
  lowCells(n.floor, fl, 0, n.near_, w.terrain.half), lowCells(n.floor, fl, n.near_, (int)fl.size(), 1050);
  mesh(&LowMap::floor, std::move(fl));
  std::vector<LowVtx> d;
  const double turn = w.theme.skySun / 360 + std::atan2(w.theme.sun.y, w.theme.sun.x) / (2 * kPi);
  const int N = 40, R = 14;
  for (int i = 0; i < N; i++)
    for (int j = 0; j < R; j++) {
      auto P = [&](int a, int b) {
        const double az = 2 * kPi * (i + a) / N, th = kPi * (9 / 16.) * (j + b) / R;
        LowVtx o;
        put(o, V3{std::sin(th) * std::cos(az), std::sin(th) * std::sin(az), std::cos(th)} * 900, turn - double(i + a) / N,
            double(j + b) / R, .5, .5, 255, 255, 255);
        return o;
      };
      const LowVtx a = P(0, 0), b = P(1, 0), c = P(1, 1), e = P(0, 1);
      for (auto& q : {a, b, c, a, c, e}) d.push_back(q);
    }
  mesh(&LowMap::dome, std::move(d));
  up([n_, sky = std::move(sky)] {
    n_->sky = lowTexture(sky, false, false);
    rlTextureParameters(n_->sky, RL_TEXTURE_WRAP_S, RL_TEXTURE_WRAP_REPEAT);
    if (!gR.white) {
      const uint8_t one[4] = {255, 255, 255, 255};
      gR.white = rlLoadTexture(one, 1, 1, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1);
    }
  });
  up.take([n_] {
    gR.free();
    static_cast<LowMap&>(gR) = std::move(*n_);
    if (gR.newThings) {
      if (gR.thingTex) rlUnloadTexture(gR.thingTex);
      gR.thingTex = gR.newThings, gR.newThings = 0, gR.thingTall = gR.tall;
    }
    *n_ = {};
    gR.ok = true;
  });
  return true;
}
void lowDraw(const World& w) {
  // The camera answers to how bright the view is, like the one of the other levels. Reading the picture back would make a small
  // computer wait, a few rays ten times a second are enough to know: is it sky, in the sun or in the shade.
  const double now = sceneClock(),
               dt = clampv(now - gR.last, 0., 1.);
  gR.last = now;
  if ((gR.look -= dt) <= 0) {
    gR.look = .1;
    double t;
    V3 k;
    Color3 c;
    int sky = 0;
    for (int i = 0; i < 12; i++) {
      const double z = 1 - (i + .5) / 12 * 1.05, a = i * 2.39996, s = std::sqrt(std::max(0., 1 - z * z));
      sky += !w.raycast(gEye, {s * std::cos(a), s * std::sin(a), z}, 60, t, k, c);
    }
    const double open = clampv(sky / 6., .02, 1.);  // light of the sky that gets here
    const V3 f = norm({gMvp[3], gMvp[7], gMvp[11]}), x = norm({gMvp[0], gMvp[4], gMvp[8]}), y = cross(x, f);
    double sum = 0;
    for (int i = 0; i < 24; i++) {
      const V3 d = norm(f + x * (((i % 6) + .5) / 3 - 1) * 1.1 + y * ((i / 6 + .5) / 2 - 1) * .65);
      double l = .55;
      if (w.raycast(gEye, d, 200, t, k, c)) {
        double far_;
        V3 n;
        Color3 q;
        const double nl = dot(k, w.theme.sun);
        const bool lit = nl > 0 && !w.raycast(gEye + d * t + k * .05, w.theme.sun, 120, far_, n, q);
        l = toLight(int(.3 * c.r + .6 * c.g + .1 * c.b)) * (.40 * open + (lit ? 2.8 * nl : 0));
      }
      sum += std::log(clampv(l, .004, 2.));
    }
    gR.want = sum / 24;
  }
  gR.open += (gR.want - gR.open) * (gR.start ? 1 : 1 - std::exp(-dt * 3.5)), gR.start = false;
  const float bright = w.theme.night ? 2.3f : (float)std::min(8., .33 * std::exp(-.5 * gR.open + .7 * std::max(0., -3.2 - gR.open)));  // fitted to the level High on six maps
  rlEnableShader(gR.shader);
  Matrix M{};
  const float* d = gMvp;
  M.m0 = d[0], M.m1 = d[1], M.m2 = d[2], M.m3 = d[3], M.m4 = d[4], M.m5 = d[5], M.m6 = d[6], M.m7 = d[7];
  M.m8 = d[8], M.m9 = d[9], M.m10 = d[10], M.m11 = d[11], M.m12 = d[12], M.m13 = d[13], M.m14 = d[14], M.m15 = d[15];
  rlSetUniformMatrix(gR.mvp, M);
  const float fog[4] = {gR.haze[0], gR.haze[1], gR.haze[2], w.theme.night ? -bright : bright};
  rlSetUniform(gR.fog, fog, RL_SHADER_UNIFORM_VEC4, 1);
  auto set = [&](V3 e, double dist, double mul, double most) {
    const float a[3] = {(float)e.x, (float)e.y, (float)e.z}, p[4] = {(float)dist, (float)mul, (float)most, 0};
    rlSetUniform(gR.eye, a, RL_SHADER_UNIFORM_VEC3, 1), rlSetUniform(gR.params, p, RL_SHADER_UNIFORM_VEC4, 1);
  };
  auto draw = [&](const LowMap::Buf& b, int from, int n, unsigned colour, unsigned light) {
    if (!n) return;
    rlActiveTextureSlot(1), rlEnableTexture(light);
    rlActiveTextureSlot(0), rlEnableTexture(colour);
    if (!rlEnableVertexArray(b.vao)) lowLayout(b.vbo);  // OpenGL ES 2 without vertex array objects
    if (b.cells.empty()) return rlDrawVertexArray(from, n);
    int a = 0, m = 0;  // cells in sight that follow each other are drawn at once
    for (auto& c : b.cells) {
      if (c.from < from || c.from >= from + n || !visible(c.lo, c.hi)) continue;
      if (m && a + m != c.from) rlDrawVertexArray(a, m), m = 0;
      if (!m) a = c.from;
      m += c.n, gW.drawn += c.n / 3;
    }
    if (m) rlDrawVertexArray(a, m);
  };
  set(gEye, w.theme.fogDist, 4 * kLowLight, .92);
  rlEnableBackfaceCulling();
  for (int i = 0; i < kReals; i++) draw(gR.walls, gR.first[i], gR.first[i + 1] - gR.first[i], gR.tex[i], gR.light);
  draw(gR.floor, 0, gR.near_, gR.detail, gR.ground);
  set(gEye, w.theme.fogDist * 1.7, 4 * kLowLight, .85);  // mountains stay in sight through the haze
  draw(gR.floor, gR.near_, gR.floor.n - gR.near_, gR.detail, gR.ground);
  rlDisableBackfaceCulling();
  if (gR.thingTex && gR.things.n) {
    rlEnableShader(gR.thing);
    const float a[3] = {(float)gEye.x, (float)gEye.y, (float)gEye.z}, p[4] = {(float)w.theme.fogDist, float(kLowLight), .92f, 0};
    rlSetUniformMatrix(gR.tmvp, M);
    rlSetUniform(gR.tfog, fog, RL_SHADER_UNIFORM_VEC4, 1), rlSetUniform(gR.teye, a, RL_SHADER_UNIFORM_VEC3, 1);
    rlSetUniform(gR.tparams, p, RL_SHADER_UNIFORM_VEC4, 1);
    draw(gR.things, 0, gR.things.n, gR.thingTex, gR.white);
    rlEnableShader(gR.shader);
  }
  set({0, 0, 0}, 1e6, 4, 0);  // the sky last, only where nothing else is
  draw(gR.dome, 0, gR.dome.n, gR.sky, gR.white);
  rlDisableVertexArray(), rlDisableVertexBuffer();
  rlActiveTextureSlot(1), rlDisableTexture(), rlActiveTextureSlot(0), rlDisableTexture();
  rlDisableShader();
}
}  // namespace
}  // namespace fpv
