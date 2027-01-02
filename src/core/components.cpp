#include "components.h"
#include "physics.h"
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include "../../third_party/json.hpp"
namespace fpv {
using nlohmann::json;
static json readJson(const std::string& p) {
  std::ifstream f(p);
  if (!f) throw std::runtime_error("cannot open " + p);
  try {
    return json::parse(f);
  } catch (std::exception& e) { throw std::runtime_error(p + ": " + e.what()); }
}
static V3 mm(const json& a) { return {a[0].get<double>() / 1000, a[1].get<double>() / 1000, a[2].get<double>() / 1000}; }
void Database::load(const std::string& dir) {
  json j = readJson(dir + "/components.json");
  std::string cur;
  try {
    for (auto& e : j["motors"]) {
      cur = e["id"];
      double r = e["r_mohm"].is_null() ? 0 : e["r_mohm"].get<double>();
      motors[cur] = {cur,
                     e["name"],
                     e["kv"],
                     e["stator_mm"][0],
                     e["stator_mm"][1],
                     e["mass_g"].get<double>() / 1000,
                     r / 1000,
                     e["r_eff_mohm"].get<double>() / 1000,
                     e["idle_a"],
                     e["max_a"],
                     e["cells"][0],
                     e["cells"][1],
                     e["shaft_mm"],
                     e.value("rotor_inertia_gcm2", 0.0) * 1e-7,
                     e.value("ripple_a", 0.0)};
    }
    for (auto& e : j["props"]) {
      cur = e["id"];
      props[cur] = {cur,
                    e["name"],
                    e["diameter_mm"].get<double>() / 1000,
                    e["pitch_in"].get<double>() * 0.0254,
                    e["blades"],
                    e["mass_g"].get<double>() / 1000,
                    e["ct0"],
                    e["cp0"],
                    e["j0"],
                    e["shaft_mm"]};
    }
    for (auto& e : j["batteries"]) {
      cur = e["id"];
      batteries[cur] = {cur,
                        e["name"],
                        e["cells"],
                        e["mah"],
                        e["c_rating"],
                        e["mass_g"].get<double>() / 1000,
                        e["ir_mohm_cell"].get<double>() / 1000,
                        e["v_max_cell"],
                        mm(e["dims_mm"])};
    }
    for (auto& e : j["escs"]) {
      cur = e["id"];
      escs[cur] = {
          cur, e["name"], e["amp_per_motor"], e["cells"][0], e["cells"][1], e["mass_g"].get<double>() / 1000, mm(e["dims_mm"])};
    }
    for (auto& e : j["frames"]) {
      cur = e["id"];
      frames[cur] = {cur,
                     e["name"],
                     e["wheelbase_mm"].get<double>() / 1000,
                     e["mass_g"].get<double>() / 1000,
                     e["arm_thickness_mm"].get<double>() / 1000,
                     e["arm_width_mm"].get<double>() / 1000,
                     mm(e["body_mm"]),
                     e["max_prop_mm"].get<double>() / 1000,
                     e["max_stator_mm"][0],
                     e["max_stator_mm"][1],
                     e["max_battery_g"].get<double>() / 1000,
                     e["min_prop_mm"].get<double>() / 1000,
                     e["arm_angle_deg"].get<double>() * kPi / 180,
                     e["ducted"],
                     e["props_out"],
                     mm(e["battery_pos_mm"]),
                     e["cda_m2"][0],
                     e["cda_m2"][1],
                     e["cda_m2"][2],
                     e.value("inertia_factor", 1.0),
                     e.value("pusher", false),
                     e.value("duct_mass_g", 0.0) / 1000,
                     e.value("installed", 0.0),
                     e.contains("camera_mm") ? mm(e["camera_mm"]) : V3{},
                     e.value("max_esc_mm", 1000.0) / 1000};
    }
    j = readJson(dir + "/quads.json");
    for (auto& e : j["quads"]) {
      cur = e["id"];
      QuadConfig q;
      q.preset = cur;
      q.name = e["name"];
      q.motor = e["motor"];
      q.prop = e["prop"];
      q.battery = e["battery"];
      q.esc = e["esc"];
      q.frame = e["frame"];
      q.cameraTilt = e["camera_tilt_deg"];
      q.boardAmps = e.value("electronics_a", 0.4);
      for (auto& x : e["extras"])
        q.extras.push_back({x["name"], x["mass_g"].get<double>() / 1000, mm(x["pos_mm"]), mm(x["dims_mm"])});
      for (auto& x : e["cli"]) q.cli.push_back(x);
      if (e.contains("tunes"))
        for (auto& x : e["tunes"]) q.tunes.push_back({x["name"], x["cli"].get<std::vector<std::string>>()});
      quads[cur] = q;
    }
  } catch (json::exception& e) { throw std::runtime_error("component data, entry '" + cur + "': " + e.what()); }
}
static std::string fmt(const char* f, ...) {
  char b[400];
  va_list a;
  va_start(a, f);
  vsnprintf(b, sizeof b, f, a);
  va_end(a);
  return b;
}
// The same motor wound for another KV. Turns go with 1/KV, so resistance goes with 1/KV^2 and
// the current it takes and wastes goes with KV.
Motor rewound(Motor m, double kv) {
  if (kv <= 0) return m;
  double k = kv / m.kv;
  m.kv = kv;
  m.rDc /= k * k;
  m.rEff /= k * k;
  m.i0 *= k;
  m.iMax *= k;
  m.ripple *= k;
  return m;
}
std::vector<std::string> validate(const Database& db, const QuadConfig& q) {
  std::vector<std::string> e;
  auto miss = [&](const char* k, const std::string& id, bool ok) {
    if (!ok) e.push_back(fmt("Unknown %s '%s'.", k, id.c_str()));
    return ok;
  };
  bool ok = miss("motor", q.motor, db.motors.count(q.motor)) & miss("prop", q.prop, db.props.count(q.prop)) &
            miss("battery", q.battery, db.batteries.count(q.battery)) & miss("ESC", q.esc, db.escs.count(q.esc)) &
            miss("frame", q.frame, db.frames.count(q.frame));
  if (!ok) return e;
  if (q.kv < 0 || (q.kv > 0 && (q.kv < db.motors.at(q.motor).kv * 0.5 || q.kv > db.motors.at(q.motor).kv * 1.6)))
    e.push_back(fmt("KV out of range: %s can be wound for %.0f to %.0f KV.", db.motors.at(q.motor).name.c_str(),
                    db.motors.at(q.motor).kv * 0.5, db.motors.at(q.motor).kv * 1.6));
  const Motor m = rewound(db.motors.at(q.motor), q.kv);
  auto& p = db.props.at(q.prop);
  auto& b = db.batteries.at(q.battery);
  auto& s = db.escs.at(q.esc);
  auto& f = db.frames.at(q.frame);
  if (q.payload < 0 || q.payload > f.maxBattery * 0.6)
    e.push_back(
        fmt("Extra weight out of range: %s carries at most %.0f g besides the battery.", f.name.c_str(), f.maxBattery * 600));
  if (b.mass > f.maxBattery)
    e.push_back(fmt("Battery too heavy for the frame: %s weighs %.0f g, but %s carries at most %.0f g.", b.name.c_str(),
                    b.mass * 1e3, f.name.c_str(), f.maxBattery * 1e3));
  if (m.statorD > f.maxStatorD || m.statorH > f.maxStatorH)
    e.push_back(fmt("Motor too large for the frame: %s has a %.0fx%.0f mm stator, but %s fits at most %.0fx%.0f mm.",
                    m.name.c_str(), m.statorD, m.statorH, f.name.c_str(), f.maxStatorD, f.maxStatorH));
  if (p.diameter > f.maxProp + 1e-6)
    e.push_back(fmt("Props too large for the frame: %s is %.0f mm across, but %s fits at most %.0f mm.", p.name.c_str(),
                    p.diameter * 1e3, f.name.c_str(), f.maxProp * 1e3));
  if (p.diameter < f.minProp - 1e-6)
    e.push_back(fmt("Props too small for the frame: %s is %.0f mm across, but %s needs at least %.0f mm.", p.name.c_str(),
                    p.diameter * 1e3, f.name.c_str(), f.minProp * 1e3));
  if (std::max(s.dims.x, s.dims.y) > f.maxEsc + 1e-6)
    e.push_back(fmt("ESC too large for the frame: %s is %.0f mm long, but %s has room for %.0f mm.", s.name.c_str(),
                    std::max(s.dims.x, s.dims.y) * 1e3, f.name.c_str(), f.maxEsc * 1e3));
  if (b.cells > s.cellsMax || b.cells < s.cellsMin)
    e.push_back(fmt("Battery voltage outside the ESC rating: %s is %dS, but %s accepts %dS to %dS.", b.name.c_str(), b.cells,
                    s.name.c_str(), s.cellsMin, s.cellsMax));
  if (b.cells > m.cellsMax || b.cells < m.cellsMin)
    e.push_back(fmt("Battery voltage outside the motor rating: %s is %dS, but %s is rated %dS to %dS.", b.name.c_str(), b.cells,
                    m.name.c_str(), m.cellsMin, m.cellsMax));
  if (m.iMax > s.ampPerMotor * 1.3)
    e.push_back(fmt("Motor can overload the ESC: %s peaks at %.0f A, but %s is rated %.0f A per motor.", m.name.c_str(), m.iMax,
                    s.name.c_str(), s.ampPerMotor));
  if (std::fabs(m.shaft - p.shaft) > 0.3)
    e.push_back(fmt("Prop does not fit the motor shaft: %s has a %.1f mm bore, but %s has a %.1f mm shaft.", p.name.c_str(),
                    p.shaft, m.name.c_str(), m.shaft));
  return e;
}
bool fitPart(const Database& db, QuadConfig& q, Part part, const std::string& id) {
  QuadConfig c = q;
  c.kv = 0;
  (part == Part::Frame   ? c.frame
   : part == Part::Motor ? c.motor
   : part == Part::Prop  ? c.prop
   : part == Part::Esc   ? c.esc
                         : c.battery) = id;
  int best = 9;
  auto test = [&](const std::string& m, const std::string& p, const std::string& b) {
    const int n = (m != c.motor) + (p != c.prop) + (b != c.battery);
    if (n >= best || (part == Part::Motor && m != c.motor) || (part == Part::Prop && p != c.prop) ||
        (part == Part::Battery && b != c.battery))
      return;
    QuadConfig t = c;
    t.motor = m, t.prop = p, t.battery = b;
    if (validate(db, t).empty()) best = n, q = t;
  };
  test(c.motor, c.prop, c.battery);
  if (best)
    for (auto& [m, x] : db.motors)
      for (auto& [p, y] : db.props)
        for (auto& [b, z] : db.batteries) test(m, p, b);
  return best < 9;
}
namespace {
struct Mass {
  double m;
  V3 p;
  double ix, iy, iz;
};  // point of mass plus its own principal inertia
Mass box(double m, V3 p, V3 d) {
  return {m, p, m / 12 * (d.y * d.y + d.z * d.z), m / 12 * (d.x * d.x + d.z * d.z), m / 12 * (d.x * d.x + d.y * d.y)};
}
Mass cyl(double m, V3 p, double r, double h) {
  double t = m * (3 * r * r + h * h) / 12;
  return {m, p, t, t, m * r * r / 2};
}
}  // namespace
QuadParams buildQuad(const Database& db, const QuadConfig& q) {
  auto errs = validate(db, q);
  if (!errs.empty()) {
    std::string s;
    for (auto& x : errs) s += (s.empty() ? "" : " ") + x;
    throw std::runtime_error(s);
  }
  QuadParams o;
  o.config = q;
  if (q.tune >= 0 && q.tune < (int)q.tunes.size())
    for (auto& x : q.tunes[q.tune].cli) o.config.cli.push_back(x);
  if (!o.config.cli.empty()) o.tune.read(o.config.cli);
  o.motor = rewound(db.motors.at(q.motor), q.kv);
  o.prop = db.props.at(q.prop);
  o.battery = db.batteries.at(q.battery);
  o.frame = db.frames.at(q.frame);
  auto& m = o.motor;
  auto& p = o.prop;
  auto& b = o.battery;
  auto& f = o.frame;
  auto& esc = db.escs.at(q.esc);
  double L = f.wheelbase / 2, ax = L * std::cos(f.armAngle), ay = L * std::sin(f.armAngle);
  const double hang = f.pusher ? -1 : 1;  // upside down the motor is taller than its stator by the base and the cables
  const double mz = f.pusher ? -f.armThick / 2 - 1.4 * m.statorH / 1000 : f.armThick / 2 + m.statorH / 1000,  // motor centre
               propZ = mz + hang * m.statorH / 1000 * (f.pusher ? 2 : 1.5);
  V3 mp[4] = {{-ax, -ay, mz}, {ax, -ay, mz}, {-ax, ay, mz}, {ax, ay, mz}};
  std::vector<Mass> parts;
  // Frame: arm mass follows carbon volume, capped at 60%; the rest is the centre body.
  double armLen = L, armVol = 4 * armLen * f.armWidth * f.armThick, armMass = std::min(0.6 * f.mass, armVol * 1600.0);
  if (f.ducted) armMass = f.ductMass > 0 ? f.ductMass : 0.7 * f.mass;  // whoop frames carry their mass in the duct rings
  parts.push_back(box(f.mass - armMass, {0, 0, f.pusher ? f.body.z * 0.2 : f.body.z / 2}, f.body));
  for (auto& c : mp) {
    if (f.ducted) {
      double r = p.diameter / 2 + 0.002, mr = armMass / 4;
      parts.push_back({mr, {c.x, c.y, f.pusher ? propZ : 0.004}, mr * r * r / 2, mr * r * r / 2, mr * r * r});
    } else {
      V3 d = norm({c.x, c.y, 0});
      double i = armMass / 4 * armLen * armLen / 12;
      parts.push_back({armMass / 4, {c.x / 2, c.y / 2, 0}, i * d.y * d.y, i * d.x * d.x, i});
    }
    parts.push_back(cyl(m.mass, c, m.statorD / 2000 * 1.2, m.statorH / 1000 * 2.5));
    double r = p.diameter / 2;
    parts.push_back(
        {p.mass, {c.x, c.y, propZ}, p.mass * r * r / 8, p.mass * r * r / 8, p.mass * r * r / 4});
  }
  parts.push_back(box(esc.mass, {0, 0, f.pusher ? -0.008 : f.body.z * 0.3}, esc.dims));
  parts.push_back(box(b.mass, f.batteryPos, b.dims));
  if (q.payload > 0) {
    double d = std::cbrt(q.payload / 1100);  // about as dense as an action camera
    parts.push_back(box(q.payload, {f.body.x * 0.3, 0, f.body.z + d / 2}, {d, d, d}));
  }
  for (auto& x : q.extras) parts.push_back(box(x.mass, x.pos, x.dims));
  V3 c;
  for (auto& x : parts) {
    o.mass += x.m;
    c += x.p * x.m;
  }
  o.com = c * (1 / o.mass);
  for (auto& x : parts) {
    V3 r = x.p - o.com;
    double rr = dot(r, r), own[3] = {x.ix, x.iy, x.iz};
    for (int i = 0; i < 3; i++)
      for (int k = 0; k < 3; k++) o.inertia.m[i][k] += (i == k ? own[i] + x.m * rr : 0) - x.m * r[i] * r[k];
  }
  for (auto& row : o.inertia.m)
    for (double& x : row) x *= f.inertiaFactor;
  o.inertiaInv = o.inertia.inverse();
  // Betaflight "props in": RR and FL clockwise, FR and RL counter-clockwise.
  double s = f.propsOut ? -1 : 1;
  o.spin = {-s, s, s, -s};
  for (int i = 0; i < 4; i++) o.motorPos[i] = V3{mp[i].x, mp[i].y, propZ} - o.com;
  o.ke = 60 / (2 * kPi * m.kv);
  // Benches run the motor until it is hot. In flight it keeps more speed: 0.7 fits the logs of two 6S quads best. No log of
  // smaller quads with known motors was found, so those stay as on the bench.
  const double flight = b.cells > 4 ? 0.7 : 1;
  // Such logs also show 1.4 to 2.0 % more duty than DShot asks for, and little friction. All in docs/blackbox.md.
  if (b.cells > 1) o.dutyExtra = 0.015, o.shaftShare = 0.3;
  o.rBench = m.rEff;
  o.rEff = m.rEff * flight;
  o.i0 = m.i0;
  o.iMax = m.iMax;
  o.escAmp = esc.ampPerMotor * 1.3;
  double rb = m.statorD / 2000 * 1.15;  // bell: about 45% of motor mass on a ring just outside the stator
  // Logs with RPM give resistance times inertia; this sum fits them with the resistance of the bench.
  o.jRotor = (0.45 * m.mass * rb * rb + 0.10 * p.mass * p.diameter * p.diameter / 4) / flight;
  if (m.jRotor > 0) o.jRotor = m.jRotor;
  o.ct0 = p.ct0;
  o.cp0 = p.cp0;
  o.j0 = p.j0;
  o.propD = p.diameter;
  {  // hover inflow over tip speed; share of the torque that moves air, the rest is blade drag
    const double ct = p.ct0 * 4 / (kPi * kPi * kPi);
    o.inflow = std::sqrt(ct / 2);
    const double r = std::max(p.j0 / kPi / o.inflow, 1.35);
    o.bladeGain = r / (r - 1);
    o.inducedShare = clampv(1.15 * ct * o.inflow / (p.cp0 * 4 / (kPi * kPi * kPi * kPi)), 0.3, 0.85);
  }
  o.blades = p.blades;
  o.cells = b.cells;
  o.capacityAh = b.mah / 1000;
  // In flight packs sag more than their cell resistance says: logs of three quads with 4S and 6S, docs/blackbox.md. No log
  // of a 1S pack was found.
  o.rBatt = b.cells > 1 ? 1.3 * b.rCell * b.cells + 0.011 : b.rCell + 0.012;
  o.vCellMax = b.vMax;
  o.cda = {f.cdaX, f.cdaY, f.cdaZ};
  o.radius = L + p.diameter / 2;
  o.armBreakJ = 2.6e6 * L * f.armWidth * f.armThick * (f.ducted ? 4 : 1);  // 5-inch arm: about 25 J
  o.hullBreakJ = 8 * o.armBreakJ;
  o.armLossMass = armMass / 4 + m.mass + p.mass;
  // On the quad a propeller gives less than on the test bench: it blows on arms and body, a whoop has its duct and the
  // plate below as well.
  o.installed = f.installed > 0 ? f.installed : f.ducted ? 0.85 : 0.92;
  o.maxThrust = o.installed * thrustBench(o, 1, o.vCellMax * o.cells * 0.92).thrustG * kG / 1000;
  return o;
}
}  // namespace fpv
