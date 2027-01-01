// Datagram formats shared by server and client. Little-endian on every supported platform.
#pragma once
#include "net.h"
#include "physics.h"
namespace fpv {
constexpr int kProto = 9, kBlock = 4;  // the sticks count every 4 ticks (250 Hz)
constexpr int kLobbySize = 10;         // most pilots on one map, one colour for each
enum : uint8_t { kInput = 1, kState = 2 };
// Paint numbers (kPaint) of the pilots of a lobby, told apart even when far away.
constexpr int kPilotPaint[kLobbySize] = {5, 9, 13, 7, 6, 10, 4, 1, 12, 8};
struct InputSample {
  int16_t roll = 0, pitch = 0, yaw = 0;
  uint16_t throttle = 0;
  uint8_t flags = 0;
};  // flags: 1 arm, 2-4 mode, 8 reset, 16-128 where to: 0 the platform of the map, otherwise track + 1
inline InputSample packRc(const RcInput& r, bool reset, int track = -1) {
  auto q = [](float v) { return (int16_t)std::lround(clampv(v, -1.f, 1.f) * 32767); };
  return {q(r.roll), q(r.pitch), q(r.yaw), (uint16_t)std::lround(clampv(r.throttle, 0.f, 1.f) * 65535),
          (uint8_t)((r.arm ? 1 : 0) | (r.mode & 3) << 1 | (reset ? 8 : 0) | clampv(track + 1, 0, 15) << 4)};
}
inline int resetTrack(const InputSample& s) { return (s.flags >> 4) - 1; }
inline RcInput unpackRc(const InputSample& s) {
  RcInput r;
  r.roll = s.roll / 32767.f;
  r.pitch = s.pitch / 32767.f;
  r.yaw = s.yaw / 32767.f;
  r.throttle = s.throttle / 65535.f;
  r.arm = s.flags & 1;
  r.mode = std::min((s.flags >> 1) & 3, 2);
  return r;
}
inline void put(Writer& w, const InputSample& s) {
  w.put(s.roll);
  w.put(s.pitch);
  w.put(s.yaw);
  w.put(s.throttle);
  w.put(s.flags);
}
inline InputSample getSample(Reader& r) {
  InputSample s;
  s.roll = r.get<int16_t>();
  s.pitch = r.get<int16_t>();
  s.yaw = r.get<int16_t>();
  s.throttle = r.get<uint16_t>();
  s.flags = r.get<uint8_t>();
  return s;
}
// Since version 8 everybody simulates the own quad at home, exactly as offline, and tells the server its way: one sample
// every kSampleTicks. The server checks it (judge.h), passes it on, times the laps and decides about collisions.
constexpr int kSampleTicks = 16, kSampleKeep = 1024;  // kept until the server has them, enough for 16 s without a link
struct FlightSample {
  uint32_t seq = 0, tick = 0;  // seq without gaps; tick is the clock of the pilot, in ms
  uint8_t stage = 0;           // the server counts it up with every new map, lobby or quad
  uint8_t epoch = 0;           // counted up with every reset
  uint8_t fixAck = 0, bumpAck = 0;
  V3 pos, vel;
  Quat q;
  V3 w;
  uint16_t rpm[4] = {};  // rad/s
  uint8_t flags = 0;     // see OtherState
  uint8_t blades = 0;
  uint8_t pilot = 0;  // 1-127 throttle stick, 128 arm switch
};
struct FlightPacket {
  uint32_t clientUs = 0;
  std::vector<FlightSample> samples;  // the newest ones first, then what the server misses
};
struct OtherState {
  uint8_t id = 0;
  uint32_t tick = 0;  // the clock of that pilot
  V3 pos, vel;
  Quat q;
  uint8_t rpm[4] = {};
  uint8_t flags = 0;   // 1 crashed, 2 armed, 4 exploded, 8 in water, 16-128 arm 0-3 missing
  uint8_t blades = 0;  // blades lost, two bits per prop
  uint32_t best = 0;   // best lap in ms on the track of the pilot who gets this packet, 0 = none
  uint16_t laps = 0;
};  // rpm in units of 25 rad/s
struct Bump {  // another quad was hit: added once to the own one
  uint8_t seq = 0, epoch = 0;
  V3 dv, dw;  // m/s in world axes, rad/s in body axes
  float prop[4] = {}, arm[4] = {}, hull = 0;  // what broke
};
struct StatePacket {
  uint32_t tick = 0, echoUs = 0, have = 0;  // have: all samples up to this one are here
  uint16_t echoHoldUs = 0;
  uint8_t upLoss = 0, stage = 0;
  uint8_t fixSeq = 0;
  bool fix = false;  // the way was not possible: go back to here
  V3 fixPos, fixVel;
  Quat fixQ;
  std::vector<Bump> bumps;  // until they are acknowledged
  uint8_t track = 0;        // the one flown last; best and laps belong to it
  uint32_t best = 0;        // since joining the lobby, a reset does not clear them
  uint16_t laps = 0;
  std::vector<OtherState> others;
};
inline void put(Writer& w, V3 v) {
  for (int i = 0; i < 3; i++) w.put((float)v[i]);
}
inline V3 getV(Reader& r) {
  V3 v;
  for (int i = 0; i < 3; i++) v[i] = r.get<float>();
  return v;
}
inline void putShort(Writer& w, V3 v, double k) {
  for (int i = 0; i < 3; i++) w.put((int16_t)std::lround(clampv(v[i] * k, -32767.0, 32767.0)));
}
inline V3 getShort(Reader& r, double k) {
  V3 v;
  for (int i = 0; i < 3; i++) v[i] = r.get<int16_t>() / k;
  return v;
}
inline void putQ(Writer& w, const Quat& q) {
  for (double v : {q.w, q.x, q.y, q.z}) w.put((int16_t)std::lround(clampv(v, -1.0, 1.0) * 32767));
}
inline Quat getQ(Reader& r) {
  Quat q;
  q.w = r.get<int16_t>() / 32767.0, q.x = r.get<int16_t>() / 32767.0;
  q.y = r.get<int16_t>() / 32767.0, q.z = r.get<int16_t>() / 32767.0;
  return q;
}
constexpr double kShortV = 100, kShortW = 500;
inline Bytes encode(const FlightPacket& p) {
  Writer w;
  w.put(p.clientUs);
  w.put((uint8_t)p.samples.size());
  for (auto& s : p.samples) {
    w.put(s.seq), w.put(s.tick);
    w.put(s.stage), w.put(s.epoch), w.put(s.fixAck), w.put(s.bumpAck);
    put(w, s.pos);
    putShort(w, s.vel, kShortV);
    putQ(w, s.q);
    putShort(w, s.w, kShortW);
    for (auto m : s.rpm) w.put(m);
    w.put(s.flags), w.put(s.blades), w.put(s.pilot);
  }
  return w.b;
}
inline bool finite(V3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
inline bool decode(const Bytes& b, FlightPacket& p) {
  Reader r(b);
  p.clientUs = r.get<uint32_t>();
  const int n = r.get<uint8_t>();
  if (n > 32) return false;
  p.samples.clear();
  for (int i = 0; i < n && r.ok; i++) {
    FlightSample s;
    s.seq = r.get<uint32_t>(), s.tick = r.get<uint32_t>();
    s.stage = r.get<uint8_t>(), s.epoch = r.get<uint8_t>(), s.fixAck = r.get<uint8_t>(), s.bumpAck = r.get<uint8_t>();
    s.pos = getV(r);
    s.vel = getShort(r, kShortV);
    s.q = getQ(r);
    s.w = getShort(r, kShortW);
    for (auto& m : s.rpm) m = r.get<uint16_t>();
    s.flags = r.get<uint8_t>(), s.blades = r.get<uint8_t>(), s.pilot = r.get<uint8_t>();
    const double l = s.q.w * s.q.w + s.q.x * s.q.x + s.q.y * s.q.y + s.q.z * s.q.z;
    if (!finite(s.pos) || len(s.pos) > 1e5 || !(l > 0.9 && l < 1.1)) return false;
    s.q = s.q.normalized();
    p.samples.push_back(s);
  }
  return r.ok;
}
inline uint8_t flagsOf(const QuadState& s, bool armed) {
  int f = (s.crashed ? 1 : 0) | (armed ? 2 : 0) | (s.fate == kExploded ? 4 : 0) | (s.fate == kInWater ? 8 : 0);
  for (int i = 0; i < 4; i++)
    if (s.arm[i] <= 0) f |= 16 << i;
  return (uint8_t)f;
}
inline uint8_t bladesOf(const QuadState& s, int blades) {
  int b = 0;
  for (int i = 0; i < 4; i++) b |= std::min(3, bladesLost(s.prop[i], blades)) << (2 * i);
  return (uint8_t)b;
}
inline FlightSample sampleOf(const Craft& c, const QuadParams& p, uint32_t tick) {
  FlightSample f;
  f.tick = tick;
  f.pos = c.s.pos, f.vel = c.s.vel, f.q = c.s.q, f.w = c.s.w;
  for (int i = 0; i < 4; i++) f.rpm[i] = (uint16_t)std::lround(clampv(c.s.motorW[i], 0.0, 65535.0));
  f.flags = flagsOf(c.s, c.out.armed), f.blades = bladesOf(c.s, p.blades);
  return f;
}
// The part of a quad that a sample tells. Battery and chips in the blades stay with the pilot.
inline QuadState stateOf(const FlightSample& f, const QuadParams& p) {
  QuadState s;
  s.pos = f.pos, s.vel = f.vel, s.q = f.q, s.w = f.w;
  s.vbat = openCircuitCell(0.7, p.vCellMax) * p.cells;
  s.crashed = f.flags & 1;
  s.fate = f.flags & 4 ? kExploded : f.flags & 8 ? kInWater : f.flags & 1 ? kOutOfRange : kFine;
  for (int i = 0; i < 4; i++) {
    s.motorW[i] = f.rpm[i];
    s.arm[i] = f.flags & (16 << i) ? 0 : 1;
    const int lost = f.blades >> (2 * i) & 3;
    s.prop[i] = lost ? std::max(0.0, 1 - lost / (double)p.blades) : 1;
  }
  return s;
}
inline Bytes encode(const StatePacket& p) {
  Writer w;
  w.put(p.tick), w.put(p.echoUs), w.put(p.have), w.put(p.echoHoldUs);
  w.put(p.upLoss), w.put(p.stage), w.put(p.fixSeq);
  w.put((uint8_t)p.fix);
  if (p.fix) put(w, p.fixPos), putShort(w, p.fixVel, kShortV), putQ(w, p.fixQ);
  w.put((uint8_t)p.bumps.size());
  for (auto& b : p.bumps) {
    w.put(b.seq), w.put(b.epoch);
    put(w, b.dv), put(w, b.dw);
    for (float x : b.prop) w.put((uint8_t)std::lround(clampv(x, 0.f, 1.f) * 255));
    for (float x : b.arm) w.put((uint8_t)std::lround(clampv(x, 0.f, 1.f) * 255));
    w.put((uint8_t)std::lround(clampv(b.hull, 0.f, 1.f) * 255));
  }
  w.put(p.track), w.put(p.best), w.put(p.laps);
  w.put((uint8_t)p.others.size());
  for (auto& t : p.others) {
    w.put(t.id), w.put(t.tick);
    put(w, t.pos);
    putQ(w, t.q);
    putShort(w, t.vel, kShortV);
    w.raw(t.rpm, 4);
    w.put(t.flags), w.put(t.blades), w.put(t.best), w.put(t.laps);
  }
  return w.b;
}
inline bool decode(const Bytes& b, StatePacket& p) {
  Reader r(b);
  p.tick = r.get<uint32_t>(), p.echoUs = r.get<uint32_t>(), p.have = r.get<uint32_t>(), p.echoHoldUs = r.get<uint16_t>();
  p.upLoss = r.get<uint8_t>(), p.stage = r.get<uint8_t>(), p.fixSeq = r.get<uint8_t>();
  p.fix = r.get<uint8_t>();
  if (p.fix) p.fixPos = getV(r), p.fixVel = getShort(r, kShortV), p.fixQ = getQ(r).normalized();
  p.bumps.clear();
  for (int n = r.get<uint8_t>(); n > 0 && r.ok; n--) {
    Bump k;
    k.seq = r.get<uint8_t>(), k.epoch = r.get<uint8_t>();
    k.dv = getV(r), k.dw = getV(r);
    for (float& x : k.prop) x = r.get<uint8_t>() / 255.f;
    for (float& x : k.arm) x = r.get<uint8_t>() / 255.f;
    k.hull = r.get<uint8_t>() / 255.f;
    p.bumps.push_back(k);
  }
  p.track = r.get<uint8_t>(), p.best = r.get<uint32_t>(), p.laps = r.get<uint16_t>();
  p.others.clear();
  for (int n = r.get<uint8_t>(); n > 0 && r.ok; n--) {
    OtherState t;
    t.id = r.get<uint8_t>(), t.tick = r.get<uint32_t>();
    t.pos = getV(r);
    t.q = getQ(r);
    t.vel = getShort(r, kShortV);
    for (auto& m : t.rpm) m = r.get<uint8_t>();
    t.flags = r.get<uint8_t>(), t.blades = r.get<uint8_t>(), t.best = r.get<uint32_t>(), t.laps = r.get<uint16_t>();
    p.others.push_back(t);
  }
  return r.ok;
}
}  // namespace fpv
