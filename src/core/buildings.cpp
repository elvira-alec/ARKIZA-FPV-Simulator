// Large and dense structures: the castle ruin, the building site and the old town.
#include "scenery_build.h"
namespace fpv {
namespace {
const C kCon{166, 164, 160}, kCon2{146, 146, 146}, kSteel{104, 112, 124}, kRust{150, 84, 56}, kPlank{196, 158, 104},
    kYellow{236, 178, 44}, kOrange{232, 112, 44}, kBrick{162, 94, 74};
Quat yawQ(double a) { return Quat::axis({0, 0, 1}, a); }
// Floor with a square hole; fly up or down through it.
void slab(Build& b, double x0, double y0, double x1, double y1, double z, double th, C c, double hx = 0, double hy = 0,
          double hw = 0) {
  auto put = [&](double a, double e, double f, double g) {
    if (f - a > .05 && g - e > .05) b.box({(a + f) / 2, (e + g) / 2, z - th / 2}, {f - a, g - e, th}, b.vary(c, .04));
  };
  if (hw <= 0) return put(x0, y0, x1, y1);
  put(x0, y0, hx - hw / 2, y1);
  put(hx + hw / 2, y0, x1, y1);
  put(hx - hw / 2, y0, hx + hw / 2, hy - hw / 2);
  put(hx - hw / 2, hy + hw / 2, hx + hw / 2, y1);
}
void ring(Build& b, V3 o, double r, int n, double h, double th, C c, uint32_t open, double doorW, double doorH, double ragged,
          double foot) {
  for (int i = 0; i < n; i++) {
    double a = 2 * kPi * i / n, e = 2 * kPi * (i + 1) / n;
    V3 A = o + V3{r * std::cos(a), r * std::sin(a), 0}, B = o + V3{r * std::cos(e), r * std::sin(e), 0};
    std::vector<Hole> q;
    if (open >> i & 1) q.push_back({len(B - A) / 2, doorW, 0, doorH});
    if (h > 7 && i % 2) q.push_back({len(B - A) / 2, .95, h * .55, h * .55 + 2});
    wall(b, A, B, h, th, c, q, ragged, foot);
  }
}
struct Room {
  double x0, y0, x1, y1;
  double w() const { return x1 - x0; }
  double h() const { return y1 - y0; }
  double area() const { return w() * h(); }
};
struct Part {  // a wall line of the plan
  bool vert;
  double c, a, b;
  bool outer;
};
void splitRooms(Build& b, Room r, std::vector<Room>& rooms, std::vector<Part>& parts, int depth) {
  double mn = std::min(r.w(), r.h()), mx = std::max(r.w(), r.h()), stop = b.rnd(38, 230);
  if (mx < 9.5 || (depth > 2 && r.area() < stop && mx / mn < 3.2)) {
    rooms.push_back(r);
    return;
  }
  bool vert = mx / mn > 1.35 ? r.w() > r.h() : b.rnd() > .5;
  if ((vert ? r.w() : r.h()) < 9.5) vert = !vert;
  double lo = vert ? r.x0 : r.y0, L = vert ? r.w() : r.h(), c = lo + clampv(L * b.rnd(.28, .72), 4.6, L - 4.6);
  parts.push_back(vert ? Part{true, c, r.y0, r.y1, false} : Part{false, c, r.x0, r.x1, false});
  Room p = r, q = r;
  (vert ? p.x1 : p.y1) = c;
  (vert ? q.x0 : q.y0) = c;
  splitRooms(b, p, rooms, parts, depth + 1);
  splitRooms(b, q, rooms, parts, depth + 1);
}
// Big ruined castle. The plan is cut into rooms of very different size; every dividing wall gets at
// least one opening, so all rooms are connected.
void greatRuin(Build& b) {
  const double L = b.d.len ? b.d.len : 78, W = b.d.w ? b.d.w : 58, z = b.low(L, W) - .3;
  const C c1{178, 168, 148}, c2{164, 154, 136};
  std::vector<Room> rooms;
  std::vector<Part> parts{{true, -L / 2, -W / 2, W / 2, true},
                          {true, L / 2, -W / 2, W / 2, true},
                          {false, -W / 2, -L / 2, L / 2, true},
                          {false, W / 2, -L / 2, L / 2, true}};
  splitRooms(b, {-L / 2, -W / 2, L / 2, W / 2}, rooms, parts, 0);
  std::vector<V3> doors;
  for (size_t k = 0; k < parts.size(); k++) {
    auto& p = parts[k];
    std::vector<double> j{p.a, p.b};
    for (auto& q : parts)
      if (q.vert != p.vert && (std::fabs(q.a - p.c) < .01 || std::fabs(q.b - p.c) < .01) && q.c > p.a + .1 && q.c < p.b - .1)
        j.push_back(q.c);
    std::sort(j.begin(), j.end());
    size_t best = 0;
    for (size_t i = 0; i + 1 < j.size(); i++)
      if (j[i + 1] - j[i] > j[best + 1] - j[best]) best = i;
    std::vector<Hole> h;
    double H = p.outer ? 7.5 : b.rnd(5.2, 9);
    for (size_t i = 0; i + 1 < j.size(); i++) {
      double u = j[i] - p.a, S = j[i + 1] - j[i];
      if (S < 2.9) continue;
      if (i == best || b.rnd() < .6) {
        double w = std::min(b.rnd(2.4, 3.8), S - 1.4), x = u + .7 + w / 2 + (S - 1.4 - w) * b.rnd();
        h.push_back({x, w, z, b.rnd(3, 4.2)});
        doors.push_back(p.vert ? V3{p.c, p.a + x, 0} : V3{p.a + x, p.c, 0});
      }
      if (S > 5 && b.rnd() < .5) h.push_back({u + S * b.rnd(.25, .75), b.rnd(1.2, 2.2), 4.5, 6.4});  // hole high up
    }
    V3 A = p.vert ? V3{p.c, p.a, 0} : V3{p.a, p.c, 0}, B = p.vert ? V3{p.c, p.b, 0} : V3{p.b, p.c, 0};
    wall(b, A, B, H, p.outer ? 1.2 : .7, k & 1 ? c1 : c2, h, p.outer ? .3 : b.rnd(.04, .5), z);
  }
  size_t court = 0;
  for (size_t i = 0; i < rooms.size(); i++)
    if (rooms[i].area() > rooms[court].area()) court = i;
  int towers = 0;
  for (size_t i = 0; i < rooms.size(); i++) {
    Room r = rooms[i];
    double cx = (r.x0 + r.x1) / 2, cy = (r.y0 + r.y1) / 2, mn = std::min(r.w(), r.h()), mx = std::max(r.w(), r.h());
    auto nearDoor = [&](double x, double y, double d) {
      for (auto& q : doors)
        if (std::hypot(q.x - x, q.y - y) < d) return true;
      return false;
    };
    slab(b, r.x0, r.y0, r.x1, r.y1, .06, .5, i % 3 ? C{150, 142, 124} : C{136, 134, 110});
    if (i == court) {  // open yard with a broken fountain and a colonnade
      b.cone({cx, cy, 0}, 1.8, 1.7, .7, 8, kStone, kStone2);
      b.cone({cx, cy, .7}, .4, .3, 1.5, 6, kStone, kStone);
      for (double x = r.x0 + 2.4; x < r.x1 - 1.8; x += 3)
        if (b.rnd() > .2) b.cone({x, r.y0 + 2.4, 0}, .34, .3, b.rnd(1.2, 4.6), 7, c1, c2);
      continue;
    }
    double t = b.rnd();
    if (mx / mn > 2 && mn < 8) {  // passage with ribs overhead
      bool alongX = r.w() > r.h();
      for (double u = (alongX ? r.x0 : r.y0) + 1.6; u < (alongX ? r.x1 : r.y1) - 1; u += 3.1) {
        if (b.rnd() < .15) continue;
        double h = 3.4;
        V3 A = alongX ? V3{u, r.y0, h} : V3{r.x0, u, h}, B = alongX ? V3{u, r.y1, h} : V3{r.x1, u, h},
           M = alongX ? V3{u, cy, h + 1.5} : V3{cx, u, h + 1.5};
        b.beam(A, M, .22, c2, 5);
        b.beam(B, M, .22, c2, 5);
      }
    } else if (r.area() > 105) {  // hall: columns, some fallen, with arches between them
      bool alongX = r.w() > r.h();
      double lo = (alongX ? r.x0 : r.y0) + 2.6, hi = (alongX ? r.x1 : r.y1) - 2.4, off = mn * .24;
      for (int s = -1; s <= 1; s += 2) {
        V3 prev;
        bool have = false;
        for (double u = lo; u < hi; u += 4.1) {
          V3 p = alongX ? V3{u, cy + s * off, 0} : V3{cx + s * off, u, 0};
          bool up = b.rnd() > .22 && !nearDoor(p.x, p.y, 1.8);
          if (up) b.cone(p, .48, .4, 4.8, 8, c1, c2);
          if (up && have) {
            V3 m = (p + prev) * .5;
            b.beam({prev.x, prev.y, 4.5}, {m.x, m.y, 5.6}, .25, c2, 5);
            b.beam({p.x, p.y, 4.5}, {m.x, m.y, 5.6}, .25, c2, 5);
          }
          prev = p;
          have = up;
        }
      }
    } else if (t < .3 && towers < 4 && mn > 5) {  // tower shaft above the room, open at the top
      towers++;
      double T = b.rnd(14, 21), g = 5.2, o = .35;
      Room q{r.x0 + o, r.y0 + o, r.x1 - o, r.y1 - o};
      auto win = [&](double S) { return std::vector<Hole>{{S * .5, 1.7, 1.8, 4.2}, {S * .5, 1.5, 7, 9}}; };
      double h = T - g;
      wall(b, {q.x0, q.y0, g}, {q.x1, q.y0, g}, h, .6, c1, win(q.w()), .1);
      wall(b, {q.x0, q.y1, g}, {q.x1, q.y1, g}, h, .6, c2, win(q.w()), .5);
      wall(b, {q.x0, q.y0, g}, {q.x0, q.y1, g}, h, .6, c2, win(q.h()), .15);
      wall(b, {q.x1, q.y0, g}, {q.x1, q.y1, g}, h, .6, c1, win(q.h()), .35);
      slab(b, r.x0, r.y0, r.x1, r.y1, g, .35, c2, cx, cy, 2.8);
    } else if (t < .62) {  // upper floor, partly there
      double hw = std::min(mn - 1.6, b.rnd(2.2, 3.6)),
             hx = clampv(cx + b.rnd(-1, 1) * r.w() * .2, r.x0 + hw / 2 + .5, r.x1 - hw / 2 - .5);
      slab(b, r.x0, r.y0, b.rnd() < .4 ? cx + hw * .5 : r.x1, r.y1, 4.35, .3, C{150, 128, 98}, hx, cy, hw);
    } else if (t < .8) {  // roof beams only
      for (double x = r.x0 + 1.2; x < r.x1 - .6; x += 1.9)
        if (b.rnd() > .25) b.beam({x, r.y0, 4.7}, {x + b.rnd(-.4, .4), r.y1, b.rnd() < .2 ? 1.2 : 4.7}, .14, kDarkWood, 5);
    }
    if (mn > 6.5 && r.area() < 160)  // cut corners make odd-shaped rooms
      for (int s = 0; s < 4; s++) {
        double x = s & 1 ? r.x1 : r.x0, y = s & 2 ? r.y1 : r.y0, k = b.rnd(1.6, 2.8);
        if (b.rnd() < .5 || nearDoor(x, y, k + 2.4)) continue;
        wall(b, {x + (s & 1 ? -k : k), y, 0}, {x, y + (s & 2 ? -k : k), 0}, b.rnd(3, 5.5), .5, c2, {}, .3, z);
      }
    for (int k = 0; k < 3; k++) {
      double x = b.rnd(r.x0 + 1, r.x1 - 1), y = b.rnd(r.y0 + 1, r.y1 - 1), s = b.rnd(.25, .65);
      if (!nearDoor(x, y, 2)) b.lump({x, y, .1}, {s, s * .8, s * .7}, b.vary(c2), 10, .25);
    }
  }
  for (int s = 0; s < 4; s++) {  // round corner towers, hollow
    V3 o{(s & 1 ? 1 : -1) * (L / 2 + 2.2), (s & 2 ? 1 : -1) * (W / 2 + 2.2), 0};
    ring(b, o, 4.6, 8, s == 1 ? 5 : b.rnd(9, 14), .8, c1, 0b10110101, 1.9, 3, .22, z);
  }
  V3 ap{L / 2, 0, 0};  // half-round chapel end
  for (int i = 0; i < 6; i++) {
    double a = -kPi / 2 + kPi * i / 6, e = a + kPi / 6;
    V3 A = ap + V3{7 * std::cos(a), 7 * std::sin(a), 0}, B = ap + V3{7 * std::cos(e), 7 * std::sin(e), 0};
    wall(b, A, B, 6.5, .7, c1, {{len(B - A) / 2, 1.6, i == 2 || i == 4 ? z : 1.6, 4.6}}, .15, z);
  }
  for (int i = 0; i < 26; i++) {
    double a = b.rnd() * 6.28, x = std::cos(a) * L * b.rnd(.56, .66), y = std::sin(a) * W * b.rnd(.6, .72), s = b.rnd(.3, .9);
    b.lump({x, y, b.groundAt(x, y) + .1}, {s, s * .8, s * .6}, b.vary(c2), 11, .25);
  }
}
// ---- building site ----
void concreteFrame(Build& b) {  // half-built block. len x w bays, variant floors
  const double bay = 4.6, F = 3.3;
  int nx = b.d.len ? (int)b.d.len : 4, ny = b.d.w ? (int)b.d.w : 3, fl = b.d.variant ? b.d.variant : 3;
  double L = nx * bay, W = ny * bay, z = b.low(L, W);
  slab(b, -L / 2 - .3, -W / 2 - .3, L / 2 + .3, W / 2 + .3, .08, .3 - z, kCon2);
  for (int f = 0; f < fl; f++) {
    bool top = f == fl - 1;
    for (int i = 0; i <= nx; i++)
      for (int j = 0; j <= ny; j++) {
        double x = -L / 2 + i * bay, y = -W / 2 + j * bay, h = top && b.rnd() < .4 ? F * .55 : F;
        b.box({x, y, f * F + h / 2}, {.4, .4, h}, b.vary(kCon, .04));
        if (top)
          for (int k = 0; k < 3; k++)
            b.beam({x - .12 + .12 * k, y + (k & 1) * .1, f * F + h}, {x - .14 + .14 * k, y + (k & 1) * .12, f * F + h + .9}, .022,
                   kRust, 4);
      }
    if (top) continue;
    for (int i = 0; i < nx; i++)
      for (int j = 0; j < ny; j++) {
        double x = -L / 2 + i * bay, y = -W / 2 + j * bay, k = b.rnd();
        if (f == fl - 2 && k < .28) {  // still formwork: joists on props
          for (int q = 0; q < 4; q++) b.box({x + .6 + q * 1.1, y + bay / 2, (f + 1) * F - .1}, {.12, bay, .16}, kPlank);
          continue;
        }
        bool hole = k > .72;
        slab(b, x, y, x + bay, y + bay, (f + 1) * F, .26, kCon, x + bay / 2, y + bay / 2, hole ? 2.3 : 0);
        if (!hole && k < .45)
          for (int q = 0; q < 2; q++)
            b.beam({x + 1.4 + q * 1.8, y + 1.3 + q, f * F}, {x + 1.4 + q * 1.8, y + 1.3 + q, (f + 1) * F - .25}, .045, kOrange,
                   5);
      }
    for (int s = -1; s <= 1; s += 2) {  // some block walls going up, edge rails elsewhere
      for (int i = 0; i < nx; i++) {
        double k = b.rnd(), x = -L / 2 + i * bay;
        V3 A{x + .2, s * W / 2, f * F}, B{x + bay - .2, s * W / 2, f * F};
        if (k < .22)
          wall(b, A, B, F - .26, .2, kBrick, {{bay / 2 - .2, 1.9, .8, 2.5}});
        else if (k < .36)
          wall(b, A, B, 1.7, .2, kBrick, {}, .7);
        else if (f)
          for (double h : {.5, 1.05}) b.beam(A + V3{0, 0, h}, B + V3{0, 0, h}, .03, kYellow, 4);
      }
      for (int j = 0; j < ny; j++) {
        double k = b.rnd(), y = -W / 2 + j * bay;
        V3 A{s * L / 2, y + .2, f * F}, B{s * L / 2, y + bay - .2, f * F};
        if (j != ny / 2 && k < .3)
          wall(b, A, B, F - .26, .2, kBrick, {{bay / 2 - .2, 1.8, .7, 2.5}});
        else if (f)
          for (double h : {.5, 1.05}) b.beam(A + V3{0, 0, h}, B + V3{0, 0, h}, .03, kYellow, 4);
      }
    }
  }
  double sx = -L / 2 + bay * .5;  // ramp stairs in one bay
  b.box({sx, -W / 2 - 1.1, F / 2}, {5.4, 1.3, .2}, kCon2, Quat::axis({0, 1, 0}, -.65));
}
void scaffold(Build& b) {  // along x, fly between the levels or lengthwise
  double L = b.d.len ? b.d.len : 10, D = 1.7, H = 2.1;
  int n = std::max(1, (int)std::lround(L / 2.5)), lv = b.d.variant ? b.d.variant : 3;
  double st = L / n;
  for (int i = 0; i <= n; i++)
    for (int s = -1; s <= 1; s += 2) {
      double x = -L / 2 + i * st, g = std::min(b.groundAt(x, s * D / 2), 0.0);
      b.beam({x, s * D / 2, g - .1}, {x, s * D / 2, lv * H + 1.1}, .04, kSteel, 5);
    }
  for (int k = 1; k <= lv; k++) {
    for (int s = -1; s <= 1; s += 2)
      for (double h : {0., 1.}) b.beam({-L / 2, s * D / 2, k * H + h}, {L / 2, s * D / 2, k * H + h}, .032, kSteel, 4);
    for (int i = 0; i < n; i++)
      if (b.rnd() < .78) b.box({-L / 2 + (i + .5) * st, 0, k * H + .05}, {st, D - .15, .07}, b.vary(kPlank, .1));
    int i = int(b.rnd() * n);
    b.beam({-L / 2 + i * st, D / 2, (k - 1) * H}, {-L / 2 + (i + 1) * st, D / 2, k * H}, .03, kYellow, 4);
  }
}
void crane(Build& b) {  // tower crane with a load on the hook
  double H = b.d.h ? b.d.h : 26, w = .85, J = b.d.len ? b.d.len : 24;
  b.box({0, 0, .3}, {4.2, 4.2, 1.2}, kCon);
  auto lattice = [&](V3 a, V3 e, double r, int n, V3 u, V3 v) {
    for (int i = 0; i < 4; i++) {
      V3 o = u * ((i & 1 ? 1 : -1) * r) + v * ((i & 2 ? 1 : -1) * r);
      b.beam(a + o, e + o, .07, kYellow, 4);
    }
    for (int i = 0; i < n; i++)
      for (int s = 0; s < 2; s++) {
        V3 p = a + (e - a) * (double(i) / n), q = a + (e - a) * (double(i + 1) / n), o = s ? u * r : v * r, t = s ? v * r : u * r;
        double g = i & 1 ? 1 : -1;
        b.beam(p + o - t * g, q + o + t * g, .04, kYellow, 4);
        b.beam(p - o + t * g, q - o - t * g, .04, kYellow, 4);
      }
  };
  lattice({0, 0, .8}, {0, 0, H}, w, 9, {1, 0, 0}, {0, 1, 0});
  b.box({0, 0, H + .3}, {2.2, 2.2, .6}, kSteel);
  b.box({1.2, -1.3, H + 1.3}, {1.6, 1.2, 1.7}, kWhite);
  lattice({1, 0, H + 1}, {J, 0, H + 1}, .5, 9, {0, 1, 0}, {0, 0, 1});
  lattice({-1, 0, H + 1}, {-8, 0, H + 1}, .5, 3, {0, 1, 0}, {0, 0, 1});
  b.box({-7, 0, H - .1}, {2, 1.4, 2.4}, kCon2);
  b.beam({0, 0, H + .6}, {0, 0, H + 5}, .14, kYellow, 5);
  b.beam({0, 0, H + 5}, {J * .75, 0, H + 1.5}, .035, kIron, 4);
  b.beam({0, 0, H + 5}, {-7, 0, H + 1.5}, .035, kIron, 4);
  double tx = J * b.rnd(.45, .9), lz = b.rnd(6, 11);
  b.beam({tx, 0, lz + 1.4}, {tx, 0, H + .5}, .03, kIron, 4);
  for (int s = -1; s <= 1; s += 2) b.beam({tx, s * 1.8, lz}, {tx, 0, lz + 1.4}, .025, kIron, 4);
  b.box({tx, 0, lz}, {.3, 5.5, .35}, kRust);
}
void containerAt(Build& b, V3 o, Quat r, C c, bool open) {
  const double L = 6.06, W = 2.6, H = 2.7, t = .09;
  const uint8_t m = b.mat;
  auto P = [&](double x, double y, double z, V3 s, C k) { b.box(o + r.rot({x, y, z}), s, k, r); };
  b.mat = 9;  // painted steel, whatever the colour. No two faces lie in the same plane, that would flicker.
  P(0, W / 2, H / 2, {L, t, H}, c);
  P(0, -W / 2, H / 2, {L, t, H}, c);
  P(0, 0, H - t, {L - .02, W - t, t}, b.vary(c));
  if (!open)
    for (int s = -1; s <= 1; s += 2) P(s * (L / 2 - .08), 0, H / 2 - .03, {t, W - t, H - .1}, b.vary(c, .1));
  else
    for (int s = -1; s <= 1; s += 2) P(L / 2 + .64, s * (W / 2 + .4), H / 2, {1.25, t, H - .2}, b.vary(c, .1));
  for (int i = -2; i <= 2; i++)
    for (int s = -1; s <= 1; s += 2) P(i * 1.15, s * (W / 2 + .06), H / 2, {.5, .06, H - .3}, b.vary(c, .08));
  b.mat = 5;
  P(0, 0, .08, {L - .06, W - t, .12}, kDarkWood);
  b.mat = m;
}
C crateColour(Build& b) {
  static const C k[] = {{184, 64, 48}, {44, 98, 142}, {58, 122, 92}, {214, 132, 48}, {120, 124, 130}};
  return k[std::min(4, int(b.rnd() * 5))];
}
void container(Build& b) { containerAt(b, {0, 0, 0}, {}, crateColour(b), b.d.variant == 0); }
void containerStack(Build& b) {  // two columns with a slot between, one bridging on top
  C c = crateColour(b);
  for (int s = -1; s <= 1; s += 2) {
    const bool open = b.rnd() < .6;
    containerAt(b, {0, s * 2.6, 0}, {}, crateColour(b), open);
    if (b.rnd() < .75) {
      const bool up = b.rnd() < .5;
      const C k = crateColour(b);
      const Quat r = yawQ(b.rnd(-.06, .06));
      containerAt(b, {b.rnd(-.8, .8), s * 2.6, 2.75}, r, k, up);
    } else
      containerAt(b, {0, s * 2.6, 2.75}, {}, c, true);
  }
  c = crateColour(b);
  containerAt(b, {b.rnd(-1, 1), 0, 5.5}, yawQ(kPi / 2), c, true);
}
void tubeWalls(Build& b, V3 o, double r, double L, int n, C c) {  // concrete pipe along x
  for (int i = 0; i < n; i++) {
    double a = 2 * kPi * (i + .5) / n, w = 2 * (r + .16) * std::tan(kPi / n);
    b.box(o + V3{0, (r + .08) * std::cos(a), (r + .08) * std::sin(a)}, {L, .16, w}, b.vary(c, .04), Quat::axis({1, 0, 0}, a));
  }
}
void pipeGate(Build& b) {  // one large culvert ring; opening w x h
  double r = b.d.w / 2 * 1.04;
  tubeWalls(b, {0, 0, b.d.h / 2}, r, b.d.len ? b.d.len : 4, 12, kCon);
  for (int s = -1; s <= 1; s += 2) b.box({0, s * r * .95, .1}, {1.6, .5, .8}, kDarkWood);
}
void pipeStack(Build& b) {
  double r = .82, d = 2 * r + .36, h = d * .866, L = 5;
  for (int i = -1; i <= 1; i++) tubeWalls(b, {0, i * d, r + .16}, r, L, 8, kCon);
  for (int s = -1; s <= 1; s += 2) tubeWalls(b, {b.rnd(-.3, .3), s * d / 2, r + .16 + h}, r, L, 8, kCon2);
}
void excavator(Build& b) {
  C y = kYellow;
  for (int s = -1; s <= 1; s += 2) b.box({0, s * 1.05, .45}, {3.6, .55, .9}, kIron);
  Quat r = yawQ(b.rnd(-.8, .8));
  b.box({0, 0, 1.05}, {2, 1.6, .3}, kIron);
  b.box(r.rot({-.5, 0, 1.9}), {2.8, 2.3, 1.3}, y, r);
  b.box(r.rot({.7, .65, 2.4}), {1.3, 1, 1.7}, kGlass, r);
  V3 a = r.rot({.9, -.3, 1.8}), e = r.rot({3.6, -.3, 4.8}), f = r.rot({5.6, -.3, 2.7}), g = r.rot({5.1, -.3, 1.2});
  b.beam(a, e, .26, y, 4, .2);
  b.beam(e, f, .2, y, 4, .15);
  b.beam(f, g, .13, kIron, 4);
  b.box(g, {.9, 1.1, .9}, kIron, r * Quat::axis({0, 1, 0}, .5), .6);
}
void truck(Build& b) {
  for (double x : {-2.2, -1.1, 2.1})
    for (int s = -1; s <= 1; s += 2) b.cone({x, s * 1.05 - .2, .5}, .5, .5, .4, 8, kIron, kIron, Quat::axis({1, 0, 0}, -kPi / 2));
  b.box({0, 0, .95}, {6.6, 1.1, .35}, kIron);
  b.box({2.4, 0, 2}, {1.7, 2.3, 1.9}, kOrange);
  b.box({3.2, 0, 2.4}, {.15, 2, .8}, kGlass);
  Quat r = Quat::axis({0, 1, 0}, b.rnd() < .4 ? .55 : 0);
  V3 o{-3, 0, 1.2};
  auto P = [&](V3 c, V3 s) { b.box(o + r.rot(c), s, kSteel, r); };
  P({2, 0, .1}, {4.2, 2.4, .15});
  for (int s = -1; s <= 1; s += 2) P({2, s * 1.2, .7}, {4.2, .12, 1.2});
  P({4.05, 0, .8}, {.12, 2.4, 1.5});
}
void siteCabin(Build& b) {
  int n = b.d.variant ? b.d.variant : 2;
  for (int k = 0; k < n; k++) {
    b.box({0, 0, 1.4 + k * 2.8}, {6, 2.5, 2.6}, k & 1 ? C{208, 214, 218} : C{96, 134, 164});
    for (double x : {-1.7, 1.5}) b.box({x, -1.26, 1.7 + k * 2.8}, {1.4, .06, 1}, kGlass);
    b.box({0, 0, 2.75 + k * 2.8}, {6.2, 2.7, .12}, kIron);
  }
  if (n > 1) b.box({-3.9, -.4, 1.4}, {4, .9, .14}, kSteel, Quat::axis({0, 1, 0}, -.8));
}
void pallet(Build& b) {
  double t = b.rnd();
  b.box({0, 0, .1}, {1.2, 1, .16}, kPlank);
  if (t < .5)
    b.box({0, 0, .7}, {1.1, .95, 1.05}, b.vary(kBrick, .1));
  else if (t < .8)
    b.box({0, 0, .45}, {1.1, .9, .55}, b.vary(kCon, .1));
  else
    for (int i = 0; i < 3; i++) b.cone({-.4 + .4 * i, 0, .2}, .19, .19, .75, 7, kOrange, kIron);
}
void launchPad(Build& b) {  // the top is at height 0, the legs reach into sloping ground
  const double h = kPadHalf;
  if (b.d.variant) {  // the start of a track: a wooden box, the arrow points at the start portal
    for (int i = 0; i < 6; i++) b.box({-h + h / 6 * (2 * i + 1), 0, -.05}, {h / 3 - .02, 2 * h, .1}, b.vary(kPlank, .10));
    b.box({0, 0, -.85}, {2 * h - .1, 2 * h - .1, 1.5}, b.vary(C{122, 84, 50}, .04));
    for (double s : {-1., 1.}) {
      b.box({0, s * (h + .03), -.07}, {2 * h + .12, .06, .16}, kOrange);
      b.box({s * (h + .03), 0, -.07}, {.06, 2 * h, .16}, kOrange);
      for (double t : {-1., 1.}) b.box({s * (h - .05), t * (h - .05), -.85}, {.14, .14, 1.5}, kPlank);
      b.box({.38, s * .2, 0}, {.72, .13, .012}, kWhite, Quat::axis({0, 0, 1}, -s * .7));
    }
    return;
  }
  b.box({0, 0, -.05}, {2 * h, 2 * h, .1}, kPlank);
  for (double s : {-1., 1.}) {
    b.box({0, s * (h + .03), -.07}, {2 * h + .12, .06, .16}, kOrange);
    b.box({s * (h + .03), 0, -.07}, {.06, 2 * h, .16}, kOrange);
    for (double t : {-1., 1.}) b.box({s * (h - .1), t * (h - .1), -.8}, {.12, .12, 1.4}, kIron);
  }
}
void beamStack(Build& b) {
  for (int k = 0; k < 3; k++)
    for (int i = 0; i < 4 - k; i++) {
      const C c = b.vary(b.d.variant ? kPlank : kRust, .08);
      b.box({b.rnd(-.3, .3), (i - (3 - k) / 2.) * .45, .2 + k * .36}, {6.5, .3, .32}, c);
    }
}
void spoil(Build& b) {
  C c{146, 112, 78};
  b.lump({0, 0, .2}, {4.2, 3.4, 2.6}, c, 18, .2);
  b.lump({3, 1.2, 0}, {2.4, 2.2, 1.5}, b.vary(c), 14, .2);
}
void hoarding(Build& b) {
  double L = b.d.len ? b.d.len : 12;
  int n = std::max(1, (int)std::lround(L / 2.4));
  for (int i = 0; i < n; i++) {
    double x = -L / 2 + (i + .5) * L / n, g = b.groundAt(x, 0);
    if (b.rnd() < .07) continue;
    const Quat r = Quat::axis({1, 0, 0}, b.rnd(-.03, .03));
    b.box({x, 0, g + 1}, {L / n - .04, .07, 2.3}, i % 4 == 1 ? kWhite : b.vary({64, 112, 150}, .05), r);
  }
}
void barrier(Build& b) {
  for (int i = -1; i <= 1; i++) b.box({i * 2.05, 0, .4}, {2, .55, .9}, i ? C{214, 74, 52} : kWhite, {}, .55);
}
void steelHall(Build& b) {  // portal frames, partly clad, open at both ends
  double L = b.d.len ? b.d.len : 26, W = b.d.w ? b.d.w : 13, H = 6.5, R = 1.9;
  int n = (int)std::lround(L / 5.2);
  double st = L / n;
  for (int i = 0; i <= n; i++) {
    double x = -L / 2 + i * st;
    for (int s = -1; s <= 1; s += 2) {
      double g = b.groundAt(x, s * W / 2) - .3;
      b.box({x, s * W / 2, (H + g) / 2}, {.32, .3, H - g}, kRust);
      b.beam({x, s * W / 2, H}, {x, 0, H + R}, .17, kRust, 4);
      if (i < n)
        for (int k = 0; k < 4; k++)
          b.beam({x, s * W / 2 * (1 - k / 3.), H + R * k / 3.}, {x + st, s * W / 2 * (1 - k / 3.), H + R * k / 3.}, .06, kSteel,
                 4);
      if (i < n && b.rnd() < .45)
        b.box({x + st / 2, s * (W / 2 + .2), 2.2 + (b.rnd() < .5) * 2}, {st, .08, 3.6}, C{150, 172, 184});
      if (i < n && b.rnd() < .4)
        b.box({x + st / 2, s * W / 4, H + R / 2 + .2}, {st, std::hypot(W / 2, R), .07}, C{140, 160, 172},
              Quat::axis({1, 0, 0}, -s * std::atan2(R, W / 2)));
    }
    if (i && i < n && b.rnd() < .5) b.beam({x, -W / 2, 3.4}, {x, W / 2, 3.4}, .13, kRust, 4);  // crane beam to dodge
  }
}
void formwork(Build& b) {  // cast wall with an opening, propped from one side; opening w x h
  double w = b.d.w ? b.d.w : 2.4, h = b.d.h ? b.d.h : 2.4, L = w + 6;
  wall(b, {0, -L / 2, 0}, {0, L / 2, 0}, h + 1.6, .3, kCon, {{L / 2, w, 0, h}}, 0, b.low(2, L));
  for (int s = -1; s <= 1; s += 2)
    for (int k = 0; k < 2; k++) {
      double y = s * (w / 2 + .9 + k * 1.7);
      b.beam({-1.8, y, b.groundAt(-1.8, y)}, {-.15, y, h + .9}, .05, kOrange, 5);
    }
  for (int i = 0; i < 9; i++)
    b.beam({0, -L / 2 + .4 + i * (L - .8) / 8, h + 1.6}, {0, -L / 2 + .4 + i * (L - .8) / 8, h + 2.4}, .02, kRust, 4);
}
void scaffoldGate(Build& b) {
  double w = b.d.w, h = b.d.h;
  for (int s = -1; s <= 1; s += 2)
    for (int e = -1; e <= 1; e += 2)
      for (double y : {w / 2 + .15, w / 2 + 1.5}) b.beam({e * .7, s * y, -.4}, {e * .7, s * y, h + 1.4}, .045, kSteel, 5);
  for (int e = -1; e <= 1; e += 2)
    for (double z : {h + .15, h + 1.2}) b.beam({e * .7, -w / 2 - 1.6, z}, {e * .7, w / 2 + 1.6, z}, .04, kSteel, 4);
  b.box({0, 0, h + .24}, {1.4, w + 3, .08}, kPlank);
  b.box({-.8, 0, h + .75}, {.05, w, .7}, kYellow);
}
void rebarCage(Build& b) {
  for (int i = 0; i < 5; i++)
    for (int k = 0; k < 6; k++)
      b.beam({-1.6 + i * .8, 1.1 * std::cos(k * kPi / 3), 1.2 + 1.1 * std::sin(k * kPi / 3)},
             {-1.6 + i * .8, 1.1 * std::cos((k + 1) * kPi / 3), 1.2 + 1.1 * std::sin((k + 1) * kPi / 3)}, .035, kRust, 4);
  for (int k = 0; k < 6; k++)
    b.beam({-1.9, 1.1 * std::cos(k * kPi / 3), 1.2 + 1.1 * std::sin(k * kPi / 3)},
           {1.9, 1.1 * std::cos(k * kPi / 3), 1.2 + 1.1 * std::sin(k * kPi / 3)}, .035, kRust, 4);
}
void lightMast(Build& b) {
  b.beam({0, 0, 0}, {0, 0, 7}, .08, kSteel, 5);
  b.box({0, 0, .4}, {1.2, .9, .8}, kYellow);
  for (int s = -1; s <= 1; s += 2) b.box({.15, s * .45, 7}, {.2, .7, .5}, {250, 240, 190});
}
void struts(Build& b) {  // beams across an excavation, along y
  double W = b.d.w ? b.d.w : 16;
  for (int i = -1; i <= 1; i++) {
    const V3 e{i * 5. + b.rnd(-1, 1), W / 2, b.rnd(-.3, .3)};
    b.beam({i * 5., -W / 2, b.rnd(-.3, .3)}, e, .28, kRust, 6);
  }
}
// ---- old town ----
static C shade(C c, double f) {
  auto m = [&](int v) { return uint8_t(clampv(v * f, 0., 255.)); };
  return {m(c.r), m(c.g), m(c.b)};
}
void townhouse(Build& b) {  // variant 0 solid, 1 passage through the ground floor, 2 gutted shell
  double L = b.d.len ? b.d.len : 8, W = b.d.w ? b.d.w : 7, H = b.d.h ? b.d.h : 6.5, z = b.low(L, W);
  static const C pl[] = {{226, 206, 172}, {214, 170, 128}, {196, 186, 172}, {218, 192, 150}, {186, 150, 124}, {204, 196, 158}};
  static const C rf[] = {{168, 84, 60}, {146, 70, 54}, {110, 92, 84}, {92, 100, 112}};
  C c = pl[std::min(5, int(b.rnd() * 6))], r = rf[std::min(3, int(b.rnd() * 4))];
  int v = b.d.variant;
  double g = 3.1;
  if (v == 2) {
    auto win = [&](double S) {
      std::vector<Hole> h;
      int n = std::max(1, int(S / 3));
      for (int i = 0; i < n; i++) {
        double x = S * (i + .5) / n;
        h.push_back({x, 1.5, i == n / 2 ? z : .9, 2.6});
        if (H > 5.5) h.push_back({x, 1.4, 4, 5.6});
      }
      return h;
    };
    for (int s = -1; s <= 1; s += 2) {
      wall(b, {-L / 2, s * W / 2, 0}, {L / 2, s * W / 2, 0}, H, .4, c, win(L), s > 0 ? .1 : .4, z);
      wall(b, {s * L / 2, -W / 2, 0}, {s * L / 2, W / 2, 0}, H, .4, c, win(W), s > 0 ? .3 : .1, z);
    }
    slab(b, -L / 2, -W / 2, b.rnd() < .5 ? L / 2 : L * .1, W / 2, 3.4, .25, kDarkWood, -L * .1, 0, 2.2);
    for (int i = 0; i < 3; i++)
      b.beam({-L / 2 + 1 + i * (L - 2) / 2, -W / 2, H * .9}, {-L / 2 + 1 + i * (L - 2) / 2, W / 2, H * .95}, .12, kDarkWood, 5);
    return;
  }
  if (v == 1) {
    double w = 2.6, side = (W - w) / 2;
    for (int s = -1; s <= 1; s += 2) b.box({0, s * (w / 2 + side / 2), (g + z) / 2}, {L, side, g - z}, kStone);
    b.box({0, 0, g + .1}, {L + .2, W + .2, .25}, kDarkWood);
  } else
    b.box({0, 0, (g + z) / 2}, {L, W, g - z}, b.rnd() < .5 ? kStone : c);
  double o = b.rnd(.1, .45);  // upper floors lean out over the street
  b.box({0, 0, (g + H) / 2 + .1}, {L + o, W + o, H - g}, c);
  for (double h : {g + .1, H}) b.box({0, 0, h}, {L + o + .1, W + o + .1, .2}, kDarkWood);
  double pitch = b.rnd(.5, .75), lx = L + o, ly = W + o, h = ly * pitch, sl = std::atan2(h, ly / 2),
         rl = std::hypot(h, ly / 2) + .5;
  b.gable({0, 0, H}, lx, ly, h, c);
  std::vector<uint32_t>& fine = b.w.fine;
  auto small = [&] { fine.push_back(uint32_t(b.w.solids.size() - 1)); };
  for (int s = -1; s <= 1; s += 2) {  // a thick roof far over the wall, boards at its ends, rafters below
    const double t = .30, over = .35, R = rl + over;
    const Quat q = Quat::axis({1, 0, 0}, -s * sl);
    const V3 up = q.rot({0, 0, 1}), down = q.rot({0, double(s), 0});
    const V3 mid = V3{0, s * (ly / 4 + .14), H + h / 2 - .02} + down * (over / 2) + up * (t / 2 - .08);
    b.box(mid, {lx + 1.3, R, t}, r, q);
    for (int e = -1; e <= 1; e += 2) b.box(mid + V3{e * (lx / 2 + .68), 0, 0} - up * .05, {.09, R + .06, t + .22}, kDarkWood, q);
    b.box(mid + down * (R / 2 + .03) - up * .05, {lx + 1.27, .08, t + .06}, kDarkWood, q);
    for (double x = -lx / 2 + .3; x < lx / 2; x += .9) b.box(mid + down * (R / 2 - .42) - up * (t / 2 + .07) + V3{x, 0, 0}, {.12, .75, .16}, kDarkWood, q), small();
  }
  b.box({0, 0, H + h + .22}, {lx + 1.36, .34, .22}, shade(r, .8));
  b.box({lx * b.rnd(-.35, .35), ly * .2, H + h * .85}, {.7, .7, 1.7}, kBrick);
  int nw = std::max(1, int(L / 2.6));
  auto framed = [&](V3 c, V3 x, V3 n, double w, double tall) {  // a frame that stands out of the wall, a heavy sill, bars
    const Quat q = Quat::axis({0, 0, 1}, std::atan2(x.y, x.x));
    const V3 up{0, 0, 1}, at = c + n * .06;
    for (int e = -1; e <= 1; e += 2) b.box(at + x * (e * (w / 2 + .05)), {.14, .26, tall + .1}, kDarkWood, q), small();
    b.box(at + up * (tall / 2 + .09), {w + .42, .30, .18}, kDarkWood, q), small();
    b.box(c + n * .12 - up * (tall / 2 + .08), {w + .44, .42, .14}, {176, 166, 148}, q), small();
    b.box(c + n * .04, {.05, .12, tall}, {232, 226, 210}, q), small();
    b.box(c + n * .04 + up * (tall * .16), {w, .12, .05}, {232, 226, 210}, q), small();
  };
  for (int s = -1; s <= 1; s += 2)
    for (int i = 0; i < nw; i++) {
      double x = L * ((i + .5) / nw - .5);
      const V3 along{1, 0, 0}, out{0, double(s), 0};
      if (H > g + 1.8) {
        const V3 c{x, s * (ly / 2 + .02), g + 1.6};
        b.box(c, {.9, .1, 1.2}, kGlass), framed(c, along, out, .9, 1.2);
      }
      if (v == 0 && b.rnd() < .7) {
        const V3 c{x, s * (W / 2 + .02), 1.6};
        b.box(c, {.8, .1, 1.1}, i == nw / 2 ? kDarkWood : kGlass);
        if (i != nw / 2) framed(c, along, out, .8, 1.1);
      }
    }
  for (int s = -1; s <= 1; s += 2) {
    const V3 c{s * (lx / 2 + .02), 0, g + 1.7};
    b.box(c, {.1, 1, 1.3}, kGlass), framed(c, {0, 1, 0}, {double(s), 0, 0}, 1, 1.3);
  }
  for (double x = -lx / 2 + .25; x < lx / 2; x += .8)  // the ends of the floor beams
    for (int s = -1; s <= 1; s += 2) b.box({x, s * (ly / 2 + .02), g - .08}, {.16, .5, .18}, kDarkWood), small();
  if (v) return;
  const C foot{150, 146, 138};  // a heavy foot, and corner stones a little darker than the wall, each one smooth
  const auto was = b.mat;
  for (int s = -1; s <= 1; s += 2) b.box({0, s * (W / 2 + .05), .28 + z / 2}, {L + .36, .26, .56 - z}, foot), b.box({s * (L / 2 + .05), 0, .28 + z / 2}, {.26, W + .36, .56 - z}, foot);
  b.mat = 8;
  for (int cx = -1; cx <= 1; cx += 2)
    for (int cy = -1; cy <= 1; cy += 2)
      for (int i = 0; i < 6; i++) {
        const double a = i & 1 ? .62 : .36, e = i & 1 ? .36 : .62;
        b.box({cx * (L / 2 + .06 - a / 2), cy * (W / 2 + .06 - e / 2), .60 + (i + .5) * .40}, {a, e, .385}, shade({156, 148, 134}, .86 + .07 * ((i * 5 + cx + 3 * cy + 8) % 5))), small();
      }
  b.mat = was;
}
void streetArch(Build& b) {  // room bridging a street; opening w x h
  double w = b.d.w, h = b.d.h, D = b.d.len ? b.d.len : 3;
  C c{206, 186, 150};
  for (int s = -1; s <= 1; s += 2) {
    b.box({0, s * (w / 2 + .5), h / 2 - .3}, {D, 1, h + .6}, kStone);
    b.box({0, s * (w / 2 - .2), h - .1}, {D * .9, .5, .4}, kStone2, Quat::axis({1, 0, 0}, s * .75));
  }
  b.box({0, 0, h + 1.4}, {D, w + 2, 2.5}, c);
  b.box({0, 0, h + .2}, {D + .2, w + 2.2, .22}, kDarkWood);
  for (int s = -1; s <= 1; s += 2) b.box({s * D / 2, 0, h + 1.6}, {.12, 1.2, 1.1}, kGlass);
  b.gable({0, 0, h + 2.65}, D + .5, w + 2.5, 1.5, kRoof, false);
}
void stall(Build& b) {
  static const C k[] = {{196, 62, 54}, {64, 122, 168}, {226, 178, 70}, {92, 146, 94}};
  C c = k[std::min(3, int(b.rnd() * 4))];
  for (int i = 0; i < 4; i++)
    b.beam({i & 1 ? 1.2 : -1.2, i & 2 ? .8 : -.8, 0}, {i & 1 ? 1.2 : -1.2, i & 2 ? .8 : -.8, 2.1}, .05, kWood, 5);
  b.box({0, 0, .8}, {2.5, 1.3, .12}, kPlank);
  for (int i = 0; i < 5; i++) b.box({-1.12 + i * .56, 0, 2.25}, {.56, 2.1, .08}, i & 1 ? kWhite : c, Quat::axis({1, 0, 0}, .18));
  for (int i = 0; i < 3; i++) b.box({-.8 + i * .8, 0, 1.02}, {.55, .8, .3}, b.vary({200, 120, 60}, .3));
}
void crates(Build& b) {
  for (int i = 0; i < 4; i++) {
    double a = b.rnd(.5, .95);
    const Quat r = yawQ(b.rnd(-.7, .7));
    const C c = b.vary(kWood, .12);
    b.box({b.rnd(-1, 1), b.rnd(-.8, .8), a / 2}, {a, a, a}, c, r);
  }
  b.cone({1.2, .5, 0}, .36, .36, 1, 8, kDarkWood, kWood);
}
void laundry(Build& b) {  // line across a street along y
  double W = b.d.w ? b.d.w : 6;
  b.beam({0, -W / 2, 0}, {0, W / 2, 0}, .025, kIron, 4);
  for (double y = -W / 2 + .8; y < W / 2 - .5; y += b.rnd(.8, 1.3)) {
    double h = b.rnd(.6, 1.1);
    const C c = b.vary({212, 206, 210}, .2);
    b.box({0, y, -h / 2}, {.05, b.rnd(.5, .75), h}, c);
  }
}
void fountain(Build& b) {
  b.cone({0, 0, -.3}, 3.2, 3.1, .9, 10, kStone, kStone2);
  b.cone({0, 0, .6}, 2.8, 2.8, .06, 10, {92, 156, 176}, {92, 156, 176});
  b.cone({0, 0, .5}, .5, .35, 2, 7, kStone, kStone);
  b.cone({0, 0, 2.4}, .5, 1.4, .4, 9, kStone, {92, 156, 176});
}
void marketHall(Build& b) {  // open timber hall on posts, opening through all sides
  double L = b.d.len ? b.d.len : 14, W = 8, H = 3.8;
  int n = (int)std::lround(L / 3.5);
  for (int i = 0; i <= n; i++)
    for (double y : {-W / 2, W / 2}) {
      double x = -L / 2 + i * L / n;
      b.box({x, y, (H + b.groundAt(x, y) - .3) / 2}, {.3, .3, H - b.groundAt(x, y) + .3}, kDarkWood);
      b.beam({x, y, H - .1}, {x, 0, H - .1}, .13, kDarkWood, 4);
    }
  double sl = std::atan2(3.2, W / 2), rl = std::hypot(3.2, W / 2) + .8;
  for (int s = -1; s <= 1; s += 2)
    b.box({0, s * (W / 4 + .2), H + 1.6}, {L + 1.2, rl, .18}, kRoof, Quat::axis({1, 0, 0}, -s * sl));
}
void clockTower(Build& b) {  // passage below, open belfry above
  double S = 4.6, z = b.low(5, 5), H = 15;
  C c{190, 178, 152};
  for (int s = 0; s < 4; s++)
    b.box({(s & 1 ? 1 : -1) * 1.75, (s & 2 ? 1 : -1) * 1.75, (3.6 + z) / 2}, {1.1, 1.1, 3.6 - z}, kStone);
  b.box({0, 0, (3.6 + H) / 2}, {S, S, H - 3.6}, c);
  for (int i = 0; i < 4; i++) {
    Quat r = yawQ(i * kPi / 2);
    b.box(r.rot({S / 2 + .05, 0, H - 2}), {.15, 2.2, 2.2}, kWhite, r);
    b.box(r.rot({S / 2 + .15, .2, H - 1.8}), {.06, .9, .14}, kIron, r);
    b.box(r.rot({S / 2 + .15, 0, H - 1.6}), {.06, .12, .9}, kIron, r);
    b.box(r.rot({S / 2 - .3, S / 2 - .3, H + 1.7}), {.6, .6, 3.2}, c, r);
  }
  b.box({0, 0, H}, {S + .5, S + .5, .3}, kStone);
  b.box({0, 0, H + 3.4}, {S + .5, S + .5, .3}, kStone);
  b.cone({0, 0, H + 3.5}, 3.6, .1, 5.5, 4, kSlate, kSlate);
}
void stairs(Build& b) {
  for (int i = 0; i < 8; i++) b.box({-1.6 + i * .42, 0, .1 + i * .13}, {.44, 2.2, .3 + i * .26}, b.vary(kStone));
}
// ---- made for the tracks ----
C trackColour(const Build& b) {
  static const C k[] = {{236, 92, 40}, {40, 128, 214}, {228, 60, 110}, {244, 190, 40}};
  return k[b.d.seed % 4];
}
void raceGate(Build& b) {  // opening w x h, its lower edge at height length; variant: number of openings one above the other
  const double w = b.d.w, h = b.d.h, z = b.d.len, t = .16;
  const int n = std::max(1, b.d.variant);
  const C c = trackColour(b);
  b.mat = 9;
  for (int s = -1; s <= 1; s += 2) {
    const double y = s * (w / 2 + t / 2), top = z + n * (h + t);
    b.box({0, y, (top + b.groundAt(0, y) - .3) / 2}, {t, t, top - b.groundAt(0, y) + .3}, kWhite);
    for (int i = 0; i < n; i++)  // cloth on the sides, easy to see from afar
      b.box({0, y + s * .3, z + i * (h + t) + h / 2}, {.05, .5, h}, i & 1 ? kWhite : c);
    if (top > 5)
      for (int e = -1; e <= 1; e += 2)
        b.beam({e * 1.6, y + s * 1.2, b.groundAt(e * 1.6, y + s * 1.2) - .1}, {0, y, top * .8}, .03, kIron, 4);
  }
  for (int i = 0; i <= n; i++) {
    const double y = z + i * (h + t) - (i ? t / 2 : 0);
    if (i || z > .3) b.box({0, 0, y - (i ? 0 : t / 2)}, {t, w + 2 * t, t}, kWhite);
    if (i == n) b.box({0, 0, y + .32}, {.05, w + 1.3, .5}, c);
  }
}
// A ruined castle with a plan: gatehouse, ward, great hall, cloister, chapel and keep. x runs from the gate in the west to the
// back wall, y from the chapel to the hall. No opening on the way is narrower than 3 m.
void castleRuin(Build& b) {
  const double X = 39, Y = 29, z = b.low(2 * X, 2 * Y) - .3;
  const C c1{178, 168, 148}, c2{164, 154, 136}, floor{150, 142, 124}, grass{136, 134, 110};
  const Hole gate{Y, 5, z, 4.8};
  auto door = [&](double x, double w = 3.2, double h = 3.8) { return Hole{x, w, z, h}; };
  // Curtain wall: the gate in the west, a gap where the north wall fell, a sally port in the south and one in the east.
  wall(b, {-X, -Y, 0}, {-X, Y, 0}, 7.5, 1.4, c1, {gate}, .15, z);
  wall(b, {X, -Y, 0}, {X, Y, 0}, 7, 1.4, c1, {door(38, 4, 4)}, .45, z);
  wall(b, {-X, -Y, 0}, {X, -Y, 0}, 7, 1.4, c2, {door(24, 4.6, 4.2)}, .3, z);
  wall(b, {-X, Y, 0}, {-3, Y, 0}, 7, 1.4, c2, {}, .35, z), wall(b, {6, Y, 0}, {X, Y, 0}, 7, 1.4, c2, {}, .5, z);
  for (int i = 0; i < 14; i++) {  // what fell out of the gap
    const double r = b.rnd(.35, .9), x = b.rnd(-3.5, 6.5), y = Y + b.rnd(-1.5, 5);
    if (std::fabs(x - 1.5) > 1.9 || i % 3 == 0) b.lump({x, y, b.groundAt(x, y) + r * .2}, {r, r * .8, r * .6}, c2);
  }
  // Round towers at the corners, each broken off at its own height, and a gatehouse.
  const double tall[4] = {11, 13.5, 8.5, 10};
  for (int i = 0; i < 4; i++) {
    const double x = (i & 1 ? 1 : -1) * X, y = (i & 2 ? 1 : -1) * Y, h = tall[i];
    b.cone({x, y, z}, 4.3, 3.9, h - z, 12, i & 1 ? c1 : c2, c2);
    b.cone({x, y, h}, 4.3, 4.3, .5, 12, c1, c2);
    for (int k = 0; k < 8; k++) {
      if (b.rnd() < .35) continue;
      const double a = k * kPi / 4;
      b.box({x + 3.7 * std::cos(a), y + 3.7 * std::sin(a), h + 1}, {.8, 1.2, 1.1}, c1, Quat::axis({0, 0, 1}, a));
    }
  }
  for (int s = -1; s <= 1; s += 2) {
    b.box({-X, s * 5.6, (10 + z) / 2}, {6, 5.4, 10 - z}, s > 0 ? c1 : c2);
    for (int k = 0; k < 4; k++) b.box({-X + (k & 1 ? 2.3 : -2.3), s * 5.6 + (k & 2 ? 2 : -2), 10.5}, {1.3, 1.3, 1}, c1);
  }
  b.box({-X, 0, 6.6}, {3.4, 6, 1.6}, c2);
  // Great hall: open roof, the stone arches that carried it still stand.
  const double hx0 = -2, hx1 = 25, hy0 = 9, hy1 = 24;
  slab(b, hx0, hy0, hx1, hy1, .06, .5, floor);
  std::vector<Hole> tallWindows, high;
  for (int i = 0; i < 5; i++) tallWindows.push_back({3 + i * 5.25, 3, 1, 6}), high.push_back({3 + i * 5.25, 2, 3, 6});
  wall(b, {hx0, hy0, 0}, {hx1, hy0, 0}, 8, .9, c1, tallWindows, .12, z), wall(b, {hx0, hy1, 0}, {hx1, hy1, 0}, 8, .9, c1, high, .3, z);
  for (double x : {hx0, hx1}) {
    wall(b, {x, hy0, 0}, {x, hy1, 0}, 8, .9, c2, {door((hy1 - hy0) / 2, 3.8, 4.4)}, .1, z);
    b.gable({x, (hy0 + hy1) / 2, 8}, .9, 9, 3.4, c2, true);
  }
  for (int i = 0; i < 4; i++) {
    const double x = 3.6 + i * 5.25, m = (hy0 + hy1) / 2;
    if (i == 2) {  // this one came down
      b.beam({x, hy0 + .4, 6}, {x, hy0 + 3, 8.6}, .3, c2, 5);
      continue;
    }
    V3 last{x, hy0 + .4, 6};
    for (int k = 1; k <= 6; k++) {
      const double a = kPi * k / 6;
      const V3 p{x, m - (m - hy0 - .4) * std::cos(a), 6 + 4.4 * std::sin(a)};
      b.beam(last, p, .32, c2, 5), last = p;
    }
  }
  // Cloister: a square court between hall and chapel with arcades on two sides.
  const double kx0 = -2, kx1 = 19, ky0 = -9, ky1 = 5;
  slab(b, kx0, ky0, kx1, ky1, .05, .5, grass);
  for (double y : {ky0, ky1}) {
    std::vector<Hole> arch;
    for (int i = 0; i < 5; i++) arch.push_back({2.3 + i * 4.1, 3.2, z, 3.6});
    wall(b, {kx0, y, 0}, {kx1, y, 0}, 4.6, .6, c1, arch, .05, z);
  }
  b.cone({(kx0 + kx1) / 2, -2, 0}, 1.3, 1.2, .8, 8, kStone, kStone2);
  // Chapel: the door in the west, a tall window without glass in the east.
  const double px0 = -4, px1 = 16, py0 = -25, py1 = -13;
  slab(b, px0, py0, px1, py1, .06, .5, floor);
  std::vector<Hole> lights;
  for (int i = 0; i < 4; i++) lights.push_back({2.8 + i * 4.8, 1.8, 1.6, 5.4});
  wall(b, {px0, py0, 0}, {px1, py0, 0}, 7, .9, c2, lights, .25, z), wall(b, {px0, py1, 0}, {px1, py1, 0}, 7, .9, c2, lights, .15, z);
  wall(b, {px0, py0, 0}, {px0, py1, 0}, 7, .9, c1, {door(6, 3.4, 4.2)}, 0, z), wall(b, {px1, py0, 0}, {px1, py1, 0}, 7, .9, c1, {{6, 3.4, 1.4, 5.6}}, 0, z);
  b.gable({px0, (py0 + py1) / 2, 7}, .9, 12.9, 5, c1), b.gable({px1, (py0 + py1) / 2, 7}, .9, 12.9, 5, c1);
  // Keep: four walls, the floors fell in long ago. Down from above and out through a door.
  const double tx = 29.5, ty = -14, r = 6.5;
  slab(b, tx - r, ty - r, tx + r, ty + r, .06, .5, floor);
  for (int s = -1; s <= 1; s += 2) {
    wall(b, {tx - r, ty + s * r, 0}, {tx + r, ty + s * r, 0}, 14.5, 1.1, c1, {door(r, 3.4, 4), {r, 2.6, 7, 10}}, .12, z);
    wall(b, {tx + s * r, ty - r, 0}, {tx + s * r, ty + r, 0}, 14.5, 1.1, c2, {door(r, 3.4, 4), {r, 2.6, 7, 10}}, .12, z);
  }
  for (int s = -1; s <= 1; s += 2) b.box({tx + s * (r - 1), ty, 5.6}, {.9, 2 * r - 1.1, .3}, kDarkWood);
  // Stables along the south wall of the ward, a well, and stones here and there.
  for (int i = 0; i < 4; i++) b.cone({-33 + i * 4.4, -22, z}, .4, .34, 3.2 - z + b.rnd(-1.2, .3), 7, c1, c2);
  b.box({-28.6, -22, 3.5}, {9, .5, .5}, kDarkWood);
  b.cone({-28, 17, 0}, 1.3, 1.25, .9, 10, kStone, kStone2);
  for (int i = 0; i < 12; i++) {
    const double q = b.rnd(.25, .6), x = b.rnd(-35, -8), y = (i & 1 ? 1 : -1) * b.rnd(20, 27);
    b.lump({x, y, b.groundAt(x, y) + q * .2}, {q, q, q * .7}, c2);
  }
}
// Dry stone wall along x, as long as len, over hill and dale. It ties houses, yards and paths together.
void yardWall(Build& b) {
  const double L = b.d.len ? b.d.len : 10, H = b.d.h ? b.d.h : 1.05;
  const int n = std::max(1, (int)std::lround(L / 2.5));
  const C c{168, 158, 140};
  for (int i = 0; i < n; i++) {
    const double x0 = -L / 2 + L * i / n, x1 = x0 + L / n, z0 = b.groundAt(x0, 0), z1 = b.groundAt(x1, 0), h = H + b.rnd(-.08, .08), t = .25;
    const C k = b.vary(c, .05);
    b.loft({{x0, -t, z0 - .4}, {x1, -t, z1 - .4}, {x1, t, z1 - .4}, {x0, t, z0 - .4}},
           {{x0, -t * .8, z0 + h}, {x1, -t * .8, z1 + h}, {x1, t * .8, z1 + h}, {x0, t * .8, z0 + h}}, k, k);
  }
}
// Lean-to for wood and tools, 5.2 along x and open to -y. It stands beside houses. variant: colour of its boards.
void shed(Build& b) {
  const double L = 5.2, W = 3.2, H = 2.3, R = 2.9, z = b.low(L, W);
  static const C boards[] = {{146, 106, 68}, {150, 120, 86}, {128, 112, 92}, {116, 84, 58}};
  const C c = boards[(b.d.variant + 3) & 3];
  b.box({0, 0, (z + .06) / 2}, {L + .3, W + .3, .06 - z}, kStone2);
  for (int i = -1; i <= 1; i++) b.box({i * (L / 2 - .1), -W / 2 + .1, R / 2}, {.18, .18, R}, kDarkWood);
  b.mat = 5;
  b.box({0, W / 2 - .05, H / 2}, {L, .1, H}, c);
  for (int s = -1; s <= 1; s += 2) b.box({s * (L / 2 - .05), .35, H / 2}, {.1, W - .8, H}, b.vary(c));
  b.box({0, 0, (H + R) / 2 + .1}, {L + .7, W + .8, .12}, {112, 84, 66}, Quat::axis({1, 0, 0}, -std::atan2(R - H, W)));
  for (int row = 0; row < 4; row++)  // split logs, stacked at the back
    for (int i = 0; i < 2; i++) {
      const double r = b.rnd(-.08, .08);
      b.box({-L / 4 + i * L / 2 + r, W / 2 - .45, .26 + row * .38}, {L / 2 - .5, .7, .36}, b.vary({164, 122, 80}, .12));
    }
}
// A plain cross, one post and one bar. It makes four corners of w x h: through the lower two, over the top and back through the
// upper two. Striped, so that it is seen in time.
void crossGate(Build& b) {
  const double w = b.d.w, h = b.d.h, t = .28, z = .35, mid = z + h + .18, top = z + 2 * (h + .18);
  const C c = trackColour(b);
  b.mat = 9;
  const int n = 6;
  const double foot = b.groundAt(0, 0) - .3;
  for (int i = 0; i < n; i++) {
    const double lo = i ? top * i / n : foot, hi = top * (i + 1) / n;
    b.box({0, 0, (lo + hi) / 2}, {t, t, hi - lo}, i & 1 ? kWhite : c);
  }
  for (int s = -1; s <= 1; s += 2)
    for (int i = 0; i < 3; i++) {
      const double a = t / 2 + (w - t / 2) * i / 3, e = t / 2 + (w - t / 2) * (i + 1) / 3;
      b.box({0, s * (a + e) / 2, mid}, {t, e - a, t}, i & 1 ? kWhite : c);
    }
}
void diveGate(Build& b) {  // flat frame high up, to be flown from above; opening w x w at height h
  const double w = b.d.w, h = b.d.h, r = w / 2 + .1;
  const C c = trackColour(b);
  b.mat = 9;
  for (int s = 0; s < 4; s++) {
    const double x = (s & 1 ? 1 : -1) * r, y = (s & 2 ? 1 : -1) * r, g = b.groundAt(x * 1.5, y * 1.5);
    b.beam({x * 1.5, y * 1.5, g - .2}, {x, y, h}, .08, kWhite, 5);
    const Quat q = yawQ(s * kPi / 2);
    b.box(q.rot({r, 0, h}), {.2, w + .4, .2}, c, q);
    b.box(q.rot({r + .3, 0, h}), {.45, w + 1.3, .05}, c, q);
  }
}
void post(Build& b) {  // striped mast to fly round; height h
  const double H = b.d.h ? b.d.h : 9, g = b.groundAt(0, 0) - .3;
  const C c = trackColour(b);
  const int n = std::max(3, (int)std::lround(H / 1.2));
  for (int i = 0; i < n; i++) b.cone({0, 0, g + (H - g) * i / n}, .3, .3, (H - g) / n, 9, i & 1 ? kWhite : c, kWhite);
  b.cone({0, 0, H}, .5, .1, .7, 9, c, c);
}
void raceFlag(Build& b) {  // feather flag for a slalom
  const C c = trackColour(b);
  b.beam({0, 0, b.groundAt(0, 0) - .3}, {0, 0, 5.2}, .06, kWhite, 5);
  for (int i = 0; i < 4; i++) b.box({-.45 + .04 * i, 0, 1.6 + i * .95}, {.9 - .08 * i, .05, .94}, i & 1 ? kWhite : c);
}
// House to drop into from above: a big hatch in the roof towards the back, an opening for two storeys at the front.
// len x w x h; variant 0 plaster, 1 castle keep, 2 raw concrete, 3 boards.
void diveHouse(Build& b) {
  const double L = b.d.len, W = b.d.w, H = b.d.h, z = b.low(L, W), hole = 3.8, hx = -L / 2 + 3;
  static const C wallC[] = {{222, 196, 158}, {170, 160, 142}, {166, 164, 160}, {150, 66, 50}},
                 edgeC[] = {{98, 68, 46}, {140, 132, 116}, {146, 146, 146}, {236, 230, 214}};
  const int v = clampv(b.d.variant, 0, 3);
  const C c = wallC[v], e = edgeC[v];
  if (v == 1) b.mat = 4;
  if (v == 2) b.mat = 8;
  if (v == 3) b.mat = 5;
  const double t = v == 1 ? .7 : .35;
  for (int s = -1; s <= 1; s += 2) {
    std::vector<Hole> h;
    for (double x = 2; x < L - 1.5; x += 3) h.push_back({x, 1.1, H * .55, H * .55 + 1.6});
    wall(b, {-L / 2, s * W / 2, 0}, {L / 2, s * W / 2, 0}, H, t, c, h, 0, z);
  }
  wall(b, {-L / 2, -W / 2, 0}, {-L / 2, W / 2, 0}, H, t, c, {}, 0, z);
  wall(b, {L / 2, -W / 2, 0}, {L / 2, W / 2, 0}, H, t, c, {{W / 2, 4, .5, 4.7}}, 0, z);
  for (int s = -1; s <= 1; s += 2) b.box({L / 2, s * 2.12, 2.6}, {t + .15, .24, 4.4}, e);
  b.box({L / 2, 0, 4.82}, {t + .15, 4.5, .24}, e);
  b.box({L / 2, 0, .4}, {t + .15, 4.5, .2}, e);
  slab(b, -L / 2, -W / 2, L / 2, W / 2, .08, .3 - z, e);
  slab(b, -L / 2 - .25, -W / 2 - .25, L / 2 + .25, W / 2 + .25, H + .2, .3, c, hx, 0, hole);
  for (int s = 0; s < 4; s++) {  // a rim that shows the hatch from above
    const Quat q = yawQ(s * kPi / 2);
    b.box(V3{hx, 0, H + .3} + q.rot({hole / 2 + .12, 0, 0}), {.24, hole + .48, .24}, trackColour(b), q);
  }
  if (v == 1)
    for (int s = -1; s <= 1; s += 2) {
      for (double x = -L / 2 + .3; x < L / 2; x += 1.5) b.box({x, s * (W / 2 + .05), H + .7}, {.8, .4, 1}, c);
      for (double y = -W / 2 + .3; y < W / 2; y += 1.5) b.box({s * (L / 2 + .05), y, H + .7}, {.4, .8, 1}, c);
    }
}
}  // namespace
void addBuildings(std::map<std::string, PropFn>& m) {
  std::map<std::string, PropFn> n{{"great_ruin", greatRuin},
                                  {"concrete_frame", concreteFrame},
                                  {"scaffold", scaffold},
                                  {"crane", crane},
                                  {"container", container},
                                  {"container_stack", containerStack},
                                  {"pipe_gate", pipeGate},
                                  {"pipe_stack", pipeStack},
                                  {"excavator", excavator},
                                  {"truck", truck},
                                  {"site_cabin", siteCabin},
                                  {"pallet", pallet},
                                  {"launch_pad", launchPad},
                                  {"beam_stack", beamStack},
                                  {"spoil", spoil},
                                  {"hoarding", hoarding},
                                  {"barrier", barrier},
                                  {"steel_hall", steelHall},
                                  {"formwork", formwork},
                                  {"scaffold_gate", scaffoldGate},
                                  {"rebar_cage", rebarCage},
                                  {"light_mast", lightMast},
                                  {"struts", struts},
                                  {"townhouse", townhouse},
                                  {"street_arch", streetArch},
                                  {"stall", stall},
                                  {"crates", crates},
                                  {"laundry", laundry},
                                  {"fountain", fountain},
                                  {"market_hall", marketHall},
                                  {"clock_tower", clockTower},
                                  {"stairs", stairs},
                                  {"race_gate", raceGate},
                                  {"dive_gate", diveGate},
                                  {"castle_ruin", castleRuin},
                                  {"cross_gate", crossGate},
                                  {"yard_wall", yardWall},
                                  {"shed", shed},
                                  {"post", post},
                                  {"race_flag", raceFlag},
                                  {"dive_house", diveHouse}};
  m.insert(n.begin(), n.end());
}
}  // namespace fpv
