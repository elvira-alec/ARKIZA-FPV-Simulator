#include "physics.h"
namespace fpv {
static double table(const double (*t)[2], int n, double x) {
  if (x <= t[0][0]) return t[0][1];
  for (int i = 1; i < n; i++)
    if (x <= t[i][0]) return t[i - 1][1] + (t[i][1] - t[i - 1][1]) * (x - t[i - 1][0]) / (t[i][0] - t[i - 1][0]);
  return t[n - 1][1];
}
double escDuty(double u) {
  // DShot sets the duty of the ESC directly. Test benches of motor makers show more power at low throttle, because their
  // signal and ESC settings differ. With such a curve a 5-inch hovered at 10 %, real ones need about 20 %.
  // A running motor gets about 1.5 % more duty than DShot asks for: logs with RPM of three quads say 1.4 to 2.0 %.
  return u <= 0 ? 0 : clampv(0.015 + u, 0.0, 1.0);
}
double openCircuitCell(double soc, double vMax) {
  static const double t[][2] = {{-.05, .5},  {-.02, 2.7}, {0, 3.27},   {.05, 3.61}, {.1, 3.69},  {.2, 3.75},
                                {.3, 3.79},  {.4, 3.81},  {.5, 3.84},  {.6, 3.87},  {.75, 3.99}, {.8, 4.02},
                                {.85, 4.08}, {.9, 4.11},  {.95, 4.15}, {1, 4.20}};
  return table(t, 16, soc) + (vMax - 4.2) * clampv(soc, 0.0, 1.0);
}
static double ctScale(double x) {
  x = clampv(x, -0.6, 1.4);
  return 1 - 0.35 * x - 0.65 * x * std::fabs(x);
}  // DA4052 5x3.75x3 J sweep, x = J/J0
static double cpScale(double x) {
  x = clampv(x, -1.0, 1.4);
  return std::max(1 - 0.78 * x * x, -0.4);
}
// Translational lift. Sideways air carries the wake away, so the propeller sucks less air down onto itself and gives more
// thrust at the same speed. ct is CT/CT0 of axial flow, vh the hover induced velocity, climb and lat the axial and sideways
// air speed over the propeller, tip its tip speed. Glauert momentum theory with a linear blade element, relative to axial flow.
static double translationalLift(const QuadParams& p, double ct, double vh, double climb, double lat, double tip) {
  if (ct <= 0.02 || lat < 0.1 * vh || tip < 10) return 1;
  climb = std::max(climb, -vh);  // below that the momentum theory has no single answer
  const double c = vh * vh * ct, v0 = -climb / 2 + std::sqrt(climb * climb / 4 + c);  // induced velocity without sideways air
  double v = v0;
  for (int i = 0; i < 2; i++) {  // Newton for v * hypot(lat, climb + v) = c
    const double a = climb + v, s = std::sqrt(lat * lat + a * a);
    v -= (v * s - c) / (s + v * a / s);
  }
  const double mu = std::min(lat / tip, 0.6),
               r = (ct * p.inflowSpan + v0 / tip + 1.6 * mu * mu * p.j0 / kPi) / (ct * p.inflowSpan + v / tip);
  return clampv(r, 1.0, 1.6);
}
static double smoothNoise(uint32_t seed, uint64_t tick, uint32_t ch, int period) {
  uint64_t b = tick / period;
  double f = double(tick % period) / period;
  f = f * f * (3 - 2 * f);
  return tickNoise(seed, b, ch) * (1 - f) + tickNoise(seed, b + 1, ch) * f;
}
int bladesLost(double h, int B) { return std::min(B, (int)std::floor((1 - h) * B + 1e-6)); }
double propGrip(double h, int B) {
  int k = bladesLost(h, B);
  return k >= B ? 0 : (B - k - 0.5 * ((1 - h) * B - k)) / B;
}
double propImbalance(double h, int B) {
  int k = bladesLost(h, B);
  double part = (1 - h) * B - k, x = 0, y = 0;
  for (int b = k; b < B; b++) {
    double m = b == k ? 1 - 0.25 * part : 1;
    x += m * std::cos(2 * kPi * b / B);
    y += m * std::sin(2 * kPi * b / B);
  }
  return k >= B ? 0 : std::hypot(x, y);
}
bool canFly(const QuadState& s, const QuadParams& p) {
  if (s.fate) return false;
  for (int i = 0; i < 4; i++)
    if (s.arm[i] <= 0 || propGrip(s.prop[i], p.blades) < 0.3) return false;
  return true;
}
void resetQuad(QuadState& s, const QuadParams& p, const World& w, int slot, int track) {
  s = QuadState{};
  const bool own = track >= 0 && track < (int)w.tracks.size() && w.tracks[track].pad;
  double a = own ? w.tracks[track].startYaw : w.spawnYaw;
  // A whole lobby fits on a platform: ahead and to the left of its middle, the best place first.
  static const double kAt[10][2] = {{0, 0},        {0, 0.6},       {0, -0.6}, {-0.6, 0.225}, {-0.6, -0.225},
                                    {-0.6, 0.675}, {-0.6, -0.675}, {0.6, 0},  {0.6, 0.6},    {0.6, -0.6}};
  const double* at = kAt[slot % 10];
  s.pos = (own ? w.tracks[track].start : w.spawn) + V3{std::cos(a), std::sin(a), 0} * at[0] +
          V3{-std::sin(a), std::cos(a), 0} * at[1];
  s.pos.z = (own || !w.solids.empty() ? s.pos.z : w.ground(s.pos.x, s.pos.y)) + 0.03 + p.com.z;
  s.q = Quat::axis({0, 0, 1}, a);
  s.vbat = openCircuitCell(1, p.vCellMax) * p.cells;
}
FcIn sensorRead(QuadState& s, const V3& prevW, const SimOptions& o, uint32_t seed, uint64_t tick, double dt) {
  FcIn in;
  double k = 1 - std::exp(-2 * kPi * o.gyroLpfHz * dt), vib = 0;
  for (double m : s.motorW) vib += m / 4;
  vib = std::min(vib / 2500, 1.2);
  for (int i = 0; i < 3; i++) {
    double w = s.w[i] + (o.sensors ? o.gyroNoise * (0.2 + vib) * tickNoise(seed, tick, i) : 0), d = k * (w - s.gyroLp[i]);
    s.gyroLp[i] += d;
    in.gyro[i] = s.gyroLp[i];
    in.gyroDot[i] = (s.w[i] - prevW[i]) / dt;
    in.acc[i] = s.acc[i] + (o.sensors ? o.accNoise * (0.2 + vib) * tickNoise(seed, tick, 3 + i) : 0);
  }
  double gd = len(in.gyroDot);
  if (gd > 2000) in.gyroDot = in.gyroDot * (2000 / gd);
  in.att = s.q;
  return in;
}
void physicsStep(QuadState& s, const QuadParams& p, const World& world, const float motor[4], const SimOptions& o, uint32_t seed,
                 uint64_t tick, double dt) {
  const double D = p.propD, D4 = D * D * D * D, A = kPi * D * D / 4;
  // Battery: open-circuit voltage, 70% ohmic and 30% polarisation (1.5 s) resistance, solved with the motors.
  const Rules& ru = o.rules;
  double cap = p.capacityAh * (1 - 0.25 * ru.wear), soc = 1 - s.usedAh / cap, dod = 1 - soc,
         r = p.rBatt * (1 + 0.8 * dod * dod * dod) * (1 + 1.5 * ru.wear) * (ru.cold ? 1.7 : 1) * (ru.sag ? 1 : 0.1), r0 = 0.7 * r;
  double voc = openCircuitCell(soc, p.vCellMax) * p.cells - s.vPol, num = voc, den = 1, duty[4];
  for (int i = 0; i < 4; i++) {
    duty[i] = s.crashed || s.arm[i] <= 0 ? 0 : escDuty(motor[i]);
    if (duty[i] > 0) {
      num += r0 * duty[i] * p.ke * s.motorW[i] / p.rEff;
      den += r0 * duty[i] * duty[i] / p.rEff;
    }
  }
  double v = std::max(num / den, 0.0);
  s.amps = 0;
  V3 wind;
  if (ru.wind > 0) {  // gusts of about 30%, weaker near the ground
    double a = ru.windDir * kPi / 180, k = ru.wind *
                                           (1 + 0.3 * smoothNoise(77, tick, 40, 1700) + 0.12 * smoothNoise(77, tick, 41, 310)) *
                                           clampv(0.45 + 0.05 * (s.pos.z - world.ground(s.pos.x, s.pos.y)), 0.45, 1.0);
    wind = {k * std::cos(a), k * std::sin(a), 0};
  }
  V3 up = s.q.rot({0, 0, 1}), vRel = s.q.inv(s.vel - wind), F, M, shift;
  double mass = p.mass;
  double spinH = 0, sumW = 0;
  for (int i = 0; i < 4; i++) {
    if (s.arm[i] <= 0) {  // the arm is gone: lighter, and out of balance
      s.motorW[i] = 0;
      mass -= p.armLossMass;
      shift = shift - p.motorPos[i] * p.armLossMass;
      continue;
    }
    double w = s.motorW[i], n = w / (2 * kPi), grip = propGrip(s.prop[i], p.blades);
    V3 vp = vRel + cross(s.w, p.motorPos[i]);
    double J = n > 5 ? vp.z / (n * D) : 0, x = J / p.j0, rel = ctScale(x), ct = p.ct0 * rel, cp = p.cp0 * cpScale(x);
    double T = grip * ct * kRho * n * n * D4, Q = std::max(grip, 0.01) * cp * kRho * n * n * D4 * D / (2 * kPi),
           T0 = grip * p.ct0 * kRho * n * n * D4;
    T *= p.installed;
    // Descending into the wake: strongest near 0.4-1.4 times hover induced velocity, blown clear by sideways air.
    const double R = D / 2;
    double vh = std::sqrt(std::max(T0, 1e-6) / (2 * kRho * A)), xd = -vp.z / vh, lat = std::sqrt(vp.x * vp.x + vp.y * vp.y) / vh;
    double target = n > 20 && xd > 0.15 && xd < 2.6
                        ? std::min((xd - 0.15) / 0.5, 1.0) * std::min((2.6 - xd) / 1.2, 1.0) * std::exp(-lat * lat * 0.8)
                        : 0;
    s.wash[i] += (target - s.wash[i]) * dt / (target > s.wash[i] ? 0.06 : 0.15);
    if (o.washStrength > 0 && s.wash[i] > 1e-4)
      T *= 1 - o.washStrength * s.wash[i] * clampv(0.26 + 0.13 * smoothNoise(seed, tick, 10 + i, 22), 0.0, 0.6);
    T *= translationalLift(p, rel, vh, vp.z, lat * vh, w * R);
    // Falling fast on slow propellers: the air hits the blades flat, beyond what the thrust curve covers.
    if (double cover = 0.6 * p.j0 * n * D; -vp.z > cover)
      T += grip * 0.5 * kRho * 1.1 * p.blades * 0.085 * D * R * (vp.z * vp.z - cover * cover);
    // Ground effect (Cheeseman-Bennett), height clamped so the measured ~20% peak gain is not exceeded.
    V3 mp = s.pos + s.q.rot(p.motorPos[i]);
    double hAbove = mp.z - std::max(world.ground(mp.x, mp.y), world.waterZ);
    if (hAbove < 4 * R && up.z > 0) {
      double k = R / (4 * std::max(hAbove, 0.62 * R));
      T *= 1 + (1 / (1 - k * k) - 1) * up.z;
    }
    // Motor: V = I R + ke w. Solved implicitly because the electrical damping is stiff on small motors.
    // No-load current is given near full speed. Most of it is iron loss, which fades as the motor slows down.
    // Only part of it brakes the shaft (logs with RPM: 0.2 to 0.3 of it), the rest just heats motor and ESC.
    const double iron = p.i0 * (0.25 + 0.75 * clampv(w * p.ke / std::max(v, 1.0), 0.0, 1.0)), i0 = 0.3 * iron;
    double tauAero = Q, dnew;
    if (duty[i] > 0) {
      double a = p.ke * p.ke / p.rEff, b = p.ke * duty[i] * v / p.rEff - p.ke * i0 - tauAero + 2 * tauAero,
             c = w > 1 ? 2 * tauAero / w : 0;
      dnew = (w + dt / p.jRotor * b) / (1 + dt / p.jRotor * (a + c));
      double I = (duty[i] * v - p.ke * dnew) / p.rEff, lim = p.escAmp;
      if (std::fabs(I) > lim) {
        I = clampv(I, -lim, lim);
        dnew = w + dt / p.jRotor * (p.ke * (I - i0) - tauAero);
      }
      s.amps += (I + iron - i0) * duty[i];
    } else
      dnew = w - dt / p.jRotor * (tauAero + p.ke * i0);
    dnew = std::max(dnew, 0.0);
    double react = -p.spin[i] * (Q + p.jRotor * (dnew - w) / dt);  // drag torque plus rotor acceleration
    s.motorW[i] = dnew;
    spinH += p.spin[i] * p.jRotor * dnew;
    sumW += dnew;
    V3 f{0, 0, T};
    if (s.prop[i] < 1 || s.arm[i] < 0.95) {
      // A chipped or missing blade, or a bent motor, pulls sideways once per turn.
      double U = p.prop.mass / p.blades * 0.6 * 0.28 * D *
                 (propImbalance(s.prop[i], p.blades) + (s.arm[i] < 0.95 ? 0.12 * (1 - s.arm[i]) : 0)),
             k = U * dnew * dnew * clampv(2.6 - dnew * dt, 0.15, 1.0);
      s.phase[i] = std::fmod(s.phase[i] + p.spin[i] * dnew * dt + 4 * kPi, 2 * kPi);
      f.x += k * std::cos(s.phase[i]);
      f.y += k * std::sin(s.phase[i]);
    }
    if (s.arm[i] < 0.6) {  // cracked arm: bends up under load, wears, and lets go when pulled too hard
      double bend = (0.6 - s.arm[i]) * 0.5 * T / p.maxThrust, load = std::fabs(T) / p.maxThrust + 0.012 * len(s.w);
      V3 in = norm(V3{-p.motorPos[i].x, -p.motorPos[i].y, 0});
      f += in * (T * bend);
      if (ru.damage > 0 && !ru.god) {
        s.arm[i] -= dt * 0.25 * (0.65 - s.arm[i]) * std::max(0.0, load - 0.45);
        if (s.arm[i] < 0.02 || load > 0.35 + 1.6 * s.arm[i]) s.arm[i] = 0;
      }
    }
    double kd = 0.0186 * kRho * D * D * D * w;
    f.x -= kd * vp.x;
    f.y -= kd * vp.y;  // rotor drag, linear in speed
    F += f;
    M += cross(p.motorPos[i], f);
    M.z += react;
  }
  (void)sumW;
  if (mass < p.mass) M += cross(F, shift * (1 / mass));
  s.amps += 0.4;
  s.usedAh = ru.god ? 0 : clampv(s.usedAh + ru.drain * s.amps * dt / 3600, 0.0, cap * 1.05);
  s.vPol += (s.amps * 0.3 * r - s.vPol) * dt / 1.5;
  s.vbat = v;
  for (int i = 0; i < 3; i++) F[i] -= 0.5 * kRho * p.cda[i] * std::fabs(vRel[i]) * vRel[i];
  double rot = 0.5 * kRho * p.cda.z * p.radius * p.radius * p.radius;
  for (int i = 0; i < 3; i++) M[i] -= rot * std::fabs(s.w[i]) * s.w[i];
  // Gyroscopic torque of body and rotors, taken in the middle of the step: taken at its start it would add energy to
  // every tumble. The force is turned to the attitude in the middle as well.
  const V3 w0 = s.w, v0 = s.vel;
  auto turn = [&](V3 w) { return p.inertiaInv * (M - cross(w, p.inertia * w + V3{0, 0, spinH})); };
  s.w = w0 + turn(w0 + turn(w0) * (dt / 2)) * dt;
  for (int i = 0; i < 3; i++) s.w[i] = clampv(s.w[i], -60.0, 60.0);
  s.vel += (s.q.rot(F + cross(w0, F) * (dt / 2)) * (1 / mass) + V3{0, 0, s.fate == kInWater ? -0.2 * kG : -kG}) * dt;
  if (s.fate == kInWater) {
    s.vel = s.vel * (1 - 2.5 * dt);
    s.w = s.w * (1 - 2.5 * dt);
  }
  // Contacts: body sphere plus one sphere per rotor. Fast quads look at places in between as well, so that no pole or
  // branch fits between two steps.
  const V3 pts[5] = {{0, 0, 0}, p.motorPos[0], p.motorPos[1], p.motorPos[2], p.motorPos[3]};
  const double tipR = p.frame.ducted ? D / 2 * 0.75 : D / 2 * 0.62, bodyR = p.frame.ducted ? 0.012 : 0.03;
  struct Touch {
    V3 n, at, nb, slide;  // normal; contact point from the centre, normal and friction so far in body axes
    double vn, give, push, jn;
    int part;
    bool soft;
  } touch[9];
  int hits = 0, looks = 1 + (int)std::min(len(s.vel) * dt / 0.02, 7.0);
  const double part = dt / looks;
  double hardest = 0, left = dt, dep;
  V3 n;
  s.onGround = false;
  const V3 half = s.vel * ((dt - part) / 2);
  const bool near = world.contact(s.pos + half, p.radius + 0.05 + len(half), n, dep);  // anything on the way at all?
  for (int look = 0; near && look < looks && !hits; look++) {
    if (look) s.pos += s.vel * part, left -= part;
    if (looks > 1 && !world.contact(s.pos, p.radius + 0.05, n, dep)) continue;
    for (int i = 0; i < 5; i++) {
      if (i && s.arm[i - 1] <= 0) continue;
      V3 arm = s.q.rot(pts[i]), c = s.pos + arm;
      double rad = i ? std::min(tipR, 0.03) : bodyR;
      // Rotor discs are flat: test the rim point nearest the obstacle as well as the hub.
      for (int e = 0; e < (i ? 2 : 1); e++) {
        if (e) {
          V3 t = n - up * dot(n, up);
          if (len(t) < 0.05) break;
          arm = arm - norm(t) * tipR;
          c = s.pos + arm;
          rad = 0.01;
        }
        Touch& h = touch[hits];
        double cd;
        if (!world.contact(c, rad, h.n, cd)) continue;
        s.onGround |= h.n.z > 0.7;
        h.part = i, h.soft = c.z - rad - world.ground(c.x, c.y) < 0.05, h.push = cd * 0.4, h.jn = 0, h.slide = {};
        h.at = s.q.inv(arm - h.n * rad);
        hits++;
        if (e && !p.frame.ducted && s.prop[i - 1] > 0 && !s.fate) {  // blades hitting something while they turn
          const double wr = s.motorW[i - 1], tip = wr * D / 2, x = std::max(0.0, tip - 45) / 100;
          if (ru.damage > 0 && !ru.god)
            s.prop[i - 1] =
                std::max(0.0, s.prop[i - 1] - ru.damage * dt * wr / (2 * kPi) * p.blades * 0.06 * x * x * (h.soft ? 0.25 : 1));
          s.motorW[i - 1] *= 0.985;
          // What stops the blade kicks the quad the other way.
          const V3 kick = cross(up, arm - s.q.rot(pts[i])) * (-p.spin[i - 1] * p.jRotor * wr * 0.015 / (tipR * tipR));
          s.vel += kick * (1 / mass);
          s.w += p.inertiaInv * cross(pts[i], s.q.inv(kick));
        }
      }
    }
  }
  if (hits) {
    // All contacts are solved together in body axes, a few rounds until they agree.
    V3 out, v = s.q.inv(s.vel);
    auto give = [&](V3 r, V3 u) { return 1 / mass + dot(u, cross(p.inertiaInv * cross(r, u), r)); };
    auto hit = [&](const Touch& h, V3 J) {
      v += J * (1 / mass);
      s.w += p.inertiaInv * cross(h.at, J);
    };
    for (int k = 0; k < hits; k++) {
      Touch& h = touch[k];
      out += h.n * std::max(0.0, h.push - dot(out, h.n));
      h.nb = s.q.inv(h.n);
      h.give = give(h.at, h.nb);
      h.vn = dot(v + cross(s.w, h.at), h.nb);
    }
    s.pos += out;
    double moved = 1;
    for (int round = 0; round < 4 && moved > 1e-3; round++) {
      moved = 0;
      for (int k = 0; k < hits; k++) {
        Touch& h = touch[k];
        const double want = h.vn < -0.3 ? -world.restitution * h.vn : 0, jn = h.jn;
        h.jn = std::max(0.0, jn + (want - dot(v + cross(s.w, h.at), h.nb)) / h.give);
        moved = std::max(moved, std::fabs(h.jn - jn) * h.give);
        if (h.jn != jn) hit(h, h.nb * (h.jn - jn));
        if (h.jn <= 0 && jn <= 0) continue;
        const V3 u = v + cross(s.w, h.at), ut = u - h.nb * dot(u, h.nb);
        const double ut2 = dot(ut, ut);
        V3 j = h.slide;
        if (ut2 > 1e-12) j += ut * (-1 / (1 / mass + dot(ut, cross(p.inertiaInv * cross(h.at, ut), h.at)) / ut2));
        const double j2 = dot(j, j), most = world.friction * h.jn;
        if (j2 > most * most) j = j * (most / std::sqrt(j2));
        hit(h, j - h.slide);
        h.slide = j;
      }
    }
    s.vel = s.q.rot(v);
    if (ru.damage > 0 && !ru.god && !s.fate)
      for (int k = 0; k < hits; k++) {
        const Touch& h = touch[k];
        if (h.vn >= -1) continue;
        double E = ru.damage * 0.5 * h.jn * -h.vn / (1 + world.restitution) * (h.soft ? 0.6 : 1);
        if (h.part) {
          double x = std::max(0.0, E / p.armBreakJ - 0.04), &a = s.arm[h.part - 1], &b = s.prop[h.part - 1];
          // Only so much energy can pass through an arm before it snaps; the rest stays in the quad.
          a = std::max(0.0, a - x);
          b = std::max(0.0, b - (p.frame.ducted ? 0.15 : 0.6) * x);
          if (a < 0.02) a = 0;
          E *= 0.5;
        }
        hardest = std::max(hardest, E / p.hullBreakJ);
        s.hull -= std::max(0.0, E / p.hullBreakJ - 0.01);
      }
  }
  s.acc = s.q.inv((s.vel - v0) * (1 / dt) + V3{0, 0, kG});
  for (int i = 0; i < 3; i++) s.acc[i] = clampv(s.acc[i], -156.0, 156.0);  // 16 g sensor range
  s.pos += (hits ? s.vel : (v0 + s.vel) * 0.5) * left;
  s.q = (s.q * Quat::rotvec((hits ? s.w : (w0 + s.w) * 0.5) * dt)).normalized();
  if (s.hull <= 0 || hardest > 0.2) {
    if (!s.fate) {  // the battery goes up
      s.fate = kExploded;
      for (int i = 0; i < 4; i++) {
        s.prop[i] = 0;
        if (tickNoise(seed, tick, 60 + i) > -0.3) s.arm[i] = 0;
      }
    }
    s.hull = 0;
  }
  if (!ru.god) {
    if (world.inWater(s.pos) && s.fate != kExploded) s.fate = kInWater;
  } else if (world.waterZ > world.ground(s.pos.x, s.pos.y) && s.pos.z < world.waterZ + 0.05) {
    s.pos.z = world.waterZ + 0.05;
    if (s.vel.z < 0) s.vel.z *= -0.3;
  }
  double lim = world.size;
  double top = world.spawn.z + std::max(200.0, lim);
  if (std::fabs(s.pos.x) > lim || std::fabs(s.pos.y) > lim || s.pos.z > top) {
    if (ru.god) {
      V3 c{clampv(s.pos.x, -lim, lim), clampv(s.pos.y, -lim, lim), std::min(s.pos.z, top)};
      for (int i = 0; i < 3; i++)
        if (c[i] != s.pos[i]) s.vel[i] = 0;
      s.pos = c;
    } else if (!s.fate)
      s.fate = kOutOfRange;
  }
  s.crashed = s.fate != kFine;
}
bool closeBy(const QuadState& a, const QuadParams& p, const QuadState& b, const QuadParams& q, double room) {
  const V3 d = a.pos - b.pos;
  const double r = p.radius + q.radius + room;
  return dot(d, d) < r * r;
}
bool collide(QuadState& a, const QuadParams& pa, QuadState& b, const QuadParams& pb, const Rules& ru, double dt) {
  if (a.fate || b.fate || !closeBy(a, pa, b, pb, 0.02)) return false;
  struct Side {
    QuadState& s;
    const QuadParams& p;
    double tip = p.propD / 2 * (p.frame.ducted ? 0.9 : 0.8);  // discs overlap a little less than they are wide
    V3 at(int i) const { return i ? s.q.rot(p.motorPos[i - 1]) : V3{}; }
    bool there(int i) const { return !i || s.arm[i - 1] > 0; }
  } A{a, pa}, B{b, pb};
  const V3 upA = a.q.rot({0, 0, 1}), upB = b.q.rot({0, 0, 1});
  // The point of a part that is nearest to c: the frame is a small ball, a propeller a flat disc.
  auto nearest = [](const Side& x, int i, V3 up, V3 c) {
    const V3 m = x.s.pos + x.at(i);
    if (!i) return m;
    V3 d = c - m;
    d = d - up * dot(d, up);
    const double l = len(d);
    return l > x.tip ? m + d * (x.tip / l) : m + d;
  };
  bool hit = false;
  for (int i = 0; i < 5; i++)
    for (int k = 0; k < 5; k++) {
      if (!A.there(i) || !B.there(k)) continue;
      V3 ca = nearest(A, i, upA, b.pos + B.at(k)), cb = nearest(B, k, upB, ca);
      ca = nearest(A, i, upA, cb);
      const double ra = i ? 0.012 : 0.03, rb = k ? 0.012 : 0.03;
      const V3 d = ca - cb;
      const double l = len(d), deep = ra + rb - l;
      if (deep <= 0) continue;
      const V3 apart = a.pos - b.pos, n = l > 1e-4 ? d * (1 / l) : len(apart) > 1e-6 ? norm(apart) : V3{0, 0, 1};  // towards a
      hit = true;
      const double share = pb.mass / (pa.mass + pb.mass);
      a.pos += n * (deep * 0.4 * share), b.pos += n * (-deep * 0.4 * (1 - share));
      const V3 at = cb + n * rb, la = at - a.pos, lb = at - b.pos;
      const V3 v = a.vel + a.q.rot(cross(a.w, a.q.inv(la))) - b.vel - b.q.rot(cross(b.w, b.q.inv(lb)));
      const double vn = dot(v, n);
      auto give = [&](const Side& x, V3 arm, V3 dir) {  // how easily this point moves
        const V3 r = x.s.q.inv(arm), u = x.s.q.inv(dir);
        return 1 / x.p.mass + dot(u, cross(x.p.inertiaInv * cross(r, u), r));
      };
      const bool hurts = ru.damage > 0 && !ru.god;
      auto blades = [&](Side& x, int part) {
        if (!part || !hurts || x.p.frame.ducted || x.s.prop[part - 1] <= 0) return;
        const double w = x.s.motorW[part - 1], q = std::max(0.0, w * x.p.propD / 2 - 45) / 100;
        x.s.prop[part - 1] = std::max(0.0, x.s.prop[part - 1] - ru.damage * dt * w / (2 * kPi) * x.p.blades * 0.06 * q * q);
        x.s.motorW[part - 1] *= 0.985;
      };
      blades(A, i), blades(B, k);
      if (vn >= 0) continue;
      const double im = give(A, la, n) + give(B, lb, n), j = -(1 + (vn < -0.3 ? 0.3 : 0)) * vn / im;
      if (hurts && vn < -1) {
        const double E = ru.damage * 0.25 / im * vn * vn;  // each of them takes half
        auto harm = [&](Side& x, int part) {
          double e = E;
          if (part) {
            const double y = std::max(0.0, e / x.p.armBreakJ - 0.04);
            double &arm = x.s.arm[part - 1], &prop = x.s.prop[part - 1];
            arm = std::max(0.0, arm - y);
            prop = std::max(0.0, prop - (x.p.frame.ducted ? 0.15 : 0.6) * y);
            if (arm < 0.02) arm = 0;
            e *= 0.5;
          }
          x.s.hull -= std::max(0.0, e / x.p.hullBreakJ - 0.01);
          if (e / x.p.hullBreakJ > 0.2) x.s.hull = 0;  // the next step sets the battery off
        };
        harm(A, i), harm(B, k);
      }
      V3 J = n * j;
      const V3 vt = v - n * vn;
      if (const double lt = len(vt); lt > 1e-6) {
        const V3 t = vt * (-1 / lt);
        J += t * std::min(lt / (give(A, la, t) + give(B, lb, t)), 0.3 * j);
      }
      auto push = [&](Side& x, V3 arm, V3 I) {
        x.s.vel += I * (1 / x.p.mass);
        x.s.w += x.p.inertiaInv * cross(x.s.q.inv(arm), x.s.q.inv(I));
        for (int z = 0; z < 3; z++) x.s.w[z] = clampv(x.s.w[z], -60.0, 60.0);
      };
      push(A, la, J), push(B, lb, J * -1);
    }
  return hit;
}
BenchPoint thrustBench(const QuadParams& p, double duty, double V) {
  double D4 = std::pow(p.propD, 4), w = 100;
  for (int i = 0; i < 4000; i++) {
    double n = w / (2 * kPi), Q = p.cp0 * kRho * n * n * D4 * p.propD / (2 * kPi), I = (duty * V - p.ke * w) / p.rEff;
    w += 0.0005 / p.jRotor * 0.05 * (p.ke * (I - p.i0) - Q) * 4;
  }
  double n = w / (2 * kPi);
  return {n * 60, p.ct0 * kRho * n * n * D4 / kG * 1000, (duty * V - p.ke * w) / p.rEff * duty};
}
FcIn Craft::sense(const QuadParams& p, const RcInput& rc, uint32_t seq, const SimOptions& o, uint64_t tick) {
  FcIn in = sensorRead(s, prevW, o, seed, tick, 1e-3);
  in.rc = rc;
  in.rcSeq = seq;
  prevW = s.w;
  if (s.crashed) in.rc.arm = 0;
  fc.yawDir = p.frame.propsOut ? -1.f : 1.f;
  return in;
}
void Craft::apply(const QuadParams& p, const World& w, const FcOut& f, const SimOptions& o, uint64_t tick) {
  out = f;
  physicsStep(s, p, w, out.motor, o, seed, tick, 1e-3);
}
void Craft::step(const QuadParams& p, const World& w, const RcInput& rc, uint32_t seq, const SimOptions& o, uint64_t tick,
                 SitlFc* sitl) {
  FcIn in = sense(p, rc, seq, o, tick);
  apply(p, w, sitl ? sitl->step(in, 1000) : fc.step(in, 1e-3), o, tick);
}
double hoverThrottle(const QuadParams& p) {  // lets a slow regulator hold the height and reads its output
  World w;
  w.size = 1e9;
  Craft c;
  resetQuad(c.s, p, w);
  c.s.pos.z = 500, c.s.onGround = false;
  RcInput r;
  double t = 0.2;
  for (int i = 0; i < 6000; i++) {
    r.arm = i > 50, r.mode = 1;
    if (i == 100) c.s.vel = {};
    if (i > 100) t = clampv(t - 0.0004 * clampv(c.s.vel.z, -1.0, 1.0), 0.01, 0.9);
    r.throttle = i > 100 ? (float)clampv(t - 0.12 * c.s.vel.z, 0.0, 1.0) : 0;
    c.step(p, w, r, i / 4 + 1, {}, i);
  }
  return t;
}
}  // namespace fpv
