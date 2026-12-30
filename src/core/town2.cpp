// The old town: walls with a gate, the main street up to the market square, around it the town hall with its arcade, the cathedral,
// the granary and terraces of burgher houses; the iron market hall, a hotel from the time the railway came, and a cloister
// behind the cathedral. Real sizes in metres. The skin rubble is slate here.
#include "photo_build.h"
namespace fpv {
using namespace photo;
namespace {
const Skin tStone{rConcrete, {176, 164, 142}}, tStoneD{rConcrete, {142, 132, 116}}, tPave{rFloor, {138, 130, 120}}, tBrick{rBrick, {150, 86, 66}},
    tBrickD{rBrick, {122, 80, 66}}, tIron{rSheet, {44, 48, 50}}, tGreen{rSheet, {58, 82, 68}}, tBeam{rWood, {74, 56, 42}}, tWood{rWood, {122, 92, 64}},
    tDoor{rWood, {84, 52, 36}}, tGlass{rTiles, {40, 48, 56}}, tRed{rRoof, {160, 84, 58}}, tRedD{rRoof, {128, 72, 54}}, tSlate{rRubble, {92, 96, 104}},
    tCopper{rSheet, {98, 138, 118}}, tWhite{rPlaster, {216, 210, 196}}, tTrim{rOffice, {204, 198, 184}}, tInside{rOffice, {206, 196, 176}},
    tZinc{rSheet, {150, 154, 156}}, tBoard{rWood, {164, 138, 100}}, tGold{rSheet, {190, 150, 60}}, tWater{rTiles, {58, 84, 88}};
const Skin tWalls[] = {{rPlaster, {212, 188, 142}}, {rPlaster, {196, 148, 118}}, {rPlaster, {218, 210, 192}}, {rPlaster, {158, 168, 148}}, {rPlaster, {206, 164, 98}},
                       {rPlaster, {172, 178, 184}}, {rPlaster, {188, 118, 98}},  {rPlaster, {224, 204, 168}}, {rPlaster, {146, 154, 166}}, {rPlaster, {204, 182, 168}}};
const Skin tCloth[] = {{rSheet, {164, 52, 44}}, {rSheet, {206, 196, 172}}, {rSheet, {52, 92, 74}}, {rSheet, {196, 142, 56}}, {rSheet, {62, 84, 120}}};
struct Town : Works {
  using Works::Works;
  void cathedral();
  void cloister();
  void cityHall();
  void granary();
  void marketHall();
  void hotel();
  void walls();
  void square();
  void house(bool alongX, double line, int out, double a, double e, double depth, int style, int floors, uint32_t id);
  void terrace(bool alongX, double line, int out, double from, double to, double depth, int low, int high, uint32_t seed);
  void lamp(double x, double y, double h = 4.2) {
    block({x - .16, y - .16, -.2}, {x + .16, y + .16, .5}, tIron), rod({x, y, .4}, {x, y, h}, .045, tIron, 6);
    turned({x, y, h + .22}, {.3, .3, .44}, tTrim, {}, 1.35), turned({x, y, h + .52}, {.46, .46, .18}, tIron, {}, .3);
  }
};
// One house of a terrace. u runs along the street from a to e, v into the depth; out: the side of the street.
void Town::house(bool ax, double line, int out, double a, double e, double D, int style, int n, uint32_t id) {
  auto h = [&](int k) { return hash01(id, uint32_t(k), 77); };
  auto P = [&](double u, double v, double z) { return ax ? V3{u, line - out * v, z} : V3{line - out * v, u, z}; };
  auto B = [&](double u0, double u1, double v0, double v1, double z0, double z1, Skin s, Skin top) {
    const V3 p = P(u0, v0, z0), q = P(u1, v1, z1);
    block({std::min(p.x, q.x), std::min(p.y, q.y), z0}, {std::max(p.x, q.x), std::max(p.y, q.y), z1}, s, top, s);
  };
  auto B1 = [&](double u0, double u1, double v0, double v1, double z0, double z1, Skin s) { B(u0, u1, v0, v1, z0, z1, s, s); };
  const double W = e - a, m = (a + e) / 2, G = 3.3 + .6 * h(1), F = 2.75 + .45 * h(2), T = G + F * (n - 1);
  const Skin body = style == 1 ? (h(3) < .6 ? tBrick : tBrickD) : style == 4 ? tStone : tWalls[int(h(3) * 9.99)], foot = h(4) < .4 ? tStoneD : h(4) < .7 ? body : shade(body, .8),
             tile = h(5) < .68 ? (h(5) < .4 ? tRed : tRedD) : tSlate, shut = tCloth[int(h(6) * 4.99)];
  const bool jetty = style == 2, shutters = style == 0 && h(7) < .7;
  const double j = jetty ? .35 : 0;
  B1(a, e, 0, D, -.6, G, foot), B(a, e, -j, D, G, T, body, body);
  if (style != 2) B1(a, e, -.10, .1, G - .12, G + .1, tTrim);
  // Ground floor: a shop, a gateway or a plain front.
  const int bays = std::max(2, (int)std::lround(W / 2.5));
  const double du = W / bays;
  const int door = int(h(8) * bays * .999);
  const bool shop = h(9) < .6;
  for (int i = 0; i < bays; i++) {
    const double c = a + du * (i + .5);
    if (i == door) {
      B1(c - .72, c + .72, -.06, .05, 0, 2.55, tTrim), B1(c - .56, c + .56, -.09, .05, 0, 2.4, tDoor), B1(c - .8, c + .8, -.45, 0, -.2, .14, tStoneD);
    } else if (shop) {
      B1(c - du * .42, c + du * .42, -.07, .05, .45, 2.75, h(10) < .5 ? tBeam : shut), B1(c - du * .36, c + du * .36, -.09, .05, .62, 2.55, tGlass);
    } else {
      B1(c - .58, c + .58, -.05, .05, .95, 2.5, tTrim), B1(c - .46, c + .46, -.08, .05, 1.07, 2.38, tGlass), B1(c - .66, c + .66, -.16, .05, .87, .97, tStoneD);
    }
  }
  if (shop && h(11) < .7) {  // awning
    const double c = m, w = W * .42, z = 2.95;
    prism({P(c - w, 0, z), P(c - w, 0, z + .06), P(c - w, -1.5, z - .62), P(c - w, -1.5, z - .68)}, {P(c + w, 0, z), P(c + w, 0, z + .06), P(c + w, -1.5, z - .62), P(c + w, -1.5, z - .68)}, shut, shut);
  }
  // Upper floors.
  for (int k = 1; k < n; k++) {
    const double z = G + F * (k - 1), hw = style == 5 ? .52 : .46, z0 = z + (style == 5 && k == 1 ? .35 : .8), z1 = z + F - .45;
    for (int i = 0; i < bays; i++) {
      const double c = a + du * (i + .5), v = -j;
      if (style != 2) B1(c - hw - .12, c + hw + .12, v - .05, v + .05, z0 - .1, z1 + (style == 5 ? .22 : .12), style == 4 || style == 1 ? tStone : tTrim);
      B1(c - hw, c + hw, v - .075, v + .05, z0, z1, tGlass), B1(c - .03, c + .03, v - .1, v, z0, z1, tTrim);
      B1(c - hw - .18, c + hw + .18, v - .17, v, z0 - .17, z0 - .08, style == 2 ? tBeam : tStoneD);
      if (shutters)
        for (int s : {-1, 1}) B1(c + s * (hw + .3) - .22, c + s * (hw + .3) + .22, v - .11, v, z0 - .05, z1 + .05, shut);
    }
    if (style == 2) {  // timber frame
      const double v = -j;
      for (double q : {z, z + F - .16}) B1(a, e, v - .05, v + .04, q, q + .18, tBeam);
      B1(a, e, v - .045, v + .04, z0 - .34, z0 - .18, tBeam);
      for (int i = 0; i <= bays; i++) B1(std::max(a, a + du * i - .09), std::min(e, a + du * i + .09), v - .055, v + .04, z, z + F, tBeam);
      for (int i = 0; i < bays; i++)
        if ((i + k) % 2) {
          const V3 p = P(a + du * i + .1, v - .02, z + .1), q = P(a + du * (i + 1) - .1, v - .02, z0 - .25);
          rod(p, q, .07, tBeam);
        }
    } else if (style == 5 && k > 1)
      B1(a, e, -.07, .05, z - .06, z + .06, tTrim);
    if (style == 5 && k == 1) {  // balcony
      const double c = a + du * (int(h(12) * bays * .99) + .5);
      B1(c - 1.1, c + 1.1, -.95, 0, z + .1, z + .25, tStoneD);
      for (int q = 0; q <= 8; q++) B1(c - 1.05 + .2625 * q - .012, c - 1.05 + .2625 * q + .012, -.92, -.89, z + .25, z + 1.15, tIron);
      B1(c - 1.08, c + 1.08, -.93, -.88, z + 1.15, z + 1.2, tIron);
    }
  }
  // The back, seen from yards and from above.
  for (int k = 0; k < n; k++)
    for (int i = 0; i < bays; i += 2) {
      const double c = a + du * (i + .5), z = k ? G + F * (k - 1) + .8 : 1;
      B1(c - .45, c + .45, D - .04, D + .05, z, z + 1.35, tGlass);
    }
  // Roofs.
  const double o = .35, y0 = -j - o, y1 = D + o;
  if (style == 1 || style == 3) {  // the gable looks at the street, stepped or curved
    const double H = W * (style == 1 ? .85 : .72);
    prism({P(a, .3, T), P(e, .3, T), P(m, .3, T + H)}, {P(a, D, T), P(e, D, T), P(m, D, T + H)}, body, tile);
    const int st = std::max(3, (int)std::lround(W / 1.7));
    for (int i = 0; i < st; i++) {
      const double w = W / 2 * (1 - double(i) / st) + (i ? .12 : 0), z0 = T + H * i / st, z1 = T + H * (i + 1) / st + (style == 1 ? .35 : .15), g = style == 3 ? .82 : 1;
      B1(m - w * (i ? g : 1), m + w * (i ? g : 1), 0, .34, z0, z1, body);
      B1(m - w * (i ? g : 1) - .06, m + w * (i ? g : 1) + .06, -.06, .4, z1, z1 + .1, style == 1 ? tStone : tTrim);
    }
    for (int i = 0; i < (W > 7 ? 2 : 1); i++) {
      const double c = W > 7 ? m + (i ? 1.1 : -1.1) : m;
      B1(c - .42, c + .42, -.06, .05, T + .55, T + 1.75, tTrim), B1(c - .32, c + .32, -.08, .05, T + .65, T + 1.65, tGlass);
    }
    if (H > 4.6) B1(m - .3, m + .3, -.08, .05, T + H * .52, T + H * .52 + .9, tGlass);
  } else if (style == 5) {  // mansard with a row of dormers
    const double H1 = 2.7, H2 = 1.5, in = .95;
    B1(a, e, -.35, 0, T - .1, T + .18, tTrim);
    prism({P(a, y0 + .1, T), P(a, y1 - .1, T), P(a, y1 - in - .1, T + H1), P(a, y0 + in + .1, T + H1)}, {P(e, y0 + .1, T), P(e, y1 - .1, T), P(e, y1 - in - .1, T + H1), P(e, y0 + in + .1, T + H1)}, body, tSlate);
    prism({P(a, y0 + in, T + H1), P(a, y1 - in, T + H1), P(a, D / 2, T + H1 + H2)}, {P(e, y0 + in, T + H1), P(e, y1 - in, T + H1), P(e, D / 2, T + H1 + H2)}, body, tSlate);
    for (int i = 0; i < bays; i++) {
      const double c = a + du * (i + .5);
      B1(c - .55, c + .55, -.02, 1.2, T + .45, T + 2.1, tTrim), B1(c - .4, c + .4, -.05, .05, T + .6, T + 1.9, tGlass);
      B1(c - .68, c + .68, -.15, 1.3, T + 2.1, T + 2.22, tSlate);
    }
  } else {  // eaves along the street
    const double H = (D / 2 + o) * (style == 2 ? 1.05 : .82), k = H / (D / 2 + o + j / 2);
    const double c = (y0 + y1) / 2;
    prism({P(a, y0, T - .05), P(a, y1, T - .05), P(a, c, T + H)}, {P(e, y0, T - .05), P(e, y1, T - .05), P(e, c, T + H)}, body, tile);
    B1(a, e, y0 - .02, y0 + .12, T - .16, T + .02, tZinc);
    if (H > 3.4)
      for (int i = 0; i < bays; i++) {
        if (bays > 2 && (i + int(id)) % 2) continue;
        const double q = a + du * (i + .5), v = .9, z = T + (v - y0) * k;
        B1(q - .6, q + .6, v, v + 2, z - .1, z + 1.25, body), B1(q - .42, q + .42, v - .04, v + .05, z + .15, z + 1.1, tGlass);
        prism({P(q - .75, v - .15, z + 1.25), P(q + .75, v - .15, z + 1.25), P(q, v - .15, z + 1.95)}, {P(q - .75, v + 2.4, z + 1.25), P(q + .75, v + 2.4, z + 1.25), P(q, v + 2.4, z + 1.95)}, body, tile);
      }
  }
  const double cu = h(13) < .5 ? a + .7 : e - .7, cz = T + W * .5;
  B1(cu - .35, cu + .35, D * .5 - .3, D * .5 + .3, T, std::max(cz + 1.2, T + D * .5 + 1.0), tBrickD);
  B1(cu - .42, cu + .42, D * .5 - .37, D * .5 + .37, std::max(cz + 1.2, T + D * .5 + 1.0), std::max(cz + 1.2, T + D * .5 + 1.0) + .12, tStoneD);
}
void Town::terrace(bool ax, double line, int out, double from, double to, double D, int low, int high, uint32_t seed) {
  double u = from;
  int last = -1, lastN = -1;
  for (uint32_t i = 0; to - u > .5; i++) {
    double w = 5.6 + 5.2 * hash01(seed, i, 5);
    if (to - u - w < 5.4) w = to - u > 11.5 ? (to - u) / 2 : to - u;
    int st = int(hash01(seed, i, 6) * 5.999), n = low + int(hash01(seed, i, 7) * (high - low + .999));
    if (st == last) st = (st + 1 + int(hash01(seed, i, 8) * 3.99)) % 6;
    if (n == lastN) n = n < high ? n + 1 : std::max(low, n - 1);
    if (w > 9 && (st == 1 || st == 3)) st = 5;  // no gable carries that width
    if (st == 2) n = std::min(n, 4);
    house(ax, line, out, u, u + w, D - 1.6 * hash01(seed, i, 9), st, n, seed * 100 + i);
    last = st, lastN = n, u += w;
  }
}
void Town::cathedral() {
  const double Y = 40, h = 5.5, A = 11.6, x0 = -22, x1 = 14, x2 = 24, x3 = 36, zA = 9.2, zV = 15.4, zR = 5.8, E = 20.4, g = .15, t = .9;
  block({-31, Y - 12.6, -.6}, {x1, Y + 12.6, g}, tStoneD, tPave, tStoneD), block({x1, Y - 18.8, -.6}, {x2, Y + 18.8, g}, tStoneD, tPave, tStoneD);
  block({x2, Y - 6.2, -.6}, {x3 + 6.4, Y + 6.2, g}, tStoneD, tPave, tStoneD);
  const bool open_[6] = {false, false, false, true, false, false};  // the bay under repair: neither vault nor roof
  for (int s : {-1, 1}) {
    const double c = Y + s * h, o = Y + s * A;
    // Arcade between nave and aisle, clerestory above it.
    std::vector<Arch> low, up, out;
    for (int i = 0; i < 6; i++) {
      const double x = x0 + 6. * i;
      low.push_back({x + .65, x + 5.35, g, 4.6, 3.2}), up.push_back({x + 1.5, x + 4.5, 10.4, 13.2, 2.1});
      if (s > 0 && i == 1)
        out.push_back({x + 1.3, x + 4.7, g, 2.6, 1.6});  // door to the cloister
      else
        out.push_back({x + 1.7, x + 4.3, 2.6, 5.4, 1.7});
    }
    arcade(true, c, x0, x1, g, zA + .4, t, tInside, tInside, tStone, low), arcade(true, c, x0, x1, zA + .4, E, t, tInside, tInside, tStone, up);
    // The upper part shows stone outside: thin facing with the same windows.
    wall(true, c + s * (t / 2 + .06), x0, x1, zA + .4, E, .12, tStone, tStone, [&] {
      std::vector<Cut> k;
      for (auto& q : up) k.push_back({q.a, q.e, q.z0, q.zs + q.rise + .02});
      return k;
    }(), tStone);
    for (auto& q : up) arch(true, c + s * (t / 2 + .06), q.a, q.e, q.zs, q.zs + q.rise + .02, .12, q.rise, tStone, tStone, tStone);
    arcade(true, o, x0, x1, -.4, zA, t, s < 0 ? tStone : tInside, s < 0 ? tInside : tStone, tStone, out);
    for (auto& q : out)
      if (q.z0 > 1)
        block({(q.a + q.e) / 2 - .07, o - .1, q.z0}, {(q.a + q.e) / 2 + .07, o + .1, q.zs + q.rise - .1}, tStone);
    for (int i = 0; i <= 6; i++) {
      const double x = clampv(x0 + 6. * i, x0 + .6, x1 - .6);
      // Shafts on the piers carry the ribs.
      if (i && i < 6) rod({x, c - s * .55, g}, {x, c - s * .55, zV}, .2, tStone, 8), rod({x, c + s * .5, g}, {x, c + s * .5, zR}, .2, tStone, 8), block({x - .8, c - .75, g}, {x + .8, c + .75, .75}, tStone);
      if (i && i < 6) block({x - .45, o - (s > 0 ? -.4 : 1.9), -.4}, {x + .45, o + (s > 0 ? 1.9 : -.4), zA + 1.6}, tStone, tStoneD, tStone);
      if (i && i < 6) turned({x, o + s * 1.2, zA + 2.2}, {.8, .9, 1.4}, tStone, {}, .15);
      if (i && i < 6) {  // flying buttress
        const V3 p{x, o + s * .9, zA + .9}, q{x, c + s * .5, 15.8};
        turned((p + q) * .5, {.5, len(q - p) + .4, .55}, tStone, Quat::axis({1, 0, 0}, std::atan2(q.z - p.z, q.y - p.y) + (s > 0 ? kPi : 0)));
      }
    }
    // Aisle: vault and lean-to roof.
    vault(true, x0, x1, Y + s * (h + A) / 2, (A - h) / 2 - t / 2, zR, 2.4, .25, tInside, tStoneD, true, 3);
    prism({{x0, o + s * .6, zA}, {x0, c + s * .5, zA}, {x0, c + s * .5, zA + 1.15}, {x0, o + s * .6, zA + .15}}, {{x1, o + s * .6, zA}, {x1, c + s * .5, zA}, {x1, c + s * .5, zA + 1.15}, {x1, o + s * .6, zA + .15}}, tStone, tSlate);
    // Pews.
    for (int i = 0; i < 9; i++) {
      const double x = -17 + 2.0 * i, a = Y + s * 1.7, e = Y + s * 4.4;
      if (i == 6) continue;
      block({x, std::min(a, e), .55}, {x + .42, std::max(a, e), .61}, tDoor), block({x - .06, std::min(a, e), g}, {x, std::max(a, e), 1.1}, tDoor);
      for (double q : {a, e}) block({x - .1, q - .04, g}, {x + .46, q + .04, 1.15}, tDoor);
    }
  }
  for (int i = 0; i < 6; i++) {
    const double x = x0 + 6. * i;
    if (open_[i]) continue;
    vault(true, x, x + 6, Y, h - t / 2, zV, 4.4, .25, tInside, tStoneD);
    prism({{x, Y - h - .9, E}, {x, Y + h + .9, E}, {x, Y, E + 8.6}}, {{x + 6, Y - h - .9, E}, {x + 6, Y + h + .9, E}, {x + 6, Y, E + 8.6}}, tStone, tSlate);
  }
  for (int i = 1; i < 6; i++) vault(true, x0 + 6. * i - .22, x0 + 6. * i + .22, Y, h - t / 2 - .16, zV, 4.25, .3, tStone, tStone);  // ribs
  for (double x : {-3.9, 1.9}) {  // rafters of the open bay
    for (int s : {-1, 1}) rod({x, Y + s * 6.2, E}, {x, Y, E + 8.4}, .12, tBeam);
    rod({x, Y - 6.2, E + .1}, {x, Y + 6.2, E + .1}, .12, tBeam);
  }
  // Transept: a hall across, doors at both ends; the south one opens to the square.
  for (int s : {-1, 1}) {
    const double q = Y + s * 18;
    arcade(true, q, x1, x2, -.4, E + 1, t + .2, s < 0 ? tStone : tInside, s < 0 ? tInside : tStone, tStone, {{17.0, 21.0, g, 3.8, 2.4}, {16.6, 21.4, 9, 13.4, 3.6}});
    for (double x : {18.2, 19.8}) block({x - .09, q - .15, 9}, {x + .09, q + .15, 15.6}, tStone);
    block({x1, q - .3, 7.6}, {x2, q + .3 + (s > 0 ? .4 : 0), 8.0}, tStone);
    prism({{x1 - .4, q + s * .55, E + 1}, {x2 + .4, q + s * .55, E + 1}, {(x1 + x2) / 2, q + s * .55, E + 9.6}}, {{x1 - .4, q - s * .55, E + 1}, {x2 + .4, q - s * .55, E + 1}, {(x1 + x2) / 2, q - s * .55, E + 9.6}}, tStone, tStone);
    for (double x : {x1 - .2, x2 + .2}) block({x - .8, q - .8, -.4}, {x + .8, q + .8, E + 3}, tStone), turned({x, q, E + 4.6}, {1.5, 1.5, 3.2}, tStone, {}, .08);
    const double a = s < 0 ? Y - 18 : Y + h, e = s < 0 ? Y - h : Y + 18;
    arcade(false, x1, s < 0 ? a : Y + A, s < 0 ? Y - A : e, -.4, E, t, tStone, tInside, tStone, {{s < 0 ? a + 2.2 : Y + A + 1.8, s < 0 ? a + 4.8 : Y + A + 4.4, 9, 13, 2}});
    arcade(false, x1, s < 0 ? Y - A : Y + h, s < 0 ? Y - h : Y + A, g, E, t, tStone, tInside, tStone, {{Y + s * (h + A) / 2 - 2.2, Y + s * (h + A) / 2 + 2.2, g, 4.6, 3}});
    arcade(false, x2, a, e, -.4, E, t, tInside, tStone, tStone, {{a + 2.2, a + 4.8, 6, 12.6, 2.2}, {a + 7.2, a + 9.8, 6, 12.6, 2.2}});
    vault(false, std::min(q, Y + s * h), std::max(q, Y + s * h), (x1 + x2) / 2, (x2 - x1) / 2 - t / 2, zV, 4.2, .25, tInside, tStoneD);
    prism({{x1 - .9, q, E}, {x2 + .9, q, E}, {(x1 + x2) / 2, q, E + 8.4}}, {{x1 - .9, Y + s * .5, E}, {x2 + .9, Y + s * .5, E}, {(x1 + x2) / 2, Y + s * .5, E + 8.4}}, tStone, tSlate);
  }
  // Crossing: four great arches and a slim ridge turret.
  for (double x : {x1, x2}) arcade(false, x, Y - h, Y + h, g, E, t, tInside, tInside, tStone, {{Y - h + .5, Y + h - .5, g, zV - .4, 4.2}}, {}, 5);
  slab(x1, x2, Y - h, Y + h, E - .2, E + .1, {}, tStoneD, tInside);
  prism({{x1 + .2, Y - .3, E + 8}, {x1 + .2, Y + .3, E + 8}, {x1 + .2, Y, E + 8.6}}, {{x2 - .2, Y - .3, E + 8}, {x2 - .2, Y + .3, E + 8}, {x2 - .2, Y, E + 8.6}}, tSlate, tSlate);
  {
    const size_t f = b.w.faces.size();
    b.cone({19, Y, E + 6.6}, 1.3, 1.1, 5, 8, tCopper.c, tCopper.c), b.cone({19, Y, E + 11.6}, 1.5, .06, 11, 8, tCopper.c, tCopper.c);
    skin(f, [&](V3) { return tCopper; });
  }
  // Choir with its round end.
  for (int s : {-1, 1}) {
    arcade(true, Y + s * h, x2, x3, -.4, E - 2, t, s < 0 ? tStone : tInside, s < 0 ? tInside : tStone, tStone, {{26, 28.8, 5, 12, 2.4}, {31.4, 34.2, 5, 12, 2.4}});
    for (double x : {30., 35.6}) block({x - .45, Y + s * (h + .4) - .4, -.4}, {x + .45, Y + s * (h + 1.6) + .4, 13}, tStone);
  }
  vault(true, x2, x3, Y, h - t / 2, 13.6, 4.2, .25, tInside, tStoneD);
  prism({{x2, Y - h - .9, E - 2}, {x2, Y + h + .9, E - 2}, {x2, Y, E + 6}}, {{x3, Y - h - .9, E - 2}, {x3, Y + h + .9, E - 2}, {x3, Y, E + 6}}, tStone, tSlate);
  const int na = 5;
  for (int i = 0; i < na; i++) {
    const double a = -kPi / 2 + kPi * i / na, e = -kPi / 2 + kPi * (i + 1) / na, m = (a + e) / 2;
    auto Q = [&](double r, double q, double z) { return V3{x3 + r * std::cos(q), Y + r * std::sin(q), z}; };
    auto seg = [&](double p0, double p1, double z0, double z1) {
      const size_t f = b.w.faces.size();
      auto L = [&](double r, double p, double z) { return Q(r, a, z) + (Q(r, e, z) - Q(r, a, z)) * p; };
      b.loft({L(5.05, p0, z0), L(5.95, p0, z0), L(5.95, p1, z0), L(5.05, p1, z0)}, {L(5.05, p0, z1), L(5.95, p0, z1), L(5.95, p1, z1), L(5.05, p1, z1)}, tStone.c, tStone.c);
      const V3 k{std::cos(m), std::sin(m), 0};
      skin(f, [&](V3 n) { return dot(n, k) < -.7 ? tInside : tStone; });
    };
    seg(0, 1, -.4, 5), seg(0, .24, 5, 14), seg(.76, 1, 5, 14), seg(0, 1, 14, E - 2);
    block({x3 + 5.5 * std::cos(m) - .07, Y + 5.5 * std::sin(m) - .07, 5}, {x3 + 5.5 * std::cos(m) + .07, Y + 5.5 * std::sin(m) + .07, 14}, tStone);
    prism({Q(6.5, a, E - 2), Q(6.5, e, E - 2), {x3 - .01, Y, E - 2}}, {{x3 + .05 * std::cos(a), Y + .05 * std::sin(a), E + 6}, {x3 + .05 * std::cos(e), Y + .05 * std::sin(e), E + 6}, {x3 - .02, Y, E + 6}}, tSlate, tSlate);
    turned(Q(6.7, a, 6.2), {1.6, .8, 13.2}, tStone, Quat::axis({0, 0, 1}, a));
  }
  block({30.6, Y - 1.4, g}, {32, Y + 1.4, 1.25}, tStone), block({28.6, Y - 4.8, g}, {36, Y + 4.8, .45}, tStone, tPave, tStone);  // altar
  block({32.6, Y - .08, 1}, {32.76, Y + .08, 4.6}, tGold), block({32.62, Y - .8, 3.5}, {32.74, Y + .8, 3.66}, tGold);
  for (double x : {-13., -1., 10.5}) {  // hanging lights
    rod({x, Y, 9.4}, {x, Y, 19.2}, .02, tIron);
    for (int i = 0; i < 8; i++) rod({x + 1.1 * std::cos(i * kPi / 4), Y + 1.1 * std::sin(i * kPi / 4), 9.3}, {x + 1.1 * std::cos((i + 1) * kPi / 4), Y + 1.1 * std::sin((i + 1) * kPi / 4), 9.3}, .05, tGold);
    for (int i = 0; i < 8; i += 2) rod({x + 1.1 * std::cos(i * kPi / 4), Y + 1.1 * std::sin(i * kPi / 4), 9.3}, {x, Y, 10.6}, .015, tIron);
  }
  // West front: portal and great window between two towers, one of them never finished.
  arcade(false, -29.6, Y - 4, Y + 4, -.4, E + 2, 1.4, tStone, tInside, tStone, {{Y - 2.3, Y + 2.3, g, 4.4, 2.8}, {Y - 2.6, Y + 2.6, 9.6, 13.4, 4}}, {}, 5);
  arcade(false, x0, Y - 4, Y + 4, g, E, .8, tInside, tInside, tStone, {{Y - 3.4, Y + 3.4, g, 13, 5.4}}, {}, 5);
  prism({{-30.6, Y - 4, E + 2}, {-30.6, Y + 4, E + 2}, {-30.6, Y, E + 8}}, {{x0, Y - 4, E + 2}, {x0, Y + 4, E + 2}, {x0, Y, E + 8}}, tStone, tSlate);
  block({-29, Y - 4, E}, {x0, Y + 4, E + .3}, tStoneD, tStoneD, tInside);
  for (int k = 0; k < 3; k++)  // steps of the portal
    for (int s : {-1, 1}) block({-30.7 - .3 * k, Y + s * (2.6 + .35 * k) - .25, g}, {-30.2 - .3 * k, Y + s * (2.6 + .35 * k) + .25, 5}, tStone);
  block({-32.6, Y - 5, -.4}, {-30.2, Y + 5, .1}, tStoneD);
  for (int s : {-1, 1}) {
    const double c = Y + s * 8, r = 4, H = s < 0 ? 38 : 27, th = 1.1, i = r - th / 2;
    const Skin o = tStone, n = tStoneD;
    const double X = -26;
    std::vector<Arch> w{{X - 1.1, X + 1.1, 11, 14.4, 1.9}, {X - 1.1, X + 1.1, 19, 22.4, 1.9}}, wy{{c - 1.1, c + 1.1, 11, 14.4, 1.9}, {c - 1.1, c + 1.1, 19, 22.4, 1.9}};
    std::vector<Arch> door = w, in = wy;
    if (s < 0)
      for (auto* q : {&w, &door}) q->push_back({X - 1.9, X + 1.9, 28.5, 33, 3.2});
    if (s < 0)
      for (auto* q : {&wy, &in}) q->push_back({c - 1.9, c + 1.9, 28.5, 33, 3.2});
    in.push_back({c - 1.9, c + 1.9, g, 3.6, 2.4});  // to the aisle
    arcade(true, c - s * i, X - r, X + r, -.4, H, th, s < 0 ? n : o, s < 0 ? o : n, o, w), arcade(true, c + s * i, X - r, X + r, -.4, H, th, s < 0 ? o : n, s < 0 ? n : o, o, door);
    arcade(false, X - i, c - r + th, c + r - th, -.4, H, th, o, n, o, wy), arcade(false, X + i, c - r + th, c + r - th, -.4, H, th, n, o, o, in);
    for (double q : {9.4, 17.6, 27.}) {
      if (q > H - 1) continue;
      for (int k : {-1, 1}) block({X - r - .15, c + k * r - .15, q}, {X + r + .15, c + k * r + .15, q + .35}, tStoneD), block({X + k * r - .15, c - r, q}, {X + k * r + .15, c + r, q + .35}, tStoneD);
    }
    for (int p : {-1, 1})
      for (int q : {-1, 1}) block({X + p * r - .55, c + q * r - .55, -.4}, {X + p * r + .55, c + q * r + .55, H * .72}, o), turned({X + p * r, c + q * r, H + 1.1}, {1.0, 1.0, 2.6}, o, {}, .1);
    if (s < 0) {
      const size_t f = b.w.faces.size();
      std::vector<V3> lo, hi;
      for (int k = 0; k < 8; k++) {
        const double a = kPi / 8 + kPi / 4 * k;
        lo.push_back({X + 4.1 * std::cos(a), c + 4.1 * std::sin(a), H}), hi.push_back({X + .12 * std::cos(a), c + .12 * std::sin(a), H + 19});
      }
      b.loft(lo, hi, tSlate.c, tSlate.c), skin(f, [&](V3) { return tSlate; });
      rod({X, c, H + 18.6}, {X, c, H + 21.5}, .06, tGold), rod({X, c - .6, H + 20.6}, {X, c + .6, H + 20.6}, .05, tGold);
      for (double q : {-.9, .9}) {  // bells
        const size_t f2 = b.w.faces.size();
        b.cone({X + q * 1.3, c - 1.9, 34}, .62, .3, .9, 10, tGold.c, tGold.c), skin(f2, [&](V3) { return tCopper; });
      }
      block({X - 3, c - 2, 35}, {X + 3, c - 1.8, 35.2}, tBeam);
    } else {
      slab(X - r + th, X + r - th, c - r + th, c + r - th, H - 1.4, H - 1.1, {{X - 1.8, X + 1.8, c - 1.8, c + 1.8}}, tStoneD, tStoneD);
      for (int k = 0; k < 4; k++)
        for (int q : {-1, 1}) block({X - 3.2 + 1.8 * k, c + q * (r - .5), H}, {X - 2.2 + 1.8 * k, c + q * (r - .1), H + 1.1}, o);
    }
  }
  // Repairs at the open bay: scaffold on the aisle roof and a hoist.
  scaffold(-4.6, 2.6, Y - A - 3.0, 5, tZinc, tBoard);
}
void Town::cloister() {
  const double x0 = -20, x1 = 10, y0 = 53, y1 = 79, d = 4.0, H = 4.6, g = .15;  // a covered walk round a garden
  slab(x0, x1, y0, y1, -.5, g, {{x0 + d, x1 - d, y0 + d, y1 - d}}, tPave, tStoneD, tStoneD);
  auto side = [&](bool ax, double c, double a, double e, bool low, double door = 1e9) {  // door: a wide arch to fly through
    std::vector<Arch> q;
    const int n = (int)std::lround((e - a) / 3.0);
    for (int i = 0; i < n; i++) {
      const double p = a + (e - a) * i / n, r = a + (e - a) * (i + 1) / n;
      if (std::fabs((p + r) / 2 - door) > 3.2) q.push_back({p + .32, r - .32, .8, 2.3, 1.35});
    }
    if (door < 1e8) {
      q.push_back({door - 1.8, door + 1.8, g, 2.5, 1.5});
    }
    arcade(ax, c, a, e, g, H, .4, low ? tInside : tStone, low ? tStone : tInside, tStone, q, {}, 3);
  };
  side(true, y0 + d, x0 + d - .2, x1 - d + .2, true, -13), side(true, y1 - d, x0 + d - .2, x1 - d + .2, false, -5.2), side(false, x0 + d, y0 + d, y1 - d, true, 65.8), side(false, x1 - d, y0 + d, y1 - d, false, 65.8);
  wall(true, y1, x0, x1, -.4, H + .3, .5, tInside, tStone, {{-7, -3.4, g, 3.6}}), wall(false, x0, y0, y1, -.4, H + .3, .5, tStone, tInside, {{64, 67.6, g, 3.6}}), wall(false, x1, y0, y1, -.4, H + .3, .5, tInside, tStone, {{64, 67.6, g, 3.6}});
  wall(true, y0, x0, x1, -.4, H + .3, .5, tStone, tInside, {{-14.8, -11.2, g, 4.2}, {14, 15, 0, 1}});
  auto roof = [&](V3 a, V3 e, V3 in) {  // lean-to, falling towards the garden
    const V3 o{0, 0, 1.5}, k = in * (d + .5);
    prism({a, a + o, a + k + V3{0, 0, .12}, a + k}, {e, e + o, e + k + V3{0, 0, .12}, e + k}, tStone, tRedD);
  };
  roof({x0 - .3, y0 - .2, H}, {x1 + .3, y0 - .2, H}, {0, 1, 0}), roof({x0 - .3, y1 + .2, H}, {x1 + .3, y1 + .2, H}, {0, -1, 0});
  roof({x0 - .2, y0 + d, H}, {x0 - .2, y1 - d, H}, {1, 0, 0}), roof({x1 + .2, y0 + d, H}, {x1 + .2, y1 - d, H}, {-1, 0, 0});
  rod({-5, 66, -.2}, {-5, 66, .8}, 1.1, tStone, 10), rod({-5, 66, .78}, {-5, 66, .84}, .9, tWater, 10);
  for (int s : {-1, 1}) block({-6.2, 66 + s * 1.2 - .08, .7}, {-6.04, 66 + s * 1.2 + .08, 2.6}, tIron);
  rod({-6.12, 64.8, 2.55}, {-6.12, 67.2, 2.55}, .05, tIron);
}
void Town::cityHall() {
  const double x0 = -44, x1 = -28, y0 = -16, y1 = 12, g = .2, H1 = 5.2, F = 4.0, T = H1 + F * 2;
  block({x0 - .4, y0 - .4, -.5}, {x1 + .6, y1 + .4, g}, tStoneD, tPave, tStoneD);
  const Skin s{rPlaster, {198, 122, 92}};
  // Open arcade towards the square, hall and rooms behind it.
  std::vector<Arch> q;
  for (int i = 0; i < 7; i++) q.push_back({y0 + .55 + 4. * i, y0 + 3.45 + 4. * i, g, 2.7, 1.5, false});
  arcade(false, x1 - .3, y0, y1, g, H1, .6, tStone, tStone, tStone, q);
  std::vector<Arch> ends{{x1 - 4.4, x1 - .9, g, 2.7, 1.5, false}};
  for (int k : {-1, 1}) arcade(true, k < 0 ? y0 + .3 : y1 - .3, x0, x1 - .6, -.4, H1, .6, k < 0 ? tStone : tInside, k < 0 ? tInside : tStone, tStone, ends);
  wall(false, x1 - 5, y0 + .6, y1 - .6, g, H1, .4, tInside, tTrim, {{-4.2, .2, g, 4.2}}, tStone);
  wall(false, x0 + .3, y0 + .6, y1 - .6, -.4, H1, .6, tStone, tInside, {{-4.2, .2, g, 4.2}, {-13, -11, 1.4, 3.8}, {-9, -7, 1.4, 3.8}, {4, 6, 1.4, 3.8}, {8, 10, 1.4, 3.8}}, tStone);
  for (double y : {-4.6, .6}) wall(true, y, x0 + .6, x1 - 5.2, g, H1, .3, tInside, tInside, {{-38, -35, g, 3}});
  block({x0, y0, H1}, {x1, y1, H1 + .35}, tTrim, tStone, tInside);
  block({x0, y0, H1 + .35}, {x1, y1, T}, s);
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < 7; i++) {
      const double y = y0 + 2 + 4. * i, z = H1 + .35 + F * k + .9;
      for (int d : {-1, 1}) {
        const double x = d > 0 ? x1 : x0;
        auto X = [&](double a, double e, double w, double z0, double z1, Skin c) { block({d > 0 ? x + a : x - e, y - w, z0}, {d > 0 ? x + e : x - a, y + w, z1}, c); };
        X(-.02, .08, .95, z - .12, z + 2.5, tStone), X(0, .11, .72, z, z + 2.25, tGlass), X(0, .15, .05, z, z + 2.25, tStone), X(0, .15, .72, z + 1.4, z + 1.5, tStone), X(0, .28, 1.1, z - .3, z - .12, tStone);
        if (!k) X(0, .3, 1.05, z + 2.5, z + 2.7, tStone);
      }
    }
  for (int d : {-1, 1})
    for (int k = 0; k < 2; k++)
      for (int i = 0; i < 4; i++) {
        const double x = x0 + 2 + 4. * i, z = H1 + .35 + F * k + .9, y = d > 0 ? y1 : y0;
        block({x - .9, d > 0 ? y : y - .08, z - .12}, {x + .9, d > 0 ? y + .08 : y, z + 2.4}, tStone), block({x - .7, d > 0 ? y : y - .11, z}, {x + .7, d > 0 ? y + .11 : y, z + 2.2}, tGlass);
      }
  block({x0 - .4, y0 - .4, T}, {x1 + .4, y1 + .4, T + .35}, tStone);
  // Steep roof with a stepped gable over the middle, clock and turret.
  const double R = T + .35, m = (x0 + x1) / 2, H = 8.4;
  prism({{x0 - .3, y0 - .1, R}, {x1 + .3, y0 - .1, R}, {m, y0 - .1, R + H}}, {{x0 - .3, y1 + .1, R}, {x1 + .3, y1 + .1, R}, {m, y1 + .1, R + H}}, s, tRed);
  for (int k : {-1, 1})
    for (int i = 0; i < 6; i++) {
      const double w = 8.2 * (1 - i / 6.) + .3, y = k < 0 ? y0 : y1;
      block({m - w, y - .25, R + 1.45 * i}, {m + w, y + .25, R + 1.45 * (i + 1) + .4}, s), block({m - w - .1, y - .33, R + 1.45 * (i + 1) + .4}, {m + w + .1, y + .33, R + 1.45 * (i + 1) + .52}, tStone);
    }
  for (int i = 0; i < 4; i++) {
    const double w = 4.2 * (1 - i / 4.) + .4, z = R + 1.6 * i;
    block({x1 - 5, -2 - w, z}, {x1 + .1, -2 + w, z + 1.6 + (i == 3 ? .8 : .3)}, s), block({x1 - .3, -2 - w - .1, z + 1.6 + (i == 3 ? .8 : .3)}, {x1 + .2, -2 + w + .1, z + 1.72 + (i == 3 ? .8 : .3)}, tStone);
  }
  rod({x1 + .05, -2, R + 3.4}, {x1 + .2, -2, R + 3.4}, 1.15, tStone, 16), rod({x1 + .15, -2, R + 3.4}, {x1 + .24, -2, R + 3.4}, 1.0, tWhite, 16);
  block({x1 + .24, -2.05, R + 3.4}, {x1 + .27, -1.95, R + 4.2}, tIron), block({x1 + .24, -2, R + 3.36}, {x1 + .27, -1.4, R + 3.44}, tIron);
  block({m - 1.4, -3.4, R + 5.4}, {m + 1.4, -.6, R + 10}, tCopper);
  for (int p : {-1, 1})
    for (int k : {-1, 1}) block({m + p * 1.25 - .15, -2 + k * 1.25 - .15, R + 10}, {m + p * 1.25 + .15, -2 + k * 1.25 + .15, R + 12.6}, tCopper);
  block({m - 1.6, -3.6, R + 12.6}, {m + 1.6, -.4, R + 12.8}, tCopper), turned({m, -2, R + 14.8}, {3, 3, 4}, tCopper, {}, .05);
  for (double y : {-11., 7.}) block({m + 3, y, R + 2}, {m + 4, y + 1, R + 7.5}, tBrickD);
  for (int i = 0; i < 3; i++) block({x1 + .6 + .35 * i, y0, -.4}, {x1 + .95 + .35 * i, y1, .13 - .06 * i}, tStoneD);
}
void Town::granary() {
  const double x0 = 24, x1 = 38, y0 = -20, y1 = 12, F = 2.9, g = .1, T = 3.9 + F * 3, m = (x0 + x1) / 2;
  block({x0 - .3, y0 - .3, -.5}, {x1 + .3, y1 + .3, g}, tStoneD, tPave, tStoneD);
  // Stone ground floor: a wagon way right through, brick stores above, a loft along the whole roof.
  for (int s : {-1, 1}) arcade(false, s < 0 ? x0 : x1, y0, y1, -.4, 3.9, .8, s < 0 ? tStoneD : tInside, s < 0 ? tInside : tStoneD, tStone, {{-6.2, -1.8, g, 1.9, 1.7, false}, {-17, -14.4, g, 1.9, 1.2, false}, {5.4, 8, g, 1.9, 1.2, false}});
  for (int s : {-1, 1}) wall(true, s < 0 ? y0 : y1, x0, x1, -.4, 3.9, .8, s < 0 ? tStoneD : tInside, s < 0 ? tInside : tStoneD, {{m - 1.8, m + 1.8, g, 3.1}});
  for (int i = 0; i < 4; i++)
    for (double x : {28.4, 33.6}) block({x - .3, -16 + 7.4 * i, g}, {x + .3, -15.4 + 7.4 * i, 3.6}, tStone);
  block({x0 - .4, y0 - .4, 3.6}, {x1 + .4, y1 + .4, 3.9}, tTrim, tStone, tBeam), block({x0, y0, 3.9}, {x1, y1, T}, tBrick, tWood, tBrick);
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < 8; i++)
      for (int s : {-1, 1}) {
        const double y = y0 + 2 + 4. * i, z = 3.9 + F * k + .9, x = s < 0 ? x0 : x1;
        if (i == 4) {
          block({s < 0 ? x - .08 : x, y - .8, z - .8}, {s < 0 ? x : x + .08, y + .8, z + 1.4}, tGreen);  // hoist doors
          continue;
        }
        block({s < 0 ? x - .06 : x, y - .52, z - .1}, {s < 0 ? x : x + .06, y + .52, z + 1.1}, tStone), block({s < 0 ? x - .09 : x, y - .4, z}, {s < 0 ? x : x + .09, y + .4, z + 1}, tGlass);
      }
  for (int s : {-1, 1})
    for (int k = 0; k < 3; k++)
      for (double x : {27.5, 31., 34.5}) {
        const double z = 3.9 + F * k + .9, y = s < 0 ? y0 : y1;
        block({x - .52, s < 0 ? y - .06 : y, z - .1}, {x + .52, s < 0 ? y : y + .06, z + 1.1}, tStone), block({x - .4, s < 0 ? y - .09 : y, z}, {x + .4, s < 0 ? y : y + .09, z + 1}, tGlass);
      }
  const double H = 10.6;
  for (int s : {-1, 1}) {
    prism({{s < 0 ? x0 - .5 : x1 + .5, y0 - .4, T}, {m, y0 - .4, T + H}, {m, y0 - .4, T + H + .3}, {s < 0 ? x0 - .9 : x1 + .9, y0 - .4, T}}, {{s < 0 ? x0 - .5 : x1 + .5, y1 + .4, T}, {m, y1 + .4, T + H}, {m, y1 + .4, T + H + .3}, {s < 0 ? x0 - .9 : x1 + .9, y1 + .4, T}}, tBeam, tRedD);
    for (int k : {-1, 1}) {  // gable walls leave the loft doors open
      const double y = k < 0 ? y0 : y1, a = m + s * 1.7, o = s < 0 ? x0 : x1, zi = T + H * (1 - 1.7 / 7.5);
      prism({{o, y - .2, T}, {a, y - .2, T}, {a, y - .2, zi}}, {{o, y + .2, T}, {a, y + .2, T}, {a, y + .2, zi}}, tBrick, tBrick);
    }
  }
  for (int k : {-1, 1}) {
    const double y = k < 0 ? y0 : y1;
    prism({{m - 1.75, y - .2, T + 3.6}, {m + 1.75, y - .2, T + 3.6}, {m + 1.7, y - .2, T + H * (1 - 1.7 / 7.5)}, {m, y - .2, T + H}, {m - 1.7, y - .2, T + H * (1 - 1.7 / 7.5)}},
          {{m - 1.75, y + .2, T + 3.6}, {m + 1.75, y + .2, T + 3.6}, {m + 1.7, y + .2, T + H * (1 - 1.7 / 7.5)}, {m, y + .2, T + H}, {m - 1.7, y + .2, T + H * (1 - 1.7 / 7.5)}}, tBrick, tBrick);
    block({m - .12, y - (k < 0 ? 2.2 : 0), T + 4.4}, {m + .12, y + (k < 0 ? 0 : 2.2), T + 4.7}, tBeam);
  }
  for (int i = 0; i <= 6; i++) {
    const double y = y0 + 1 + 5 * i;
    for (int s : {-1, 1}) rod({m + s * 7.1, y, T}, {m, y, T + H - .1}, .13, tBeam), block({m + s * 3.2 - .12, y - .12, T}, {m + s * 3.2 + .12, y + .12, T + 5.8}, tBeam);
    block({m - 3.6, y - .12, T + 5.3}, {m + 3.6, y + .12, T + 5.6}, tBeam);
  }
  for (int i = 0; i < 5; i++)
    for (int s : {-1, 1}) block({m + s * 4.9 - .7, y0 + 3 + 5.6 * i, T}, {m + s * 4.9 + .7, y0 + 5.2 + 5.6 * i, T + .5 + .4 * hash01(i, s + 3, 4)}, tBoard);
}
void Town::marketHall() {
  const double x0 = -63, x1 = -47, y0 = -52, y1 = -22, H = 5.4, m = (x0 + x1) / 2, g = .1;
  block({x0 - .5, y0 - .5, -.5}, {x1 + .5, y1 + .5, g}, tStoneD, tPave, tStoneD);
  for (int i = 0; i <= 6; i++) {
    const double y = y0 + 5. * i;
    for (double x : {x0, m - 3.6, m + 3.6, x1}) {
      const bool in = std::fabs(x - m) < 5;
      block({x - .25, y - .25, g}, {x + .25, y + .25, .7}, tStone), rod({x, y, .6}, {x, y, in ? H + 2.4 : H}, .1, tGreen, 8);
    }
    for (int s : {-1, 1}) {
      const V3 a{m + s * 8, y, H}, e{m + s * 3.6, y, H + 1.9}, t{m, y, H + 4.4};
      rod(a, e, .07, tGreen), rod({m + s * 3.6, y, H + 2.4}, t, .07, tGreen), rod({m + s * 8, y, H - 1.2}, {m + s * 6.6, y, H + .5}, .05, tGreen), rod({m + s * 3.6, y, H - .6}, {m + s * 5, y, H + 1.2}, .05, tGreen);
    }
    rod({x0, y, H}, {x1, y, H}, .05, tGreen);
  }
  for (int s : {-1, 1}) {
    auto roof = [&](double a, double za, double e, double ze, Skin k) {
      prism({{m + s * a, y0 - .8, za}, {m + s * e, y0 - .8, ze}, {m + s * e, y0 - .8, ze + .1}, {m + s * a, y0 - .8, za + .1}}, {{m + s * a, y1 + .8, za}, {m + s * e, y1 + .8, ze}, {m + s * e, y1 + .8, ze + .1}, {m + s * a, y1 + .8, za + .1}}, tGreen, k);
    };
    roof(8.7, H - .2, 3.5, H + 2.0, tZinc), roof(4.2, H + 2.3, 0, H + 4.5, tZinc);
    for (double x : {8., 3.6}) block({m + s * x - .05, y0, H - .1}, {m + s * x + .05, y1, H + .12}, tGreen);
  }
  // Stalls in two rows, the middle aisle stays free.
  for (int i = 0; i < 6; i++)
    for (int s : {-1, 1}) {
      const double x = m + s * 5.8, y = y0 + 2.5 + 5. * i;
      if (i == 3 && s > 0) continue;
      block({x - 1, y - 1.5, g}, {x + 1, y + 1.5, .95}, tWood), block({x - 1.1, y - 1.6, .95}, {x + 1.1, y + 1.6, 1.02}, tBoard);
      for (int k = 0; k < 4; k++) turned({x - .55 + 1.1 * (k & 1), y - .75 + 1.4 * (k >> 1), 1.17}, {.8, 1.1, .3}, tCloth[(i + k) % 5], Quat::axis({0, 0, 1}, .1 * (k - 1.5)));
    }
}
void Town::hotel() {
  const double x0 = 16, x1 = 42, y0 = -57, y1 = -42;
  const int n = 5;
  const double G = 4.6, F = 3.5, T = G + F * n;
  const Skin s{rPlaster, {214, 196, 160}};
  block({x0 - .2, y0 - .2, -.5}, {x1 + .2, y1 + .2, .5}, tStoneD), block({x0, y0, .5}, {x1, y1, G}, tStone), block({x0, y0, G}, {x1, y1, T}, s);
  block({x0 - .25, y0 - .25, G - .2}, {x1 + .25, y1 + .25, G + .15}, tTrim), block({x0 - .7, y0 - .7, T}, {x1 + .7, y1 + .7, T + .5}, tTrim), block({x0 - .2, y0 - .2, T - F - .1}, {x1 + .2, y1 + .2, T - F + .1}, tTrim);
  auto face = [&](bool ax, double c, int out, double a, double e, int bays) {
    auto B = [&](double u0, double u1, double d0, double d1, double z0, double z1, Skin k) {
      const double p = std::min(c + out * d0, c + out * d1), q = std::max(c + out * d0, c + out * d1);
      ax ? block({u0, p, z0}, {u1, q, z1}, k) : block({p, u0, z0}, {q, u1, z1}, k);
    };
    const double du = (e - a) / bays;
    for (int i = 0; i < bays; i++) {
      const double u = a + du * (i + .5);
      B(u - .95, u + .95, -.02, .07, .7, 3.9, tTrim), B(u - .78, u + .78, 0, .1, .8, 3.7, i == bays / 2 && ax ? tDoor : tGlass);
      for (int k = 0; k < n; k++) {
        const double z = G + F * k + .55;
        B(u - .72, u + .72, -.02, .06, z - .1, z + 2.45, tTrim), B(u - .55, u + .55, 0, .09, z, z + 2.25, tGlass), B(u - .035, u + .035, 0, .12, z, z + 2.25, tTrim), B(u - .85, u + .85, 0, .22, z + 2.45, z + 2.62, tTrim);
        if (k == 1 || (k == 3 && i % 2)) {
          B(u - .95, u + .95, 0, .75, z - .25, z - .1, tStone), B(u - .92, u + .92, .68, .72, z + .8, z + .86, tIron);
          for (int q = 0; q <= 6; q++) B(u - .9 + .3 * q - .012, u - .9 + .3 * q + .012, .685, .71, z - .1, z + .8, tIron);
        }
      }
    }
  };
  face(true, y1, 1, x0 + .6, x1 - .6, 8), face(true, y0, -1, x0 + .6, x1 - .6, 8), face(false, x0, -1, y0 + .4, y1 - .4, 5), face(false, x1, 1, y0 + .4, y1 - .4, 5);
  {
    const double R = T + .5, h = 3.4, in = 1.5;
    prism({{x0, y0, R}, {x1, y0, R}, {x1, y1, R}, {x0, y1, R}}, {{x0 + in, y0 + in, R + h}, {x1 - in, y0 + in, R + h}, {x1 - in, y1 - in, R + h}, {x0 + in, y1 - in, R + h}}, tSlate, tSlate);
    for (int i = 0; i < 7; i++)
      for (int k : {-1, 1}) {
        const double x = x0 + 3.2 + 3.3 * i, y = k < 0 ? y0 + .3 : y1 - .3;
        block({x - .65, std::min(y, y - k * 1.4), R + .5}, {x + .65, std::max(y, y - k * 1.4), R + 2.4}, tTrim), block({x - .48, k < 0 ? y - .04 : y, R + .7}, {x + .48, k < 0 ? y : y + .04, R + 2.2}, tGlass);
      }
    for (double x : {20., 29., 37.}) block({x, -50.4, R + h}, {x + 1.4, -49.4, R + h + 1.7}, tBrickD);
    // Corner turret.
    rod({x0 + .4, y1 - .4, G}, {x0 + .4, y1 - .4, T + 3}, 2.0, s, 12);
    const size_t f = b.w.faces.size();
    b.cone({x0 + .4, y1 - .4, T + 3}, 2.4, .08, 6, 12, tCopper.c, tCopper.c), skin(f, [&](V3) { return tCopper; });
  }
  const double c = (x0 + x1) / 2 + 1.6;  // canopy over the door
  block({c - 2.6, y1, 3.9}, {c + 2.6, y1 + 2.6, 4.05}, tIron);
  for (int q : {-1, 1}) rod({c + q * 2.4, y1 + 2.4, 0}, {c + q * 2.4, y1 + 2.4, 3.9}, .05, tIron, 6);
}
void Town::walls() {
  const double X0 = -76, X1 = 64, Y0 = -66, Y1 = 92, H = 7;
  auto run = [&](bool ax, double c, double a, double e, int out) {
    const double th = 1.5;
    auto B = [&](double u0, double u1, double d0, double d1, double z0, double z1, Skin s, Skin top) { ax ? block({u0, c + d0, z0}, {u1, c + d1, z1}, s, top, s) : block({c + d0, u0, z0}, {c + d1, u1, z1}, s, top, s); };
    const int n = std::max(1, (int)std::lround((e - a) / 24));
    for (int i = 0; i < n; i++) {
      const double p = a + (e - a) * i / n, q = a + (e - a) * (i + 1) / n;
      B(p, q, -th / 2, th / 2, -1.5, H, tStoneD, tPave);
      const double o = out * th / 2, w0 = std::min(o, o - out * .4), w1 = std::max(o, o - out * .4);
      B(p, q, w0, w1, H, H + .9, tStoneD, tStone);
      const int k = (int)std::lround((q - p) / 3.4);
      for (int j = 0; j < k; j++) B(p + (q - p) * (j + .2) / k, p + (q - p) * (j + .75) / k, w0, w1, H + .9, H + 1.75, tStoneD, tStone);
    }
  };
  run(true, Y0, X0, -9, -1), run(true, Y0, 1, X1, -1), run(true, Y1, X0, X1, 1), run(false, X0, Y0, Y1, -1), run(false, X1, Y0, Y1, 1);
  auto round = [&](double x, double y, double r, double h, bool roof) {
    const int n = 12;
    for (int i = 0; i < n; i++) {
      const double a = 2 * kPi * i / n, e = 2 * kPi * (i + 1) / n;
      auto P = [&](double q, double t, double z) { return V3{x + q * std::cos(t), y + q * std::sin(t), z}; };
      auto ring = [&](double z0, double z1, double q0, double q1) {
        prism({P(q0, a, z0), P(q1, a, z0), P(q1, e, z0), P(q0, e, z0)}, {P(q0, a, z1), P(q1, a, z1), P(q1, e, z1), P(q0, e, z1)}, tStoneD, tStone);
      };
      ring(-1.5, h, r - .9, r);
      if (!roof && i % 2) ring(h, h + 1.2, r - .5, r);
    }
    rod({x, y, h - 1.6}, {x, y, h - 1.3}, r - .8, tPave, 12);
    if (roof) {
      const size_t f = b.w.faces.size();
      b.cone({x, y, h}, r + .6, .1, r * 1.9, 12, tRedD.c, tRedD.c), skin(f, [&](V3) { return tRedD; });
    }
  };
  round(X0, Y0, 5, 12, true), round(X1, Y0, 4.4, 10, false), round(X0, Y1, 4.4, 10, false), round(X1, Y1, 5, 13, true), round(X0, 14, 3.8, 10, false), round(X1, 20, 3.8, 11, true);
  // The gate tower over the main street.
  const double T = 21;
  arcade(true, Y0 - 3.4, -9.5, 1.5, -.5, T, 1.2, tStoneD, tInside, tStone, {{-6.4, -1.6, 0, 3.4, 2.4}}, {{-7, -5.8, 9, 11}, {-2.2, -1, 9, 11}, {-4.8, -3.2, 14.5, 17.2}});
  arcade(true, Y0 + 3.4, -9.5, 1.5, -.5, T, 1.2, tInside, tStoneD, tStone, {{-6.4, -1.6, 0, 3.4, 2.4}}, {{-7, -5.8, 9, 11}, {-2.2, -1, 9, 11}, {-4.8, -3.2, 14.5, 17.2}});
  for (double x : {-8.9, .9}) wall(false, x, Y0 - 2.8, Y0 + 2.8, -.5, T, 1.2, x < -4 ? tStoneD : tInside, x < -4 ? tInside : tStoneD, {{Y0 - .8, Y0 + .8, 7.1, 9.2}, {Y0 - .8, Y0 + .8, 14.5, 17.2}}, tStone);
  block({-8.3, Y0 - 2.8, 6.6}, {.3, Y0 + 2.8, 7}, tBeam, tWood, tBeam), block({-10, Y0 - 4.5, T}, {2, Y0 + 4.5, T + .5}, tStone);
  prism({{-10.2, Y0 - 4.7, T + .5}, {2.2, Y0 - 4.7, T + .5}, {2.2, Y0 + 4.7, T + .5}, {-10.2, Y0 + 4.7, T + .5}}, {{-6, Y0 - .1, T + 9}, {-2, Y0 - .1, T + 9}, {-2, Y0 + .1, T + 9}, {-6, Y0 + .1, T + 9}}, tRed, tRed);
  rod({-4, Y0 + 4.02, 18.9}, {-4, Y0 + 4.12, 18.9}, 1.2, tWhite, 16);
  // Road and a few farm houses outside.
  house(false, -14, 1, -92, -82, 9, 0, 2, 9901), house(false, 8, -1, -96, -85, 9, 4, 2, 9902);
}
void Town::square() {
  // Fountain, stalls, lamps, benches.
  const double fx = -5, fy = -3;
  const int n = 8;
  for (int i = 0; i < n; i++) {
    const double a = 2 * kPi * i / n, e = 2 * kPi * (i + 1) / n;
    auto P = [&](double r, double t, double z) { return V3{fx + r * std::cos(t), fy + r * std::sin(t), z}; };
    prism({P(2.9, a, -.2), P(3.3, a, -.2), P(3.3, e, -.2), P(2.9, e, -.2)}, {P(2.9, a, .75), P(3.3, a, .75), P(3.3, e, .75), P(2.9, e, .75)}, tStone, tStone);
  }
  rod({fx, fy, -.2}, {fx, fy, .06}, 4.2, tStoneD, 8), rod({fx, fy, 0}, {fx, fy, .5}, 2.95, tWater, 8), rod({fx, fy, .3}, {fx, fy, 1.5}, .55, tStone, 8), rod({fx, fy, 1.5}, {fx, fy, 4.4}, .24, tStone, 8);
  rod({fx, fy, 1.5}, {fx, fy, 1.7}, 1.3, tStone, 12), rod({fx, fy, 4.4}, {fx, fy, 4.65}, .5, tStone, 8), turned({fx, fy, 5.3}, {.5, .4, 1.4}, tCopper, {}, .7), rod({fx, fy, 5.9}, {fx, fy, 6.4}, .17, tCopper, 8);
  auto stall = [&](double x, double y, double yaw, Skin s) {
    const Quat q = Quat::axis({0, 0, 1}, yaw);
    auto P = [&](V3 c) { return V3{x, y, 0} + q.rot(c); };
    for (int i : {-1, 1})
      for (int j : {-1, 1}) rod(P({1.4 * i, .95 * j, 0}), P({1.4 * i, .95 * j, j < 0 ? 2.1 : 2.6}), .035, tBeam);
    turned(P({0, 0, 2.42}), {3.4, 2.5, .05}, s, q * Quat::axis({1, 0, 0}, .25)), turned(P({0, -.75, .45}), {2.8, .8, .9}, tWood, q);
    for (int k = 0; k < 3; k++) turned(P({-.9 + .9 * k, -.75, 1.0}), {.75, .6, .22}, tCloth[(k + int(x + 90)) % 5], q);
  };
  const double st[8][3] = {{-20, -12, .1}, {-15.6, -12.4, -.05}, {-20.4, -7, .05}, {-15.8, -7.4, 0}, {8, 6, 3.1}, {12.4, 6.4, 3.2}, {8.4, 11, 3.14}, {12.8, 11.2, 3.05}};
  for (int i = 0; i < 8; i++) stall(st[i][0], st[i][1], st[i][2], tCloth[i % 5]);
  for (double x : {-24., 18.})
    for (double y : {-19., 2., 14.}) lamp(x, y);
  for (double y : {-54., -44., -34.}) lamp(-7.2, y), lamp(-.8, y + 5);
  for (double y : {30., 44., 58.}) lamp(-45.6, y - 6);
  for (int i = 0; i < 4; i++) {  // tables of the cafe
    const double x = 6 + 3 * i, y = -20.4 + .5 * (i & 1);
    rod({x, y, 0}, {x, y, .72}, .04, tIron), rod({x, y, .7}, {x, y, .74}, .42, tWood, 10);
    for (int s : {-1, 1}) block({x + s * .85 - .2, y - .2, .42}, {x + s * .85 + .2, y + .2, .46}, tGreen), block({x + s * 1.03 - .02, y - .2, 0}, {x + s * 1.03 + .02, y + .2, .9}, tGreen);
  }
}
}  // namespace
void town2(Build& b) {
  Town t(b);
  t.cathedral(), t.cloister(), t.cityHall(), t.granary(), t.marketHall(), t.hotel(), t.walls(), t.square();
  t.terrace(true, -24, 1, -42, -9, 11, 3, 5, 11), t.terrace(true, -24, 1, 1, 41, 11, 3, 5, 12);
  t.terrace(false, -9, 1, -58, -35, 11, 2, 4, 13), t.terrace(false, 1, -1, -58, -35, 11, 2, 4, 14);
  t.terrace(false, -52, 1, -16, 24, 11, 2, 4, 15), t.terrace(false, -52, 1, 30, 62, 11, 2, 4, 16);
  t.terrace(true, 72, -1, -62, -25, 11, 2, 4, 17), t.terrace(true, 72, -1, 15, 58, 11, 2, 4, 18);
  t.terrace(false, 47.5, -1, 18, 58, 11, 3, 5, 19), t.terrace(false, 45, -1, -36, 10, 11, 3, 5, 20);
}
}  // namespace fpv
