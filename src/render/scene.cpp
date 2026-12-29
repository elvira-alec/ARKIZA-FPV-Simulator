#include "scene.h"
#include "rlgl.h"
#include "font8x8_basic.h"
namespace fpv {
static V3 gSun = norm(V3{0.45, 0.3, 0.85});
static V3 gEye;
static float gMvp[16];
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
Camera fpvCamera(const V3& pos, Quat q, const QuadParams& p) {
  double t = p.config.cameraTilt * kPi / 180;
  V3 off{p.frame.body.x * 0.42, 0, p.frame.body.z * 0.7};
  off = off - p.com;
  return {pos + q.rot(off), q * Quat::axis({0, 1, 0}, -t), 95};
}

// ---- static world mesh ----
struct Mesh {
  unsigned vao = 0, vbo[2] = {0, 0};
  int count = 0;
  std::vector<float> pos;
  std::vector<uint8_t> col;
  void add(V3 p, Color3 c, double k = 1, uint8_t a = 255) {
    for (int i = 0; i < 3; i++) pos.push_back((float)p[i]);
    col.insert(col.end(), {u8(c.r * k), u8(c.g * k), u8(c.b * k), a});
  }
  void tri(V3 a, V3 b, V3 c, Color3 k, uint8_t al = 255) {
    add(a, k, 1, al);
    add(b, k, 1, al);
    add(c, k, 1, al);
  }
  void bind() {
    rlEnableVertexBuffer(vbo[0]);
    rlSetVertexAttribute(0, 3, RL_FLOAT, false, 0, 0);
    rlEnableVertexAttribute(0);
    rlEnableVertexBuffer(vbo[1]);
    rlSetVertexAttribute(3, 4, RL_UNSIGNED_BYTE, true, 0, 0);
    rlEnableVertexAttribute(3);
  }
  void free() {
    if (!vbo[0]) return;
    rlUnloadVertexBuffer(vbo[0]);
    rlUnloadVertexBuffer(vbo[1]);
    rlUnloadVertexArray(vao);
    vbo[0] = vbo[1] = vao = 0;
    count = 0;
  }
  void upload() {
    free();
    count = int(pos.size() / 3);
    vao = rlLoadVertexArray();
    rlEnableVertexArray(vao);
    vbo[0] = rlLoadVertexBuffer(pos.data(), int(pos.size() * 4), false);
    vbo[1] = rlLoadVertexBuffer(col.data(), (int)col.size(), false);
    bind();
    rlDisableVertexArray();
    rlDisableVertexBuffer();
    pos = {};
    col = {};
  }
  void draw() {
    if (!count) return;
    if (!rlEnableVertexArray(vao)) bind();  // OpenGL ES 2 without vertex array objects
    rlDrawVertexArray(0, count);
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
  void upload() {
    lo.assign(m.size(), {1e9, 1e9, 1e9});
    hi.assign(m.size(), {-1e9, -1e9, -1e9});
    for (size_t i = 0; i < m.size(); i++) {
      for (size_t k = 0; k < m[i].pos.size(); k++) {
        double v = m[i].pos[k];
        int a = int(k % 3);
        lo[i][a] = std::min(lo[i][a], v);
        hi[i][a] = std::max(hi[i][a], v);
      }
      if (!m[i].pos.empty()) m[i].upload();
    }
  }
  int triangles() const {
    int t = 0;
    for (auto& x : m) t += x.count / 3;
    return t;
  }
};
static struct {
  uint32_t uid = 0;
  unsigned shader = 0;
  int mvp, eye, fog, params, drawn = 0;
  Layer ground, props, detail, shadow, water;
  Mesh back;
} gW;
static void loadShader() {
  bool es = rlGetVersion() == RL_OPENGL_ES_20 || rlGetVersion() == RL_OPENGL_ES_30;
  std::string v = es ? "#version 100\nprecision highp float;\n#define IN attribute\n#define OUT varying\n"
                     : "#version 330\n#define IN in\n#define OUT out\n";
  std::string f = es ? "#version 100\nprecision mediump float;\n#define IN varying\n#define COL gl_FragColor\n"
                     : "#version 330\n#define IN in\nout vec4 COL;\n";
  v += "IN vec3 vertexPosition;IN vec4 vertexColor;uniform mat4 mvp;uniform vec3 eye;uniform vec4 params;OUT vec4 c;OUT float g;"
       "void main(){c=vertexColor;vec3 d=vertexPosition-eye;float l=length(d)/params.x;g=(1.0-exp(-l*l))*params.y;"
       "gl_Position=mvp*vec4(d,1.0);gl_Position.z-=params.z*gl_Position.w;}";
  f += "IN vec4 c;IN float g;uniform vec4 fog;void main(){COL=vec4(mix(c.rgb,fog.rgb,g),c.a);}";
  gW.shader = rlLoadShaderCode(v.c_str(), f.c_str());
  gW.mvp = rlGetLocationUniform(gW.shader, "mvp");
  gW.eye = rlGetLocationUniform(gW.shader, "eye");
  gW.fog = rlGetLocationUniform(gW.shader, "fog");
  gW.params = rlGetLocationUniform(gW.shader, "params");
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
static void emit(Mesh& m, const World& w, std::vector<V3> r, Color3 c, double lift) {
  for (auto& v : r) v.z = w.ground(v.x, v.y) + lift;
  for (size_t a = 1; a + 1 < r.size(); a++) m.tri(r[0], r[a], r[a + 1], c);
}
// Sun shadow of one solid, cut along the terrain triangles so it lies exactly on the ground. Shadow
// pieces are opaque, so overlapping shadows do not get darker.
static void castShadow(const World& w, const Solid& s, Mesh& m) {
  V3 mid = (s.lo + s.hi) * 0.5;
  double gz = w.ground(mid.x, mid.y);
  for (int i = 0; i < 3; i++) {
    double k = std::max(0.0, mid.z - gz) / gSun.z;
    gz = w.ground(mid.x - gSun.x * k, mid.y - gSun.y * k);
  }
  if (gz < w.waterZ || s.hi.z - gz < 0.15) return;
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
  if (k < 4) return;
  h.resize(k - 1);
  drape(w, h, [&](const std::vector<V3>& r, V3 n, Color3 c) {
    emit(m, w, r, lit(c, n, true), 0.012);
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
        if (cut.size() >= 3) emit(m, w, cut, lit(P.col, n, true), 0.016);
      }
  });
}
static void buildWorld(const World& w) {
  gW.uid = w.uid;
  gSun = w.theme.sun;
  const Terrain& t = w.terrain;
  double E = t.half;
  int cells = clampv((int)(2 * E / 45), 6, 20);
  for (Layer* l : {&gW.ground, &gW.props, &gW.detail, &gW.shadow, &gW.water}) l->reset(E, cells);
  gW.back = {};
  for (int j = 0; j + 1 < t.n; j++)
    for (int i = 0; i + 1 < t.n; i++) {
      double X = i * t.cell - E, Y = j * t.cell - E;
      V3 a{X, Y, t.at(i, j)}, b{X + t.cell, Y, t.at(i + 1, j)}, c{X, Y + t.cell, t.at(i, j + 1)},
          d{X + t.cell, Y + t.cell, t.at(i + 1, j + 1)};
      auto T = [&](V3 p, V3 q, V3 r, int k) {
        gW.ground.at(X, Y).tri(p, q, r, lit(t.col[(size_t(j) * (t.n - 1) + i) * 2 + k], norm(cross(q - p, r - p))));
      };
      T(a, b, d, 0);
      T(a, d, c, 1);
    }
  for (auto& P : w.paths)
    for (size_t i = 0; i + 3 < P.p.size(); i += 2) {
      double k = 0.95 + 0.1 * hash01((uint32_t)i, 7, 7);
      Color3 c{u8(P.col.r * k), u8(P.col.g * k), u8(P.col.b * k)};
      drape(w, {P.p[i], P.p[i + 1], P.p[i + 3], P.p[i + 2]},
            [&](const std::vector<V3>& r, V3 n, Color3) { emit(gW.shadow.at(r[0].x, r[0].y), w, r, lit(c, n), 0.008); });
    }
  for (auto& s : w.solids) {
    V3 mid = (s.lo + s.hi) * 0.5;
    Mesh& M = (s.hard ? gW.props : gW.detail).at(mid.x, mid.y);
    for (int f = 0; f < s.nf; f++) {
      auto& F = w.faces[s.f0 + f];
      Color3 c = lit(F.c, F.n);
      auto V = [&](int k) {  // slightly darker close to the ground
        V3 v = w.verts[F.v0 + k];
        M.add(v, c, s.hard ? 0.80 + 0.20 * clampv((v.z - w.ground(v.x, v.y)) / 1.6, 0.0, 1.0) : 1);
      };
      for (int k = 1; k + 1 < F.nv; k++) V(0), V(k), V(k + 1);
    }
    V3 e = s.hi - s.lo;
    if (s.hard && std::max(e.x, std::max(e.y, e.z)) > 0.35) castShadow(w, s, gW.shadow.at(mid.x, mid.y));
  }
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
          k ? gW.water.at(X, Y).tri(P(0, 0), P(1, 1), P(0, 1), c, 205) : gW.water.at(X, Y).tri(P(0, 0), P(1, 0), P(1, 1), c, 205);
        }
      }
    if (w.ground(-E, -E) < w.waterZ) {  // open sea to the horizon
      double F = 1450;
      V3 z{0, 0, w.waterZ};
      auto Q = [&](double x0, double y0, double x1, double y1) {
        V3 a = z + V3{x0, y0, 0}, b = z + V3{x1, y0, 0}, c = z + V3{x1, y1, 0}, d = z + V3{x0, y1, 0};
        gW.back.tri(a, b, c, w.theme.water);
        gW.back.tri(a, c, d, w.theme.water);
      };
      Q(-F, -F, F, -E);
      Q(-F, E, F, F);
      Q(-F, -E, -E, E);
      Q(E, -E, F, E);
    }
  }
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
          gW.back.tri(x, y, z, {u8(c.r * q), u8(c.g * q), u8(c.b * q)});
        };
        T(a, b, m);
        T(a, m, l);
        T(b, r, m);
        T(l, m, p);
        T(m, r, p);
        if (h(i) > H * 0.8) {
          double s = 0.72;
          V3 u = l + (p - l) * s, v = m + (p - m) * s, x = r + (p - r) * s, in = P(i + 0.5, -3, 0);
          gW.back.tri(u + in, v + in, p + in, {240, 244, 250});
          gW.back.tri(v + in, x + in, p + in, {222, 230, 242});
        }
      }
    }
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
      gW.back.tri(sky.verts[F.v0], sky.verts[F.v0 + k], sky.verts[F.v0 + k + 1], {u8(250 * q), u8(250 * q), u8(255 * q)});
  }
  for (Layer* l : {&gW.ground, &gW.props, &gW.detail, &gW.shadow, &gW.water}) l->upload();
  gW.back.upload();
}
WorldStats worldStats() {
  return {gW.ground.triangles(), gW.props.triangles() + gW.detail.triangles(), gW.shadow.triangles(), gW.drawn};
}

static const World* gCur = nullptr;
void beginScene(const Camera& c, int w, int h, const World& world) {
  if (!gW.shader) loadShader();
  if (gW.uid != world.uid) buildWorld(world);
  gCur = &world;
  gEye = c.pos;
  auto& T = world.theme;
  rlViewport(0, 0, w, h);
  rlClearColor(T.fog.r, T.fog.g, T.fog.b, 255);
  rlClearScreenBuffers();
  rlEnableDepthTest();
  rlDisableBackfaceCulling();
  rlSetTexture(rlGetTextureIdDefault());
  rlMatrixMode(RL_PROJECTION);
  rlLoadIdentity();
  const double n = 0.03, far = 1700, t = n * std::tan(c.fovY * kPi / 360), r = t * w / h;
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
static void setMaterial(double fogDist, double fogMax, double bias) {
  rlEnableShader(gW.shader);
  Matrix M{};
  float* d = gMvp;
  M.m0 = d[0], M.m1 = d[1], M.m2 = d[2], M.m3 = d[3], M.m4 = d[4], M.m5 = d[5], M.m6 = d[6], M.m7 = d[7];
  M.m8 = d[8], M.m9 = d[9], M.m10 = d[10], M.m11 = d[11], M.m12 = d[12], M.m13 = d[13], M.m14 = d[14], M.m15 = d[15];
  rlSetUniformMatrix(gW.mvp, M);
  float e[3] = {(float)gEye.x, (float)gEye.y, (float)gEye.z}, p[4] = {(float)fogDist, (float)fogMax, (float)bias, 0};
  auto& F = gCur->theme.fog;
  float f[4] = {F.r / 255.f, F.g / 255.f, F.b / 255.f, 1};
  rlSetUniform(gW.eye, e, RL_SHADER_UNIFORM_VEC3, 1);
  rlSetUniform(gW.fog, f, RL_SHADER_UNIFORM_VEC4, 1);
  rlSetUniform(gW.params, p, RL_SHADER_UNIFORM_VEC4, 1);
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
  for (size_t i = 0; i < l.m.size(); i++) {
    if (!l.m[i].count || !visible(l.lo[i], l.hi[i])) continue;
    double dx = std::max({l.lo[i].x - gEye.x, gEye.x - l.hi[i].x, 0.0}),
           dy = std::max({l.lo[i].y - gEye.y, gEye.y - l.hi[i].y, 0.0});
    if (dx * dx + dy * dy > range * range) continue;
    l.m[i].draw();
    gW.drawn += l.m[i].count / 3;
  }
}
static void drawSky(const Theme& t) {
  auto mixc = [](Color3 a, Color3 b, double k) {
    return Color3{u8(a.r + (b.r - a.r) * k), u8(a.g + (b.g - a.g) * k), u8(a.b + (b.b - a.b) * k)};
  };
  const double el[6] = {-1.57, -0.02, 0.10, 0.32, 0.75, 1.57};
  const Color3 c[6] = {t.fog, t.fog, t.skyLow, mixc(t.skyLow, t.skyTop, 0.5), t.skyTop, t.skyTop};
  auto P = [&](double a, double e) { return gEye + V3{std::cos(a) * std::cos(e), std::sin(a) * std::cos(e), std::sin(e)} * 50; };
  for (int b = 0; b < 5; b++)
    for (int i = 0; i < 20; i++) {
      double a0 = i * kPi / 10, a1 = (i + 1) * kPi / 10;
      rlCheckRenderBatchLimit(6);
      rlBegin(RL_TRIANGLES);
      auto V = [&](double a, int k) { col(c[k]), vtx(P(a, el[k])); };
      V(a0, b), V(a1, b), V(a1, b + 1), V(a0, b), V(a1, b + 1), V(a0, b + 1);
      rlEnd();
    }
  V3 u = norm(cross(t.sun, {0, 0, 1})), v = cross(t.sun, u);
  for (int ring = 0; ring < 2; ring++) {
    double r = ring ? 1.7 : 3.4;
    rlCheckRenderBatchLimit(36);
    rlBegin(RL_TRIANGLES);
    col({255, 246, 214}, ring ? 1.0f : 0.35f);
    for (int i = 0; i < 10; i++) {
      double a = i * kPi / 5, b = (i + 1) * kPi / 5;
      vtx(gEye + t.sun * 49);
      vtx(gEye + t.sun * 49 + u * (r * std::cos(a)) + v * (r * std::sin(a)));
      vtx(gEye + t.sun * 49 + u * (r * std::cos(b)) + v * (r * std::sin(b)));
    }
    rlEnd();
  }
}
void drawWorld(int next) {
  const World& w = *gCur;
  rlDisableDepthMask();
  rlDisableDepthTest();
  drawSky(w.theme);
  rlDrawRenderBatchActive();
  rlEnableDepthTest();
  rlEnableDepthMask();
  double fd = w.theme.fogDist;
  gW.drawn = 0;
  setMaterial(2500, 0.6, 0);
  gW.back.draw();
  setMaterial(fd, 0.92, 0);
  drawLayer(gW.props);
  drawLayer(gW.detail, 55);
  drawLayer(gW.ground);
  setMaterial(fd, 0.92, 2.5e-6);
  drawLayer(gW.shadow, 330);
  setMaterial(fd, 0.95, 0);
  drawLayer(gW.water);
  rlDisableShader();
  if (next >= 0 && next < (int)w.gates.size()) {  // corner brackets and an arrow mark the next opening
    auto& g = w.gates[next];
    Frame3 f{g.c, Quat::axis({0, 0, 1}, g.yaw)};
    const Color3 k{255, 214, 40};
    double L = std::min(0.8, g.w * 0.2), y = g.w / 2 - 0.1, z = g.h / 2 - 0.1;
    for (int a = -1; a <= 1; a += 2)
      for (int b = -1; b <= 1; b += 2) {
        double zz = b > 0 ? z - g.w * 0.12 : -z + 0.15;
        box(f, {0, a * (y - L / 2), b * zz * (b > 0 ? 1 : -1)}, {0.03, L / 2, 0.035}, k);
        box(f, {0, a * y, (b > 0 ? zz - L / 2 : zz + L / 2)}, {0.03, 0.035, L / 2}, k);
      }
    for (int s = -1; s <= 1; s += 2)
      box({f.at(0, 0, z * 0.45 + 0.1), f.q * Quat::axis({1, 0, 0}, s * 0.8)}, {0, s * 0.0, 0.28}, {0.03, 0.04, 0.28}, k);
  }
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
