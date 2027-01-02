// A district of an invented city at night. West of the main street: a covered arcade, houses full of signs, alleys with food stalls
// and a small shrine. East of it: an elevated railway with a station, a car park, and behind them a factory with its yard. Everything
// has its real size in metres; the light of the signs is worked out in advance, see tools/bake.cpp.
#include "photo_build.h"
namespace fpv {
using namespace photo;
namespace {
const Skin nConc{rConcrete, {112, 116, 124}}, nConcD{rConcrete, {78, 82, 92}}, nPlain{rPlaster, {120, 124, 134}}, nTile{rOffice, {150, 156, 166}}, nTileB{rOffice, {92, 108, 132}},
    nTileR{rOffice, {132, 92, 84}}, nBand{rBrick, {92, 84, 88}}, nShut{rWood, {112, 120, 130}}, nShutB{rWood, {70, 98, 124}}, nCorr{rTiles, {92, 104, 114}}, nRoof{rRoof, {70, 74, 82}},
    nPave{rFloor, {100, 102, 108}}, nSteel{rSheet, {66, 74, 86}}, nCase{rSheet, {28, 30, 36}}, nRed{rSheet, {158, 38, 30}}, nYel{rSheet, {176, 132, 36}}, nTeal{rSheet, {42, 104, 110}},
    nBlue{rSheet, {40, 72, 130}}, nWhite{rSheet, {170, 174, 178}}, nRust{rRust, {92, 60, 43}}, nCloth{rSheet, {150, 44, 50}},
    nClean{rPlaster, {170, 178, 188}}, nCleanT{rPlaster, {34, 96, 110}};
const V3 kPink{1, .16, .55}, kCyan{.10, .80, 1}, kAmber{1, .50, .12}, kGreen{.16, 1, .40}, kViolet{.55, .24, 1}, kWarm{1, .74, .42}, kCool{.72, .88, 1}, kRedL{1, .10, .07}, kOne{1, 1, 1};
enum Side { kW = 1, kE = 2, kS = 4, kN = 8 };
struct Neon : Works {
  using Works::Works;
  // --- light
  // c: middle, n: where it faces (level), w and h in metres, light: brightness of the picture, power: of what it throws on the street
  void glow(int cell, V3 c, V3 n, double w, double h, V3 light, double power, int flicker = 0) {
    NeonSign g;
    g.cell = uint8_t(cell), g.pos = b.at(c), g.u = cross({0, 0, 1}, n) * (w / 2), g.v = V3{0, 0, 1} * (h / 2), g.light = light, g.power = float(power), g.flicker = uint8_t(flicker);
    b.w.glows.push_back(g);
  }
  void flat(int cell, V3 c, double w, double h, bool up, V3 light, double power) {  // lies on the ground or under a ceiling; w along x
    NeonSign g;
    g.cell = uint8_t(cell), g.pos = b.at(c), g.u = {w / 2, 0, 0}, g.v = {0, up ? h / 2 : -h / 2, 0}, g.light = light, g.power = float(power);
    b.w.glows.push_back(g);
  }
  // A glowing tube from a to e, seen from two sides of its channel.
  void tube(V3 a, V3 e, V3 n, V3 col, double power = 1.4, double r = .035) {
    const V3 m = (a + e) * .5, d = e - a;
    NeonSign g;
    g.cell = gStrip, g.pos = b.at(m + n * .012), g.light = col * 1.5, g.power = float(power);
    const V3 along = d * .5, across = norm(cross(n, d)) * r;
    g.u = along, g.v = across;
    if (dot(cross(g.u, g.v), n) < 0) g.v = g.v * -1;
    b.w.glows.push_back(g);
  }
  static V3 out(int side) { return side == kW ? V3{-1, 0, 0} : side == kE ? V3{1, 0, 0} : side == kS ? V3{0, -1, 0} : V3{0, 1, 0}; }
  // --- signs
  void blade(V3 foot, int side, int cell, double w, double h, double power = 2.2, int flicker = 0) {  // stands out from a wall, foot: on the wall, lower end
    const V3 o = out(side), n = cross({0, 0, 1}, o), c = foot + o * (w / 2 + .28) + V3{0, 0, h / 2};
    const double ex = std::fabs(o.x) * w + std::fabs(n.x) * .26 + .06, ey = std::fabs(o.y) * w + std::fabs(n.y) * .26 + .06;
    block(c - V3{ex / 2, ey / 2, h / 2 + .03}, c + V3{ex / 2, ey / 2, h / 2 + .03}, nCase);
    for (double z : {.5, h - .5}) {
      const V3 p = foot + V3{0, 0, z}, q = p + o * .34;
      block({std::min(p.x, q.x) - .04, std::min(p.y, q.y) - .04, p.z - .04}, {std::max(p.x, q.x) + .04, std::max(p.y, q.y) + .04, p.z + .04}, nSteel);
    }
    for (int s : {-1, 1}) glow(cell, c + n * (s * .175), n * s, w, h, kOne * 1.15, power, flicker);
  }
  void board(V3 c, int side, int cell, double w, double h, double power = 2, int flicker = 0, V3 light = kOne * 1.1) {  // flat on a wall; c: on the wall
    const V3 o = out(side), u{std::fabs(o.y), std::fabs(o.x), 0}, m = c + o * .11;
    block(m - u * (w / 2 + .07) - V3{std::fabs(o.x), std::fabs(o.y), 0} * .11 - V3{0, 0, h / 2 + .07}, m + u * (w / 2 + .07) + V3{std::fabs(o.x), std::fabs(o.y), 0} * .11 + V3{0, 0, h / 2 + .07}, nCase);
    glow(cell, c + o * .235, o, w, h, light, power, flicker);
  }
  void lantern(V3 c, bool red, double s = .42) {  // c: middle
    block(c - V3{s / 2, s / 2, s * .62}, c + V3{s / 2, s / 2, s * .62}, nCase);
    for (int d : {kW, kE, kS, kN}) glow(red ? gLantern : gLamp, c + out(d) * (s / 2 + .012), out(d), s, s * 1.2, kOne * 1.0, d == kW || d == kS ? 1.5 : 1.5);
  }
  void vending(V3 foot, int side, int which) {
    const V3 o = out(side), u{std::fabs(o.y), std::fabs(o.x), 0}, a{std::fabs(o.x), std::fabs(o.y), 0}, c = foot + o * .4;
    block(c - u * .52 - a * .38, c + u * .52 + a * .38 + V3{0, 0, 1.9}, which ? nRed : nBlue);
    glow(which ? gCoffee : gDrinks, c + o * .392 + V3{0, 0, .97}, o, .98, 1.78, kOne * .5, 1.7);
  }
  void lamp(double x, double y, double dx, double dy) {  // street lamp with an arm
    rod({x, y, 0}, {x, y, 6.2}, .07, nSteel, 6), rod({x, y, 6.1}, {x + dx, y + dy, 6.3}, .045, nSteel);
    const V3 c{x + dx, y + dy, 6.28};
    const double ex = dx ? .45 : .14, ey = dx ? .14 : .45;
    block(c - V3{ex, ey, .05}, c + V3{ex, ey, .05}, nSteel);
    flat(gStrip, c - V3{0, 0, .062}, ex * 1.8, ey * 1.8, false, kCool * 1.6, 7);
  }
  // --- houses
  struct Plan {
    int open = 15, signs = 0;  // sides one can see; sides with signs and shops
    Skin skin = nConc, band = nConcD;
    int shops = -1;
  };
  void face(double x0, double x1, double y0, double y1, int side, int floors, double base, double fh, const Plan& p) {
    const bool along = side == kS || side == kN;  // along x
    const V3 o = out(side);
    const double a0 = along ? x0 : y0, a1 = along ? x1 : y1, line = side == kW ? x0 : side == kE ? x1 : side == kS ? y0 : y1, in = .30;
    const bool shop = p.signs & side;
    const int n = std::max(1, (int)std::lround((a1 - a0) / (shop ? 3.3 : 3.0)));
    const double bay = (a1 - a0) / n, H = base + fh * floors, dir = o.x + o.y;
    auto at = [&](double t, double off, double z) { return along ? V3{t, line + dir * off, z} : V3{line + dir * off, t, z}; };
    auto B = [&](double t0, double t1, double d0, double d1, double z0, double z1, Skin s) {  // d: outwards from the line
      const V3 p0 = at(t0, d0, z0), p1 = at(t1, d1, z1);
      block({std::min(p0.x, p1.x), std::min(p0.y, p1.y), z0}, {std::max(p0.x, p1.x), std::max(p0.y, p1.y), z1}, s);
    };
    for (int i = 1; i < n; i++) B(a0 + bay * i - .22, a0 + bay * i + .22, -in, 0, 0, H, p.skin);
    for (int i = 0; i < n; i++) {
      const double t0 = a0 + bay * i + (i ? .22 : .35), t1 = a0 + bay * (i + 1) - (i + 1 < n ? .22 : .35), m = (t0 + t1) / 2, w = t1 - t0;
      for (int f = 0; f < floors; f++) {
        const double z0 = base + fh * f + .85, z1 = base + fh * (f + 1) - .35, r = b.rnd(), r2 = b.rnd();
        const double lit = shop ? .62 : .42;
        int cell = r < lit ? gWindow0 + int(r2 * 11.99) : gDark0 + int(r2 * 3.99);
        const double k = r < lit ? .30 + .45 * b.rnd() : .34;
        glow(cell, at(m, -in + .015, (z0 + z1) / 2), o, w, z1 - z0, kOne * k, r < lit ? k * .8 : 0);
        const double q = b.rnd(), q2 = b.rnd();
        if (q < .30 && !(shop && f == 0)) {  // air conditioning
          const double c = t0 + .5 + (w - 1) * q2;
          B(c - .42, c + .42, .0, .34, z0 - .70, z0 - .12, nClean);
        } else if (q < .38 && w > 2 && !shop)  // a small balcony
          B(t0, t1, 0, .75, z0 - .95, z0 - .83, nConcD), B(t0, t1, .69, .75, z0 - .83, z0 + .12, nSteel);
      }
      const double z = b.rnd(), z2 = b.rnd();
      if (shop) {
        const int s = p.shops >= 0 ? p.shops : int(z2 * 3.99);
        if (z < .74) {
          glow(gShopRamen + s, at(m, -in + .015, 1.56), o, w, 2.9, kOne * .62, 1.15);
          const Skin cloth[4] = {nRed, nWhite, nBlue, nCloth};
          const V3 c = at(m, .38, 3.18);
          turned(c, along ? V3{w, 1.0, .06} : V3{1.0, w, .06}, cloth[s], Quat::axis(along ? V3{1, 0, 0} : V3{0, 1, 0}, (along ? -dir : dir) * .32));
        } else
          B(t0, t1, -in, -in + .07, .1, 3.0, z2 < .5 ? nShut : nShutB);
      } else if (z < .30)
        B(t0 + .3, t0 + 1.35, -in, -in + .06, .1, 2.25, nSteel);
      else if (z < .5)
        vending(at(m, -in, 0), side, z2 < .5);
      else if (z < .62)
        glow(gPoster, at(m, -in + .02, 1.5), o, 1.1, 1.1, kOne * .16, 0);
    }
    if (!shop && a1 - a0 > 6) {  // pipes down the back
      const double t = a0 + bay * (1 + int(b.rnd() * (n - 1.01)));
      for (double d : {-.07, .09}) rod(at(t + d, .07, .1), at(t + d, .07, H - .4), .05, nSteel, 6);
    }
  }
  void house(double x0, double x1, double y0, double y1, int floors, Plan p) {
    const double base = 3.9, fh = 3.2, H = base + fh * floors, in = .30;
    block({x0 + in, y0 + in, -.4}, {x1 - in, y1 - in, H}, p.skin, nRoof, nConcD);
    for (double x : {x0, x1 - .35})
      for (double y : {y0, y1 - .35}) block({x, y, -.4}, {x + .35, y + .35, H}, p.skin);
    for (int f = 0; f <= floors; f++) block({x0 + .02, y0 + .02, base + fh * f - .35 - (f ? 0 : .42)}, {x1 - .02, y1 - .02, f == floors ? H + .02 : base + fh * f + .85}, p.band, nRoof, nConcD);
    for (int s : {kW, kE, kS, kN})
      if (p.open & s) face(x0, x1, y0, y1, s, floors, base, fh, p);
    // Parapet and what stands on the roof.
    for (double x : {x0 + .02, x1 - .22}) block({x, y0 + .02, H}, {x + .2, y1 - .02, H + .9}, p.band);
    for (double y : {y0 + .02, y1 - .22}) block({x0 + .22, y, H}, {x1 - .22, y + .2, H + .9}, p.band);
    const double w = x1 - x0, d = y1 - y0, r0 = b.rnd(), r1 = b.rnd(), r2 = b.rnd();
    if (w > 6 && d > 6) {
      const double x = x0 + 2.4 + (w - 4.8) * r0, y = y0 + 2.4 + (d - 4.8) * r1;
      if (r2 < .5) {
        for (double a : {-.9, .9})
          for (double e : {-.9, .9}) rod({x + a, y + e, H}, {x + a, y + e, H + 1.9}, .06, nSteel);
        rod({x, y, H + 1.9}, {x, y, H + 4.1}, 1.35, nClean, 12);
      } else
        block({x - 1.5, y - 1.2, H}, {x + 1.5, y + 1.2, H + 2.6}, p.skin, nRoof, nRoof), glow(gWindow0 + 2, {x, y - 1.212, H + 1.6}, {0, -1, 0}, .9, .9, kOne * .5, .4);
      const double u = x0 + 1.6 + (w - 3.2) * b.rnd(), v = y0 + 1.6 + (d - 3.2) * b.rnd();
      if (std::fabs(u - x) + std::fabs(v - y) > 4) {
        block({u - .9, v - .5, H}, {u + .9, v + .5, H + 1.2}, nWhite);
        rod({u + 1.1, v + .6, H}, {u + 1.1, v + .6, H + 5}, .03, nSteel), rod({u + .4, v + .6, H + 4.2}, {u + 1.8, v + .6, H + 4.2}, .015, nSteel);
      }
    }
  }
  // Signs all over a front: several upright ones, one lying over the shops, tubes along the edges.
  void dress(double x0, double x1, double y0, double y1, int side, int floors, int blades, int first, int lying = -1) {
    const bool along = side == kS || side == kN;
    const double a0 = along ? x0 : y0, a1 = along ? x1 : y1, line = side == kW ? x0 : side == kE ? x1 : side == kS ? y0 : y1, H = 3.9 + 3.2 * floors;
    auto at = [&](double t, double z) { return along ? V3{t, line, z} : V3{line, t, z}; };
    for (int i = 0; i < blades; i++) {
      const double t = a0 + (a1 - a0) * (i + .5) / blades + b.rnd(-.5, .5), h = std::min(H - 5.2, b.rnd(3.8, 6.4)), z = 4.5 + (H - 5.0 - h) * b.rnd();
      const double k = b.rnd();
      blade(at(t, z), side, (first + i * 3) % 10, h / 4, h, 2.4, k < .14 ? 20 + i * 9 : 0);
    }
    if (lying >= 0) board(at((a0 + a1) / 2, 4.15), side, lying, std::min(a1 - a0 - 1.2, 6.), std::min(a1 - a0 - 1.2, 6.) / 4, 2);
  }
  void trim(double x0, double x1, double y0, double y1, double z, int sides, V3 col, double power = 1.2) {
    if (sides & kW) tube({x0, y0, z}, {x0, y1, z}, {-1, 0, 0}, col, power);
    if (sides & kE) tube({x1, y0, z}, {x1, y1, z}, {1, 0, 0}, col, power);
    if (sides & kS) tube({x0, y0, z}, {x1, y0, z}, {0, -1, 0}, col, power);
    if (sides & kN) tube({x0, y1, z}, {x1, y1, z}, {0, 1, 0}, col, power);
  }
  // A frame to race through, edged with light. yaw in degrees, z: lower edge of the opening.
  void gate(double x, double y, double z, double yaw, double w, double h, V3 col) {
    const Quat q = Quat::axis({0, 0, 1}, yaw * kPi / 180);
    auto P = [&](double d, double s, double u) { return V3{x, y, z} + q.rot({d, s, u}); };
    const double t = .22;
    for (int s : {-1, 1}) turned(P(0, s * (w / 2 + t / 2), h / 2 + t / 2), {t, t, h + t}, nCase, q);
    turned(P(0, 0, h + t / 2), {t, w, t}, nCase, q);
    for (int f : {-1, 1}) {
      const V3 n = q.rot({double(f), 0, 0});
      const double d = f * t / 2, m = t / 2;
      tube(P(d, -w / 2 - m, 0), P(d, -w / 2 - m, h + m), n, col, 1.8, .06), tube(P(d, w / 2 + m, 0), P(d, w / 2 + m, h + m), n, col, 1.8, .06);
      tube(P(d, -w / 2 - m, h + m), P(d, w / 2 + m, h + m), n, col, 1.8, .06);
    }
  }
  void wire(V3 a, V3 e, double sag, double r = .018, int n = 4) {
    V3 p = a;
    for (int i = 1; i <= n; i++) {
      const double t = double(i) / n;
      const V3 q = a + (e - a) * t - V3{0, 0, sag * 4 * t * (1 - t)};
      rod(p, q, r, nCase, 4, false), p = q;
    }
  }
  void pole(double x, double y) {
    rod({x, y, 0}, {x, y, 9.5}, .13, nConc, 8);
    for (double z : {8.2, 9.0}) block({x - .9, y - .05, z - .05}, {x + .9, y + .05, z + .05}, nSteel);
    rod({x + .38, y, 6.9}, {x + .38, y, 7.8}, .22, nSteel, 8);
  }
  void stall(double x, double y, double yaw, int i) {  // a cart with a roof, lanterns and light over the counter
    const Quat q = Quat::axis({0, 0, 1}, yaw);
    auto P = [&](V3 c) { return V3{x, y, 0} + q.rot(c); };
    turned(P({0, 0, .5}), {2.4, 1.1, .8}, i & 1 ? nRed : nTeal, q), turned(P({0, 0, .95}), {2.8, 1.5, .07}, nWhite, q);
    for (int s : {-1, 1}) turned(P({1.15 * s, .55, 1.6}), {.07, .07, 1.3}, nSteel, q), turned(P({1.15 * s, -.55, 1.6}), {.07, .07, 1.3}, nSteel, q);
    turned(P({0, 0, 2.3}), {3.0, 1.9, .10}, i & 1 ? nCloth : nBlue, q);
    const V3 n = q.rot({0, -1, 0});
    glow(gNoodles + (i % 3 == 2), P({0, -.97, 2.02}), n, 2.7, .5, kOne * 1.0, 2.0);
    glow(gShopRamen + 3 * (i & 1), P({0, .50, 1.58}), n, 2.2, 1.1, kOne * .7, 1.3);
    for (int s : {-1, 1}) {
      const V3 c = P({1.5 * s, -.8, 1.85});
      lantern(c, true, .34);
    }
    for (int s = -1; s <= 1; s++) rod(P({.8 * s, -1.25, 0}), P({.8 * s, -1.25, .5}), .16, nCase, 8);
  }
  void torii(double x, double y, double yaw, double w, double h) {
    const Quat q = Quat::axis({0, 0, 1}, yaw);
    auto P = [&](double s, double z) { return V3{x, y, z} + q.rot({0, s, 0}); };
    for (int s : {-1, 1}) rod(P(s * w / 2, -.1), P(s * w / 2, h), .17, nRed, 10), rod(P(s * w / 2, 0), P(s * w / 2, .35), .23, nCase, 10);
    turned(P(0, h + .42), {.34, w + 1.7, .30}, nCase, q), turned(P(0, h + .15), {.28, w + 1.4, .26}, nRed, q), turned(P(0, h - .55), {.18, w + .7, .22}, nRed, q);
  }
  // --- places
  void streets();
  void west();
  void arcade_();
  void yokocho();
  void railway();
  void carPark();
  void factory_();
  void rim();
};
void Neon::streets() {
  // Pavements with a kerb; the roads are the ground itself.
  auto pave = [&](double x0, double x1, double y0, double y1) { block({x0, y0, -.3}, {x1, y1, .13}, nConcD, nPave, nConcD); };
  for (int s : {-1, 1}) {
    pave(s > 0 ? 4.6 : -7.4, s > 0 ? 7.4 : -4.6, 6.6, 64), pave(s > 0 ? 4.6 : -7.4, s > 0 ? 7.4 : -4.6, -64, -6.6);
    pave(-64, -7.4, s > 0 ? 4.4 : -6.8, s > 0 ? 6.8 : -4.4);
  }
  pave(-62, -7.4, 30, 37);  // floor of the arcade
  // Crossing: white bars.
  for (int i = 0; i < 8; i++) {
    const double x = -3.9 + 1.1 * i;
    for (double y : {-8.2, 8.2}) flat(gStrip, {x, y, .012}, .5, 2.8, true, kOne * .11, 0);
  }
  for (int i = 0; i < 7; i++)
    for (double x : {-9.6, 9.6}) flat(gStrip, {x, -3.5 + 1.15 * i, .012}, 2.8, .5, true, kOne * .11, 0);
  for (int k = -6; k <= 6; k++)
    if (std::abs(k) > 1) flat(gStrip, {0, k * 9.5, .012}, .14, 4.5, true, kOne * .10, 0), flat(gStrip, {k * 9.5, 0, .012}, 4.5, .14, true, kOne * .10, 0);
  for (double y : {-52., -30., 16., 44.}) lamp(-5.1, y, 1.9, 0);
  for (double y : {-41., -19., 27., 55.}) lamp(5.1, y, -1.9, 0);
  for (double x : {-54., -24.}) lamp(x, 4.9, 0, -1.8);
  for (double x : {-39., -14.}) lamp(x, -4.9, 0, 1.8);
  for (double x : {12., 40., 56.}) lamp(x, 6.0, 0, -1.8);
  // Poles and their wires along the main street.
  const double ys[5] = {-58, -36, -12, 12, 38};
  for (double y : ys) pole(6.3, y);
  for (int i = 0; i + 1 < 5; i++)
    for (double d : {-.8, .8}) wire({6.3 + d, ys[i], 9.05}, {6.3 + d, ys[i + 1], 9.05}, .7);
  const double over[6][5] = {{-7, 20, 9.4, 7, 9.0}, {-7, 44, 8.2, 7, 8.8}, {-7, -28, 8.6, 7, 9.4}, {-7, -46, 9.3, 7, 8.5}, {-7, 41, 9.9, 7, 10.4}, {-7, -14, 10.2, 7, 9.9}};
  for (auto& o : over) wire({o[0], o[1], o[2]}, {o[3], o[1] + 1.5, o[4]}, .5);
  gate(0, 27, .15, 90, 5, 3.4, kCyan), gate(0, -26, .15, 90, 5, 3.4, kPink), gate(-48, 0, .15, 0, 5, 3.4, kViolet);
}
void Neon::west() {
  // North of the cross street, two rows of houses back to back, the alley x -33.4 to -30 between them.
  const Plan corner{kE | kS, kE | kS, nTile, nConcD}, a1{kS | kN, kS, nBand, nConcD}, a2{kS | kW, kS, nPlain, nConc}, a3{kS | kE, kS, nTileB, nConcD}, a4{kS | kW, kS, nConc, nConcD};
  house(-18, -7, 6.5, 16.5, 5, corner), dress(-18, -7, 6.5, 16.5, kE, 5, 2, 0), dress(-18, -7, 6.5, 16.5, kS, 5, 2, 4, gDistrict);
  board({-7, 11.5, 15.4}, kE, gScreen0, 8, 4, 2.6);
  trim(-18, -7, 6.5, 16.5, 20.5, kE | kS, kPink);
  house(-30, -18.6, 6.5, 16.5, 3, a2), dress(-30, -18.6, 6.5, 16.5, kS, 3, 3, 1, gNoodles);
  house(-46, -33.4, 6.5, 16.5, 4, a3), dress(-46, -33.4, 6.5, 16.5, kS, 4, 3, 6, gRepair), trim(-46, -33.4, 6.5, 16.5, 17.3, kS | kE, kCyan);
  house(-60, -46.6, 6.5, 16.5, 3, a1), dress(-60, -46.6, 6.5, 16.5, kS, 3, 3, 2, gNeon);
  const Plan b1{kE | kN, kE | kN, nPlain, nConcD}, b2{kN | kW, kN, nTileR, nConcD}, b3{kN | kE, kN, nConc, nBand};
  house(-20, -7, 17.1, 29.5, 4, b1), dress(-20, -7, 17.1, 29.5, kE, 4, 3, 3, gRepair);
  house(-30, -20.6, 17.1, 29.5, 3, b2), house(-45, -33.4, 17.1, 29.5, 3, b3), house(-60, -45.6, 17.1, 29.5, 4, b2);
  // North of the arcade.
  const Plan c1{kE | kS | kN, kE | kS, nBand, nConcD}, c2{kS | kN | kW, kS, nConc, nConcD}, c3{kS | kN | kE, kS, nPlain, nBand}, c4{kS | kN, kS, nTileB, nConcD};
  house(-19, -7, 37.5, 50, 4, c1), dress(-19, -7, 37.5, 50, kE, 4, 3, 8, gNeon), trim(-19, -7, 37.5, 50, 17.3, kE, kViolet);
  house(-30, -19.6, 37.5, 50, 3, c2), house(-44, -33.4, 37.5, 50, 4, c3), house(-60, -44.6, 37.5, 50, 3, c4);
  const Plan d1{kE | kS, kE, nTile, nConcD}, d2{kS, 0, nConcD, nConc};
  house(-24, -7, 53.4, 66, 7, d1), dress(-24, -7, 53.4, 66, kE, 7, 2, 2, gDistrict), dress(-24, -7, 53.4, 66, kS, 7, 2, 5), house(-44, -24.6, 53.4, 66, 5, d2), house(-62, -44.6, 53.4, 66, 6, d2);
  // The two alleys behind: signs, lanterns, machines, wires.
  for (double y : {9.5, 14., 20., 26.}) blade({-33.4, y, 3.6}, kE, int(y) % 10, .7, 2.8, 2.4, y == 20. ? 31 : 0);
  for (double y : {40., 45.}) blade({-30, y, 3.4}, kW, int(y * 7) % 10, .7, 2.8, 2.4);
  for (double y : {17., 23., 42., 48.}) lantern({-31.7, y, 4.6}, y > 20 && y < 45), wire({-33.4, y, 5.2}, {-30, y, 5.2}, .1);
  for (double x : {-52., -38., -25., -13.}) blade({x, 50, 3.5}, kN, int(-x) % 10, .7, 2.8, 2.4, x == -38 ? 44 : 0), wire({x + 3, 50, 6.5}, {x + 4, 53.4, 7}, .2);
  for (double x : {-56., -33., -18.}) lantern({x, 51.7, 4.4}, true), wire({x, 50, 5}, {x, 53.4, 5}, .08);
  vending({-22, 50, 0}, kN, 0), vending({-20.8, 50, 0}, kN, 1), vending({-33.4, 24.6, 0}, kE, 1);
  for (double x : {-50., -28.}) turned({x, 52.9, .45}, {1.6, .8, .9}, nTeal, {});
}
void Neon::arcade_() {
  // A covered shopping street: posts, a glazed vault, lamps and lanterns all the way.
  const double x0 = -61, x1 = -7.6, y0 = 30, y1 = 37, zs = 7.6;
  const int n = 12;
  for (int i = 0; i <= n; i++) {
    const double x = x0 + (x1 - x0) * i / n;
    if (x > -33.6 && x < -29.8) continue;
    for (double y : {y0 + .12, y1 - .12}) block({x - .11, y - .11, 0}, {x + .11, y + .11, zs}, nSteel);
    const int m = 6;
    V3 p{x, y0 + .12, zs};
    for (int k = 1; k <= m; k++) {
      const double a = kPi * k / m;
      const V3 q{x, (y0 + y1) / 2 - std::cos(a) * 3.38, zs + std::sin(a) * 2.2};
      rod(p, q, .07, nSteel), p = q;
    }
    if (i < n) {
      const double xm = x + (x1 - x0) / n / 2, L = (x1 - x0) / n - 1.2;
      for (int s : {-1, 1}) tube({xm - L / 2, 33.5 + s * 2.4, 9.0}, {xm + L / 2, 33.5 + s * 2.4, 9.0}, {0, 0, -1}, i % 3 == 0 ? kPink : i % 3 == 1 ? kCyan : kWarm, 5, .07);
    }
    if (i % 2 == 0)
      for (double y : {31.6, 33.5, 35.4}) lantern({x, y, 6.2}, y == 33.5, .5), rod({x, y, 6.5}, {x, y, zs + (y == 33.5 ? 2.1 : 1.4)}, .012, nCase, 4, false);
  }
  for (int s = 0; s < 6; s++) {  // panes of the vault, some are missing
    const double a = kPi * s / 6, e = kPi * (s + 1) / 6;
    auto P = [&](double x, double t, double r) { return V3{x, 33.5 - std::cos(t) * (3.38 + r), zs + std::sin(t) * (2.2 + r)}; };
    for (int i = 0; i < n; i++) {
      const double x = x0 + (x1 - x0) * i / n, x2 = x0 + (x1 - x0) * (i + 1) / n;
      if (b.rnd() < .30 || (x2 > -33 && x < -30.5)) continue;
      prism({P(x + .06, a, 0), P(x + .06, e, 0), P(x + .06, e, .05), P(x + .06, a, .05)}, {P(x2 - .06, a, 0), P(x2 - .06, e, 0), P(x2 - .06, e, .05), P(x2 - .06, a, .05)}, nCorr, nCorr);
    }
  }
  for (double x : {-56., -50., -41., -36., -26., -21., -14.}) blade({x, 29.5, 3.5}, kN, int(-x * 3) % 10, .75, 3, 2.3);
  for (double x : {-53., -46., -38., -27., -23., -16., -10.}) blade({x, 37.5, 3.5}, kS, int(-x * 7) % 10, .75, 3, 2.3, x == -38 ? 52 : 0);
  // Its entrance on the main street.
  block({-7.9, 29.8, 7.2}, {-7.3, 37.2, 9.6}, nCase), glow(gNeon, {-7.288, 33.5, 8.4}, {1, 0, 0}, 7.2, 1.8, kOne * 1.2, 2.6), glow(gDistrict, {-7.912, 33.5, 8.4}, {-1, 0, 0}, 7.2, 1.8, kOne * 1.1, 2.2);
  trim(-7.9, -7.3, 29.8, 37.2, 7.25, kE, kAmber, 2);
}
void Neon::yokocho() {
  const Plan e1{kE | kN | kS, kE | kN, nTileR, nConcD}, e2{kN | kS | kW, kN, nConc, nConcD}, e3{kN | kE | kS, kN, nTileB, nConcD}, e4{kN | kS, kN, nBand, nConcD};
  house(-17, -7, -19, -6.5, 4, e1), dress(-17, -7, -19, -6.5, kE, 4, 3, 7, gNoodles), dress(-17, -7, -19, -6.5, kN, 4, 2, 1), trim(-17, -7, -19, -6.5, 17.3, kE | kN, kGreen);
  house(-29, -17.6, -19, -6.5, 3, e2), dress(-29, -17.6, -19, -6.5, kN, 3, 3, 3, gRepair);
  house(-45, -32, -19, -6.5, 5, e3), dress(-45, -32, -19, -6.5, kN, 5, 3, 0, gNeon), house(-60, -45.6, -19, -6.5, 3, e4), dress(-60, -45.6, -19, -6.5, kN, 3, 3, 5, gNoodles);
  // Low houses of the drinkers' alleys.
  const Plan f1{kE | kN | kS, kE | kN | kS, nPlain, nConcD, 3}, f2{kN | kS | kW, kN | kS, nBand, nConcD, 0};
  house(-17.4, -7, -34, -22.4, 2, f1), dress(-17.4, -7, -34, -22.4, kE, 2, 2, 1, gDistrict), house(-29, -18, -34, -22.4, 2, f2);
  const Plan g1{kE | kN, kE | kN, nTile, nConcD}, g2{kN | kW, kN, nConc, nBand, 2};
  house(-17, -7, -50, -37.4, 5, g1), dress(-17, -7, -50, -37.4, kE, 5, 3, 4, gNeon), board({-7, -43.7, 15}, kE, gScreen1, 8, 4, 2.6), house(-32, -17.6, -50, -37.4, 3, g2);
  const Plan h1{kN | kE, kE, nConcD, nConc}, h2{kN | kE, 0, nPlain, nConcD};
  house(-32, -7, -66, -50.6, 6, h1), dress(-32, -7, -66, -50.6, kE, 6, 2, 8, gRepair), house(-62, -33, -66, -45, 5, h2);
  for (double x : {-27., -23., -20., -14., -10.}) blade({x, -19, 3.4}, kS, int(-x) % 10, .65, 2.6, 2.3, x == -20 ? 61 : 0), lantern({x + 1.6, -20.7, 3.9}, true, .36), wire({x + 1.6, -19, 4.5}, {x + 1.6, -22.4, 4.5}, .06);
  for (double x : {-26., -21., -12.}) blade({x, -34, 3.4}, kS, int(-x * 3) % 10, .65, 2.6, 2.3), lantern({x - 1.5, -35.7, 3.9}, x != -21, .36), wire({x - 1.5, -34, 4.5}, {x - 1.5, -37.4, 4.5}, .06);
  for (double y : {-9., -14.}) blade({-32, y, 3.6}, kE, int(-y) % 10, .65, 2.6, 2.3), lantern({-30.5, y - 2, 4.3}, true), wire({-32, y - 2, 4.9}, {-29, y - 2, 4.9}, .06);
  vending({-29, -25, 0}, kW, 0), vending({-29, -26.2, 0}, kW, 1);
  // The square with its stalls, and the shrine behind five red gates.
  stall(-37.5, -25.2, 0, 0), stall(-43, -24.8, 0, 1), stall(-48.5, -25.2, kPi * .02, 2), stall(-38.6, -41.2, kPi, 3), stall(-44, -41.6, kPi, 4);
  for (int i = 0; i < 3; i++) torii(-44.6 - 2.5 * i, -33, 0, 4.0, 3.9 + .06 * i);
  for (int s : {-1, 1})
    for (int i = 0; i < 2; i++) {
      const double x = -45.8 - 5 * i, y = -33 + s * 3.1;
      rod({x, y, 0}, {x, y, .9}, .13, nConc, 8), lantern({x, y, 1.25}, false, .44), block({x - .42, y - .42, 1.56}, {x + .42, y + .42, 1.68}, nConc);
    }
  block({-61, -36.6, -.2}, {-56.5, -29.4, .7}, nConc, nPave, nConc), block({-60.4, -35.6, .7}, {-57.6, -30.4, 3.5}, nTileR);
  glow(gShopPub, {-57.585, -33, 2.1}, {1, 0, 0}, 4.4, 2.3, kOne * .75, 1.3);
  prism({{-61.6, -37, 3.5}, {-56.2, -37, 3.5}, {-56.2, -37, 3.7}, {-61.6, -37, 3.7}}, {{-61.6, -29, 3.5}, {-56.2, -29, 3.5}, {-56.2, -29, 3.7}, {-61.6, -29, 3.7}}, nCase, nCase);
  prism({{-61.4, -36.6, 3.7}, {-56.4, -36.6, 3.7}, {-58.7, -35.4, 5.6}, {-59.1, -35.4, 5.6}}, {{-61.4, -29.4, 3.7}, {-56.4, -29.4, 3.7}, {-58.7, -30.6, 5.6}, {-59.1, -30.6, 5.6}}, nSteel, nSteel);
  for (double y : {-38.5, -28.}) {  // strings of lanterns over the square
    wire({-33, y, 6.0}, {-61, y - 1, 6.0}, 1.0, .018, 8);
    for (int i = 0; i < 7; i++) lantern({-36. - 3.6 * i, y - .15 * i, 4.95 + .012 * (i - 3) * (i - 3) * 8}, i & 1, .36);
  }
  gate(-34.5, -33, .05, 0, 4, 3, kAmber);
}
void Neon::railway() {
  const double x0 = 18.5, x1 = 26.5, z0 = 6.4, z1 = 7.2;
  block({x0, -66, z0}, {x1, 66, z1}, nConc, nRoof, nConcD);
  for (double x : {x0, x1 - .25}) {
    const bool e = x > 20;
    if (e) block({x, -66, z1}, {x + .25, 11.5, z1 + 1.1}, nConc), block({x, 52.5, z1}, {x + .25, 66, z1 + 1.1}, nConc);
    else block({x, -66, z1}, {x + .25, 66, z1 + 1.1}, nConc);
  }
  for (int i = -6; i <= 6; i++) {
    const double y = 10.4 * i;
    if (std::fabs(y) < 5) continue;
    block({21.3, y - .8, -.4}, {23.7, y + .8, z0 - .7}, nConc), block({19, y - .9, z0 - .7}, {26, y + .9, z0}, nConc);
    for (int s : {-1, 1}) tube({21.3, y + s * .8, .3}, {21.3, y + s * .8, 5.2}, {0, double(s), 0}, i % 2 ? kCyan : kPink, 1.6, .05), tube({23.7, y + s * .8, .3}, {23.7, y + s * .8, 5.2}, {0, double(s), 0}, i % 2 ? kCyan : kPink, 1.6, .05);
  }
  for (double s : {-5.2, 5.2}) block({21.3, s - .8, -.4}, {23.7, s + .8, z0 - .7}, nConc), block({19, s - .9, z0 - .7}, {26, s + .9, z0}, nConc);
  // Rails, sleepers are paint; masts with wires.
  for (double x : {20.0, 21.43, 23.9, 25.33}) block({x - .035, -66, z1}, {x + .035, 66, z1 + .15}, nRust);
  for (int i = -3; i <= 3; i++) {
    const double y = 20. * i + 4;
    if (y > 11 && y < 53) continue;
    for (double x : {18.9, 26.1}) rod({x, y, z1}, {x, y, z1 + 6.4}, .09, nSteel, 6);
    block({18.9, y - .07, z1 + 5.9}, {26.1, y + .07, z1 + 6.05}, nSteel);
  }
  for (double x : {20.7, 24.6}) rod({x, -66, z1 + 5.2}, {x, 66, z1 + 5.2}, .012, nCase, 4, false);
  // Station: platform, roof, signs, stairs down to the street.
  const double p1 = 31;
  block({26.5, 11.5, z0}, {p1, 52.5, 8.25}, nConc, nPave, nConcD);
  for (double y : {14., 23., 32., 41., 50.}) block({29.0, y - .5, -.4}, {30.2, y + .5, z0}, nConc), block({28.9, y - .15, 8.25}, {29.2, y + .15, 11.6}, nSteel);
  block({26.2, 12.5, 11.6}, {p1 + .3, 51.5, 11.85}, nCorr, nRoof, nCorr);
  for (double y : {16., 24., 32., 40., 48.}) flat(gStrip, {28.0, y, 11.585}, .25, 5.2, false, kCool * 1.5, 4.5), flat(gStrip, {30.2, y, 11.585}, .25, 5.2, false, kCool * 1.5, 4.5);
  rail({p1 - .05, 11.6, 8.25}, {p1 - .05, 52.4, 8.25}, 1.1, nSteel);
  for (double y : {20., 32., 44.}) {
    block({27.4, y - .1, 10.5}, {30.8, y + .1, 11.15}, nCase);
    for (int s : {-1, 1}) glow(gDistrict, {29.1, y + s * .112, 10.825}, {0, double(s), 0}, 2.4, .6, kOne * 1.1, 1.8);
  }
  for (double y : {18., 28., 37.}) block({29.7, y - 1, 8.25}, {30.3, y + 1, 8.7}, nTeal);
  vending({30.9, 46.5, 8.25}, kW, 0), vending({30.9, 47.7, 8.25}, kW, 1);
  {
    const int n = 20;
    for (int i = 0; i < n; i++) block({p1 - 2.2, 11.5 - .30 * (i + 1), 8.25 - .41 * (i + 1) - .25}, {p1 - .2, 11.5 - .30 * i, 8.25 - .41 * (i + 1)}, nConc, nPave, nConcD);
  }
  // A train waits at the platform, its doors open.
  for (int c = 0; c < 2; c++) {
    const double y0 = 13.5 + 18.9 * c, y1 = y0 + 18.3, a = 23.2, e = 26.05, f = 8.2, h = 11.0;
    block({a, y0, 7.55}, {e, y1, f}, nSteel, nPave, nCase), block({a, y0, h}, {e, y1, h + .18}, nClean);
    for (double y = y0; y < y1 - 1; y += 4.58) {
      const double d0 = y + 1.55, d1 = y + 3.05;  // a door
      for (double x : {a, e - .1}) {
        block({x, y, f}, {x + .1, d0, f + .85}, nCleanT), block({x, d1, f}, {x + .1, y + 4.56, f + .85}, nCleanT), block({x, y, f + 1.85}, {x + .1, d0, h}, nClean), block({x, d1, f + 1.85}, {x + .1, y + 4.56, h}, nClean);
        block({x, y, f + .85}, {x + .1, y + .22, f + 1.85}, nClean), block({x, d0 - .22, f + .85}, {x + .1, d0, f + 1.85}, nClean), block({x, d1, f + .85}, {x + .1, d1 + .22, f + 1.85}, nClean), block({x, d0, f + 2.2}, {x + .1, d1, h}, nClean);
        if (x < 24) block({x, d0, f}, {x + .05, d1, f + 2.2}, nSteel);
      }
      flat(gStrip, {(a + e) / 2, y + 2.3, h - .012}, .35, 3.4, false, kCool * 1.4, 3.2);
      tube({e + .0, y, f + .95}, {e + .0, d0 - .05, f + .95}, {1, 0, 0}, kCyan, .8, .03), tube({e + .0, d1 + .05, f + .95}, {e + .0, y + 4.5, f + .95}, {1, 0, 0}, kCyan, .8, .03);
    }
    for (int s : {0, 1}) {  // open at the ends
      const double y = s ? y1 - .1 : y0;
      block({a + .1, y, f}, {a + .45, y + .1, h}, nCleanT), block({e - .45, y, f}, {e - .1, y + .1, h}, nCleanT), block({a + .45, y, h - .35}, {e - .45, y + .1, h}, nCleanT);
    }
  }
  // Life below the tracks.
  for (double y : {13., 23.4, 33.8, -18., -28.4, -49.}) {
    block({21.5, y, 0}, {23.5, y + 5.6, 3.2}, nBand, nRoof, nRoof);
    for (int s : {-1, 1}) glow(gShopRamen + (int(std::fabs(y)) % 4), {22.5 + s * 1.012, y + 2.8, 1.6}, {double(s), 0, 0}, 5.2, 2.6, kOne * .65, 1.2), lantern({22.5 + s * 1.35, y + .5, 2.5}, true, .34), lantern({22.5 + s * 1.35, y + 5.1, 2.5}, true, .34);
  }
  gate(22.5, -58.2, 7.2, 90, 5.4, 3.6, kGreen);
  // Houses between the main street and the line.
  const Plan a{kW | kS | kE, kW | kS, nTile, nConcD}, c{kW | kN | kE, kW | kN, nConc, nBand}, d{kW | kS | kE, kW | kS, nPlain, nConcD}, e{kW | kE, kW, nTileB, nConcD};
  house(7, 17.5, 6.5, 20, 4, a), dress(7, 17.5, 6.5, 20, kW, 4, 3, 5, gRepair), dress(7, 17.5, 6.5, 20, kS, 4, 2, 2, gNoodles), trim(7, 17.5, 6.5, 20, 17.3, kW | kS, kAmber);
  house(7, 17.5, 20.6, 34, 5, c), dress(7, 17.5, 20.6, 34, kW, 5, 3, 0, gNeon), house(7, 17.5, 37.5, 50, 3, d), dress(7, 17.5, 37.5, 50, kW, 3, 3, 6, gNoodles), house(7, 17.5, 50.6, 66, 6, e), dress(7, 17.5, 50.6, 66, kW, 6, 2, 9, gRepair);
  const Plan f{kW | kN | kE, kW | kN, nTileR, nConcD}, g{kW | kS | kE, kW | kS, nConc, nConcD}, h{kW | kN | kE, kW | kN, nBand, nConcD};
  house(7, 17.5, -20, -6.5, 5, f), dress(7, 17.5, -20, -6.5, kW, 5, 3, 1, gNeon), board({12.2, -6.5, 15}, kN, gScreen1, 8, 4, 2.6), house(7, 17.5, -34, -20.6, 3, g), dress(7, 17.5, -34, -20.6, kW, 3, 3, 8, gDistrict), trim(7, 17.5, -34, -20.6, 14, kW | kS, kPink);
  house(7, 17.5, -50, -37.5, 4, h), dress(7, 17.5, -50, -37.5, kW, 4, 3, 3, gNoodles), house(7, 17.5, -66, -50.6, 5, e), dress(7, 17.5, -66, -50.6, kW, 5, 2, 7, gNeon);
  for (double y : {35.7, -35.7}) {
    for (double x : {10., 15.}) lantern({x, y, 4.4}, x < 12);
    blade({11, y > 0 ? 34. : -37.5, 3.5}, y > 0 ? kN : kS, 2, .7, 2.8, 2.3), blade({14, y > 0 ? 37.5 : -34., 3.5}, y > 0 ? kS : kN, 6, .7, 2.8, 2.3);
  }
}
void Neon::carPark() {
  const double x0 = 36, x1 = 61, y0 = 12, y1 = 44, fh = 3.3;
  for (int k = 1; k <= 4; k++) {
    std::vector<std::array<double, 4>> h{{x0 + 1.2, x0 + 5.2, 20, 36}};  // where the ramps pass
    slab(x0, x1, y0, y1, fh * k - .3, fh * k, h, nRoof, nConc, nConcD);
    for (double y : {y0, y1 - .18}) {
      if (k == 2) block({x0, y, fh * k}, {x0 + 9, y + .18, fh * k + .95}, nConc), block({x0 + 15, y, fh * k}, {x1, y + .18, fh * k + .95}, nConc);
      else block({x0, y, fh * k}, {x1, y + .18, fh * k + .95}, nConc);
    }
    for (double x : {x0, x1 - .18}) block({x, y0 + .18, fh * k}, {x + .18, y1 - .18, fh * k + .95}, nConc);
    trim(x0, x1, y0, y1, fh * k - .15, kW | kS, k % 2 ? kCyan : kViolet, 1.3);
  }
  for (double x : {x0 + .1, x0 + 8.3, x0 + 16.6, x1 - .6})
    for (double y : {y0 + .1, y0 + 10.5, y0 + 21, y1 - .6}) block({x, y, -.3}, {x + .5, y + .5, fh * 4 - .3}, nConc);
  for (int k = 0; k < 4; k++) {  // ramps, one way up and the next back
    const double a = k & 1 ? 36 : 20, e = k & 1 ? 20 : 36, z0 = fh * k, z1 = fh * (k + 1);
    prism({{x0 + 1.3, a, z0 - .28}, {x0 + 5.1, a, z0 - .28}, {x0 + 5.1, a, z0 + .01}, {x0 + 1.3, a, z0 + .01}}, {{x0 + 1.3, e, z1 - .28}, {x0 + 5.1, e, z1 - .28}, {x0 + 5.1, e, z1}, {x0 + 1.3, e, z1}}, nConc, nRoof);
  }
  for (int k = 0; k < 4; k++)
    for (double x : {47., 55.})
      for (double y : {16., 24., 32., 40.}) flat(gStrip, {x, y, fh * (k + 1) - .315}, 2.6, .14, false, (k == 1 ? kGreen : k == 2 ? kPink : kCool) * 1.5, 7);
  board({x0, 28, 12.0}, kW, gScreen0, 9, 4.5, 2.6), board({48, y0, 11.2}, kS, gNeon, 10, 2.5, 2.4);
  block({52, 30, fh * 4}, {58, 38, fh * 4 + 3}, nTileB, nRoof, nRoof);
  gate(44.5, 17, fh * 4, 90, 5, 3.2, kViolet);
  for (double x : {42., 50., 58.}) blade({x, y0, 3.6}, kS, int(x) % 10, 1.3, 5.2, 2.5);
  for (double y : {18., 38.}) blade({x0, y, 3.6}, kW, int(y) % 10, 1.3, 5.2, 2.5);
  for (double y : {16., 30., 42.}) blade({x1, y, 3.6}, kE, int(y / 2) % 10, 1.3, 5.2, 2.5);
  const Plan a{kS | kW, 0, nConcD, nConc}, c{kS, 0, nPlain, nConcD};
  house(34, 47, 48, 66, 6, a), house(47.6, 62, 48, 66, 8, c);
  trim(34, 47, 48, 66, 23.7, kS | kW, kCyan), board({40.5, 48, 17.5}, kS, gScreen1, 8, 4, 2.6);
}
void Neon::factory_() {
  const double x0 = 35, x1 = 61, y0 = -36, y1 = -9, h = 9.5;
  // Hall with a saw-tooth roof; gates on three sides.
  block({x0, y0, -.4}, {x1, y1, .06}, nConcD, nPave, nConcD);
  wall(false, x0, y0, y1, 0, h, .3, nCorr, nConc, {{-25.5, -19, 0, 5.4}, {-34, -28, 5.2, 7.6}, {-17, -11, 5.2, 7.6}}, nSteel), wall(false, x1, y0, y1, 0, h, .3, nConc, nCorr, {{-34, -28, 5.2, 7.6}, {-25.5, -19.5, 4.5, 7.7}, {-17, -11, 5.2, 7.6}}, nSteel);
  wall(true, y0, x0, x1, 0, h, .3, nCorr, nConc, {{45, 51, 0, 5.4}, {37, 43, 5.2, 7.6}, {53, 59, 5.2, 7.6}}, nSteel), wall(true, y1, x0, x1, 0, h, .3, nConc, nCorr, {{45, 51, 0, 5.4}, {37, 43, 1.2, 7.6}, {53, 59, 5.2, 7.6}}, nSteel);
  for (int i = 0; i < 3; i++) {  // teeth, glazed to the north
    const double y = y0 + 9. * i;
    prism({{x0 - .2, y, h}, {x0 - .2, y + 9, h + 2.8}, {x0 - .2, y + 9, h + 3.0}, {x0 - .2, y - .05, h + .2}}, {{x1 + .2, y, h}, {x1 + .2, y + 9, h + 2.8}, {x1 + .2, y + 9, h + 3.0}, {x1 + .2, y - .05, h + .2}}, nCorr, nCorr);
    for (int k = 0; k <= 6; k++) block({x0 + (x1 - x0) * k / 6 - .07, y + 8.86, h}, {x0 + (x1 - x0) * k / 6 + .07, y + 9, h + 2.8}, nSteel);
    for (double x : {39., 48., 57.}) tube({x - 2.6, y + 2, h - .5}, {x + 2.6, y + 2, h - .5}, {0, 0, -1}, i == 1 ? kAmber : kCool, 8, .09);
    block({x0, y - .12 + (i ? 0 : .3), h - .35}, {x1, y + .12 + (i ? 0 : .3), h}, nSteel);
  }
  for (double y : {-27., -18.}) {
    for (double x : {40.5, 55.5}) block({x - .18, y - .18, 0}, {x + .18, y + .18, h - .3}, nYel);
  }
  for (double x : {36.2, 59.8}) block({x - .15, y0 + .2, 6.6}, {x + .15, y1 - .2, 7.0}, nYel);
  block({36.2, -14.3, 7.0}, {59.8, -13.7, 7.7}, nYel), block({50, -14.6, 7.7}, {52, -13.4, 8.3}, nYel), rod({51, -14, 4.2}, {51, -14, 7.0}, .02, nCase, 4, false), block({50.8, -14.2, 3.7}, {51.2, -13.8, 4.2}, nYel);
  for (int i = 0; i < 4; i++) {  // machines with their lights
    const double x = 37.5 + 5.6 * i;
    if (x > 44.5 && x < 51.5) continue;
    block({x, -33.5, .06}, {x + 3.2, -31, 2.4}, i & 1 ? nTeal : nBlue), block({x + .4, -33.2, 2.4}, {x + 1.6, -31.3, 3.3}, nSteel), tube({x + .1, -31, 1.9}, {x + 3.1, -31, 1.9}, {0, 1, 0}, kGreen, 1.3, .04);
  }
  for (double x : {37., 54.5}) block({x, -12.6, .06}, {x + 4.4, -10.4, 1.3}, nYel);
  board({x0, -22.2, 7.4}, kW, gRepair, 9, 2.25, 2.4), board({56, y1, 4.2}, kN, gNeon, 6, 1.5, 2.2), trim(x0 - .05, x1 + .05, y0 - .05, y1 + .05, h - .1, kW | kS | kN, kAmber, 1.4);
  // Chimneys with warning lights, tanks, a rack of pipes.
  for (double y : {-44., -53.}) {
    const size_t f = b.w.faces.size();
    b.cone({57, y, -.3}, 1.9, 1.15, 33.3, 14, nConc.c, nConc.c), skin(f, [&](V3) { return nConc; });
    for (double z : {11., 22., 32.4}) {
      const double r = 1.9 - .75 * z / 33 + .09;
      rod({57, y, z - .18}, {57, y, z + .18}, r, z > 30 ? nRed : nSteel, 14);
      for (int s : {kW, kE, kS, kN}) glow(gStrip, V3{57, y, z + .32} + out(s) * (r - .05), out(s), .34, .28, kRedL * 2, 2.5);
      for (int s : {kW, kE, kS, kN}) {
        const V3 c = V3{57, y, z + .32} + out(s) * (r - .22);
        block(c - V3{.16, .16, .16}, c + V3{.16, .16, .16}, nCase);
      }
    }
  }
  for (int i = 0; i < 3; i++) {
    const double x = 37.5 + 7. * i, y = -61;
    rod({x, y, 0}, {x, y, 7.6}, 2.7, nWhite, 16), rod({x, y, 7.6}, {x, y, 7.8}, 2.8, nSteel, 16), rod({x, y, 3.6}, {x, y, 3.8}, 2.78, nTeal, 16);
    for (int k = 0; k < 2; k++) rod({x + 2.2, y + 1.7 + .4 * k, 1. + k}, {x + 4.9, y + 1.7 + .4 * k, 1. + k}, .13, nYel, 8);
  }
  for (double y : {-60., -50., -40., -30., -20., -10.}) {
    for (double x : {29.2, 32.4}) block({x - .1, y - .1, 0}, {x + .1, y + .1, 6.3}, nSteel);
    block({28.9, y - .12, 4.9}, {32.7, y + .12, 5.1}, nSteel), block({28.9, y - .12, 6.2}, {32.7, y + .12, 6.4}, nSteel);
    tube({29.3, y, 4.89}, {32.3, y, 4.89}, {0, 0, -1}, int(y) % 20 ? kAmber : kCyan, 7, .07);
  }
  const Skin pk[4] = {nYel, nWhite, nTeal, nRed};
  for (int i = 0; i < 4; i++) rod({29.6 + .8 * i, -62, 5.32 + .03 * i}, {29.6 + .8 * i, -9, 5.32 + .03 * i}, .18 + .02 * (i & 1), pk[i], 8);
  for (int i = 0; i < 3; i++) rod({29.9 + 1.0 * i, -62, 6.62}, {29.9 + 1.0 * i, -9, 6.62}, .2, pk[3 - i], 8);
  // Signs of the works, and the way through them in light.
  blade({x0, -15, 2.2}, kW, gParts, 1.5, 6, 2.6), blade({x0, -30, 2.2}, kW, gDrone, 1.5, 6, 2.6, 27), blade({41, y1, 2.2}, kN, gRamen, 1.4, 5.6, 2.6), blade({x1, -14, 2}, kE, gGames, 1.5, 6, 2.6), blade({x1, -32, 2}, kE, gHotel, 1.5, 6, 2.6);
  board({48, y0, 7.3}, kS, gNeon, 8, 2, 2.6), board({48, y1, 7.3}, kN, gScreen1, 5.4, 2.7, 2.6), board({x1, -22.5, 3.0}, kE, gDistrict, 6, 1.5, 2.4);
  for (double y : {-25.9, -18.6}) tube({x0 - .17, y, .1}, {x0 - .17, y, 5.6}, {-1, 0, 0}, kCyan, 2.4, .07);
  for (double x : {44.6, 51.4}) tube({x, y1 + .17, .1}, {x, y1 + .17, 5.6}, {0, 1, 0}, kPink, 2.4, .07), tube({x, y0 - .17, .1}, {x, y0 - .17, 5.6}, {0, -1, 0}, kPink, 2.4, .07);
  for (double y : {-34., -25., -16.}) tube({x0 + .18, y - 3, 3.9}, {x0 + .18, y + 3, 3.9}, {1, 0, 0}, kViolet, 2, .06), tube({x1 - .18, y - 3, 3.9}, {x1 - .18, y + 3, 3.9}, {-1, 0, 0}, kCyan, 2, .06);
  for (double y : {-60., -44., -28., -12., 20., 40., 56.}) lamp(65.4, y, -1.9, 0);
  vending({35, -12, 0}, kW, 0), vending({35, -13.2, 0}, kW, 1), vending({61, -28, 0}, kE, 1);
  // The yard: containers, two of them open to fly through, under a gantry.
  auto box = [&](double x, double y, double z, bool alongX, Skin s, bool open) {
    const double L = 6.06, W = 2.44, H = 2.59, t = .08;
    const V3 lo{x, y, z}, hi = lo + (alongX ? V3{L, W, H} : V3{W, L, H});
    if (!open) return block(lo + V3{0, 0, .02}, hi, s);
    block({lo.x, lo.y, lo.z + .02}, {hi.x, hi.y, lo.z + .14}, s), block({lo.x, lo.y, hi.z - t}, hi, s);
    if (alongX) block({lo.x, lo.y, lo.z + .14}, {hi.x, lo.y + t, hi.z - t}, s), block({lo.x, hi.y - t, lo.z + .14}, {hi.x, hi.y, hi.z - t}, s);
    else block({lo.x, lo.y, lo.z + .14}, {lo.x + t, hi.y, hi.z - t}, s), block({hi.x - t, lo.y, lo.z + .14}, {hi.x, hi.y, hi.z - t}, s);
    flat(gStrip, {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2, hi.z - t - .012}, alongX ? 4 : .12, alongX ? .12 : 4, false, kPink * 1.6, 7);
  };
  const Skin cs[5] = {nRed, nBlue, nTeal, nYel, nWhite};
  const double at[11][4] = {{36, -43, 0, 1}, {36, -43, 1, 1}, {42.2, -43, 0, 1}, {36, -46, 0, 1}, {42.2, -46.1, 0, 1}, {42.2, -46.1, 1, 1}, {42.2, -46.1, 2, 1}, {36, -50.4, 0, 1}, {36, -50.4, 1, 1}, {42.3, -54.6, 0, 1}, {42.3, -54.6, 1, 1}};
  for (int i = 0; i < 11; i++) box(at[i][0], at[i][1], 2.6 * at[i][2], true, cs[(i * 2 + i / 3) % 5], i == 6 || i == 9);
  for (double x : {34.6, 50.4}) {
    for (double y : {-57., -40.6}) block({x - .25, y - .25, 0}, {x + .25, y + .25, 10.5}, nYel);
    block({x - .3, -57.3, 10.5}, {x + .3, -40.3, 11.1}, nYel);
  }
  block({34.3, -49.6, 11.1}, {50.7, -48.8, 12.1}, nYel), block({41, -50, 10.2}, {43, -48.4, 11.1}, nCase), rod({42, -49.2, 6}, {42, -49.2, 10.2}, .025, nCase, 4, false);
  tube({34.6, -49.6, 11.5}, {50.4, -49.6, 11.5}, {0, -1, 0}, kAmber, 2.4, .05), tube({34.6, -48.8, 11.5}, {50.4, -48.8, 11.5}, {0, 1, 0}, kAmber, 2.4, .05);
  gate(53, -41, .0, 90, 3.6, 3.2, kGreen), gate(33.8, -53.4, .0, 0, 3.4, 3.0, kPink);
}
void Neon::rim() {
  // Tall houses around the district, and one at each end of the two streets.
  const Plan w{kE, 0, nConcD, nConc}, e{kW, 0, nConcD, nConc}, s{kN, 0, nConcD, nConc}, n{kS, 0, nConcD, nConc}, we{kE, 0, nTileB, nConcD};
  house(-76, -64, 7, 30, 8, w), house(-76, -64, 30.6, 50, 6, we), house(-76, -64, 50.6, 72, 9, w), house(-76, -64, -28, -7, 7, w), house(-76, -64, -48, -28.6, 9, we), house(-76, -64, -70, -48.6, 6, w);
  house(-80, -69, -6.4, 6.4, 7, w), board({-69, 0, 14}, kE, gScreen1, 10, 5, 2.8), board({-69, 0, 8}, kE, gNeon, 9, 2.25, 2.4);
  house(66, 78, 8, 30, 7, e), house(66, 78, 30.6, 52, 9, e), house(66, 78, 52.6, 72, 6, e), house(66, 78, -30, -8, 8, e), house(66, 78, -50, -30.6, 6, e), house(66, 78, -70, -50.6, 7, e);
  house(69, 80, -7.4, 7.4, 6, e), board({69, 0, 14}, kW, gScreen0, 10, 5, 2.8), board({69, 0, 8}, kW, gDistrict, 9, 2.25, 2.4);
  house(-11, 11, 70, 82, 8, n), board({0, 70, 15}, kS, gScreen0, 13, 6.5, 2.8), board({0, 70, 9}, kS, gNeon, 10, 2.5, 2.4), blade({-9.5, 70, 6}, kS, gHotel, 2, 8, 2.4), blade({9.5, 70, 6}, kS, gDrone, 2, 8, 2.4);
  house(-11, 11, -82, -70, 7, s), board({0, -70, 15}, kN, gScreen1, 13, 6.5, 2.8), board({0, -70, 9}, kN, gDistrict, 10, 2.5, 2.4), blade({-9.5, -70, 6}, kN, gParts, 2, 8, 2.4), blade({9.5, -70, 6}, kN, gRamen, 2, 8, 2.4);
  house(-34, -12, 70, 82, 9, n), house(-62, -34.6, 70, 82, 7, n), house(12, 34, 70, 82, 6, n), house(34.6, 62, 70, 82, 9, n), house(-34, -12, -82, -70, 8, s), house(-62, -34.6, -82, -70, 9, s), house(12, 34, -82, -70, 9, s), house(34.6, 62, -82, -70, 6, s);
}
}  // namespace
void neon(Build& b) {
  Neon n(b);
  n.streets(), n.west(), n.arcade_(), n.yokocho(), n.railway(), n.carPark(), n.factory_(), n.rim();
}
}  // namespace fpv
