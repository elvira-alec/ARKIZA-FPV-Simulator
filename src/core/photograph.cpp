// Turns a map with painted surfaces into a photographic one. Nothing moves: every face stays where it was and only gets one of
// the photographed surfaces instead, chosen from what it was made of and how big it is.
#include "photograph.h"
#include "material.h"
namespace fpv {
void photograph(World& w, const Skins& k) {
  std::vector<char> plant(w.solids.size(), 0);
  for (auto& p : w.plants)
    for (uint32_t i = p.s0; i < p.s1 && i < plant.size(); i++) plant[i] = 1;
  for (size_t i = 0; i < w.solids.size(); i++) {
    const Solid& s = w.solids[i];
    if (plant[i] || !s.hard) continue;  // photographs of plants stand in for them
    const V3 e = s.hi - s.lo;
    const double a = std::max({e.x, e.y, e.z}), c = std::min({e.x, e.y, e.z}), b = e.x + e.y + e.z - a - c;
    const bool rod = b < .22 || (b < .35 && a > 6 * b);
    for (uint32_t f = s.f0; f < s.f0 + s.nf; f++) {
      Face& F = w.faces[f];
      if (photographed(F.mat)) continue;
      const Mat m = materialOf(F);
      double area = 0, edge = 0;
      for (int q = 0; q < F.nv; q++) edge = std::max(edge, len(w.verts[F.v0 + (q + 1) % F.nv] - w.verts[F.v0 + q]));
      for (int q = 1; q + 1 < F.nv; q++)
        area += len(cross(w.verts[F.v0 + q] - w.verts[F.v0], w.verts[F.v0 + q + 1] - w.verts[F.v0])) / 2;
      const double r = F.c.r, g = F.c.g, u = F.c.b, hi = std::max({r, g, u}), lo = std::min({r, g, u}), sat = hi > 0 ? (hi - lo) / hi : 0;
      const bool up = F.n.z > .9;
      Real o = rConcrete;
      switch (m) {
        case kMasonry: o = up ? k.path : k.masonry; break;
        case kBrick: o = !k.corrugated && sat > .55 && !rod ? rWood : rod || a < 1 || (edge > 1.8 && area < .42 * edge) ? (k.corrugated ? rRust : rWood) : rBrick; break;
        case kPlanks: o = rWood; break;
        case kTiles:  // upright: a gable, or the edge of the boards under the tiles
          o = std::fabs(F.n.z) > .15 ? k.tiles : k.corrugated ? rRoof : area < 1.2 || edge > 14 * area / edge ? rWood : hi > 205 ? rSheet : k.masonry;
          break;
        case kRock:
        case kDirt:
        case kGrass:
        case kLeaf: o = rRubble; break;
        case kCobble: o = k.path; break;
        case kMetal: o = !rod && k.corrugated && sat > .3 && area > 2 ? rRoof : rSheet; break;
        default: o = rod || sat > .3 ? rSheet : up ? rFloor : hi > 205 ? rSheet : rConcrete;
      }
      F.mat = o;
      // Paint out in the weather is duller than on a palette.
      const double l = .3 * r + .55 * g + .15 * u;
      auto dull = [&](double v) { return uint8_t(clampv((l + (v - l) * k.colour) * k.bright, 0., 255.)); };
      F.c = {dull(r), dull(g), dull(u)};
    }
  }
}
namespace {
// What a photographed surface is painted like. The same few photographs stand for different things on different maps, the colour
// tells which: the bluish ones are glass and slate, the reddish ones are tiles.
World::Own painted(const Face& f) {
  const double r = f.c.r, g = f.c.g, b = f.c.b, l = .3 * r + .55 * g + .15 * b, sat = 1 - std::min({r, g, b}) / std::max({r, g, b, 1.});
  const bool blue = b > r + 6, slope = std::fabs(f.n.z) > .15 && std::fabs(f.n.z) < .97;
  auto c = [&](double k, double bright) {  // stronger and lighter, as from a tin
    auto q = [&](double v) { return uint8_t(clampv((l + (v - l) * k) * bright, 0., 246.)); };
    return Color3{q(r), q(g), q(b)};
  };
  switch (f.mat) {
    case rConcrete: return {c(1.5, 1.22), uint8_t(sat > .15 ? kMasonry : kConcrete)};
    case rFloor: return l > 125 ? World::Own{c(1.2, 1.15), kCobble} : World::Own{c(1.1, 1.5), kConcrete};
    case rPlaster:
    case rOffice: return {c(1.35, 1.12), kConcrete};
    case rBrick: return {c(1.55, 1.25), kBrick};
    case rRust: return {c(1.35, 1.45), kMetal};
    case rSheet: return {c(1.35, 1.25), kMetal};
    case rWood: return {c(1.2, 1.35), kPlanks};
    case rTiles: return blue ? World::Own{{88, 126, 150}, kPlain} : World::Own{c(1, 1.2), kConcrete};
    case rRoof: return {c(1.12, 1.15), uint8_t(sat > .3 && slope ? kTiles : kConcrete)};
    case rRubble: return blue ? World::Own{c(1.8, 1.15), uint8_t(slope ? kTiles : kConcrete)} : World::Own{c(.8, 1.3), kRock};
    default: return {f.c, f.mat};
  }
}
// The scanned objects as toys. Each keeps the place and size of the body that a drone hits.
void toy(World& w, const ThingAt& t, uint32_t seed) {
  auto body = [&](const std::vector<V3>& a, const std::vector<V3>& b, Color3 c, Color3 side, Mat m) {  // two ends and what joins them
    std::vector<std::vector<V3>> f{a, b};
    std::vector<Color3> k{c, c};
    for (size_t i = 0; i < a.size(); i++) f.push_back({a[i], a[(i + 1) % a.size()], b[(i + 1) % a.size()], b[i]}), k.push_back(side);
    for (auto& p : f)
      for (auto& v : p) v = t.pos + t.q.rot(v * t.scale);
    w.addSolid(f, k, true, m);
  };
  auto box = [&](V3 c, V3 s, Color3 k, Mat m = kPlain, double tx = 1, double ty = 1) {  // tx, ty: how much narrower the top is
    std::vector<V3> a, b;
    for (int i = 0; i < 4; i++) {
      const double x = (i == 0 || i == 3 ? -.5 : .5) * s.x, y = (i < 2 ? -.5 : .5) * s.y;
      a.push_back(c + V3{x, y, -s.z / 2}), b.push_back(c + V3{x * tx, y * ty, s.z / 2});
    }
    body(a, b, k, k, m);
  };
  auto round = [&](V3 c, V3 axis, double r, Color3 cap, Color3 side, Mat m = kPlain, int n = 10) {  // axis: from one end to the other
    const V3 u = norm(std::fabs(axis.z) > .5 * len(axis) ? V3{1, 0, 0} : V3{0, 0, 1}), v = cross(norm(axis), u);
    std::vector<V3> a, b;
    for (int i = 0; i < n; i++) {
      const V3 e = u * (r * std::cos((i + .5) * 2 * kPi / n)) + v * (r * std::sin((i + .5) * 2 * kPi / n));
      a.push_back(c - axis * .5 + e), b.push_back(c + axis * .5 + e);
    }
    body(a, b, cap, side, m);
  };
  const V3 z = t.size;
  const Color3 black{44, 46, 52}, iron{120, 126, 134}, wood{196, 146, 88}, glass{88, 126, 150};
  static const Color3 paint[] = {{206, 66, 54}, {236, 186, 62}, {62, 128, 196}, {232, 232, 226}};
  switch (t.kind) {
    case tCar: {
      const Color3 k = paint[seed % 4];
      box({0, 0, .52}, {1.70, 4.30, .56}, k, kPlain, .94, .97);
      box({0, .1, 1.05}, {1.5, 2.5, .50}, glass, kPlain, .8, .68), box({0, .1, 1.335}, {1.24, 1.75, .07}, k);
      for (int i : {-1, 1})
        for (int j : {-1, 1}) round({i * .74, j * 1.36, .33}, {.24, 0, 0}, .33, black, black), round({i * .74, j * 1.36, .33}, {.26, 0, 0}, .18, {190, 194, 198}, black, kPlain, 6);
      for (int i : {-1, 1}) box({i * .58, -2.1, .62}, {.3, .1, .14}, {250, 240, 190}), box({i * .58, 2.1, .62}, {.3, .1, .14}, {176, 40, 36});
      break;
    }
    case tDrum:
    case tDrumBlue: {
      const Color3 k = t.kind == tDrum ? Color3{204, 84, 48} : Color3{52, 116, 190}, d{uint8_t(k.r * .8), uint8_t(k.g * .8), uint8_t(k.b * .8)};
      round({0, 0, z.z / 2}, {0, 0, z.z * .94}, z.x * .46, d, k);
      for (double h : {.33, .67}) round({0, 0, z.z * h}, {0, 0, .04}, z.x * .5, d, d);
      break;
    }
    case tTyre:
      round({0, 0, z.z / 2}, {0, z.y, 0}, z.z / 2, black, black, kPlain, 12);
      round({0, 0, z.z / 2}, {0, z.y * 1.02, 0}, z.z * .27, {112, 116, 122}, black);
      break;
    case tDesk:
      box({0, 0, z.z - .05}, {z.x * .94, z.y * .94, .08}, wood, kPlanks);
      for (int i : {-1, 1}) box({i * z.x * .32, 0, z.z * .44}, {z.x * .24, z.y * .85, z.z * .88}, {150, 158, 160});
      break;
    case tChair:
      box({0, 0, .48}, {.46, .46, .08}, {62, 128, 176}), box({0, .21, .78}, {.44, .07, .44}, {62, 128, 176});
      for (int i : {-1, 1})
        for (int j : {-1, 1}) box({i * .19, j * .19, .22}, {.05, .05, .44}, iron);
      break;
    case tShelf:
      box({0, z.y * .44, z.z / 2}, {z.x * .94, .04, z.z * .94}, {128, 142, 138});
      for (int i : {-1, 1}) box({i * z.x * .45, 0, z.z / 2}, {.04, z.y * .94, z.z * .94}, {156, 170, 166});
      for (int i = 0; i < 4; i++) box({0, 0, .05 + i * (z.z - .12) / 3}, {z.x * .86, z.y * .9, .04}, {156, 170, 166});
      break;
    case tBarrier:
      for (int i = 0; i < 4; i++)  // red and white pieces side by side
        box({z.x * .94 * (i - 1.5) / 4, 0, z.z * .47}, {z.x * .235, z.y * .94, z.z * .94}, i & 1 ? Color3{214, 70, 56} : Color3{238, 236, 228}, kPlain, 1, .4);
      break;
    default:
      round({0, 0, z.z * .47}, {z.x * .94, 0, 0}, z.z * .47, {206, 168, 112}, {128, 92, 62}, kPlain, 9);
  }
}
// The land of these maps ends on open ground, where the photographs carry on with fields: low hills up to the mountains.
void surround(World& w) {
  const double H = w.terrain.half - 1, far_[4] = {H, H * 1.7, H * 2.8, 900};
  const int N = 26;
  auto at = [&](int i, int r) {
    const int k = (i % (4 * N)) / N, m = i % N;
    const double a = 2. * m / N - 1, x = k == 0 ? a : k == 1 ? 1 : k == 2 ? -a : -1, y = k == 0 ? -1 : k == 1 ? a : k == 2 ? 1 : -a;
    const double l = r == 0 ? 1 : 1 / (1 + (std::hypot(x, y) - 1) * std::min(1., r * .5));  // from the square to a circle
    const V3 p{x * l * far_[r], y * l * far_[r], 0}, e{x * H, y * H, 0};
    return V3{p.x, p.y, w.ground(e.x, e.y) * (1 - r / 3.) + (r ? (hash01(i % (4 * N), r, 81) - .35) * 9 * r : -.25)};
  };
  const Color3 meadow[3] = {{118, 146, 74}, {108, 138, 72}, {98, 126, 72}};
  for (int r = 0; r < 3; r++)
    for (int i = 0; i < 4 * N; i++) {
      const V3 a = at(i, r), b = at(i + 1, r), c = at(i + 1, r + 1), d = at(i, r + 1);
      for (auto& t : {std::vector<V3>{a, d, b}, std::vector<V3>{b, d, c}}) {
        const double k = .94 + .12 * hash01(uint32_t(i), uint32_t(r), uint32_t(w.solids.size()));
        V3 n = norm(cross(t[1] - t[0], t[2] - t[0]));
        Solid q{t[0], t[0], (uint32_t)w.faces.size(), 1, true};
        for (auto& v : t)
          for (int m = 0; m < 3; m++) q.lo[m] = std::min(q.lo[m], v[m]), q.hi[m] = std::max(q.hi[m], v[m]);
        if (n.z < 0) n = -n;
        const Color3 m = meadow[r];
        w.faces.push_back({n, dot(n, t[0]), (uint32_t)w.verts.size(), 3, {uint8_t(m.r * k), uint8_t(m.g * k), uint8_t(m.b * k)}, kGrass});
        w.verts.insert(w.verts.end(), t.begin(), t.end());
        w.solids.push_back(q);
      }
    }
}
}  // namespace
World gameLook(const World& o) {
  World w = o;
  w.uid = o.uid | 0x80000000u;
  w.light.clear(), w.own.clear(), w.photoTrees = false;
  const bool before = o.own.size() == o.faces.size();  // made from a painted map: that is what it goes back to
  for (size_t i = 0; i < w.faces.size(); i++) {
    Face& F = w.faces[i];
    if (before) F.c = o.own[i].c, F.mat = o.own[i].mat;
    if (F.mat == rSheet && std::max({F.c.r, F.c.g, F.c.b}) > 190) F.mat = kPlain;  // gates in signal colours
    if (!photographed(F.mat)) continue;
    const World::Own k = painted(F);
    F.c = k.c, F.mat = k.mat;
  }
  for (size_t i = 0; i < o.things.size(); i++) {
    const ThingAt& t = o.things[i];
    const size_t from = w.solids.size(), old = t.kind == tCar || t.kind == tChair ? 2 : 1;
    toy(w, t, uint32_t(i));
    for (size_t k = 0; k < old; k++) w.solids[t.s0 + k] = w.solids[from + k];  // in place of the bodies, which nobody shall see
    w.solids.erase(w.solids.begin() + from, w.solids.begin() + from + old);
  }
  if (!before) {  // grey and brown under the photographs: give the land the colours of the painted maps
    auto fresh = [](Color3 c) {
      const double l = .3 * c.r + .55 * c.g + .15 * c.b;
      if (c.g > c.b * 1.3 && c.g * 1.15 > c.r) return Color3{uint8_t(l * 1.06), uint8_t(l * 1.32), uint8_t(l * .66)};
      return Color3{uint8_t(clampv(l * 1.34, 0., 255.)), uint8_t(clampv(l * 1.18, 0., 255.)), uint8_t(clampv(l * .94, 0., 255.))};
    };
    for (auto& c : w.terrain.col) c = fresh(c);
    const Color3 road = o.built.empty() ? Color3{168, 160, 148} : Color3{118, 120, 124};  // cobbles in a town, asphalt around a works
    for (auto& r : o.paved)
      w.paths.push_back({{{r.x0, r.y1, 0}, {r.x0, r.y0, 0}, {r.x1, r.y1, 0}, {r.x1, r.y0, 0}}, road});
    uint32_t s = 0;
    for (auto& g : o.weeds)
      for (int i = 0; i < g.n / 2; i++) {
        s++;
        const double a = hash01(s, 5, 71) * 2 * kPi, r = g.r * std::sqrt(hash01(s, 6, 71));
        PropDef p;
        p.type = "grass", p.seed = s, p.pos = g.c + V3{r * std::cos(a), r * std::sin(a), 0}, p.scale = .7 + .5 * hash01(s, 8, 71);
        addProp(w, p);
      }
  }
  w.buildGrid();
  if (!before) surround(w);  // nothing can touch it, so the grid does not know it
  return w;
}
}  // namespace fpv
