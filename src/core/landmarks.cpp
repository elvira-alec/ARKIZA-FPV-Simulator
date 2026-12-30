// Landmarks that give each map its own character: churches, a town hall, a harbour, a cable car ...
// Every one of them has openings to fly through; the sizes are in the comments.
#include "scenery_build.h"
namespace fpv {
namespace {
using P2 = std::pair<double, double>;
const C kSand{206, 188, 154}, kSand2{186, 166, 132}, kConcrete{176, 174, 168}, kYellow{232, 176, 44}, kGold{222, 178, 78};
Quat turn(double a) { return Quat::axis({0, 0, 1}, a); }
// Lifts the origin to the highest ground below the footprint, so that no floor is under the grass.
void level(Build& b, double lx, double ly) {
  double m = -1e9;
  for (int i = -2; i <= 2; i++)
    for (int j = -2; j <= 2; j++) m = std::max(m, b.groundAt(i * lx / 4, j * ly / 4));
  b.o.z += m * b.s;
}
// Upright plane: u runs along the wall, n through it, z up.
struct Plane {
  V3 o;
  Quat r;
  V3 at(double u, double n, double z) const { return o + r.rot({u, n, z}); }
};
void panel(Build& b, const Plane& f, const std::vector<P2>& pts, double th, C c, double n = 0) {
  std::vector<V3> p, q;
  for (auto [u, z] : pts) p.push_back(f.at(u, n - th / 2, z)), q.push_back(f.at(u, n + th / 2, z));
  b.loft(p, q, c, c);
}
void rect(Build& b, const Plane& f, double u0, double u1, double z0, double z1, double th, C c, double n = 0) {
  if (u1 - u0 > .02 && z1 - z0 > .02) panel(b, f, {{u0, z0}, {u1, z0}, {u1, z1}, {u0, z1}}, th, c, n);
}
// Outline of an arch over the opening u0 +- w/2: t from -1 to 1. A negative rise hangs downwards.
P2 archAt(double u0, double w, double spring, double rise, bool pointed, double t) {
  double a = std::fabs(t),
         z = pointed ? std::sqrt(std::max(0.0, 1 - (1 + a) * (1 + a) / 4)) / .866 : std::sqrt(std::max(0.0, 1 - a * a));
  return {u0 + t * w / 2, spring + rise * z};
}
double knot(int i, int n) { return -std::cos(kPi * i / n); }  // finer steps where the curve is steep
// Fills between the arch and the level z1 above (or below) it.
void archFill(Build& b, const Plane& f, double u0, double w, double spring, double rise, double z1, double th, C c,
              bool pointed = false, int n = 6) {
  for (int i = 0; i < n; i++) {
    P2 a = archAt(u0, w, spring, rise, pointed, knot(i, n)), e = archAt(u0, w, spring, rise, pointed, knot(i + 1, n));
    panel(b, f, {a, e, {e.first, z1}, {a.first, z1}}, th, c);
  }
}
// Raised frame round an arch.
void archRim(Build& b, const Plane& f, double u0, double w, double spring, double rise, double d, double th, C c,
             bool pointed = false, int n = 6) {
  double k = rise < 0 ? -1 : 1;
  const double in = .03;  // a little inside the wall, so that the faces do not flicker
  for (int i = 0; i < n; i++) {
    double s = knot(i, n), t = knot(i + 1, n);
    panel(b, f,
          {archAt(u0, w - 2 * in, spring, rise - k * in, pointed, s), archAt(u0, w - 2 * in, spring, rise - k * in, pointed, t),
           archAt(u0, w + 2 * d, spring, rise + k * d, pointed, t), archAt(u0, w + 2 * d, spring, rise + k * d, pointed, s)},
          th, c);
  }
}
void cross(Build& b, V3 p, double h, C c, double yaw = 0) {
  Quat r = turn(yaw);
  b.box(p + V3{0, 0, h / 2}, {h * .13, h * .13, h}, c, r);
  b.box(p + V3{0, 0, h * .68}, {h * .12, h * .6, h * .13}, c, r);
}
// Two roof slopes over a rectangle, ridge along x.
void roof(Build& b, V3 c, double lx, double ly, double h, C col, double over = .4, double th = .2) {
  double sl = std::atan2(h, ly / 2), len_ = std::hypot(h, ly / 2) + over;
  uint8_t m = b.mat;
  b.mat = 6;
  for (int s = -1; s <= 1; s += 2) {
    V3 mid{0, s * (ly / 4 + over / 2 * std::cos(sl)), h / 2 - over / 2 * std::sin(sl) + th * .4};
    b.box(c + mid, {lx, len_, th}, col, Quat::axis({1, 0, 0}, -s * sl));
  }
  b.mat = m;
  b.box(c + V3{0, 0, h + th * .5}, {lx, .3, .24}, b.vary(kStone2));
}
// Lattice girder with four chords.
void truss(Build& b, V3 a, V3 e, double half, int n, C c, double r = .07) {
  V3 z = norm(e - a), u = norm(fpv::cross(z, std::fabs(z.z) < .8 ? V3{0, 0, 1} : V3{1, 0, 0})), v = fpv::cross(z, u), k[4];
  for (int i = 0; i < 4; i++) {
    k[i] = u * (i == 0 || i == 3 ? -half : half) + v * (i < 2 ? -half : half);
    b.beam(a + k[i], e + k[i], r, c, 4);
  }
  for (int i = 0; i < n; i++)
    for (int s = 0; s < 4; s++) {
      V3 p = a + (e - a) * (double(i) / n), q = a + (e - a) * (double(i + 1) / n);
      bool f = (i + s) & 1;
      b.beam(p + k[f ? s : (s + 1) % 4], q + k[f ? (s + 1) % 4 : s], r * .6, c, 4);
    }
}
C stained(Build& b) {
  static const C k[] = {{196, 62, 66}, {58, 104, 182}, {226, 172, 58}, {74, 150, 104}, {132, 84, 168}};
  return k[int(b.rnd() * 5) % 5];
}
// Lancet window: frame and coloured glass, a little proud of a wall of thickness th.
void lancet(Build& b, const Plane& f, double u, double z0, double w, double h, double th, C frame) {
  rect(b, f, u - w / 2 - .14, u + w / 2 + .14, z0 - .16, z0, th + .22, frame);
  panel(b, f,
        {{u - w / 2 - .12, z0},
         {u + w / 2 + .12, z0},
         {u + w / 2 + .12, z0 + h * .7},
         {u, z0 + h + .2},
         {u - w / 2 - .12, z0 + h * .7}},
        th + .06, frame);
  const uint8_t m = b.mat;
  b.mat = 9;  // glass: smooth
  for (int i = 0; i < 2; i++)
    rect(b, f, u - w / 2, u + w / 2, z0 + .05 + i * h * .35, z0 + h * .33 + i * h * .35, th + .12, stained(b));
  panel(b, f, {{u - w / 2, z0 + h * .7}, {u + w / 2, z0 + h * .7}, {u, z0 + h}}, th + .12, stained(b));
  b.mat = m;
}
// Square tower: a passage on the ground (0 = none), a closed shaft and an open belfry with four arches.
// The belfry opening is S - 2*pier wide and bh high; its floor is at height H.
void bellTower(Build& b, V3 o, double S, double H, double bh, double pass, double passH, double spire, C c, C trim, C top) {
  const double pier = .72, w = S - 2 * pier, z0 = b.low(1, 1) - .8;
  double from = z0;
  if (pass > 0) {
    from = passH + .5;
    double leg = (S - pass) / 2;
    for (int s = -1; s <= 1; s += 2) b.box(o + V3{0, s * (S - leg) / 2, (from + z0) / 2}, {S, leg, from - z0}, c);
    for (int s = -1; s <= 1; s += 2) {
      Plane f{o + V3{s * (S / 2 - .3), 0, 0}, turn(kPi / 2)};
      archFill(b, f, 0, pass, passH - pass * .32, pass * .32, from, .6, c);
      archRim(b, f, 0, pass, passH - pass * .32, pass * .32, .3, .84, trim);
    }
  }
  b.box(o + V3{0, 0, (from + H) / 2}, {S, S, H - from}, c);
  for (double z : {from, (from + H) / 2 + .6}) b.box(o + V3{0, 0, z}, {S + .36, S + .36, .26}, trim);
  b.box(o + V3{0, 0, H - .1}, {S + .6, S + .6, .36}, trim);
  for (int i = 0; i < 4; i++) {
    Quat r = turn(i * kPi / 2);
    Plane f{o + r.rot({S / 2 - .28, 0, 0}), r * turn(kPi / 2)};
    b.box(o + r.rot({S / 2 - pier / 2, S / 2 - pier / 2, H + bh / 2}), {pier, pier, bh}, c, r);
    archFill(b, f, 0, w, H + bh - w * .4, w * .4, H + bh + .1, .5, c);
    archRim(b, f, 0, w, H + bh - w * .4, w * .4, .22, .66, trim);
    Plane g{o + r.rot({S / 2, 0, 0}), r * turn(kPi / 2)};
    lancet(b, g, 0, (from + H) / 2 + 1.6, .7, 1.7, .1, trim);
    if (i & 1 || pass <= 0) lancet(b, g, 0, from + 1, .7, 1.8, .1, trim);
    b.cone(o + r.rot({S / 2 - .1, S / 2 - .1, H + bh + .4}), .34, .02, 1.6, 4, trim, trim);
  }
  b.box(o + V3{0, 0, H + bh + .25}, {S + .6, S + .6, .36}, trim);
  b.beam(o + V3{-w / 2 - .2, 0, H + bh - .15}, o + V3{w / 2 + .2, 0, H + bh - .15}, .1, kDarkWood, 4);
  b.mat = 9;
  b.cone(o + V3{0, 0, H + bh - .72}, .4, .18, .56, 8, kGold, kGold);  // bell, close to the ceiling
  b.mat = 6;
  b.cone(o + V3{0, 0, H + bh + .42}, S * .66, .06, spire, 8, top, top);
  b.mat = 255;
  cross(b, o + V3{0, 0, H + bh + spire + .2}, 1.5, kGold);
}
// ---- Old Town ----
// Three-aisled church, len 19.6. Nave along x: portals 4.2 x 4.7 at both ends, 4.9 clear between the
// columns; broken rose window (3.5 across, centre 7.75 up) above the front at -x; bell tower beside it.
void church(Build& b) {
  const double L = b.d.len ? b.d.len : 19.6, hn = 3.1, hw = 5.5, H1 = 4.3, H2 = 9.8, Hr = 3.6, x0 = -L / 2;
  level(b, L, 2 * hw);
  const double z = b.low(L, 2 * hw + 6);
  const C c = kSand, t = kSand2;
  b.box({0, 0, (z + .1) / 2}, {L + .8, 2 * hw + .8, .1 - z}, kStone2);
  for (int e = -1; e <= 1; e += 2) {
    b.box({e * (L / 2 + .9), 0, (z - .02) / 2}, {1.2, 6.4, -.02 - z}, kStone);
    Plane f{{e * (L / 2 - .35), 0, 0}, turn(kPi / 2)};
    const double pw = 4.2, sp = 2.7, ri = 2.0, rz = 7.75, rr = 1.75;
    for (int s = -1; s <= 1; s += 2) {
      rect(b, f, s < 0 ? -hn - .1 : pw / 2, s < 0 ? -pw / 2 : hn + .1, z, 5.3, .7, c);
      rect(b, f, s < 0 ? -hn - .1 : rr, s < 0 ? -rr : hn + .1, 5.3, H2, .7, c);
      panel(b, f, {{s * hn, z}, {s * (hw + .1), z}, {s * (hw + .1), H1}, {s * hn, H1 + 1.6}}, .7, c);
      lancet(b, f, s * 4.35, 1.3, .8, 2.3, .7, t);
      b.box({e * (L / 2 + .1), s * (hn + .1), (H2 - 1) / 2}, {.9, .7, H2 - 1}, t);  // buttresses
      b.cone({e * (L / 2 + .1), s * (hn + .1), H2 - 1}, .55, .03, 2.6, 4, t, t);
      b.box({e * (L / 2 + .1), s * (hw + .1), H1 / 2 - .1}, {.9, .7, H1 - .2}, t);
    }
    archFill(b, f, 0, pw, sp, ri, 5.3, .7, c, true, 8);
    archRim(b, f, 0, pw, sp, ri, .34, 1.1, t, true, 8);
    archRim(b, f, 0, pw + .68, sp, ri + .34, .26, .9, kStone, true, 8);
    for (int s = -1; s <= 1; s += 2) b.box({e * (L / 2 - .1), s * (pw / 2 + .14), sp / 2}, {.7, .34, sp}, t);
    rect(b, f, -rr, rr, 5.3, rz - rr, .7, c);
    rect(b, f, -rr, rr, rz + rr, H2, .7, c);
    for (int k = -1; k <= 1; k += 2) {
      archFill(b, f, 0, 2 * rr, rz, k * rr, rz + k * rr, .7, c, false, 8);
      archRim(b, f, 0, 2 * rr, rz, k * rr, .28, 1.0, t, false, 8);
    }
    for (int i = 0; i < 12; i++) {  // tracery: whole with glass at the back, only stumps at the front
      double a = (i + .5) * kPi / 6, r1 = e < 0 ? rr - b.rnd(.04, .16) : .5;
      V3 o = f.at(0, 0, rz), u = f.r.rot({std::cos(a), 0, std::sin(a)});
      b.beam(o + u * rr, o + u * r1, .07, t, 4);
      b.mat = e > 0 ? 9 : 255;
      if (e > 0) {
        double a1 = a + kPi / 6;
        panel(b, f,
              {{.5 * std::cos(a), rz + .5 * std::sin(a)},
               {1.7 * std::cos(a), rz + 1.7 * std::sin(a)},
               {1.7 * std::cos(a1), rz + 1.7 * std::sin(a1)},
               {.5 * std::cos(a1), rz + .5 * std::sin(a1)}},
              .06, stained(b));
      }
    }
    if (e > 0) {
      std::vector<P2> p;
      for (int i = 0; i < 12; i++) p.push_back({.5 * std::cos(i * kPi / 6), rz + .5 * std::sin(i * kPi / 6)});
      panel(b, f, p, .12, kGold);
    }
    b.mat = 255;
    panel(b, f, {{-hn - .1, H2}, {hn + .1, H2}, {0, H2 + Hr}}, .7, c);
    cross(b, {e * (L / 2 - .35), 0, H2 + Hr + .2}, 1.4, kStone);
  }
  const int n = 5;
  const double bay = (L - .7) / (n + 1);
  for (int s = -1; s <= 1; s += 2) {
    Plane in{{x0 + .35, s * hn, 0}, {}}, out{{x0 + .35, s * hw, 0}, {}};
    for (int i = 0; i <= n; i++) {
      double u = (i + .5) * bay;
      archFill(b, in, u, bay - .5, 3.5, 1.3, 5.3, .5, c, true, 4);
      rect(b, in, i * bay, (i + 1) * bay, 5.3, H2, .5, b.vary(c, .04));
      lancet(b, in, u, 6.7, .8, 2.2, .5, t);
      rect(b, out, i * bay, (i + 1) * bay, z, H1, .5, b.vary(c, .04));
      lancet(b, out, u, 1.2, 1.0, 2.4, .5, t);
      if (i == 0) continue;
      V3 p = in.at(i * bay, 0, 0);
      b.box(p + V3{0, 0, .35}, {.95, .95, .6}, t);
      b.cone(p + V3{0, 0, .6}, .34, .3, 2.6, 8, kStone, kStone);
      b.box(p + V3{0, 0, 3.34}, {.8, .8, .34}, t);
      b.box(p + V3{0, 0, 4.4}, {.5, .5, 1.8}, c);
      b.box({p.x, s * (hw + .45), H1 / 2 - .4}, {.5, .8, H1 - .6}, t);
      b.beam({p.x, s * (hw + .3), H1 - .5}, {p.x, s * (hn + .2), H2 - 2.2}, .16, t, 4);  // flying buttress
      if (s > 0) b.box({p.x, 0, H2 - .1}, {.24, 2 * hn, .26}, kDarkWood);
    }
    b.mat = 6;
    double a = std::atan2(1.7, hw - hn);
    b.box({0, s * (hw + hn) / 2 + s * .18, H1 + .86}, {L - .1, std::hypot(1.7, hw - hn) + .6, .18}, kSlate,
          Quat::axis({1, 0, 0}, -s * a));
    b.mat = 255;
    for (int i = 0; i < 6; i++) {  // pews, low and off the middle
      double x = -L / 2 + 5 + i * 1.6;
      b.box({x, s * 1.75, .5}, {.42, 1.7, .1}, kWood);
      b.box({x + .24, s * 1.75, .62}, {.08, 1.7, .95}, kDarkWood);
    }
  }
  b.box({0, 0, .13}, {L - 1, 1.5, .06}, {150, 48, 52});
  roof(b, {0, 0, H2}, L + .3, 2 * hn + .3, Hr, kSlate);
  bellTower(b, {x0 + 2.6, hw + 3.1, 0}, 5, 16, 4.2, 3.4, 3.7, 8.5, c, t, kSlate);
}
// Town hall, 9 deep (x) and 12 wide. The ground floor is an open hall: middle arch 4.2 x 4, side arches 2.7 x 3.4.
void townHall(Build& b) {
  const double D = 9, W = 12.2, G = 4.7, H = 9.8;
  level(b, D, W);
  const double z = b.low(D, W);
  const C c{222, 196, 158}, t = kStone;
  b.box({0, 0, (z + .08) / 2}, {D + 1, W + 1, .08 - z}, kStone2);
  for (int e = -1; e <= 1; e += 2) {
    Plane f{{e * (D / 2 - .4), 0, 0}, turn(kPi / 2)};
    for (double y : {-5.8, -2.4, 2.4, 5.8}) {
      b.box({e * (D / 2 - .4), y, (G + z) / 2}, {.8, .6, G - z}, t);
      b.box({e * (D / 2 - .4), y, .4}, {1, .8, .7}, kStone2);
    }
    archFill(b, f, 0, 4.2, 2.6, 1.4, G, .7, c, false, 6);
    archRim(b, f, 0, 4.2, 2.6, 1.4, .28, .95, t, false, 6);
    for (int s = -1; s <= 1; s += 2) {
      archFill(b, f, s * 4.1, 2.8, 2.4, 1.0, G, .7, c, false, 4);
      archRim(b, f, s * 4.1, 2.8, 2.4, 1.0, .22, .95, t, false, 4);
    }
    Plane g{{e * D / 2, 0, 0}, turn(kPi / 2)};
    for (int i = -2; i <= 2; i++) {
      double y = i * 2.35;
      rect(b, g, y - .62, y + .62, 5.7, 8.3, .16, t);
      rect(b, g, y - .48, y + .48, 5.85, 8.15, .24, kGlass);
      rect(b, g, y - .04, y + .04, 5.85, 8.15, .3, kWhite);
      panel(b, g, {{y - .8, 8.4}, {y + .8, 8.4}, {y, 8.95}}, .36, t);
    }
    b.box({e * (D / 2 + .55), 0, G + .45}, {1.3, 4.6, .22}, t);  // balcony
    for (int i = 0; i <= 8; i++) b.box({e * (D / 2 + 1.1), -2.2 + i * .55, G + .95}, {.12, .12, .8}, kStone2);
    b.box({e * (D / 2 + 1.1), 0, G + 1.4}, {.2, 4.6, .14}, t);
    for (int s = -1; s <= 1; s += 2) {
      b.beam({e * (D / 2 + 1), s * 1.9, G + 1.3}, {e * (D / 2 + 2.2), s * 1.9, G + 3.4}, .05, kIron, 4);
      b.box({e * (D / 2 + 1.8), s * 1.9, G + 2.1}, {.9, .05, 1.3}, s > 0 ? C{190, 52, 50} : C{52, 88, 160});
    }
    for (int s = -1; s <= 1; s += 2) {
      b.box({e * (D / 2 - .1), s * (W / 2 - .1), H + .55}, {.7, .7, .9}, t);
      b.cone({e * (D / 2 - .1), s * (W / 2 - .1), H + 1}, .42, .03, 1.5, 4, t, t);
    }
  }
  for (int s = -1; s <= 1; s += 2) rect(b, {{0, s * (W / 2 - .3), 0}, {}}, -D / 2 + .8, D / 2 - .8, z, G, .5, c);
  b.box({0, 0, (G + H) / 2}, {D, W, H - G}, c);
  b.box({0, 0, G}, {D + .4, W + .4, .28}, t);
  b.box({0, 0, H}, {D + .7, W + .7, .3}, t);
  b.mat = 6;
  b.box({0, 0, H + 1.5}, {D - .4, W - .9, 2.8}, kRoof, {}, .45);
  b.mat = 255;
  const double T = H + 2.4;
  b.box({0, 0, T + 1.2}, {2.8, 2.8, 3}, c);
  for (int i = 0; i < 4; i++) {
    Quat r = turn(i * kPi / 2);
    b.box(r.rot({1.42, 0, T + 1.6}), {.1, 1.6, 1.6}, kWhite, r);
    b.box(r.rot({1.48, 0, T + 1.9}), {.06, .09, .62}, kIron, r);
    b.box(r.rot({1.48, .2, T + 1.6}), {.06, .45, .09}, kIron, r);
  }
  b.box({0, 0, T + 2.8}, {3.3, 3.3, .24}, t);
  b.mat = 9;
  b.cone({0, 0, T + 2.9}, 1.9, .9, 1.1, 8, {92, 146, 128}, {92, 146, 128});
  b.cone({0, 0, T + 4}, .8, .05, 2, 8, {92, 146, 128}, {92, 146, 128});
}
// Vaulted walk along x, len long and 4.6 wide: 3.8 x 3.9 lengthwise, side arches 3.1 x 3.6.
void arcade(Build& b) {
  const double L = b.d.len ? b.d.len : 22, W = 4.6, H = 4.4;
  const int n = std::max(1, (int)std::lround(L / 3.7));
  const double bay = L / n, w = bay - .6;
  const C c{224, 208, 178};
  level(b, L, W);
  const double z = b.low(L, W);
  b.box({0, 0, (z + .06) / 2}, {L + .8, W + .8, .06 - z}, kStone2);
  for (int s = -1; s <= 1; s += 2) {
    Plane f{{-L / 2, s * (W / 2 - .25), 0}, {}};
    for (int i = 0; i <= n; i++) {
      V3 p = f.at(i * bay, 0, 0);
      b.box(p + V3{0, 0, .3}, {.8, .7, .5}, kStone);
      b.cone(p + V3{0, 0, .5}, .28, .24, 1.75, 8, kStone, kStone);
      b.box(p + V3{0, 0, 2.38}, {.66, .6, .28}, kStone);
      b.box(p + V3{0, 0, 3.2}, {.6, .5, 1.5}, c);
      if (i == n) break;
      archFill(b, f, (i + .5) * bay, w, 2.5, 1.15, H - .4, .5, c, false, 6);
      archRim(b, f, (i + .5) * bay, w, 2.5, 1.15, .2, .62, kStone, false, 6);
      for (int k = 0; k < 4; k++) b.box(f.at((i + .5) * bay + (k - 1.5) * bay / 4, -s * .0, H + .55), {.16, .16, .7}, kStone);
    }
    b.box({0, s * (W / 2 - .25), H + .95}, {L + .5, .3, .14}, kStone);
    Plane e{{s * (L / 2 + .05), 0, 0}, turn(kPi / 2)};
    archFill(b, e, 0, W - 1, 2.7, 1.2, H - .4, .5, c, false, 6);
  }
  b.box({0, 0, H - .1}, {L + .9, W + .5, .6}, c);
  b.box({0, 0, H + .22}, {L + 1.1, W + .7, .12}, kStone);
}
void statue(Build& b) {  // figure on a column, 13 high: to fly round
  const double z = b.low(4, 4);
  for (int i = 0; i < 3; i++) b.box({0, 0, i * .28 + (z + .28) / 2}, {4.6 - i * .9, 4.6 - i * .9, .28 - z}, b.vary(kStone));
  b.box({0, 0, 1.6}, {1.7, 1.7, 1.8}, kSand);
  b.box({0, 0, 2.55}, {2, 2, .2}, kStone);
  b.mat = 8;
  for (int i = 0; i < 4; i++) b.cone({0, 0, 2.65 + i * 1.6}, .6 - .03 * i, .57 - .03 * i, 1.6, 10, kStone, kStone);
  b.box({0, 0, 9.25}, {1.5, 1.5, .4}, kSand);
  b.mat = 9;
  const C g{92, 146, 128};
  for (int s = -1; s <= 1; s += 2) b.beam({s * .06, s * .17, 9.4}, {0, s * .13, 10.6}, .15, g, 6);
  b.cone({0, 0, 10.5}, .3, .42, 1.05, 7, g, g);
  b.cone({-.12, 0, 9.55}, .62, .34, 1.9, 7, g, g);  // coat
  b.beam({0, .38, 11.4}, {.85, .55, 12.1}, .11, g, 5);
  b.beam({0, -.38, 11.4}, {.2, -.62, 10.6}, .11, g, 5);
  b.lump({.02, 0, 11.88}, {.25, .22, .28}, g, 12, .1);
  b.beam({.8, .54, 11.6}, {1.0, .58, 13.2}, .04, kGold, 4);
  b.mat = 255;
  for (int i = 0; i < 4; i++) {
    V3 p = turn(i * kPi / 2 + kPi / 4).rot({3.7, 0, 0});
    double g0 = b.groundAt(p.x, p.y);
    b.cone(p + V3{0, 0, g0 - .2}, .18, .12, 1.0, 6, kIron, kIron);
  }
}
void cafe(Build& b) {  // parasols with tables and chairs
  static const C k[] = {{206, 62, 54}, {238, 226, 200}, {52, 112, 142}, {226, 162, 58}};
  const C c = k[((b.d.variant ? b.d.variant : 1 + int(b.rnd() * 4)) - 1) & 3];
  for (int i = 0; i < 4; i++) {
    double x = (i & 1 ? 1.7 : -1.7) + b.rnd(-.2, .2), y = (i & 2 ? 1.7 : -1.7) + b.rnd(-.2, .2), g = b.groundAt(x, y);
    V3 p{x, y, g};
    b.beam(p + V3{0, 0, -.2}, p + V3{0, 0, 2.7}, .05, kWood, 5);
    b.cone(p + V3{0, 0, 2.2}, 1.5, .06, .62, 8, i & 1 ? c : b.vary(c, .15), c);
    b.cone(p + V3{0, 0, .7}, .55, .55, .07, 8, kWhite, kWhite);
    double a0 = b.rnd() * 6;
    for (int j = 0; j < 3; j++) {
      Quat r = turn(a0 + j * 2.1);
      b.box(p + r.rot({.95, 0, .24}), {.42, .42, .48}, kWood, r);
      b.box(p + r.rot({1.14, 0, .66}), {.06, .42, .5}, kDarkWood, r);
    }
  }
}
void lamp(Build& b) {
  double g = b.groundAt(0, 0);
  b.cone({0, 0, g - .2}, .2, .13, .8, 6, kIron, kIron);
  b.beam({0, 0, g + .5}, {0, 0, 3.8}, .06, kIron, 5);
  b.box({0, 0, 3.62}, {1.3, .06, .06}, kIron);
  for (int s = -1; s <= 1; s += 2) {
    b.box({s * .62, 0, 3.92}, {.26, .26, .5}, {250, 226, 160});
    b.cone({s * .62, 0, 4.16}, .27, .03, .24, 4, kIron, kIron);
  }
}
void bench(Build& b) {
  double g = b.groundAt(0, 0);
  for (int s = -1; s <= 1; s += 2) b.box({0, s * .8, g + .15}, {.45, .12, .6}, kStone2);
  b.box({0, 0, g + .48}, {.5, 2, .08}, kWood);
  b.box({-.26, 0, g + .8}, {.07, 2, .42}, kWood);
}
// ---- villages ----
// Church with the tower in front: passage 3.2 x 3.4 below it, nave 5.6 wide inside, portal 3.6 x 3.8 at the
// far end (+x). Belfry opening 3.3 x 3.6. variant 1: whitewashed chapel.
void villageChurch(Build& b) {
  const bool alp = b.d.variant == 1;
  const double L = alp ? 10 : 13, W = 6.6, H = 4.8, S = 4.8, tx = -L / 2 - S / 2 + .3;
  level(b, L + 2 * S, W);
  const double z = b.low(L + 2 * S, W);
  const C c = alp ? C{240, 234, 220} : C{176, 166, 148}, t = alp ? C{196, 178, 148} : C{144, 134, 118},
          rf = alp ? kDarkWood : C{124, 78, 62};
  b.box({-S / 2, 0, (z + .06) / 2}, {L + S + .6, W + .6, .06 - z}, kStone2);
  if (!alp) b.mat = 4;
  const int n = alp ? 3 : 4;
  const double bay = (L - .6) / n;
  for (int s = -1; s <= 1; s += 2) {
    Plane f{{-L / 2 + .3, s * (W / 2 - .25), 0}, {}};
    rect(b, f, 0, L - .6, z, H, .5, c);
    for (int i = 0; i < n; i++) lancet(b, f, (i + .5) * bay, 1.5, .9, 2.2, .5, t);
    for (int i = 0; i <= n; i++) b.box({-L / 2 + .3 + i * bay, s * (W / 2 + .2), 1.7}, {.5, .5, 3.6}, t);
  }
  for (int e = -1; e <= 1; e += 2) {  // at -x the wall opens to the tower passage
    Plane f{{e * (L / 2 - .25), 0, 0}, turn(kPi / 2)};
    const double w = e < 0 ? 3.2 : 3.6, sp = e < 0 ? 2.4 : 2.3, ri = e < 0 ? 1.0 : 1.5;
    for (int s = -1; s <= 1; s += 2) rect(b, f, s < 0 ? -W / 2 : w / 2, s < 0 ? -w / 2 : W / 2, z, H, .5, c);
    archFill(b, f, 0, w, sp, ri, H, .5, c, e > 0);
    if (e > 0) archRim(b, f, 0, w, sp, ri, .3, .8, t, true);
    panel(b, f, {{-W / 2, H}, {W / 2, H}, {0, H + 3.4}}, .5, c);
    if (e > 0) lancet(b, f, 0, H + .3, .8, 1.5, .5, t), cross(b, {L / 2 - .25, 0, H + 3.5}, 1.2, kStone);
  }
  b.mat = 255;
  for (int i = 1; i < n; i++) b.box({-L / 2 + .3 + i * bay, 0, H + .1}, {.22, W, .24}, kDarkWood);
  roof(b, {.15, 0, H}, L + .3, W, 3.4, rf);
  if (!alp) b.mat = 4;
  bellTower(b, {tx, 0, 0}, S, alp ? 10.5 : 12, 3.6, 3.2, 3.4, alp ? 7.5 : 4.2, c, t, alp ? C{92, 146, 128} : kSlate);
}
void graveyard(Build& b) {  // low wall len x width with gaps of 4.5 at both ends of the x axis, stones left and right
  const double L = b.d.len ? b.d.len : 34, W = b.d.w ? b.d.w : 22;
  auto run = [&](V3 a, V3 e) {
    int n = std::max(1, (int)std::lround(len(e - a) / 2.4));
    for (int i = 0; i < n; i++) {
      V3 p = a + (e - a) * (double(i) / n), q = a + (e - a) * (double(i + 1) / n), m = (p + q) * .5;
      double g = std::min(b.groundAt(p.x, p.y), b.groundAt(q.x, q.y)) - .3,
             h = std::max(b.groundAt(p.x, p.y), b.groundAt(q.x, q.y)) + b.rnd(.75, .95);
      Quat r = turn(std::atan2(e.y - a.y, e.x - a.x));
      b.box({m.x, m.y, (g + h) / 2}, {len(q - p) + .05, .45, h - g}, b.vary(kStone2), r);
      b.box({m.x, m.y, h + .05}, {len(q - p) + .05, .6, .14}, b.vary(kStone), r);
    }
  };
  for (int s = -1; s <= 1; s += 2) {
    run({-L / 2, s * W / 2, 0}, {L / 2, s * W / 2, 0});
    for (int e = -1; e <= 1; e += 2) run({e * L / 2, s * 2.3, 0}, {e * L / 2, s * W / 2, 0});
    for (double x = -L / 2 + 2.5; x < L / 2 - 2; x += 2.7)
      for (double y = W / 2 - 1.8; y > 4.9; y -= 2.6) {
        if (b.rnd() < .25) continue;
        double u = x + b.rnd(-.4, .4), v = s * (y + b.rnd(-.3, .3)), g = b.groundAt(u, v);
        const double lean = b.rnd(-.12, .12);
        Quat r = turn(b.rnd(-.2, .2)) * Quat::axis({0, 1, 0}, lean);
        C c = b.vary(b.rnd() < .5 ? kStone : kStone2, .12);
        double k = b.rnd();
        if (k < .3) {
          cross(b, {u, v, g - .1}, 1.4, c, b.rnd(-.2, .2));
        } else {
          b.box({u, v, g + .35}, {.18, .72, 1.1}, c, r);
          if (k > .6) b.box(V3{u, v, g} + r.rot({0, 0, .95}), {.17, .46, .26}, c, r);
        }
        b.box({u + .95, v, g + .04}, {1.5, .7, .2}, {120, 112, 84});
      }
  }
}
void lychgate(Build& b) {  // roofed gate, opening 3.6 x 3
  for (int s = -1; s <= 1; s += 2) {
    double g = b.groundAt(0, s * 2.1);
    b.box({0, s * 2.1, (g + .3) / 2}, {2.6, .7, 1.2 - g}, kStone2);
    for (int e = -1; e <= 1; e += 2) {
      b.box({e * 1.0, s * 2.0, 2}, {.24, .24, 2.6}, kDarkWood);
      b.beam({e * 1.0, s * 1.95, 2.5}, {e * 1.0, s * 1.35, 3.2}, .08, kDarkWood, 4);
    }
    b.box({0, s * 2.0, 3.2}, {3, .24, .24}, kDarkWood);
  }
  for (int e = -1; e <= 1; e += 2) {
    b.box({e * 1.0, 0, 3.24}, {.24, 4.6, .26}, kDarkWood);
    b.beam({e * 1.0, 0, 3.3}, {e * 1.0, 0, 5.0}, .09, kDarkWood, 4);
  }
  roof(b, {0, 0, 3.3}, 3.6, 4.6, 1.9, {124, 78, 62}, .5);
}
void marketCross(Build& b) {
  const double z = b.low(3, 3);
  for (int i = 0; i < 4; i++) b.cone({0, 0, z}, 2.4 - .5 * i, 2.4 - .5 * i, .26 * (i + 1) - z, 8, b.vary(kStone), kStone);
  b.cone({0, 0, 1}, .24, .17, 3.4, 8, kStone, kStone);
  b.box({0, 0, 4.5}, {.6, .6, .3}, kStone2);
  cross(b, {0, 0, 4.6}, 1.3, kStone);
}
// Mill beside a river on its left (+y): passage 3.8 x 3.5 lengthwise (x), wheel 7 across.
void watermill(Build& b) {
  const double L = 9, W = 7, G = 4.1, H = 7;
  level(b, L - 1, W - 3);
  const double z = std::min(b.low(L, W), b.groundAt(0, W / 2 + 1) - .5);
  const C st{160, 148, 128}, pl{226, 214, 186};
  b.mat = 4;
  for (int s = -1; s <= 1; s += 2) b.box({0, s * (W / 2 - .8), (G + z) / 2}, {L, 1.6, G - z}, st);
  b.box({0, 0, z / 2 + .02}, {L, W, -z + .04}, kStone2);
  for (int e = -1; e <= 1; e += 2) {
    Plane f{{e * (L / 2 - .3), 0, 0}, turn(kPi / 2)};
    archFill(b, f, 0, 3.8, 2.5, 1.0, G, .6, st);
    archRim(b, f, 0, 3.8, 2.5, 1.0, .3, .8, kStone);
  }
  b.mat = 255;
  b.box({0, 0, (G + H) / 2}, {L + .5, W + .5, H - G}, pl);
  b.box({0, 0, G + .05}, {L + .7, W + .7, .26}, kDarkWood);
  b.gable({0, 0, H}, L + .5, W + .5, 3.7, pl);
  roof(b, {0, 0, H}, L + 1.5, W + .5, 3.7, {150, 82, 60}, .6);
  for (int s = -1; s <= 1; s += 2) {  // half-timbering
    for (int i = 0; i <= 4; i++)
      b.box({-L / 2 - .1 + i * (L + .2) / 4, s * (W / 2 + .28), (G + H) / 2}, {.2, .12, H - G}, kDarkWood);
    for (int i = 0; i < 4; i += 3)
      b.beam({-L / 2 + i * L / 4 + .1, s * (W / 2 + .28), G + .2}, {-L / 2 + (i + 1) * L / 4, s * (W / 2 + .28), H - .1}, .08,
             kDarkWood, 4);
    for (int i = 1; i < 3; i++) {
      double x = -L / 2 + (i + .5) * L / 4;
      b.box({x, s * (W / 2 + .26), G + 1.6}, {1.1, .14, 1.2}, kWhite),
          b.box({x, s * (W / 2 + .3), G + 1.6}, {.9, .14, 1}, kGlass);
    }
    b.box({s * (L / 2 + .27), 0, H + 1.2}, {.14, 1.2, 1.4}, kDarkWood);
    for (int i = -1; i <= 1; i++) b.box({s * (L / 2 + .27), i * 3.2, (G + H) / 2}, {.12, .2, H - G}, kDarkWood);
  }
  b.box({L / 2 + 1, 0, H + 2.6}, {1.4, .18, .18}, kDarkWood);
  const double R = 3.5, y = W / 2 + 1.7,
               wz = clampv((b.w.waterZ - b.o.z) / b.s + R - .8, -1.0, 1.6);  // the wheel dips into the water
  const int n = 14;
  b.beam({0, W / 2 - .5, wz}, {0, y + 1.1, wz}, .22, kDarkWood, 6);
  for (int i = 0; i < n; i++) {
    double a = i * 2 * kPi / n, a1 = a + 2 * kPi / n;
    V3 u{std::cos(a), 0, std::sin(a)}, v{std::cos(a1), 0, std::sin(a1)}, c{0, y, wz};
    for (int s = -1; s <= 1; s += 2) {
      V3 o = c + V3{0, s * .62, 0};
      b.beam(o + u * R, o + v * R, .12, kWood, 4);
      if (i % 2 == 0) b.beam(o, o + u * R, .09, kDarkWood, 4);
    }
    b.box(c + u * (R - .15), {.75, 1.3, .08}, b.vary(kWood), Quat::axis({0, 1, 0}, -a));
  }
  double pg = b.groundAt(0, y + 1.3);
  b.box({0, y + 1.25, (pg + wz) / 2}, {.7, .5, wz - pg + .6}, kStone2);
  b.beam({-7.5, y, wz + R + .7}, {-.6, y, wz + R + .35}, .28, kWood, 4);  // flume
  for (double x : {-7.0, -4.2}) {
    double g = b.groundAt(x, y);
    for (int s = -1; s <= 1; s += 2) b.beam({x, y + s * .9, g - .4}, {x, y + s * .25, wz + R + .5}, .1, kDarkWood, 4);
  }
}
// ---- Alpine Valley ----
// Cable car along x, len long: open stations at both ends (hall 5.2 x 4.4, flown through along x) and
// portal pylons in between (6 wide, about 9 high below the beam). variant: number of pylons.
void cableCar(Build& b) {
  const double L = b.d.len ? b.d.len : 140;
  const int n = std::max(1, b.d.variant);
  const C red{198, 58, 50};
  std::vector<V3> top;
  auto station = [&](double x, int e) {
    double g = -1e9, lo = 1e9;
    for (double u : {-6., 0., 6.})
      for (double v : {-4., 0., 4.}) g = std::max(g, b.groundAt(x + u, v)), lo = std::min(lo, b.groundAt(x + u, v));
    b.box({x, 0, (g + lo - .4) / 2 + .05}, {13, 8.6, g - lo + .5}, kConcrete);
    for (int s = -1; s <= 1; s += 2) {
      for (double u : {-5.6, 0., 5.6}) b.box({x + u, s * 3.4, g + 2.6}, {.4, .4, 5}, kDarkWood);
      b.box({x - e * 1.5, s * 3.5, g + .85}, {8.6, .16, 1.4}, kWood);
      b.box({x, s * 3.4, g + 5.05}, {12.4, .4, .4}, kDarkWood);
      b.box({x - e * 3.4, s * 3.5, g + 3.4}, {4.4, .14, 1.4}, kGlass);
      b.mat = 9;
      b.cone({x - e * 3, s * 2.3, g + 5.5}, 1.1, 1.1, .16, 12, kIron, kIron);
      b.mat = 255;
    }
    for (double u : {-5.6, 0., 5.6}) b.box({x + u, 0, g + 5.1}, {.3, 7, .34}, kDarkWood);
    roof(b, {x, 0, g + 5.9}, 14.4, 8, 2.6, kDarkWood, .7);
    for (int s = -1; s <= 1; s += 2)
      panel(b, {{x + s * 5.6, 0, 0}, turn(kPi / 2)}, {{-3.6, g + 5.9}, {3.6, g + 5.9}, {0, g + 8.2}}, .16, kWood);
    top.push_back({x + e * 6, 0, g + 5.5});
  };
  station(0, 1);
  for (int i = 1; i <= n; i++) {
    double x = L * i / (n + 1), g = std::min(b.groundAt(x, -3), b.groundAt(x, 3)),
           h = std::max(b.groundAt(x, -3), b.groundAt(x, 3)) + 10;
    b.mat = 9;
    for (int s = -1; s <= 1; s += 2) {
      b.box({x, s * 3.6, g}, {1.6, 1.6, 1.2}, kConcrete);
      truss(b, {x, s * 3.6, g}, {x, s * 3.1, h}, .34, 7, kStone2, .06);
      b.box({x, s * 2.3, h + .55}, {2.4, .24, .2}, red);
    }
    b.box({x, 0, h + .25}, {.5, 7.6, .5}, red);
    b.mat = 255;
    top.push_back({x, 0, h + .7});
  }
  station(L, -1);
  b.mat = 9;
  int cab = 0;
  for (size_t i = 0; i + 1 < top.size(); i++)
    for (int s = -1; s <= 1; s += 2) {
      V3 a = top[i] + V3{0, s * 2.3, 0}, e = top[i + 1] + V3{0, s * 2.3, 0};
      double D = len(e - a), sag = D * .035;
      auto on = [&](double t) { return a + (e - a) * t - V3{0, 0, 4 * sag * t * (1 - t)}; };
      const int m = 5;
      for (int k = 0; k < m; k++) b.beam(on(double(k) / m), on(double(k + 1) / m), .045, kIron, 4);
      if (((int)i + (s > 0)) & 1) continue;  // every second span of a rope carries a cabin
      V3 p = on(s > 0 ? .4 : .62);
      C c = cab++ & 1 ? C{52, 104, 168} : red;
      b.beam(p - V3{0, 0, 1.5}, p, .06, kIron, 4);
      V3 q = p - V3{0, 0, 2.2};
      b.box(q + V3{0, 0, -.75}, {2.3, 1.7, .8}, c);
      b.box(q + V3{0, 0, .1}, {2.1, 1.55, .95}, kGlass);
      for (int j = 0; j < 4; j++) b.box(q + V3{j & 1 ? 1.05 : -1.05, j & 2 ? .77 : -.77, .1}, {.14, .14, .95}, kWhite);
      b.box(q + V3{0, 0, .68}, {2.4, 1.8, .24}, c);
    }
  b.mat = 255;
}
// Roofed timber bridge, len long: 4.4 x 3.9 inside. The deck is .4 above the origin.
void coveredBridge(Build& b) {
  const double L = b.d.len ? b.d.len : 26, W = 5, H = 4.2;
  const int n = std::max(2, (int)std::lround(L / 2.9));
  for (int s = -1; s <= 1; s += 2) {
    double g = std::min(b.groundAt(s * L / 2, -2), b.groundAt(s * L / 2, 2)) - .6;
    b.box({s * (L / 2 + .2), 0, (g + .2) / 2}, {2.6, W + 1.4, .2 - g}, kStone2);  // abutments
    b.box({s * (L / 2 + 2.4), 0, .1}, {3.2, W - .6, .3}, kStone, Quat::axis({0, 1, 0}, s * .06));
  }
  double g = b.groundAt(0, 0) - .5;
  b.cone({0, 0, g}, 1.9, 1.3, -.1 - g, 6, kStone2, kStone2);
  b.box({0, 0, -.1}, {1.8, W + .6, .5}, kStone);
  for (int s = -1; s <= 1; s += 2) b.box({0, s * (W / 2 - .3), .08}, {L, .4, .4}, kDarkWood);
  for (int i = 0; i < n * 2; i++)
    b.box({-L / 2 + (i + .5) * L / n / 2, 0, .34}, {L / n / 2 - .04, W - .1, .12}, b.vary(kWood, .1));
  for (int s = -1; s <= 1; s += 2) {
    double y = s * (W / 2 - .15);
    for (int i = 0; i <= n; i++) b.box({-L / 2 + i * L / n, y, H / 2 + .3}, {.24, .24, H - .2}, kDarkWood);
    for (int i = 0; i < n; i++) {
      double a = -L / 2 + i * L / n, e = a + L / n;
      if (i < n / 2) std::swap(a, e);
      b.beam({a, y, .5}, {e, y, H + .1}, .09, kDarkWood, 4);
      b.box({(a + e) / 2, s * (W / 2), 1.0}, {L / n - .06, .1, 1.3}, b.vary({150, 70, 52}, .08));
    }
    b.box({0, y, H + .3}, {L + .4, .28, .28}, kDarkWood);
    panel(b, {{s * (L / 2 - .05), 0, 0}, turn(kPi / 2)}, {{-W / 2, H + .4}, {W / 2, H + .4}, {0, H + 2.4}}, .14, {150, 70, 52});
  }
  for (int i = 0; i <= n; i++) b.box({-L / 2 + i * L / n, 0, H + .36}, {.2, W, .2}, kDarkWood);
  roof(b, {0, 0, H + .42}, L + 1.4, W, 2.1, kSlate, .7);
}
// Sawmill: open shed 16 x 9 along x with a clear lane 4.4 x 4 in the middle, log piles outside.
void sawmill(Build& b) {
  const double L = 16, W = 9, H = 4.3;
  level(b, L, W);
  const double z = b.low(L, W);
  b.box({0, 0, (z + .05) / 2}, {L + 1, W + 1, .05 - z}, {150, 136, 112});
  auto log = [&](V3 a, V3 e, double r) {
    b.mat = 5;
    b.beam(a, e, r, b.vary(kBark, .14), 7);
    V3 d = norm(e - a) * .04;
    b.beam(a - d, a, r * .86, kHay, 7), b.beam(e, e + d, r * .86, kHay, 7);
    b.mat = 255;
  };
  for (int s = -1; s <= 1; s += 2) {
    for (int i = 0; i <= 4; i++) {
      double x = -L / 2 + i * L / 4;
      b.box({x, s * W / 2, H / 2}, {.3, .3, H}, kDarkWood);
      b.beam({x, s * W / 2, H - 1.2}, {x, s * (W / 2 - 1.3), H + .1}, .09, kDarkWood, 4);
      if (s > 0) b.box({x, 0, H + .1}, {.24, W, .3}, kDarkWood);
    }
    b.box({0, s * W / 2, H + .05}, {L + .6, .3, .3}, kDarkWood);
    panel(b, {{s * L / 2, 0, 0}, turn(kPi / 2)}, {{-W / 2, H + .2}, {W / 2, H + .2}, {0, H + 2.8}}, .16, b.vary(kWood));
  }
  for (int i = 0; i < 8; i++) b.box({-7.0 + i * 2, W / 2 + .1, 1.4}, {1.94, .12, 2.7}, b.vary(kWood, .12));
  roof(b, {0, 0, H + .2}, L + 1.6, W, 2.8, {120, 88, 62}, .8);
  b.box({-1, -3.3, .5}, {9, 1.1, .8}, kIron);  // saw bench with a log on it
  log({-5, -3.3, 1.35}, {.4, -3.3, 1.35}, .42);
  b.mat = 9;
  b.beam({1.2, -3.35, 1.2}, {1.2, -3.25, 1.2}, .95, {200, 204, 206}, 14);
  b.mat = 255;
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < 5; i++) b.box({-4.5 + k * 4, 3.3, .22 + i * .3}, {3, 1.4, .24}, b.vary({214, 176, 118}, .08));
  for (int side = 0; side < 2; side++)
    for (int row = 0; row < 4; row++)
      for (int i = 0; i < 6 - row; i++) {
        double x = side ? 13 : -13, y = -2.4 + (i + row * .5) * .86 - 6.4, g = b.groundAt(x, y);
        const double r = b.rnd(.38, .44), x1 = x + 2.6 + b.rnd(-.3, .3), x0 = x - 2.6 + b.rnd(-.3, .3);
        log({x0, y, g + .4 + row * .74}, {x1, y, g + .4 + row * .74}, r);
      }
  b.lump({6.5, -7.6, b.groundAt(6.5, -7.6) + .1}, {2, 1.6, 1.4}, {222, 186, 124}, 16, .12, false);  // sawdust
}
// ---- Construction Site ----
// Gantry crane: girders along y, w between the legs, h below the girder; each leg frame is 6 wide.
void gantryCrane(Build& b) {
  const double W = b.d.w ? b.d.w : 28, H = b.d.h ? b.d.h : 11;
  b.mat = 9;
  for (int s = -1; s <= 1; s += 2) {
    double y = s * W / 2, g = std::min(b.groundAt(-3, y), b.groundAt(3, y));
    b.box({0, y, g + .02}, {11, .9, .3}, kConcrete);
    b.box({0, y, g + .9}, {7.6, .5, .5}, kYellow);
    for (int e = -1; e <= 1; e += 2) {
      for (double u : {2.6, 3.4}) b.beam({e * u, y - .16, g + .42}, {e * u, y + .16, g + .42}, .32, kIron, 8);
      truss(b, {e * 3.2, y, g + 1.1}, {e * 1.3, y, H}, .32, 7, kYellow, .07);
      if (e > 0) b.box({0, y, H * .74}, {3.6, .36, .4}, kYellow);
    }
    truss(b, {s * 1.3, -W / 2 - 4, H + .7}, {s * 1.3, W / 2 + 4, H + .7}, .6, 22, kYellow, .08);
    b.box({0, y * 1.0 + s * 3.9, H + .7}, {3.6, .3, 1.1}, kYellow);
  }
  const double ty = b.rnd(-.12, .12) * W;
  b.box({0, ty, H + 1.6}, {3.6, 2.6, .5}, kIron);
  b.box({0, ty - .3, H + 2.3}, {1.6, 1.4, 1}, {60, 96, 150});
  b.box({1.9, ty + 2.4, H - .9}, {1.5, 1.5, 1.8}, kWhite);  // cab below the girder
  b.box({2.3, ty + 2.4, H - .8}, {.9, 1.56, .9}, kGlass);
  const double cz = H - 3.6;
  for (int i = 0; i < 4; i++)
    b.beam({i & 1 ? .8 : -.8, ty + (i & 2 ? .7 : -.7), H + 1.5}, {i & 1 ? 1.0 : -1.0, ty + (i & 2 ? .9 : -.9), cz + .2}, .03,
           kIron, 4);
  b.box({0, ty, cz + .1}, {5.8, 2.2, .26}, kYellow);
  b.box({0, ty, cz - 1.35}, {6.06, 2.44, 2.6}, {40, 106, 142});
  for (int i = 0; i < 9; i++)
    for (int s = -1; s <= 1; s += 2) b.box({-2.7 + i * .67, ty + s * 1.24, cz - 1.35}, {.26, .08, 2.3}, {52, 122, 160});
}
// Concrete plant: mixer tower on legs with a drive-through 4.4 x 4.2 along y, two silos, and a conveyor
// along +x rising from the aggregate bins (len away); below its upper half there is 4 and more to pass.
void concretePlant(Build& b) {
  const double L = b.d.len ? b.d.len : 20, G = 4.5;
  const C blue{64, 108, 150};
  const double z = b.low(6, 6);
  b.mat = 9;
  for (int i = 0; i < 4; i++) {
    double x = i & 1 ? 2.5 : -2.5, y = i & 2 ? 2.2 : -2.2;
    b.box({x, y, (G + z) / 2}, {.4, .4, G - z}, kIron);
    b.box({x, y, 0}, {1, 1, .5}, kConcrete);
  }
  for (int s = -1; s <= 1; s += 2)
    b.beam({s * 2.5, -2.2, .6}, {s * 2.5, 2.2, G - .2}, .07, kIron, 4),
        b.beam({s * 2.5, 2.2, .6}, {s * 2.5, -2.2, G - .2}, .07, kIron, 4);
  b.box({0, 0, G + .1}, {5.8, 5.2, .3}, kIron);
  b.box({0, 0, G + 2.1}, {5.2, 4.6, 3.7}, {206, 208, 206});
  for (int i = 0; i < 7; i++)
    for (int s = -1; s <= 1; s += 2) b.box({-2.25 + i * .75, s * 2.33, G + 2.1}, {.14, .1, 3.6}, {184, 188, 188});
  b.box({0, 0, G + 3.4}, {5.3, 4.72, .8}, blue);
  b.box({0, -2.36, G + 1.7}, {1.6, .1, 1}, kGlass);
  b.box({0, 0, G + 5}, {3.6, 3.4, 2.2}, blue);
  b.box({0, 0, G + 6.2}, {4.2, 4, .22}, kIron);
  for (int s = -1; s <= 1; s += 2) {  // cement silos
    double x = -5.2, y = s * 2.1, g = b.groundAt(x, y);
    for (int i = 0; i < 4; i++)
      b.beam({x + (i & 1 ? 1.1 : -1.1), y + (i & 2 ? 1.1 : -1.1), g - .3},
             {x + (i & 1 ? 1.1 : -1.1), y + (i & 2 ? 1.1 : -1.1), 4.6}, .12, kIron, 4);
    b.cone({x, y, 2.6}, .3, 1.7, 2, 12, kConcrete, kConcrete);
    for (int i = 0; i < 3; i++) b.cone({x, y, 4.6 + i * 2.2}, 1.7, 1.7, 2.2, 12, i == 1 ? blue : C{222, 222, 218}, kWhite);
    b.cone({x, y, 11.2}, 1.7, .4, .8, 12, kConcrete, kConcrete);
    b.beam({x, y, 12}, {-.8, s * .6, G + 6.1}, .14, kIron, 5);
  }
  V3 lo{L, 0, b.groundAt(L, 0) + 1.4}, hi{1.2, 0, G + 6.9};
  truss(b, lo, hi, .55, std::max(6, int(L / 1.4)), kYellow, .07);
  b.box({.3, 0, G + 7.2}, {2.4, 1.8, 2}, blue);
  V3 up{0, 0, .62};
  b.beam(lo + up - V3{0, 0, .1}, hi + up - V3{0, 0, .1}, .42, {52, 52, 56}, 4);
  for (double t : {.3, .62}) {
    V3 p = lo + (hi - lo) * t;
    double g = b.groundAt(p.x, 0);
    for (int s = -1; s <= 1; s += 2) b.beam({p.x, s * 2.4, g - .3}, {p.x, s * .5, p.z - .5}, .13, kIron, 4);
    b.box({p.x, 0, p.z - .7}, {.2, 1.6, .2}, kIron);
  }
  b.mat = 8;
  for (int i = 0; i < 4; i++) {  // aggregate bins
    double y = (i - 1.5) * 3.4, g = b.groundAt(L + 3.5, y);
    if (i) b.box({L + 3.5, y - 1.7, g + .4}, {4.6, .3, 3.4}, kConcrete);
    static const C k[] = {{188, 164, 120}, {132, 130, 128}, {168, 160, 148}, {110, 100, 92}};
    b.mat = 1;
    b.cone({L + 3.8, y, g - .1}, 1.75, .25, 1.7, 9, k[i], k[i], {}, false);
    b.mat = 8;
  }
  double lo5 = 1e9, hi5 = -1e9;
  for (double y : {-6.8, -3.4, 0., 3.4, 6.8})
    lo5 = std::min(lo5, b.groundAt(L + 5.9, y)), hi5 = std::max(hi5, b.groundAt(L + 5.9, y));
  b.box({L + 5.9, 0, (lo5 - .4 + hi5 + 2.1) / 2}, {.3, 13.6, hi5 - lo5 + 2.5}, kConcrete);
  b.mat = 255;
}
// Half-built viaduct along x: hammerhead piers h high, len apart; the deck ends in the air behind each.
// Between the pier legs 3.6 x h-2.4 along x.
void bridgePier(Build& b) {
  const double L = b.d.len ? b.d.len : 20, H = b.d.h ? b.d.h : 8.5;
  b.mat = 8;
  for (int k = 0; k < 3; k++) {
    double x = (k - 1) * L / 2, g = std::min(b.groundAt(x, -2.3), b.groundAt(x, 2.3)), h = k == 2 ? H - 2.6 : H;
    b.box({x, 0, g + .05}, {3, 7.4, .5}, kConcrete);
    for (int s = -1; s <= 1; s += 2) {
      b.box({x, s * 2.4, (g + h - 1) / 2}, {1.1, 1.2, h - 1 - g}, b.vary(kConcrete));
      for (int i = 0; i < 4 && k == 2; i++)
        b.beam({x + (i & 1 ? .4 : -.4), s * 2.4 + (i & 2 ? .4 : -.4), h - 1.1},
               {x + (i & 1 ? .44 : -.44), s * 2.4 + (i & 2 ? .44 : -.44), h + .6}, .035, {150, 84, 56}, 4);
    }
    if (k == 2) continue;
    b.box({x, 0, h - .6}, {1.5, 6.2, 1.1}, b.vary(kConcrete));
    for (int s = -1; s <= 1; s += 2) b.box({x, s * 1.4, h + .06}, {.7, .7, .22}, kIron);
  }
  const double x0 = -L / 2 - 4, x1 = 4.5;
  for (int s = -1; s <= 1; s += 2) {
    b.box({(x0 + x1) / 2, s * 1.4, H + .75}, {x1 - x0, .7, 1.2}, kConcrete);
    b.box({(x0 + x1) / 2 - 1.2, s * 2.75, H + 2.1}, {x1 - x0 - 2.4, .24, .9}, b.vary(kConcrete));
  }
  b.box({(x0 + x1) / 2 - .6, 0, H + 1.5}, {x1 - x0 - 1.2, 5.9, .34}, b.vary(kConcrete));
  for (int i = 0; i < 12; i++)
    b.beam({x1 - 1.3, -2.7 + i * .49, H + 1.5}, {x1 + .2 + b.rnd(-.2, .2), -2.7 + i * .49, H + 1.5 + b.rnd(-.1, .1)}, .03,
           {150, 84, 56}, 4);
  b.mat = 255;
}
// ---- Lighthouse Island ----
void quay(Build& b) {  // pier len x width; its top is at height 0, the piles stand on the sea bed
  const double L = b.d.len ? b.d.len : 40, W = b.d.w ? b.d.w : 12;
  b.mat = 8;
  b.box({0, 0, -.4}, {L, W, .8}, kConcrete);
  for (int s = -1; s <= 1; s += 2) {
    b.box({0, s * (W / 2 - .15), .12}, {L, .4, .3}, kStone);
    for (double x = -L / 2 + 1; x <= L / 2 - .9; x += (L - 2) / std::max(1.0, std::round((L - 2) / 5.5))) {
      double g = b.groundAt(x, s * (W / 2 - .8));
      if (g < -.8) b.cone({x, s * (W / 2 - .8), g - .5}, .42, .42, -g - .2, 7, kStone2, kStone2);
      b.mat = 9;
      b.cone({x + .8, s * (W / 2 - .7), 0}, .22, .3, .55, 7, kIron, kIron);
      b.cone({x, s * (W / 2 + .16), -1.0}, .4, .4, .7, 8, {40, 40, 44}, kIron);
      b.mat = 8;
    }
  }
  b.mat = 255;
}
// Harbour crane: portal 6.4 x 5.6 (both ways), slewing house and jib. variant 1 turns the jib the other way.
void harbourCrane(Build& b) {
  const double P = 6.2;
  const C c = b.d.seed & 1 ? C{208, 74, 48} : C{58, 110, 160};
  b.mat = 9;
  for (int i = 0; i < 4; i++) {
    double x = i & 1 ? 4 : -4, y = i & 2 ? 4 : -4;
    b.box({x, y, .35}, {2, .8, .7}, kIron);
    b.beam({x, y, .6}, {x * .8, y * .8, P}, .42, c, 6, .34);
  }
  for (int s = -1; s <= 1; s += 2) b.box({0, s * 3.2, P + .1}, {7.4, .8, .9}, c), b.box({s * 3.2, 0, P + .1}, {.8, 7.4, .9}, c);
  b.box({0, 0, P + .7}, {5.6, 5.6, .4}, kIron);
  b.cone({0, 0, P + .9}, 1.7, 1.5, 1.6, 12, kStone2, kIron);
  Quat r = turn(b.d.variant == 1 ? 2.3 : .55);
  auto A = [&](double x, double y, double z) { return r.rot({x, y, z}); };
  b.box(A(-.8, 0, P + 4), {6, 3.6, 3}, c, r);
  b.box(A(-3.4, 0, P + 3.6), {1.6, 3.8, 2.4}, kStone2, r);
  b.box(A(2.1, 1.2, P + 4.4), {1.5, 1.6, 1.7}, kGlass, r);
  b.box(A(-.8, 0, P + 5.6), {6.3, 3.9, .24}, kIron, r);
  V3 foot = A(2, -.5, P + 4.2), tip = A(17, -.5, P + 17), mast = A(-1.6, -.5, P + 11);
  truss(b, foot, tip, .5, 13, c, .08);
  truss(b, A(-1.6, -.5, P + 5.6), mast, .4, 5, c, .07);
  b.beam(mast, foot + (tip - foot) * .7, .05, kIron, 4);
  b.beam(mast, tip, .05, kIron, 4);
  b.beam(mast, A(-3.6, -.5, P + 5.4), .06, kIron, 4);
  V3 hook = tip - V3{0, 0, 9};
  b.beam(hook, tip, .04, kIron, 4);
  b.box(hook, {.5, .5, .8}, kYellow);
  b.mat = 255;
}
// Boathouse over the water, len x 8: 5.6 x 4.6 above the origin (the water) along x.
void boathouse(Build& b) {
  const double L = b.d.len ? b.d.len : 14, W = 8, H = 5;
  const C red{172, 62, 50};
  for (int s = -1; s <= 1; s += 2) {
    for (int i = 0; i <= 4; i++) {
      double x = -L / 2 + i * L / 4, g = std::min(b.groundAt(x, s * W / 2) - .5, -.4);
      b.beam({x, s * (W / 2 - .15), g}, {x, s * (W / 2 - .15), H}, .2, kDarkWood, 6);
      if (s > 0) b.box({x, 0, H}, {.24, W, .28}, kWhite);
    }
    for (int i = 0; i < 12; i++)
      b.box({-L / 2 + (i + .5) * L / 12, s * W / 2, H / 2 + .6}, {L / 12 - .02, .14, H - 1}, b.vary(red, .05));
    b.box({0, s * (W / 2 - .8), .75}, {L, 1.1, .16}, kWood);  // walkways inside
    b.box({0, s * (W / 2 + .06), H}, {L + .3, .2, .3}, kWhite);
    for (double x : {-L / 4, L / 4})
      b.box({x, s * W / 2, 2.8}, {1.3, .26, 1.1}, kWhite), b.box({x, s * W / 2, 2.8}, {1.1, .32, .9}, kGlass);
    Plane f{{s * L / 2, 0, 0}, turn(kPi / 2)};
    panel(b, f, {{-W / 2, H}, {W / 2, H}, {0, H + 3.2}}, .2, red);
    for (int k = -1; k <= 1; k += 2) {
      panel(b, f, {{k * W / 2, .8}, {k * 2.85, .8}, {k * 2.85, H}, {k * W / 2, H}}, .2, red);
      b.box({s * L / 2, k * 2.86, H / 2 + .4}, {.32, .2, H - .8}, kWhite);
    }
    b.box({s * L / 2, 0, H + .02}, {.32, W + .2, .28}, kWhite);
    b.box({s * (L / 2 + .06), 0, H + 1.5}, {.2, 1, 1}, kWhite);
  }
  roof(b, {0, 0, H + .1}, L + 1.2, W, 3.2, kSlate, .6);
}
void windTurbine(Build& b) {  // hub at height h (default 34), blades 15 long
  const double H = b.d.h ? b.d.h : 34, R = 15, z = b.low(4, 4);
  b.mat = 8;
  b.cone({0, 0, z}, 3.2, 2.6, .5 - z, 10, kConcrete, kConcrete);
  b.mat = 9;
  for (int i = 0; i < 5; i++)
    b.cone({0, 0, .4 + i * (H - .8) / 5}, 1.5 - .16 * i, 1.34 - .16 * i, (H - .8) / 5, 10, i == 1 ? C{222, 92, 72} : kWhite,
           kWhite);
  b.box({1.5, 0, 1.6}, {.2, 1, 2}, kIron);
  b.box({-.5, 0, H + .3}, {5.2, 1.9, 2}, kWhite);
  b.cone({2.1, 0, H + .3}, 1.0, .3, 1.7, 10, kWhite, kWhite, Quat::axis({0, 1, 0}, kPi / 2));
  double a0 = b.rnd() * 2;
  for (int i = 0; i < 3; i++) {
    double a = a0 + i * 2 * kPi / 3;
    Quat r = Quat::axis({1, 0, 0}, a);
    auto sec = [&](double s, double w, double t) {
      std::vector<V3> p;
      for (auto [u, v] : {P2{-t, -w * .35}, {t, -w * .35}, {t, w * .3}, {0, w * .65}, {-t, w * .3}})
        p.push_back(V3{2.9, 0, H + .3} + r.rot({u, v, s}));
      return p;
    };
    b.loft(sec(.3, .8, .3), sec(3.4, 1.7, .18), kWhite, kWhite);
    b.loft(sec(3.4, 1.7, .18), sec(R - 2.6, .85, .09), kWhite, kWhite);
    b.loft(sec(R - 2.6, .85, .09), sec(R, .3, .04), {214, 62, 50}, {214, 62, 50});
  }
  b.mat = 255;
}
// Ruined temple, 26 x 13 along x: cella doors 4 x 5 on the axis, 2.9 between the columns.
void temple(Build& b) {
  const double L = 26, W = 13, H = 7.2;
  level(b, L, W);
  const double z = b.low(L + 3, W + 3), f = 1.05;
  const C c{226, 216, 194};
  for (int i = 0; i < 3; i++)
    b.box({0, 0, (z + (i + 1) * .35) / 2}, {L + 3 - i * .9, W + 3 - i * .9, (i + 1) * .35 - z}, b.vary(c, .05));
  const int nx = 7, ny = 3;
  auto column = [&](double x, double y, double part) {
    b.box({x, y, f + .12}, {1.25, 1.25, .26}, c);
    double h = H * part;
    for (double u = 0; u < h - .1; u += 1.45) {
      double t = std::min(1.45, h - u);
      const C k = b.vary(c, .05);
      b.cone({x + (part < 1 ? b.rnd(-.05, .05) : 0), y, f + .25 + u}, .56 - u * .018, .56 - (u + t) * .018, t, 10, k, c);
    }
    if (part < 1) return;
    b.cone({x, y, f + .25 + H}, .44, .74, .36, 10, c, c);
    b.box({x, y, f + .74 + H}, {1.4, 1.4, .28}, c);
  };
  const double top = f + H + .88, sx = (L - 1.6) / nx, sy = (W - 1.6) / ny;
  auto whole = [&](double x, double y) { return x < 4.5 && !(y < 0 && x > -4.5); };  // the far corner has collapsed
  for (int i = 0; i <= nx; i++)
    for (int j = 0; j <= ny; j++) {
      if (i && i < nx && j && j < ny) continue;
      double x = -L / 2 + .8 + i * sx, y = -W / 2 + .8 + j * sy;
      column(x, y, whole(x, y) ? 1 : b.rnd(.12, .75));
      if (i < nx && (j == 0 || j == ny) && whole(x, y) && whole(x + sx, y))
        b.box({x + sx / 2, y, top + .5}, {sx, 1.1, 1}, b.vary(c, .05));
      if (j < ny && i == 0) b.box({x, y + sy / 2, top + .5}, {1.1, sy, 1}, b.vary(c, .05));
    }
  Plane g{{-L / 2 + .8, 0, 0}, turn(kPi / 2)};
  b.box({-L / 2 + .8, 0, top + 1.12}, {1.7, W + .6, .3}, c);
  panel(b, g, {{-W / 2, top + 1.25}, {W / 2, top + 1.25}, {0, top + 3.5}}, .9, b.vary(c));
  for (int s = -1; s <= 1; s += 2)
    panel(b, g, {{s * (W / 2 + .4), top + 1.2}, {s * (W / 2 + .4), top + 1.5}, {0, top + 3.9}, {0, top + 3.5}}, 1.5, c);
  const double cl = 14, cw = 6.4;  // cella
  const C k{204, 190, 162};
  for (int s = -1; s <= 1; s += 2)
    wall(b, {-cl / 2 - 1, s * cw / 2, f}, {cl / 2 - 1, s * cw / 2, f}, 6, .7, k, {{cl / 2 + 2, 2.8, 0, 3.6}}, .55);
  wall(b, {-cl / 2 - 1, -cw / 2, f}, {-cl / 2 - 1, cw / 2, f}, 6.4, .7, k, {{cw / 2, 4, 0, 5}}, .12);
  wall(b, {cl / 2 - 1, -cw / 2, f}, {cl / 2 - 1, cw / 2, f}, 5.6, .7, k, {{cw / 2, 4, 0, 5}}, .5);
  for (int i = 0; i < 9; i++) {  // fallen drums
    double x = b.rnd(3, L / 2 + 5), y = -b.rnd(W / 2 + .5, W / 2 + 5), gz = b.groundAt(x, y);
    if (i % 3 == 2) {
      const double lean = b.rnd(-.3, .3);
      const Quat r = turn(b.rnd() * 3) * Quat::axis({1, 0, 0}, lean);
      const C k = b.vary(c);
      b.box({x, y, gz + .3}, {b.rnd(1.4, 2.6), 1, .9}, k, r);
      continue;
    }
    double a = b.rnd() * 6.28;
    V3 d{std::cos(a) * .7, std::sin(a) * .7, 0};
    b.beam(V3{x, y, gz + .42} - d, V3{x, y, gz + .42} + d, .52, b.vary(c), 10);
  }
}
void radioMast(Build& b) {  // guyed lattice mast, height h (default 46), hut and dishes at the foot
  const double H = b.d.h ? b.d.h : 46, g0 = b.low(3, 3);
  b.mat = 8;
  b.box({0, 0, (g0 + .5) / 2}, {2.4, 2.4, .5 - g0}, kConcrete);
  b.mat = 9;
  const int n = 6;
  for (int i = 0; i < n; i++)
    truss(b, {0, 0, .5 + i * (H - .5) / n}, {0, 0, .5 + (i + 1) * (H - .5) / n}, .55, 5, i & 1 ? kWhite : C{212, 58, 46}, .07);
  b.beam({0, 0, H}, {0, 0, H + 5}, .09, kWhite, 5);
  b.lump({0, 0, H + 5.1}, {.25, .25, .25}, {240, 60, 50}, 10, .1);
  for (int i = 0; i < 3; i++) {
    double a = i * 2 * kPi / 3 + .4;
    for (double t : {.5, .95}) {
      double R = 10 + 10 * t, x = R * std::cos(a), y = R * std::sin(a), g = b.groundAt(x, y);
      b.beam({0, 0, H * t}, {x, y, g}, .04, kIron, 4);
      b.box({x, y, g}, {1, 1, .8}, kConcrete);
    }
    Quat r = turn(a + .5);
    b.cone(r.rot({.7, 0, H * .72 + i * 2}), .25, 1.1, .5, 10, kWhite, {214, 214, 210}, r * Quat::axis({0, 1, 0}, kPi / 2));
  }
  b.mat = 255;
  double x = 6, y = -4, g = b.groundAt(x, y);
  b.box({x, y, g + 1}, {4.4, 3.2, 3.4}, kWhite);
  b.box({x, y, g + 2.85}, {5, 3.8, .3}, kIron);
  b.box({x - 2.2, y, g + 1.2}, {.14, 1, 2.1}, {70, 104, 92});
}
}  // namespace
void addLandmarks(std::map<std::string, PropFn>& m) {
  std::map<std::string, PropFn> n{{"church", church},
                                  {"town_hall", townHall},
                                  {"arcade", arcade},
                                  {"statue", statue},
                                  {"cafe", cafe},
                                  {"lamp", lamp},
                                  {"bench", bench},
                                  {"village_church", villageChurch},
                                  {"graveyard", graveyard},
                                  {"lychgate", lychgate},
                                  {"market_cross", marketCross},
                                  {"watermill", watermill},
                                  {"cable_car", cableCar},
                                  {"covered_bridge", coveredBridge},
                                  {"sawmill", sawmill},
                                  {"gantry_crane", gantryCrane},
                                  {"concrete_plant", concretePlant},
                                  {"bridge_pier", bridgePier},
                                  {"quay", quay},
                                  {"harbour_crane", harbourCrane},
                                  {"boathouse", boathouse},
                                  {"wind_turbine", windTurbine},
                                  {"temple", temple},
                                  {"radio_mast", radioMast}};
  m.insert(n.begin(), n.end());
}
}  // namespace fpv
