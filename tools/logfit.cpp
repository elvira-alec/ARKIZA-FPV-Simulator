// Compares the engine with a Betaflight blackbox log and says which numbers of the quad would fit it better.
//   fpv_logfit data freestyle5 LOG00001.BFL mass=655 kv=1960 poles=14
// A .bbl or .bfl file needs blackbox_decode (betaflight/blackbox-tools) in the PATH or in BLACKBOX_DECODE; its .csv works too.
// Blocks of 10 s take turns: one is used for the fit, the next one only for the check. See docs/blackbox.md.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include "physics.h"
using namespace fpv;
struct Log {
  std::vector<std::array<float, 4>> u, w;  // motor command 0 to 1, rad/s
  std::vector<double> v, amps, accZ;
  std::vector<V3> gyro;
  bool rpm = false, current = false;
  size_t n() const { return u.size(); }
};
static std::string decoded(const std::string& path) {
  const auto dot = path.rfind('.');
  if (dot != std::string::npos && path.substr(dot) == ".csv") return path;
  if (path.find_first_of("'\\") != std::string::npos) throw std::runtime_error("no quotes in file names please");
  const char* tool = std::getenv("BLACKBOX_DECODE");
  const std::string cmd = std::string("'") + (tool ? tool : "blackbox_decode") + "' '" + path + "'";
  if (std::system(cmd.c_str())) throw std::runtime_error("blackbox_decode failed, is it installed?");
  const std::string csv = path.substr(0, dot) + ".01.csv";
  if (!std::ifstream(csv)) throw std::runtime_error("no " + csv + " after decoding");
  return csv;
}
static Log read(const std::string& path, double poles, double accOne) {
  std::ifstream f(path);
  if (!f) throw std::runtime_error("cannot open " + path);
  std::string line, cell;
  std::getline(f, line);
  std::map<std::string, int> col;
  std::stringstream head(line);
  for (int i = 0; std::getline(head, cell, ','); i++) {
    cell.erase(0, cell.find_first_not_of(" \""));
    cell.erase(cell.find_last_not_of(" \"\r") + 1);
    if (const auto unit = cell.find(" ("); unit != std::string::npos) cell.erase(unit);
    col[cell] = i;
  }
  auto need = [&](const std::string& s) {
    if (!col.count(s)) throw std::runtime_error("the log has no " + s);
    return col[s];
  };
  auto have = [&](const std::string& s) { return col.count(s) ? col[s] : -1; };
  const int ct = need("time"), cv = need("vbatLatest"), ca = have("amperageLatest"), cz = have("accSmooth[2]");
  int cm[4], ce[4], cg[3];
  for (int i = 0; i < 4; i++) {
    cm[i] = need("motor[" + std::to_string(i) + "]"), ce[i] = have("eRPM[" + std::to_string(i) + "]");
    if (i < 3) cg[i] = need("gyroADC[" + std::to_string(i) + "]");
  }
  Log o;
  o.rpm = ce[0] >= 0, o.current = ca >= 0;
  std::vector<double> x(col.size()), old;
  double t0 = -1;
  while (std::getline(f, line)) {  // to 1 kHz, straight lines in between
    const char* p = line.c_str();
    size_t k = 0;
    for (; k < x.size() && *p; k++) {
      char* e;
      x[k] = std::strtod(p, &e);
      while (*e && *e != ',') e++;
      p = *e ? e + 1 : e;
    }
    if (k < x.size() / 2) continue;
    if (t0 < 0) t0 = x[ct], old = x;
    if (x[ct] < old[ct] || x[ct] > old[ct] + 1e6) continue;  // damaged line
    while (t0 + o.n() * 1000. <= x[ct]) {
      const double a = x[ct] > old[ct] ? (t0 + o.n() * 1000. - old[ct]) / (x[ct] - old[ct]) : 1;
      auto at = [&](int c) { return c < 0 ? 0 : old[c] + (x[c] - old[c]) * a; };
      std::array<float, 4> u{}, w{};
      for (int i = 0; i < 4; i++) {
        u[i] = (float)clampv((at(cm[i]) - 48) / 1999, 0.0, 1.0);
        w[i] = (float)(at(ce[i]) * 100 / (poles / 2) * 2 * kPi / 60);
      }
      o.u.push_back(u), o.w.push_back(w), o.v.push_back(at(cv)), o.amps.push_back(at(ca)), o.accZ.push_back(at(cz) / accOne);
      o.gyro.push_back(V3{at(cg[0]), at(cg[1]), at(cg[2])} * (kPi / 180));
    }
    old = x;
  }
  if (o.n() < 25000) throw std::runtime_error("the log is shorter than 25 s");
  if (*std::max_element(o.v.begin(), o.v.end()) > 90)
    for (double& v : o.v) v /= 10;
  return o;
}
struct Ran {
  std::vector<std::array<float, 4>> w;
  std::vector<double> amps;
};
// The engine turns the motors with the logged commands and the logged voltage, in still air.
static Ran replay(const Log& l, QuadParams p) {
  static World sky;
  sky.size = 1e9;
  Ran r;
  QuadState s;
  resetQuad(s, p, sky);
  p.rBatt = 1e-6;
  SimOptions o;
  o.sensors = false, o.washStrength = 0, o.rules.god = true;
  const double full = openCircuitCell(1, p.vCellMax) * p.cells;
  for (size_t i = 0; i < l.n(); i++) {
    std::array<float, 4> w;
    for (int k = 0; k < 4; k++) w[k] = (float)s.motorW[k];
    r.w.push_back(w);
    s.pos = {0, 0, 1000}, s.vel = {}, s.q = Quat{}, s.w = l.gyro[i], s.usedAh = 0, s.vPol = full - l.v[i];
    physicsStep(s, p, sky, l.u[i < 2 ? 0 : i - 2].data(), o, 1, i, 1e-3);  // RPM arrives about 2 ms late
    r.amps.push_back(s.amps);
  }
  return r;
}
static bool used(const Log& l, size_t i, int part) {  // part 0 = fit, 1 = check
  if (i < 1500 || int(i / 10000) % 2 != part) return false;
  for (float w : l.w[i])
    if (w < 300) return false;
  return true;
}
static double rpmError(const Log& l, const Ran& r, int part, int every = 1) {
  double sum = 0;
  size_t n = 0;
  for (size_t i = 0; i < l.n(); i += every)
    if (used(l, i, part))
      for (int k = 0; k < 4; k++) {
        const double d = (r.w[i][k] - l.w[i][k]) / std::max(l.w[i][k], 800.f);
        sum += std::min(d * d, 0.04), n++;  // stalls and knocks do not count for more
      }
  return n ? std::sqrt(sum / n) : 0;
}
static double currentScale(const Log& l, const Ran& r, int part) {
  double a = 0, b = 0, x = 0, y = 0;
  for (size_t i = 0; i < l.n(); i++) {  // both smoothed over 0.3 s
    x += (l.amps[i] - x) / 300, y += (r.amps[i] - y) / 300;
    if (i > 1500 && int(i / 10000) % 2 == part && y > 3) a += x * y, b += y * y;
  }
  return b > 0 ? a / b : 0;
}
static QuadParams with(QuadParams p, const double* f) {  // KV, resistance, prop torque, rotor inertia, no-load current
  p.ke /= f[0], p.rEff *= f[1], p.cp0 *= f[2], p.jRotor *= f[3], p.i0 *= f[4];
  return p;
}
static void floating(const Log& l, const Ran& a, const Ran& b) {
  const int at[4] = {20, 50, 100, 200};
  std::vector<double> x[3][4];
  auto mean = [](const std::array<float, 4>& v) { return (double)(v[0] + v[1] + v[2] + v[3]) / 4; };
  std::vector<double> az[4];
  for (size_t i = 200; i + 300 < l.n(); i++) {
    if (mean(l.u[i]) < .45 || mean(l.u[i + 40]) > .16) continue;
    bool stays = true;
    for (int k = 40; k < 200; k++) stays &= mean(l.u[i + k]) < .2;
    size_t j = i;
    while (j < i + 40 && mean(l.u[j]) > .36) j++;
    if (stays)
      for (int k = 0; k < 4; k++) {
        x[0][k].push_back(mean(l.w[j + at[k]]) / mean(l.w[j - 40]));
        x[1][k].push_back(mean(a.w[j + at[k]]) / mean(a.w[j - 40]));
        x[2][k].push_back(mean(b.w[j + at[k]]) / mean(b.w[j - 40]));
        double z = 0;
        for (int q = -5; q <= 5; q++) z += l.accZ[j + at[k] + q] / 11;
        az[k].push_back(z);
      }
    i += 400;
  }
  printf("\nThrottle cuts: %zu\n", x[0][0].size());
  if (x[0][0].empty()) return;
  auto mid = [](std::vector<double> v) {
    return std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()), v[v.size() / 2];
  };
  printf("  time after the cut            20     50    100    200 ms\n");
  const char* name[3] = {"motor speed left, log", "  engine before", "  engine fitted"};
  for (int r = 0; r < 3; r++) {
    printf("  %-24s", name[r]);
    for (auto& v : x[r]) printf(" %6.2f", mid(v));
    printf("\n");
  }
  printf("  %-24s", "accelerometer up, g, log");
  for (auto& v : az) printf(" %6.2f", mid(v));
  printf("\n");
}
int main(int argc, char** argv) {
  if (argc < 4) {
    printf(
        "use: %s <data folder> <quad> <log.bbl or .csv> [mass=grams] [kv=..] [poles=14] [motor=..] [prop=..] [battery=..] "
        "[frame=..] [acc_1g=2048]\n",
        argv[0]);
    return 2;
  }
  try {
    Database db;
    db.load(argv[1]);
    if (!db.quads.count(argv[2])) throw std::runtime_error(std::string("no quad called ") + argv[2]);
    QuadConfig q = db.quads.at(argv[2]);
    double mass = 0, poles = 14, one = 2048, kv = 0;
    for (int i = 4; i < argc; i++) {
      const std::string s = argv[i], v = s.substr(s.find('=') + 1), k = s.substr(0, s.find('='));
      if (k == "mass")
        mass = std::atof(v.c_str()) / 1000;
      else if (k == "kv")
        kv = std::atof(v.c_str());
      else if (k == "poles")
        poles = std::atof(v.c_str());
      else if (k == "acc_1g")
        one = std::atof(v.c_str());
      else if (k == "motor")
        q.motor = v;
      else if (k == "prop")
        q.prop = v;
      else if (k == "battery")
        q.battery = v;
      else if (k == "frame")
        q.frame = v;
      else
        throw std::runtime_error("unknown option " + k);
    }
    q.kv = 0;
    QuadParams p = buildQuad(db, q);
    if (kv > 0) p.ke = 60 / (2 * kPi * kv);  // the resistance is fitted below
    const Log l = read(decoded(argv[3]), poles, one);
    printf("%s with %s, %s: %.0f s of log, %s\n", q.name.c_str(), p.motor.name.c_str(), p.prop.name.c_str(), l.n() / 1000.,
           l.rpm ? "with RPM" : "without RPM");
    double f[5] = {1, 1, 1, 1, 1};
    const Ran before = replay(l, p);
    Ran after = before;
    if (l.rpm) {
      // Least squares in the logarithms of the factors (Levenberg-Marquardt), from a few starts because they trade off.
      const int first = kv > 0 ? 1 : 0;  // the pilot knows the KV
      auto rest = [&](const double* x) {
        double g[5];
        for (int k = 0; k < 5; k++) g[k] = std::exp(x[k]);
        const Ran r = replay(l, with(p, g));
        std::vector<double> o;
        for (size_t i = 0; i < l.n(); i += 23)
          for (int k = 0; k < 4; k++)
            o.push_back(used(l, i, 0) ? clampv<double>((r.w[i][k] - l.w[i][k]) / std::max(l.w[i][k], 800.f), -0.2, 0.2) : 0.);
        return o;
      };
      auto square = [](const std::vector<double>& v) {
        double s = 0;
        for (double x : v) s += x * x;
        return s;
      };
      double least = 1e300;
      for (const double start : {0., .5}) {
        double x[5] = {0, -start, start, start, -1.5 * start}, damp = 1e-2;
        std::vector<double> r = rest(x);
        double e = square(r);
        for (int round = 0; round < 12; round++) {
          std::vector<double> d[5];
          double A[5][6] = {};
          for (int k = first; k < 5; k++) {
            double y[5];
            std::copy(x, x + 5, y);
            y[k] += 0.02;
            d[k] = rest(y);
            for (size_t i = 0; i < r.size(); i++) d[k][i] = (d[k][i] - r[i]) / 0.02;
          }
          for (int a = first; a < 5; a++) {
            for (int b = first; b < 5; b++)
              for (size_t i = 0; i < r.size(); i++) A[a][b] += d[a][i] * d[b][i];
            for (size_t i = 0; i < r.size(); i++) A[a][5] -= d[a][i] * r[i];
          }
          bool better = false;
          const double was = e;
          for (int tries = 0; tries < 6 && !better; tries++) {
            double M[5][6], y[5];
            std::memcpy(M, A, sizeof M);
            for (int a = first; a < 5; a++) M[a][a] += damp * A[a][a] + 1e-9;
            for (int c = first; c < 5; c++)
              for (int q = first; q < 5; q++)
                if (q != c) {
                  const double g = M[q][c] / M[c][c];
                  for (int k = c; k < 6; k++) M[q][k] -= g * M[c][k];
                }
            for (int k = 0; k < 5; k++) {
              const double most = k ? 1.6 : 0.3;
              y[k] = k < first ? x[k] : clampv(x[k] + clampv(M[k][5] / M[k][k], -0.4, 0.4), -most, most);
            }
            const std::vector<double> n = rest(y);
            if (square(n) < e)
              e = square(n), r = n, std::copy(y, y + 5, x), damp *= 0.2, better = true;
            else
              damp *= 6;
          }
          if (!better || e > was * 0.9995) break;
        }
        if (e < least) {
          least = e;
          for (int k = 0; k < 5; k++) f[k] = std::exp(x[k]);
        }
      }
      after = replay(l, with(p, f));
      printf("\nMotor speed, error rms            before   fitted\n");
      printf("  blocks used for the fit         %5.2f %%  %5.2f %%\n", rpmError(l, before, 0) * 100, rpmError(l, after, 0) * 100);
      printf("  blocks held back                %5.2f %%  %5.2f %%\n", rpmError(l, before, 1) * 100, rpmError(l, after, 1) * 100);
      double scale = 1;
      if (l.current) {
        // RPM alone gives R x torque and R x inertia, not the three on their own. The current says which.
        printf("Current, log / engine             %5.2f    %5.2f\n", currentScale(l, before, 1), currentScale(l, after, 1));
        scale = clampv(currentScale(l, after, 0), 0.4, 2.5);
      }
      const double flight = p.rEff / p.rBench;
      printf("\nWould fit this log (current sensor trusted):\n");
      printf("  motor  kv %.0f   r_eff_mohm %.0f   rotor_inertia_gcm2 %.2f\n", 60 / (2 * kPi * p.ke) * f[0],
             p.rEff * f[1] / scale / flight * 1e3, p.jRotor * f[3] * scale * 1e7);
      printf("  prop   cp0 %.3f\n", p.cp0 * f[2] * scale);
      floating(l, before, after);
    } else
      printf("Set dshot_bidir = ON and log again: without RPM only battery, hover and thrust are compared.\n");
    // Thrust per speed squared and hover, from quiet flight.
    std::vector<double> kt, duty, volt;
    double slow = 1, calm = 0;
    for (size_t i = 0; i < l.n(); i++) {
      slow += (l.accZ[i] - slow) / 200, calm = std::max(calm * 0.997, len(l.gyro[i]));
      double w2 = 0, u = 0;
      for (int k = 0; k < 4; k++) w2 += l.w[i][k] * l.w[i][k], u += l.u[i][k] / 4;
      if (i > 3000 && u > .1 && u < .6 && calm < .8 && std::fabs(slow - 1) < .05) {
        duty.push_back(u), volt.push_back(l.v[i]);
        if (w2 > 1e5) kt.push_back(l.accZ[i] * kG / w2);
      }
    }
    if (duty.size() > 500) {
      auto mid = [](std::vector<double> v) {
        return std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end()), v[v.size() / 2];
      };
      printf("\nHover: motors at %.1f %% and %.1f V", mid(duty) * 100, mid(volt));
      if (!kt.empty()) {
        const double D4 = std::pow(p.propD, 4), k = mid(kt), m = mass > 0 ? mass : p.mass;
        const double ct = k * m * 4 * kPi * kPi / (kRho * D4 * p.installed);
        printf(", thrust fits ct0 %.3f at %.0f g (engine %.3f)%s", ct, m * 1000, p.ct0,
               mass > 0 ? "" : " - give the real mass= to trust this");
      }
      printf("\n");
    }
    if (l.current) {  // V = V0 - R I - Rs (I, 1.5 s behind) - c Ah: normal equations
      double A[4][5] = {}, lag = 0, ah = 0;
      for (size_t i = 0; i < l.n(); i++) {
        lag += (l.amps[i] - lag) / 1500, ah += l.amps[i] / 3.6e6;
        const double x[5] = {1, -l.amps[i], -lag, -ah, l.v[i]};
        if (i > 1500)
          for (int r = 0; r < 4; r++)
            for (int c = 0; c < 5; c++) A[r][c] += x[r] * x[c];
      }
      for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++)
          if (r != c && A[c][c] != 0) {
            const double g = A[r][c] / A[c][c];
            for (int k = c; k < 5; k++) A[r][k] -= g * A[c][k];
          }
      const double fast = A[1][4] / A[1][1], late = A[2][4] / A[2][2];
      printf("Battery: %.0f mohm at once and %.0f mohm within 1.5 s, engine %.0f and %.0f\n", fast * 1e3, late * 1e3,
             p.rBatt * 700, p.rBatt * 300);
      if (p.cells > 1) printf("  battery  ir_mohm_cell %.1f\n", std::max(0.0, (fast + late - 0.011) / 1.3 / p.cells) * 1e3);
    }
  } catch (std::exception& e) {
    fprintf(stderr, "%s\n", e.what());
    return 1;
  }
}
