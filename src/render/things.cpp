#include "things.h"
#include <cstring>
#include <fstream>
#include <unordered_map>
namespace fpv {
uint32_t thingsKey(const World& w) {
  uint32_t k = 2166136261u;
  for (auto& t : w.things)
    for (double v : {double(t.kind), t.pos.x, t.pos.y, t.pos.z, t.scale, t.q.w, t.q.z})
      k = (k ^ uint32_t(int32_t(std::lround(v * 1000 + .0137)))) * 16777619u;
  return k;
}
namespace {
struct Rect {
  float w, h, u0, v0, u1, v1;
};
struct Lod {
  std::vector<int16_t> p;
  std::vector<int8_t> n;
  std::vector<uint16_t> uv, i;
};
struct Scan {
  float size[3];
  Lod lod[2];
};
struct Light {
  double e[3] = {}, sun = 0;
};
}  // namespace
std::vector<SignCell> signCells(const std::string& dir) {
  std::ifstream f(dir + "/signs.txt");
  std::vector<SignCell> o;
  double x, y, a, b, c[3];
  while (f >> x >> y >> a >> b >> c[0] >> c[1] >> c[2]) {
    const double top = std::max({c[0], c[1], c[2], 1e-3}), e = .75;  // a little inside, or neighbours shine through from afar
    o.push_back({(x + e) / 2048, (y + e) / 1024, (x + a - e) / 2048, (y + b - e) / 1024, {c[0] / top, c[1] / top, c[2] / top}});
  }
  if (o.size() != kCells) o.clear();
  return o;
}
ThingMesh thingMesh(const World& w, const RealLayout& L, const LightPictures& P, int detail) {
  ThingMesh m;
  std::ifstream f(w.light + "/../things/things.bin", std::ios::binary);
  char magic[4];
  uint32_t ns = 0, nc = 0, nd = 0;
  auto get = [&](void* d, size_t n) { f.read((char*)d, std::streamsize(n)); };
  get(magic, 4), get(&ns, 4), get(&nc, 4), get(&nd, 4);
  if (!f || memcmp(magic, "THG1", 4) || ns != kThings || nc > 64 || nd > 64) return m;
  std::vector<Rect> cards(nc), paint(nd);
  get(cards.data(), nc * sizeof(Rect)), get(paint.data(), nd * sizeof(Rect));
  std::vector<Scan> scans(ns);
  for (auto& s : scans) {
    get(s.size, 12);
    for (auto& l : s.lod) {
      uint32_t v = 0, i = 0;
      get(&v, 4), get(&i, 4);
      if (!f || v > 65535 || i > 300000) return m;
      l.p.resize(v * 3), l.n.resize(v * 3), l.uv.resize(v * 2), l.i.resize(i);
      get(l.p.data(), v * 6), get(l.n.data(), v * 3), get(l.uv.data(), v * 4), get(l.i.data(), i * 2);
    }
  }
  if (!f) return m;
  const auto signs = w.glows.empty() ? std::vector<SignCell>{} : signCells(w.light);
  const double tall = signs.empty() ? 1 : 2 / 3.;  // the signs take the last third of the picture
  auto put = [&](V3 p, V3 n, double u, double v, const Light& l, double k = 1) {
    ThingVtx x;
    v *= tall;
    for (int i = 0; i < 3; i++) {
      x.p[i] = (float)p[i], x.n[i] = int8_t(std::lround(clampv(n[i], -1., 1.) * 127));
      x.e[i] = uint8_t(clampv(std::cbrt(l.e[i] * k / 3), 0., 1.) * 255 + .5);
    }
    x.n[3] = 0, x.uv[0] = uint16_t(clampv(u, 0., 1.) * 65535 + .5), x.uv[1] = uint16_t(clampv(v, 0., 1.) * 65535 + .5);
    x.e[3] = uint8_t(clampv(l.sun, 0., 1.) * 255 + .5);
    m.v.push_back(x);
  };
  // --- scans, lit from six sides
  std::ifstream lf(w.light + "/light.txt");
  uint32_t key = 0, tkey = 0;
  lf >> key >> tkey;
  const bool lit = lf && tkey == thingsKey(w);
  for (auto& t : w.things) {
    double side[6][3], sun = 1;
    for (auto& s : side)
      for (double& c : s) c = .5;
    if (lit) {
      for (auto& s : side)
        for (double& c : s) lf >> c;
      lf >> sun;
    }
    const Scan& s = scans[t.kind];
    const Lod& l = s.lod[detail ? 1 : 0];
    const double unit = std::max({s.size[0], s.size[1], s.size[2]}) / 32000. * t.scale;
    for (uint16_t i : l.i) {
      const V3 q{l.p[i * 3] * unit, l.p[i * 3 + 1] * unit, l.p[i * 3 + 2] * unit},
          n{l.n[i * 3] / 127., l.n[i * 3 + 1] / 127., l.n[i * 3 + 2] / 127.};
      const V3 p = t.pos + t.q.rot(q), N = t.q.rot(n);
      Light g;
      for (int a = 0; a < 3; a++)
        for (int c = 0; c < 3; c++) g.e[c] += n[a] * n[a] * side[a * 2 + (n[a] < 0)][c];
      g.sun = sun;
      const double up = clampv((p.z - t.pos.z) / .5, 0., 1.);  // darker towards the floor
      put(p, N, l.uv[i * 2] / 65535., l.uv[i * 2 + 1] / 65535., g, .55 + .45 * up);
    }
  }
  m.solid = (int)m.v.size();
  auto look = [](const Picture& e, const Picture& s, double x, double y) {
    Light l;
    if (!e || !s) return l.e[0] = l.e[1] = l.e[2] = .5, l;
    const int i = clampv((int)x, 0, e.w - 1), j = clampv((int)y, 0, e.h - 1);
    const size_t k = (size_t(j) * e.w + i) * 3;
    for (int c = 0; c < 3; c++) l.e[c] = std::pow(e.px[k + c] / 255., 3) * 3 + .012;
    l.sun = clampv((s.px[k + 2] - 18) / 225., 0., 1.);
    return l;
  };
  // --- paint on the walls: small pieces, each lit like the wall behind it and left out where there is none
  for (auto& d : w.decals) {
    if (d.kind >= paint.size()) continue;
    const Rect& r = paint[d.kind];
    const V3 U = cross({0, 0, 1}, d.n);
    const double W = d.h * r.w;
    const int nx = std::max(2, int(W / .35)), nz = std::max(2, int(d.h / .35));
    std::vector<const Chart*> near_;
    for (auto& c : L.charts) {
      const Face& F = w.faces[c.face];
      if (dot(F.n, d.n) > .995 && std::fabs(F.d - dot(F.n, d.pos)) < .05) near_.push_back(&c);
    }
    auto on = [&](V3 p, Light& l) {
      for (auto* c : near_) {
        const double a = (dot(p, c->U) - c->u0) / std::max(c->du, 1e-9), b = (dot(p, c->W) - c->w0) / std::max(c->dw, 1e-9);
        if (a < -.02 || b < -.02 || a > c->w - 3 + .02 || b > c->h - 3 + .02) continue;
        l = look(P.walls, P.wallsWay, c->x + 1.5 + a, c->y + 1.5 + b);
        return true;
      }
      return false;
    };
    for (int j = 0; j < nz; j++)
      for (int i = 0; i < nx; i++) {
        auto at = [&](double a, double b) { return d.pos + U * ((a / nx - .5) * W) + V3{0, 0, (b / nz - .5) * d.h}; };
        Light mid, l[4];
        if (!on(at(i + .5, j + .5), mid)) continue;
        const int cx[4] = {0, 1, 1, 0}, cy[4] = {0, 0, 1, 1};
        for (int k = 0; k < 4; k++)
          if (!on(at(i + cx[k], j + cy[k]), l[k])) l[k] = mid;
        for (int k : {0, 1, 2, 0, 2, 3})
          put(at(i + cx[k], j + cy[k]) + d.n * .008, d.n, r.u0 + (r.u1 - r.u0) * (i + cx[k]) / nx,
              r.v1 + (r.v0 - r.v1) * (j + cy[k]) / nz, l[k]);
      }
  }
  // --- signs, windows and lamps with their own light
  if (!signs.empty())
    for (auto& g : w.glows) {
      const SignCell& c = signs[g.cell];
      const V3 n = norm(cross(g.u, g.v));
      Light l;
      for (int q = 0; q < 3; q++) l.e[q] = g.light[q];
      for (int k : {0, 1, 2, 0, 2, 3}) {
        const int r = k == 1 || k == 2, up = k > 1;
        put(g.pos + g.u * (r * 2 - 1) + g.v * (up * 2 - 1), n, r ? c.u1 : c.u0, (2 + (up ? c.v0 : c.v1)) / 2, l);
        m.v.back().n[3] = int8_t(-g.flicker);
      }
    }
  // --- plants: two or three crossed pictures each
  static const float grow[8] = {1.f, 2.6f, 1.7f, 1.6f, 1.6f, 1.2f, 1.3f, 2.6f};
  auto plant = [&](V3 p, int kind, double size, uint32_t s, const Light& l) {
    if (kind >= (int)cards.size() || kind >= 8) return;
    const Rect& r = cards[size_t(kind)];
    const double k = grow[kind] * size, W = r.w * k / 2, H = r.h * k, a0 = hash01(s, 1, 71) * kPi;
    const int n = detail || H < .45 ? 2 : 3;
    for (int i = 0; i < n; i++) {
      const double a = a0 + kPi * i / n;
      const V3 u{std::cos(a) * W, std::sin(a) * W, 0}, h{(hash01(s, 2, 71) - .5) * .25 * H, (hash01(s, 3, 71) - .5) * .25 * H, H};
      const bool mirror = hash01(s, uint32_t(i) + 4, 71) < .5;
      const float x0 = mirror ? r.u1 : r.u0, x1 = mirror ? r.u0 : r.u1;
      const V3 c[4] = {p - u, p + u, p + u + h, p - u + h};
      for (int q : {0, 1, 2, 0, 2, 3})
        put(c[q], {0, 0, 1}, q == 0 || q == 3 ? x0 : x1, q < 2 ? r.v1 : r.v0, l, q < 2 ? 1. : 1.8);
    }
  };
  const int N = 512;
  const auto cover = groundCover(w, N);
  const double half = std::min(w.terrain.half, w.groundLight) - 2;
  auto kindOf = [&](V3 p, uint32_t s, bool dry) {
    const double q = softNoise(p.x * .12, p.y * .12, 81) + (hash01(s, 11, 71) - .5) * .5, r = hash01(s, 12, 71);
    if (r < .05) return 0;
    if (dry) return r < .45 ? 4 : r < .8 ? 3 : 6;
    return q < .30 ? 1 : q < .42 ? 5 : q < .66 ? 2 : q < .78 ? 4 : r < .3 ? 7 : r < .6 ? 6 : 3;
  };
  const int tries = w.theme.night ? 0 : detail ? 11000 : 46000;  // nothing wild grows in the middle of a city
  for (int i = 0; i < tries; i++) {
    const uint32_t s = uint32_t(i) + 1000;
    const double x = (hash01(s, 5, 71) * 2 - 1) * half, y = (hash01(s, 6, 71) * 2 - 1) * half;
    const int a = clampv(int((x / w.terrain.half * .5 + .5) * N), 0, N - 1),
              b = clampv(int((y / w.terrain.half * .5 + .5) * N), 0, N - 1);
    const uint8_t* c = &cover[(size_t(b) * N + a) * 4];
    const V3 p{x, y, w.ground(x, y) - .02};
    V3 n;
    double deep;
    const double far_ = std::max(std::fabs(x), std::fabs(y));
    double chance = (.02 * c[0] + .10 * c[1] + .22 * c[2]) / 255. * (far_ > 66 ? .5 : 1);
    const bool paved = c[0] + c[1] > 150;
    chance *= clampv((softNoise(x * .19, y * .19, 83) * .6 + softNoise(x * .7, y * .7, 84) * .4 - .36) * 5, .06, 1.9);  // they grow in groups
    if (hash01(s, 7, 71) > chance * 6) continue;
    if (w.contact(p + V3{0, 0, .35}, .16, n, deep) || w.contact(p + V3{0, 0, .09}, .05, n, deep)) continue;  // no floor here
    if (w.contact(p + V3{0, 0, .5}, .75, n, deep)) chance *= paved ? 6 : 4;
    else if (paved) chance *= w.wear < .7 ? .05 : .45;  // along walls nobody treads on them
    if (hash01(s, 7, 71) > chance) continue;
    double free_ = len(p - w.spawn);
    for (auto& t : w.tracks) free_ = std::min(free_, t.pad ? len(p - t.start) : 99.);
    if (free_ < 2.2) continue;
    const Light l =
        look(P.ground, P.groundWay, (x / w.groundLight * .5 + .5) * P.ground.w, (y / w.groundLight * .5 + .5) * P.ground.h);
    plant(p, kindOf(p, s, c[2] < 90), (paved ? .4 : .55) + .75 * hash01(s, 8, 71) * hash01(s, 9, 71), s, l);
  }
  // Trees: the same place and height as in the map, seen from the side by a photograph.
  auto tree = [&](V3 foot, double H, char kind, uint32_t s, const Light& l, int n) {
    const double r = hash01(s, 21, 71);
    const int c = kind == 'p' ? (r < .55 ? 8 : 9) : kind == 'b' ? 11 : kind == 'u' ? 12 : r < .6 ? 10 : 11;
    if (c >= (int)cards.size()) return;
    const Rect& R = cards[size_t(c)];
    const double W = R.w / R.h * H / 2, a0 = hash01(s, 1, 71) * kPi;
    for (int i = 0; i < n; i++) {
      const double a = a0 + kPi * i / n;
      const V3 u{std::cos(a) * W, std::sin(a) * W, 0}, h{0, 0, H};
      const bool mirror = hash01(s, uint32_t(i) + 4, 71) < .5;
      const float x0 = mirror ? R.u1 : R.u0, x1 = mirror ? R.u0 : R.u1;
      const V3 q[4] = {foot - u, foot + u, foot + u + h, foot - u + h}, N = norm(V3{0, 0, 1} + w.theme.sun * .5);
      for (int k : {0, 1, 2, 0, 2, 3}) put(q[k], N, k == 0 || k == 3 ? x0 : x1, k < 2 ? R.v1 : R.v0, l, k < 2 ? .35 : .75), m.v.back().n[3] = 127;  // leaves do not shine
    }
  };
  auto under = [&](V3 p) {
    Light l = look(P.ground, P.groundWay, (p.x / w.groundLight * .5 + .5) * P.ground.w, (p.y / w.groundLight * .5 + .5) * P.ground.h);
    l.sun = .55;  // leaves shade each other; the light picture shows the shadow of the tree itself
    return l;
  };
  if (w.photoTrees) {
    const bool island = w.ground(-w.terrain.half, -w.terrain.half) < w.waterZ;
    for (auto& t : w.plants)  // the better renderer grows its own
      if (t.kind != 'g' && detail) tree(t.pos - V3{0, 0, .15}, (t.hi.z - t.pos.z) * (t.kind == 'u' ? 1.2 : 1.12), t.kind, t.seed, under(t.pos), 2);
    const int many = island ? 0 : detail ? 260 : 900;  // the edge of the woods on the hills around
    for (int i = 0, got = 0; i < many * 6 && got < many; i++) {
      const uint32_t s = 700000u + uint32_t(i);
      const V3 p = landAt(w, hash01(s, 1, 72), .012 + .27 * hash01(s, 2, 72));
      if (softNoise(p.x * .021, p.y * .021, 98) * .6 + softNoise(p.x * .006, p.y * .006, 99) * .5 < .40 + .12 * hash01(s, 3, 72)) continue;
      tree(p - V3{0, 0, .8}, 9 + 9 * hash01(s, 4, 72), hash01(s, 5, 72) < .72 ? 'p' : 'o', s, under({90, 90, 0}), 2), got++;
    }
  }
  uint32_t s = 900000;
  for (auto& g : w.weeds)
    for (int i = 0; i < (detail ? g.n / 2 : g.n); i++) {
      s++;
      const double a = hash01(s, 5, 71) * 2 * kPi, r = g.r * std::sqrt(hash01(s, 6, 71));
      const V3 p = g.c + V3{r * std::cos(a), r * std::sin(a), 0};
      Light l;
      for (auto& c : L.charts) {  // the floor below
        const Face& F = w.faces[c.face];
        if (F.n.z < .95 || std::fabs(F.d - dot(F.n, p)) > .08) continue;
        const double u = (dot(p, c.U) - c.u0) / std::max(c.du, 1e-9), v = (dot(p, c.W) - c.w0) / std::max(c.dw, 1e-9);
        if (u < 0 || v < 0 || u > c.w - 3 || v > c.h - 3) continue;
        l = look(P.walls, P.wallsWay, c.x + 1.5 + u, c.y + 1.5 + v);
        plant(p, kindOf(p, s, i % 3 == 0), .5 + .5 * hash01(s, 8, 71), s, l);
        break;
      }
    }
  return m;
}
}  // namespace fpv
