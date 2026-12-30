// Construction site: a housing row built from left to right. Phase 1 is finished, phase 2 stands as a concrete frame with its
// scaffold, for phase 3 the pit is open. A crane between the last two serves both. South of the site road lie the steel hall
// of the supermarket, the store yard and the offices at the gate. Real sizes in metres.
#include "photo_build.h"
namespace fpv {
using namespace photo;
namespace {
const Skin cRaw{rConcrete, {150, 147, 139}}, cDeck{rFloor, {128, 125, 118}}, cClay{rBrick, {176, 104, 74}}, cBlock{rOffice, {150, 150, 145}},
    cWhite{rPlaster, {214, 210, 200}}, cSand{rPlaster, {188, 160, 122}}, cGrey{rPlaster, {128, 132, 134}}, cGlass{rTiles, {44, 54, 62}},
    cFrame{rSheet, {62, 66, 70}}, cZinc{rSheet, {152, 156, 158}}, cYellow{rSheet, {208, 150, 36}}, cRed{rSheet, {150, 48, 38}},
    cBlue{rSheet, {52, 86, 128}}, cPly{rWood, {150, 116, 76}}, cPlank{rWood, {168, 142, 104}}, cClad{rRoof, {150, 158, 164}},
    cCladBlue{rRoof, {62, 92, 122}}, cSteel{rSheet, {118, 58, 46}}, cBar{rRust, {104, 66, 46}}, cSoil{rRubble, {112, 92, 70}},
    cRubber{rSheet, {34, 34, 35}}, cGravel{rFloor, {120, 118, 112}};
struct Site : Works {
  using Works::Works;
  // Steel section between two points, higher than wide.
  void beam(V3 a, V3 e, double w, double h, Skin s) {
    const V3 d = e - a;
    const double L = len(d), yaw = std::atan2(d.y, d.x), up = std::atan2(d.z, std::hypot(d.x, d.y));
    turned((a + e) * .5, {L, w, h}, s, Quat::axis({0, 0, 1}, yaw) * Quat::axis({0, 1, 0}, -up));
  }
  void frame();
  void finished();
  void pit();
  void crane(double x, double y);
  void hall();
  void offices();
  void yard();
  void digger(double x, double y, double yaw);
  void mixer(double x, double y, double yaw);
  void street();
};
constexpr double kF = 3.2, kG0 = .15;
double lev(int k) { return kG0 + kF * k; }
void Site::frame() {
  const double x0 = -24, x1 = 12, y0 = 8, y1 = 24, ys[4] = {8.3, 13.5, 18.5, 23.7};
  block({x0 - .4, y0 - .4, -.6}, {x1 + .4, y1 + .4, kG0}, cRaw, cDeck, cRaw);
  const std::array<double, 4> well{-12, -6, 13.7, 18.3}, shaft{9.1, 11.8, 13.7, 18.3}, stair{6.2, 8.8, 13.7, 18.3};
  for (int k = 1; k <= 6; k++) {
    std::vector<std::array<double, 4>> h{well, shaft, stair};
    if (k == 6) h.push_back({6.0, x1 + 1, y0 - 1, 13.4});  // one bay still missing
    slab(x0, x1, y0, y1, lev(k) - .25, lev(k), h, cDeck, cRaw, cRaw);
  }
  for (int k = 0; k < 7; k++)
    for (int i = 0; i <= 6; i++)
      for (int j = 0; j < 4; j++) {
        const double x = clampv(x0 + 6. * i, x0 + .3, x1 - .3), y = ys[j];
        if (i >= 5 && (j == 1 || j == 2)) continue;  // the core stands there
        if (k == 6 && (i > 3 && !(i == 4 && j > 1))) {  // only the bars stand up here
          for (int q = 0; q < 4; q++)
            rod({x + (q & 1 ? .11 : -.11), y + (q & 2 ? .11 : -.11), lev(6)}, {x + (q & 1 ? .11 : -.11), y + (q & 2 ? .11 : -.11), lev(6) + 1.1}, .014, cBar);
          continue;
        }
        block({x - .2, y - .2, lev(k)}, {x + .2, y + .2, lev(k + 1) - .25}, cRaw);
      }
  // The core: stairs beside a lift shaft that is open below and on top.
  const double T = lev(7) + 1.6;
  std::vector<Cut> west, mid;
  for (int k = 0; k <= 7; k++) west.push_back({14.0, 15.4, lev(k), lev(k) + 2.15});
  for (int k = 1; k <= 7; k++) mid.push_back({16.6, 17.7, lev(k), lev(k) + 2.15});
  wall(false, 6, 13.5, 18.5, kG0, T, .25, cRaw, cRaw, west);
  wall(false, 8.95, 13.6, 18.4, kG0, T, .2, cRaw, cRaw, mid);
  wall(false, 11.9, 13.5, 18.5, kG0, T, .25, cRaw, cRaw, {{14.2, 17.8, kG0, 3.1}, {14.4, 17.4, lev(4) + .3, lev(4) + 2.8}});
  for (double y : {13.55, 18.45}) wall(true, y, 5.9, 12.02, kG0, T, .25, cRaw, cRaw, {});
  for (int k = 0; k < 6; k++) {
    const double m = (lev(k) + lev(k + 1)) / 2;
    block({6.15, 17.0, m - .2}, {8.85, 18.3, m}, cRaw, cDeck, cRaw);
    flight(6.2, 7.45, 14.9, 17.0, lev(k), m, true), flight(7.55, 8.8, 14.9, 17.0, m, lev(k + 1), false);
    block({6.15, 13.7, lev(k + 1) - .2}, {8.85, 14.9, lev(k + 1)}, cRaw, cDeck, cRaw);
  }
  // Clay block walls grow from below: three storeys at the back, two at the end, one along the front.
  for (int k = 0; k < 3; k++) {
    std::vector<Cut> c;
    for (int i = 0; i < 6; i++) {
      const double x = x0 + 6. * i;
      if (k == 0 && i == 4)
        c.push_back({x + 1.0, x + 5.0, lev(0), lev(0) + 2.7});
      else if ((i + k) % 3 == 0)
        c.push_back({x + .9, x + 5.1, lev(k) + .02, lev(k) + 2.4});
      else
        c.push_back({x + .9, x + 2.5, lev(k) + .9, lev(k) + 2.4}), c.push_back({x + 3.5, x + 5.1, lev(k) + .9, lev(k) + 2.4});
    }
    if (k == 2) c.push_back({-6, x1 + 1, lev(2), 90}), c.push_back({-9, -6, lev(2) + 1.2, 90});
    wall(true, y1 - .12, x0, x1, lev(k), lev(k + 1) - .25, .24, cClay, cClay, c, cClay);
  }
  for (int k = 0; k < 2; k++)
    wall(false, x0 + .12, y0, y1, lev(k), lev(k + 1) - .25, .24, cClay, cClay,
         {{9.2, 12.4, lev(k) + .9, lev(k) + 2.4}, {14.2, 17.8, lev(k) + (k ? .02 : .0), lev(k) + 2.5}, {19.6, 22.6, lev(k) + .9, lev(k) + 2.4}}, cClay);
  wall(true, y0 + .12, x0, -6, lev(0), lev(1) - .25, .24, cClay, cClay,
       {{-23, -19, lev(0), lev(0) + 2.7}, {-17, -13, lev(0) + .9, lev(0) + 2.4}, {-11, -7, lev(0), lev(0) + 2.7}}, cClay);
  // Inner walls of grey blocks on the two lowest floors.
  for (int k = 0; k < 2; k++) {
    const double a = lev(k), e = lev(k + 1) - .25;
    wall(false, -12.1, y0 + .3, 13.4, a, e, .12, cBlock, cBlock, {{9.6, 12.2, a, a + 2.4}});
    wall(false, -18, 13.5, y1 - .3, a, k ? a + 1.6 : e, .12, cBlock, cBlock, {{14.6, 17.2, a, a + 2.4}});
    wall(true, 18.6, -18, -12.2, a, e, .12, cBlock, cBlock, {{-16.6, -14.2, a, a + 2.4}});
    wall(false, 0, y0 + .3, 13.3, a, k ? a + 1.2 : e, .12, cBlock, cBlock, {{9.0, 11.8, a, a + 2.4}});
    wall(true, 18.6, -6, 5.9, a, e, .12, cBlock, cBlock, {{-4.4, -2.0, a, a + 2.4}, {1.6, 4.2, a, a + 2.4}});
  }
  // Timber rails wherever a floor ends.
  for (int k = 1; k <= 6; k++) {
    const double z = lev(k), e = k == 6 ? 6 : x1;
    if (k > 0) rail({-5.9, y0 + .1, z}, {e - .1, y0 + .1, z}, 1.05, cPlank);
    if (k > 2) rail({x0 + .1, y1 - .1, z}, {-13, y1 - .1, z}, 1.05, cPlank), rail({-5, y1 - .1, z}, {x1 - .1, y1 - .1, z}, 1.05, cPlank);
    if (k > 1) rail({x0 + .1, y0 + .1, z}, {x0 + .1, 13.4, z}, 1.05, cPlank), rail({x0 + .1, 18.6, z}, {x0 + .1, y1 - .1, z}, 1.05, cPlank);
    if (k > 2 && k < 6) rail({-12.1, 13.8, z}, {-12.1, 18.2, z}, 1.05, cPlank), rail({-5.9, 13.8, z}, {-5.9, 18.2, z}, 1.05, cPlank);
  }
  // The next floor is being made: plywood on timber beams on steel props, mats of bars on top.
  const double Z = lev(7);
  block({x0 - .3, y0 - .3, Z - .27}, {-12.4, y1 + .3, Z - .25}, cPly), block({-12.4, 18.6, Z - .27}, {-.2, y1 + .3, Z - .25}, cPly);
  for (int i = 0; i < 8; i++) {
    const double y = y0 + .6 + 2.1 * i;
    block({x0 - .3, y - .05, Z - .47}, {-12.4, y + .05, Z - .27}, cYellow);
    for (int j = 0; j < 4; j++) rod({x0 + 1.2 + 3.2 * j, y, lev(6)}, {x0 + 1.2 + 3.2 * j, y, Z - .47}, .035, cZinc);
  }
  for (int i = 0; i < 14; i++) rod({x0 + .3 + .85 * i, y0, Z - .19}, {x0 + .3 + .85 * i, y1, Z - .19}, .012, cBar);
  for (int i = 0; i < 18; i++) rod({x0, y0 + .4 + .9 * i, Z - .17}, {-12.6, y0 + .4 + .9 * i, Z - .17}, .012, cBar);
  rail({x0 - .2, y0 - .2, Z - .25}, {-12.5, y0 - .2, Z - .25}, 1.05, cPlank), rail({x0 - .2, y0 - .2, Z - .25}, {x0 - .2, y1 + .2, Z - .25}, 1.05, cPlank);
  for (int k = 4; k < 6; k++)  // still propped
    for (int i = 0; i < 5; i++)
      for (int j : {0, 2}) rod({-22.6 + 2.2 * i, 9.8 + 5.7 * j, lev(k)}, {-22.6 + 2.2 * i, 9.8 + 5.7 * j, lev(k + 1) - .25}, .032, cZinc);
  // Blocks, mortar and boards waiting on the floors.
  auto pallet = [&](double x, double y, double z, Skin s, double h) {
    block({x - .6, y - .4, z}, {x + .6, y + .4, z + .14}, cPlank), block({x - .55, y - .38, z + .14}, {x + .55, y + .38, z + .14 + h}, s);
  };
  pallet(-3, 21.6, lev(1), cBlock, .9), pallet(-1.4, 21.4, lev(1), cBlock, .5), pallet(3.6, 10.4, lev(1), cClay, .9);
  pallet(-20.4, 21.4, lev(2), cClay, 1), pallet(-15.4, 21.6, lev(2), cClay, .6), pallet(2.4, 21.4, lev(2), cClay, .9),
      pallet(-3.6, 10.8, lev(3), cPly, .5), pallet(-21, 10.6, lev(3), cPly, .8), pallet(4.4, 21.8, lev(4), cPly, .4),
      pallet(-3.8, 21.4, lev(5), cPly, .7);
}
void Site::finished() {
  const double x0 = -54, x1 = -32, y0 = 8, y1 = 22, F = 3.0, g = .12;
  const int N = 5;
  auto z = [&](int k) { return k ? g + 3.3 + F * (k - 1) : g; };
  const double T = z(N);
  block({x0 - .3, y0 - .3, -.6}, {x1 + .3, y1 + .3, g}, cRaw, cDeck, cRaw);
  // Passage through the house, wide enough for a car.
  const double p0 = -45.4, p1 = -41;
  for (int s : {-1, 1}) {
    const double c = s < 0 ? y0 : y1;
    std::vector<Pane> low, up;
    low.push_back({p0, p1, g, g + 2.9, true});
    for (double x : {-52.6, -49.0, -39.4, -35.8}) low.push_back({x, x + 2.2, g + .9, g + 2.5});
    for (int k = 1; k < N; k++)
      for (int i = 0; i < 6; i++) {
        const double x = x0 + 1.1 + 3.6 * i;
        if (s < 0 && (i == 1 || i == 4))
          up.push_back({x - .2, x + 2.2, z(k) + .05, z(k) + 2.3});  // door to the balcony
        else
          up.push_back({x + .2, x + 1.8, z(k) + .85, z(k) + 2.3});
      }
    front(true, c, x0 - .15, x1 + .15, -.4, z(1) - .1, .3, s, cSand, cGrey, low, cGlass, cFrame);
    front(true, c, x0 - .15, x1 + .15, z(1) - .1, T + .5, .3, s, cWhite, cGrey, up, cGlass, cFrame);
  }
  for (int s : {-1, 1}) {
    std::vector<Pane> v;
    for (int k = 1; k < N; k++) v.push_back({10.6, 12.0, z(k) + .85, z(k) + 2.3}), v.push_back({17.6, 19.0, z(k) + .85, z(k) + 2.3});
    front(false, s < 0 ? x0 : x1, y0 + .15, y1 - .15, -.4, z(1) - .1, .3, s, cSand, cGrey, {}, cGlass, cFrame);
    front(false, s < 0 ? x0 : x1, y0 + .15, y1 - .15, z(1) - .1, T + .5, .3, s, cWhite, cGrey, v, cGlass, cFrame);
  }
  for (double x : {p0, p1}) wall(false, x, y0, y1, g, z(1) - .3, .2, cSand, cSand, {});
  block({x0, y0, z(1) - .3}, {x1, y1, z(1) - .1}, cWhite), block({x0, y0, T - .2}, {x1, y1, T}, cGravel);
  for (int s : {-1, 1}) block({x0 - .2, s < 0 ? y0 - .2 : y1 - .25, T + .5}, {x1 + .2, s < 0 ? y0 + .25 : y1 + .2, T + .58}, cFrame);
  for (int s : {-1, 1}) block({s < 0 ? x0 - .2 : x1 - .25, y0, T + .5}, {s < 0 ? x0 + .25 : x1 + .2, y1, T + .58}, cFrame);
  for (int k = 1; k < N; k++)
    for (int i : {1, 4}) {
      const double x = x0 + 1.1 + 3.6 * i, a = x - .8, e = x + 2.8, y = y0 - 1.65, v = z(k) + .02;
      block({a, y, v - .2}, {e, y0 - .15, v}, cRaw, cDeck, cWhite);
      for (int q = 0; q <= 12; q++) block({a + (e - a) * q / 12 - .012, y + .04, v}, {a + (e - a) * q / 12 + .012, y + .07, v + 1.0}, cFrame);
      block({a, y + .02, v + 1.0}, {e, y + .09, v + 1.05}, cFrame);
      for (double t : {a, e - .04}) block({t, y + .04, v}, {t + .04, y0 - .15, v + 1.05}, cFrame);
    }
  // Roof: lift head, fans, solar panels.
  block({-44, 13, T}, {-40.6, 17, T + 2.6}, cGrey, cGravel, cGrey), block({-44.2, 12.8, T + 2.6}, {-40.4, 17.2, T + 2.75}, cFrame);
  for (double x : {-51., -48.4, -36.4}) block({x, 18.4, T}, {x + 1.2, 19.4, T + .9}, cZinc);
  for (int i = 0; i < 5; i++)
    for (int j = 0; j < 2; j++) turned({-52 + 3.2 * i + (i > 2 ? 6.4 : 0), 10.6 + 2.4 * j, T + .45}, {2.9, 1.7, .05}, cGlass, Quat::axis({1, 0, 0}, .38));
  for (double x : {x0 + .5, x1 - .5}) rod({x, y0 - .22, g}, {x, y0 - .22, T + .4}, .05, cZinc, 6);
}
void Site::pit() {
  const double x0 = 23, x1 = 45, y0 = 9, y1 = 27, B = -3.4, D = -3.1;
  block({x0, y0, B - .4}, {x1, y1, D}, cRaw, cDeck, cRaw);
  // Basement walls; the west side is open for the ramp.
  wall(true, y1 - .15, x0, x1, D, -.3, .3, cRaw, cRaw, {{25, 27.4, D + 1.1, D + 2.4}}), wall(false, x1 - .15, y0, y1, D, -.3, .3, cRaw, cRaw, {{15, 20, D, 9}});
  wall(true, y0 + .15, 31, x1, D, -.3, .3, cRaw, cRaw, {});
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 3; j++) {
      const double x = 26 + 6. * i, y = 12 + 6. * j;
      const bool done = i >= 2;
      if (done)
        block({x - .2, y - .2, D}, {x + .2, y + .2, -.3}, cRaw);
      else if (i == 1 && j != 1)
        block({x - .32, y - .32, D}, {x + .32, y + .32, D + 2.6}, cPly);  // still in its form
      else
        for (int q = 0; q < 4; q++) rod({x + (q & 1 ? .12 : -.12), y + (q & 2 ? .12 : -.12), D}, {x + (q & 1 ? .12 : -.12), y + (q & 2 ? .12 : -.12), D + 1.2}, .014, cBar);
    }
  slab(35.6, x1, y0, y1, -.3, -.05, {{40, 43.6, 14.6, 19.4}}, cDeck, cRaw, cRaw);
  rebar({35.6, 10, -.17}, {35.6, 26, -.17}, {-1, 0, 0}, 16);
  rail({35.8, y0 + .2, -.05}, {35.8, y1 - .2, -.05}, 1.05, cPlank);
  for (int i = 0; i < 5; i++) {  // wall form along the north side
    const double x = 27.9 + 1.5 * i;
    block({x, 26.2, D}, {x + 1.46, 26.32, D + 2.7}, cPly);
    for (double z : {.5, 1.4, 2.2}) block({x, 26.05, D + z}, {x + 1.46, 26.2, D + z + .1}, cYellow);
    rod({x + .7, 26.1, D + 2.2}, {x + .7, 24.5, D}, .03, cZinc);
  }
  for (int i = 0; i < 16; i++) rod({24 + .7 * i, 10.2, D + .06}, {24 + .7 * i, 20, D + .06}, .012, cBar);
  for (int i = 0; i < 12; i++) rod({23.6, 10.6 + .8 * i, D + .08}, {35, 10.6 + .8 * i, D + .08}, .012, cBar);
}
void Site::crane(double x, double y) {
  const double H = 36, a = .85;
  block({x - 2.6, y - 2.6, -.4}, {x + 2.6, y + 2.6, .7}, cRaw);
  for (int i : {-1, 1})
    for (int j : {-1, 1}) block({x + i * a - .08, y + j * a - .08, .7}, {x + i * a + .08, y + j * a + .08, H}, cYellow);
  const int n = 15;
  for (int k = 0; k < n; k++) {
    const double z0 = .7 + (H - .7) * k / n, z1 = .7 + (H - .7) * (k + 1) / n;
    for (int s : {-1, 1}) {
      const double d = (k & 1 ? 1 : -1) * a;
      rod({x - d, y + s * a, z0}, {x + d, y + s * a, z1}, .035, cYellow), rod({x + s * a, y - d, z0}, {x + s * a, y + d, z1}, .035, cYellow);
      rod({x - a, y + s * a, z1}, {x + a, y + s * a, z1}, .03, cYellow), rod({x + s * a, y - a, z1}, {x + s * a, y + a, z1}, .03, cYellow);
    }
  }
  const double yaw = 2.62, Z = H + 1.2;  // the jib points over phase 2
  const V3 u{std::cos(yaw), std::sin(yaw), 0}, v{-u.y, u.x, 0}, o{x, y, Z}, up{0, 0, 1};
  const Quat q = Quat::axis({0, 0, 1}, yaw);
  turned({x, y, H + .5}, {2.4, 2.4, 1.0}, cFrame, q), turned(o + u * 1.6 + v * 1.7 + up * .3, {1.9, 1.3, 2.1}, cWhite, q),
      turned(o + u * 2.2 + v * 1.7 + up * .5, {.75, 1.34, 1.1}, cGlass, q);
  const V3 top = o + up * 7.2;
  for (int s : {-1, 1}) rod(o + v * (.7 * s) + u * .7, top, .07, cYellow), rod(o + v * (.7 * s) - u * .7, top, .07, cYellow);
  const double L = 41, h = 1.25;
  const int m = 20;
  for (int s : {-1, 1}) rod(o + v * (.65 * s) + u * .8, o + v * (.65 * s) + u * L, .06, cYellow);
  rod(o + u * .8 + up * h, o + u * (L - 1.5) + up * h, .07, cYellow);
  for (int k = 0; k < m; k++) {
    const double p0 = .8 + (L - 2.3) * k / m, p1 = .8 + (L - 2.3) * (k + 1) / m, pm = (p0 + p1) / 2;
    for (int s : {-1, 1}) rod(o + v * (.65 * s) + u * p0, o + u * pm + up * h, .028, cYellow), rod(o + u * pm + up * h, o + v * (.65 * s) + u * p1, .028, cYellow);
    rod(o + v * .65 + u * p1, o - v * .65 + u * p1, .025, cYellow);
  }
  for (int s : {-1, 1}) beam(o + v * (.6 * s) - u * .8, o + v * (.6 * s) - u * 13, .12, .3, cYellow);
  turned(o - u * 7 + up * .17, {11.6, 1.1, .05}, cZinc, q);
  for (int k = 0; k < 3; k++) turned(o - u * (10.6 + .75 * k) - up * .9, {.62, 1.5, 2.6}, cRaw, q);
  turned(o - u * 5 + up * .7, {2, 1, 1}, cZinc, q);
  rod(top, o + u * 15 + up * h, .035, cFrame), rod(top, o + u * 31 + up * h, .035, cFrame), rod(top, o - u * 12 + up * .3, .035, cFrame);
  // Trolley, hook and a bundle of boards above the frame.
  const V3 t = o + u * 11 - up * .25;
  turned(t, {1.6, 1.5, .3}, cFrame, q);
  const double hz = 28.6;
  for (int s : {-1, 1}) rod({t.x + s * .2 * u.x, t.y + s * .2 * u.y, hz}, t + u * (.2 * s), .015, cFrame);
  block({t.x - .22, t.y - .15, hz - .7}, {t.x + .22, t.y + .15, hz}, cYellow);
  for (int s : {-1, 1}) rod({t.x, t.y, hz - .7}, {t.x + s * 1.5 * u.x, t.y + s * 1.5 * u.y, hz - 2.4}, .015, cFrame);
  turned({t.x, t.y, hz - 2.65}, {4, 1.1, .5}, cPly, q);
}
void Site::hall() {
  const double x0 = 18, y0 = -35, y1 = -13, ym = -24, E = 7.0, R = 9.4, g = .15;
  block({x0 - .4, y0 - .4, -.5}, {x0 + 36.4, y1 + .4, g}, cRaw, cDeck, cRaw);
  for (int i = 0; i <= 6; i++) {
    const double x = x0 + 6. * i;
    for (int s : {-1, 1}) {
      const double y = s < 0 ? y0 + .25 : y1 - .25;
      block({x - .1, y - .17, g}, {x + .1, y + .17, E}, cSteel);
      for (double d : {-.17, .17}) block({x - .15, y + d - .012, g}, {x + .15, y + d + .012, E}, cSteel);
      beam({x, y, E - .1}, {x, ym, R - .1}, .15, .36, cSteel);
      beam({x, y - s * .1, E - 1.0}, {x, y - s * 2.0, E + .15}, .12, .3, cSteel);
    }
  }
  const double sl = std::hypot(ym - y0, R - E), an = std::atan2(R - E, ym - y0);
  auto P = [&](int s, double t, double up) {  // t: 0 eaves to 1 ridge
    const double y = s < 0 ? y0 + (ym - y0) * t : y1 + (ym - y1) * t;
    return V3{0, y, E + (R - E) * t + .12 + up};
  };
  for (int s : {-1, 1})
    for (int j = 0; j < 6; j++) {
      const V3 p = P(s, (j + .4) / 6.2, 0);
      block({x0 - .2, p.y - .04, p.z}, {x0 + (s > 0 ? 30.1 : 36.2), p.y + .04, p.z + .16}, cZinc);  // one bay is still open
    }
  auto roof = [&](int s, double a, double e) {
    const V3 p = P(s, .5, .2);
    turned({(a + e) / 2, p.y, p.z}, {e - a, sl + .5, .06}, cClad, Quat::axis({1, 0, 0}, s < 0 ? an : -an));
  };
  roof(-1, x0 - .3, x0 + 24), roof(1, x0 - .3, x0 + 18);
  for (int s : {-1, 1}) {  // side walls: girts first, then the sheets
    const double y = s < 0 ? y0 : y1;
    for (double z : {1.2, 3.0, 5.0, 6.8}) {
      if (s > 0 && z < 4) {
        block({x0 + 12, y - .05, z}, {x0 + 18.0, y + .05, z + .14}, cZinc), block({x0 + 30, y - .05, z}, {x0 + 36, y + .05, z + .14}, cZinc);
        continue;
      }
      block({x0, y - .05, z}, {x0 + 36, y + .05, z + .14}, cZinc);
    }
    const double o = y + s * .09;
    std::vector<Cut> c;
    if (s < 0) c = {{x0 + 1, x0 + 11, 5.2, 6.7}, {x0 + 13, x0 + 17, .1, 4.4}, {x0 + 24, x0 + 40, 3.0, 20}};
    if (s > 0) c = {{x0 + 1, x0 + 11, 5.2, 6.7}, {x0 + 12, x0 + 40, .1, 20}};
    wall(true, o, x0 - .3, x0 + 30, .1, E + .25, .06, cCladBlue, cCladBlue, c, cZinc);
  }
  // West gable with the delivery gate.
  std::vector<V3> lo, hi;
  wall(false, x0 - .24, y0 - .1, y1 + .1, .1, E + .1, .06, cCladBlue, cCladBlue, {{-27, -21, g, 5.4}}, cZinc);
  {
    const size_t f = b.w.faces.size();
    b.loft({{x0 - .27, y0 - .1, E + .1}, {x0 - .27, y1 + .1, E + .1}, {x0 - .27, ym, R + .1}}, {{x0 - .21, y0 - .1, E + .1}, {x0 - .21, y1 + .1, E + .1}, {x0 - .21, ym, R + .1}}, cCladBlue.c, cCladBlue.c);
    skin(f, [&](V3) { return cCladBlue; });
  }
  for (int i : {0, 5})  // wind bracing
    for (int s : {-1, 1}) {
      const double y = s < 0 ? y0 + .4 : y1 - .4;
      if (i == 5 || s < 0) rod({x0 + 6. * i, y, g}, {x0 + 6. * (i + 1), y, E - .4}, .025, cZinc), rod({x0 + 6. * (i + 1), y, g}, {x0 + 6. * i, y, E - .4}, .025, cZinc);
    }
  // Sheets, insulation and a lifting platform inside.
  for (int i = 0; i < 3; i++) block({20.5, -33.6 + 1.5 * i, g}, {25.5, -32.5 + 1.5 * i, .5 + .3 * i}, i == 1 ? cCladBlue : cClad);
  block({47, -33.6, g}, {49.4, -31.2, 1.9}, cSand), block({49.8, -33.4, g}, {52, -31.4, 1.2}, cSand);
  block({44.4, -16.6, .55}, {46.8, -15.4, 1.0}, cYellow);
  for (double x : {44.7, 46.5})
    for (double y : {-16.65, -15.35}) rod({x, y - .1, .55}, {x, y + .1, .55}, .38, cRubber, 10);
  for (int k = 0; k < 4; k++)
    for (int s : {-1, 1}) rod({45.6 - s * .95, -16.0 + .4 * s, 1.0 + .9 * k}, {45.6 + s * .95, -16.0 + .4 * s, 1.9 + .9 * k}, .05, cYellow);
  block({44.3, -16.7, 4.6}, {46.9, -15.3, 4.75}, cFrame);
  for (double y : {-16.65, -15.35}) rail({44.35, y, 4.75}, {46.85, y, 4.75}, 1.1, cYellow);
}
void Site::offices() {
  const double L = 6.06, W = 2.44, H = 2.7;
  for (int k = 0; k < 2; k++)
    for (int i = 0; i < 3; i++) {
      const double x = -20 + (L + .06) * i, y = -41.6, z = .2 + (H + .05) * k;
      const Skin s = (i + k) % 3 == 1 ? cBlue : cWhite;
      wall(true, y + W, x, x + L, z, z + H, .08, cWhite, s, {{x + .5, x + 1.45, z + .1, z + 2.2}, {x + 2.6, x + 5.2, z + .95, z + 2.15}}, cFrame);
      wall(true, y, x, x + L, z, z + H, .08, s, cWhite, {{x + 2, x + 4, z + .95, z + 2.15}}, cFrame);
      wall(false, x + .04, y, y + W, z, z + H, .08, s, cWhite, {}), wall(false, x + L - .04, y, y + W, z, z + H, .08, cWhite, s, {});
      block({x, y, z - .02}, {x + L, y + W, z + .1}, cFrame), block({x, y, z + H - .1}, {x + L, y + W, z + H}, cFrame);
      block({x + 2.6, y + W - .02, z + .95}, {x + 5.2, y + W + .01, z + 2.15}, cGlass), block({x + 2, y - .01, z + .95}, {x + 4, y + .02, z + 2.15}, cGlass);
      block({x + .5, y + W - .03, z + .1}, {x + 1.45, y + W + .01, z + 2.2}, cGrey);
      for (double q : {x + .3, x + L - .5}) block({q, y + .2, -.1}, {q + .2, y + W - .2, .2}, cPlank);
    }
  const double z = .2 + H + .05, y = -39.16;  // walkway and stairs
  block({-20, y + .05, z - .02}, {-1.6, y + 1.2, z + .06}, cZinc), rail({-20, y + 1.18, z + .06}, {-1.6, y + 1.18, z + .06}, 1.05, cYellow);
  for (int i = 0; i <= 5; i++) rod({-19.9 + 3.64 * i, y + 1.15, -.1}, {-19.9 + 3.64 * i, y + 1.15, z}, .04, cZinc);
  for (int i = 0; i < 13; i++) block({-20.3 - .27 * i, y + .15, z - .21 * (i + 1)}, {-20.0 - .27 * i, y + 1.15, z - .21 * (i + 1) + .05}, cZinc);
  for (double q : {.15, 1.15}) beam({-20, y + q, z}, {-23.6, y + q, .1}, .05, .2, cZinc), rail({-20, y + q, z}, {-21.8, y + q, z * .5}, 1.0, cYellow);
  // Tool containers in front, one of them open at both ends.
  auto box = [&](double x, double y_, double yaw, Skin s, bool open) {
    const Quat q = Quat::axis({0, 0, 1}, yaw);
    auto P2 = [&](V3 p) { return V3{x, y_, 0} + q.rot(p); };
    turned(P2({0, 0, .08}), {6.06, 2.44, .16}, cPlank, q), turned(P2({0, 0, 2.55}), {6.06, 2.44, .08}, s, q);
    for (int k : {-1, 1}) turned(P2({0, k * 1.19, 1.33}), {5.8, .05, 2.36}, s, q);
    for (int i : {-1, 1})
      for (int k : {-1, 1}) turned(P2({i * 2.96, k * 1.15, 1.33}), {.14, .14, 2.36}, s, q);
    if (!open) turned(P2({-2.98, 0, 1.33}), {.05, 2.2, 2.36}, s, q), turned(P2({2.98, 0, 1.33}), {.05, 2.2, 2.36}, s, q);
  };
  box(-27.6, -39.6, 1.45, cBlue, false), box(13.6, -30, 1.57, cRed, false), box(-38, -40.4, 0, cYellow, true);
}
void Site::yard() {
  // Store yard between the road and the offices.
  for (int i = 0; i < 4; i++) pipe({-52 + 2.5 * i, -30, 1.12}, 1.5708, 2.5, .95, .15, cRaw);
  for (int i = 0; i < 2; i++) pipe({-50.7 + 2.5 * i, -30, 3.24}, 1.5708, 2.5, .95, .15, cRaw);
  pipe({-41.6, -26.4, 1.12}, .5, 2.5, .95, .15, cRaw);
  for (int r = 0; r < 3; r++)  // small pipes
    for (int i = 0; i < 7 - r; i++) rod({-37 + .42 * i + .21 * r, -33, .25 + .36 * r}, {-37 + .42 * i + .21 * r, -27, .25 + .36 * r}, .2, cYellow, 8);
  for (int k = 0; k < 4; k++) {  // bundles of bars on timber
    const double y = -15.2 - 1.1 * k;
    for (double x : {-52., -48., -44.}) block({x, y - .4, 0}, {x + .12, y + .4, .14}, cPlank);
    for (int i = 0; i < 6; i++) rod({-53.5 + b.rnd(0, .3), y - .25 + .1 * i, .19 + .04 * (i & 1)}, {-42 + b.rnd(-.3, .3), y - .25 + .1 * i, .19 + .04 * (i & 1)}, .035, cBar);
  }
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 2; j++) {
      const double x = -36 + 1.6 * i, y = -17.4 + 1.5 * j, h = .5 + .5 * hash01(i, j, 71);
      block({x - .6, y - .5, 0}, {x + .6, y + .5, .14}, cPlank), block({x - .55, y - .45, .14}, {x + .55, y + .45, .14 + h * 1.1}, i < 2 ? cClay : cBlock);
    }
  for (int k = 0; k < 3; k++) {  // boards and formwork beams
    block({-28.4, -26 + 1.6 * k, 0}, {-28.2, -24.8 + 1.6 * k, .12}, cPlank), block({-25.6, -26 + 1.6 * k, 0}, {-25.4, -24.8 + 1.6 * k, .12}, cPlank);
    block({-29.4, -26 + 1.6 * k, .12}, {-24.4, -24.8 + 1.6 * k, .5 + .28 * k}, k == 1 ? cYellow : cPly);
  }
  // Silo with dry mortar next to the road.
  const double sx = -20.6, sy = -13.2;
  for (int i : {-1, 1})
    for (int j : {-1, 1}) rod({sx + 1.05 * i, sy + 1.05 * j, 0}, {sx + 1.05 * i, sy + 1.05 * j, 3.2}, .07, cZinc, 6);
  for (int s : {-1, 1}) rod({sx - 1.05, sy + 1.05 * s, .3}, {sx + 1.05, sy + 1.05 * s, 3}, .03, cZinc), rod({sx + 1.05 * s, sy - 1.05, .3}, {sx + 1.05 * s, sy + 1.05, 3}, .03, cZinc);
  size_t f = b.w.faces.size();
  b.cone({sx, sy, 1.3}, .2, 1.25, 1.8, 14, cZinc.c, cZinc.c), b.cone({sx, sy, 3.1}, 1.25, 1.25, 3.4, 14, cZinc.c, cZinc.c), b.cone({sx, sy, 6.5}, 1.25, .5, .5, 14, cZinc.c, cZinc.c);
  skin(f, [&](V3) { return cZinc; });
  // Soil from the pit.
  auto heap = [&](double x, double y, double r, double h) {
    const double g = b.w.ground(x, y) - .3;
    f = b.w.faces.size();
    b.cone({x, y, g}, r, r * .62, h * .55, 11, cSoil.c, cSoil.c), b.cone({x + .2, y, g + h * .55}, r * .62, r * .12, h * .45, 11, cSoil.c, cSoil.c);
    skin(f, [&](V3) { return cSoil; });
    for (int i = 0; i < 14; i++) {
      const double a = b.rnd(0, 6.28), d = r * b.rnd(.8, 1.15), s = b.rnd(.15, .5), t = b.rnd(0, 3);
      turned({x + d * std::cos(a), y + d * std::sin(a), g + .3 + s * .1}, {s, s * .8, s * .5}, cSoil, Quat::axis({.3, .4, 1}, t), .7);
    }
  };
  heap(52.4, 31, 5, 3.6), heap(45.6, 33.6, 3.6, 2.4), heap(-3, 32.4, 3.2, 1.9);
  digger(53, 25.5, 2.9), mixer(-15.5, 1.8, .02);
  // Hoarding round the site, with the gate to the street in the south.
  const double X = 58, Y0 = -44, Y1 = 38;
  auto fence = [&](bool ax, double c, double from, double to) {
    const int n = std::max(1, (int)std::lround((to - from) / 5));
    for (int i = 0; i < n; i++) {
      const double a = from + (to - from) * i / n, e = from + (to - from) * (i + 1) / n, m = (a + e) / 2, g = ax ? b.w.ground(m, c) : b.w.ground(c, m);
      const Skin s = hash01(i, int(c) + 90, 3) < .16 ? cPly : ax && c < 0 ? cBlue : cWhite;
      ax ? block({a, c - .03, g - .1}, {e, c + .03, g + 2.2}, s) : block({c - .03, a, g - .1}, {c + .03, e, g + 2.2}, s);
      ax ? block({a - .05, c - .05, g - .4}, {a + .05, c + .05, g + 2.3}, cPlank) : block({c - .05, a - .05, g - .4}, {c + .05, a + .05, g + 2.3}, cPlank);
    }
  };
  fence(true, Y0, -X, 1.5), fence(true, Y0, 10.5, X), fence(true, Y1, -X, X), fence(false, -X, Y0, Y1), fence(false, X, Y0, Y1);
  for (int s : {-1, 1}) {
    const double x = 6 + 4.5 * s;
    block({x - .1, Y0 - .1, -.3}, {x + .1, Y0 + .1, 2.6}, cFrame);
    for (int i = 0; i <= 8; i++) rod({x + .05 * s, Y0 + .5 * i, .2}, {x + .05 * s, Y0 + .5 * i, 2.2}, .018, cZinc);
    for (double z : {.2, 1.2, 2.2}) rod({x + .05 * s, Y0, z}, {x + .05 * s, Y0 + 4, z}, .025, cZinc);
  }
  // Light masts and the board that tells what is built here.
  for (auto [x, y] : {std::pair<double, double>{-30.6, 3}, {16.4, -10.8}, {55.6, 2}, {-56, -10.6}}) {
    block({x - .45, y - .45, -.2}, {x + .45, y + .45, .5}, cRaw), rod({x, y, .4}, {x, y, 9}, .07, cZinc, 6);
    block({x - .8, y - .06, 8.8}, {x + .8, y + .06, 8.92}, cZinc);
    for (double d : {-.55, .55}) turned({x + d, y - .1, 9.2}, {.5, .14, .4}, cFrame, Quat::axis({1, 0, 0}, .4));
  }
  for (double x : {13.2, 18.8}) block({x - .08, -43.2, -.2}, {x + .08, -43.04, 5.2}, cFrame);
  block({13, -43.3, 2.5}, {19, -43.2, 5.4}, cWhite), block({13.3, -43.33, 4.4}, {18.7, -43.3, 5.1}, cBlue), block({13.3, -43.33, 2.8}, {16, -43.3, 4.1}, cSand);
}
void Site::digger(double x, double y, double yaw) {
  const double g = b.w.ground(x, y);
  const Quat q = Quat::axis({0, 0, 1}, yaw);
  auto B = [&](V3 c, V3 s, Skin k, double pitch = 0, double taper = 1) { turned(V3{x, y, g} + q.rot(c), s, k, q * Quat::axis({0, 1, 0}, pitch), taper); };
  for (int s : {-1, 1}) {
    B({0, 1.1 * s, .42}, {3.5, .55, .62}, cRubber), B({0, 1.1 * s, .42}, {4.0, .5, .3}, cRubber);
  }
  B({0, 0, .75}, {1.9, 1.7, .4}, cFrame), B({-.5, 0, 1.55}, {3.2, 2.5, 1.1}, cYellow), B({-1.75, 0, 1.6}, {.7, 2.5, 1.0}, cFrame);
  B({.75, .72, 1.95}, {1.5, .95, 1.75}, cYellow, 0, .9), B({.85, .72, 2.3}, {1.4, .99, .8}, cGlass, 0, .92);
  auto S = [&](V3 a, V3 e, double w, double h, Skin k) {
    const V3 d = e - a;
    B((a + e) * .5, {len(d), w, h}, k, std::atan2(-d.z, d.x));
  };
  S({.9, -.3, 1.7}, {3.3, -.3, 4.0}, .42, .55, cYellow), S({3.2, -.3, 4.05}, {5.3, -.3, 3.3}, .4, .5, cYellow), S({5.2, -.3, 3.6}, {6.1, -.3, 1.2}, .34, .42, cYellow);
  S({1.2, -.3, 1.3}, {3.0, -.3, 3.3}, .14, .14, cZinc), S({3.6, -.3, 4.4}, {5.1, -.3, 3.9}, .13, .13, cZinc);
  B({5.75, -.3, .75}, {.8, 1.1, .75}, cFrame, .5, .75);
}
void Site::mixer(double x, double y, double yaw) {
  const Quat q = Quat::axis({0, 0, 1}, yaw);
  auto P = [&](V3 c) { return V3{x, y, 0} + q.rot(c); };
  auto B = [&](V3 c, V3 s, Skin k, double taper = 1) { turned(P(c), s, k, q, taper); };
  B({0, 0, .95}, {8.2, .9, .3}, cFrame), B({3.3, 0, 1.75}, {2.0, 2.4, 2.0}, cWhite, .94), B({3.5, 0, 2.25}, {1.72, 2.34, .7}, cGlass, .97), B({4.3, 0, .8}, {.2, 2.4, .5}, cFrame);
  for (double w : {3.2, -1.2, -2.6})
    for (int s : {-1, 1}) rod(P({w, .85 * s, .52}), P({w, 1.2 * s, .52}), .52, cRubber, 12);
  const size_t f = b.w.faces.size();
  const V3 a = P({1.9, 0, 1.75}), d = norm(q.rot({-1, 0, .24}));
  const Quat r = q * Quat::axis({0, 1, 0}, -std::atan2(1, .24));
  b.cone(a, .75, 1.18, 1.3, 14, cRed.c, cRed.c, r), b.cone(a + d * 1.3, 1.18, 1.18, 1.5, 14, cWhite.c, cWhite.c, r), b.cone(a + d * 2.8, 1.18, .5, 1.7, 14, cRed.c, cRed.c, r);
  int i = 0;
  const int per = 16;
  skin(f, [&](V3) { return (i++ / per) == 1 ? cWhite : cRed; });
  B({-3.3, 0, 1.9}, {.2, 1.6, 1.8}, cFrame), B({-4.1, 0, 1.6}, {1.4, .5, .12}, cZinc);
}
void Site::street() {
  // The other side of the street: older houses, no two alike.
  struct House {
    double x, w, d;
    int n;
    Skin s, foot;
    bool pitched;
  };
  const Skin cOchre{rPlaster, {198, 164, 108}}, cPink{rPlaster, {190, 142, 124}}, cSage{rPlaster, {150, 158, 136}}, cTile{rRust, {132, 72, 54}};
  const House hs[] = {{-70, 17, 12, 3, cOchre, cGrey, true}, {-52, 14, 12, 4, cClay, cRaw, false}, {-36, 20, 13, 5, cGrey, cSand, false}, {-11, 13, 11, 3, cPink, cGrey, true},
                      {4, 16, 12, 4, cWhite, cClay, true},   {24, 26, 14, 6, cSand, cGrey, false},  {54, 13, 11, 3, cSage, cRaw, true}};
  for (auto& h : hs) {
    const double y = -58, z1 = 3.4, T = z1 + 2.9 * (h.n - 1);
    block({h.x, y - h.d, -.5}, {h.x + h.w, y, z1}, h.foot), block({h.x - .05, y - h.d, z1}, {h.x + h.w + .05, y + .06, T}, h.s, cGravel, h.s);
    const int m = (int)std::lround(h.w / 2.9);
    for (int i = 0; i < m; i++) {
      const double c = h.x + h.w * (i + .5) / m;
      block({c - 1.0, y - .02, .6}, {c + 1.0, y + .03, 2.8}, cGlass);
      for (int k = 1; k < h.n; k++) {
        const double z = z1 + 2.9 * (k - 1);
        block({c - .62, y, z + .75}, {c + .62, y + .09, z + 2.25}, cGlass), block({c - .72, y, z + .66}, {c + .72, y + .16, z + .75}, cWhite);
      }
    }
    if (h.pitched) {
      const size_t f = b.w.faces.size();
      const V3 a{h.x - .4, y + .5, T}, e{h.x - .4, y - h.d - .5, T}, r{h.x - .4, y - h.d / 2, T + 4.2}, L{h.w + .8, 0, 0};
      b.loft({a, e, r}, {a + L, e + L, r + L}, cTile.c, cTile.c);
      skin(f, [&](V3 n) { return std::fabs(n.x) > .9 ? h.s : cTile; });
      block({h.x + h.w * .3, y - h.d * .4, T + 2}, {h.x + h.w * .3 + .8, y - h.d * .4 + .8, T + 5}, cClay);
    } else {
      block({h.x, y - .1, T}, {h.x + h.w, y + .1, T + .6}, h.s), block({h.x + h.w * .4, y - 8, T}, {h.x + h.w * .4 + 3, y - 5, T + 2.4}, h.s);
    }
  }
  for (double x : {-60., -30., 0., 30., 60.}) rod({x, -56.4, -.3}, {x, -56.4, 7}, .08, cFrame, 6), rod({x, -56.4, 6.95}, {x, -54.6, 7.3}, .04, cFrame), block({x - .14, -54.9, 7.2}, {x + .14, -54.1, 7.34}, cZinc);
}
}  // namespace
void site2(Build& b) {
  Site s(b);
  s.finished(), s.frame(), s.scaffold(-24, -6, 6.3, 9, cZinc, cPlank), s.pit(), s.crane(15.4, 2.9), s.hall(), s.offices(), s.yard(), s.street();
}
}  // namespace fpv
