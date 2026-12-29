// Datagram formats shared by server and client. Little-endian on every supported platform.
#pragma once
#include "net.h"
#include "physics.h"
namespace fpv {
constexpr int kProto = 7, kBlock = 4;  // one input sample covers 4 ticks (250 Hz)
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
struct InputPacket {
  uint32_t clientUs = 0, ackTick = 0, newestBlock = 0;
  std::vector<InputSample> samples;
};  // samples[i] is block newestBlock - i
inline Bytes encode(const InputPacket& p) {
  Writer w;
  w.put(p.clientUs);
  w.put(p.ackTick);
  w.put(p.newestBlock);
  w.put((uint8_t)p.samples.size());
  for (auto& s : p.samples) put(w, s);
  return w.b;
}
inline bool decode(const Bytes& b, InputPacket& p) {
  Reader r(b);
  p.clientUs = r.get<uint32_t>();
  p.ackTick = r.get<uint32_t>();
  p.newestBlock = r.get<uint32_t>();
  int n = r.get<uint8_t>();
  if (n > 32) return false;
  p.samples.clear();
  for (int i = 0; i < n; i++) p.samples.push_back(getSample(r));
  return r.ok;
}

struct OwnState {
  QuadState s;
  float iterm[3] = {}, attErr[2] = {};
  float motor[4] = {};
  bool armed = false;
  uint8_t epoch = 0;
  uint8_t track = 0;  // the one flown last; lap, best and laps belong to it
  LapState lap;
  uint32_t best = 0;  // on this track since joining the lobby, a reset does not clear them
  uint16_t laps = 0;
};
struct OtherState {
  uint8_t id = 0;
  V3 pos, vel;
  Quat q;
  uint8_t rpm[4] = {};
  uint8_t flags = 0;   // 1 crashed, 2 armed, 4 exploded, 8 in water, 16-128 arm 0-3 missing
  uint8_t blades = 0;  // blades lost, two bits per prop
  uint32_t best = 0;   // best lap in ms on the track of the pilot who gets this packet, 0 = none
  uint16_t laps = 0;
};  // rpm in units of 25 rad/s
struct StatePacket {
  uint32_t tick = 0, echoUs = 0, lastBlock = 0;
  uint16_t echoHoldUs = 0;
  int16_t margin = 0;
  uint8_t upLoss = 0;
  OwnState own;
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
inline Bytes encode(const StatePacket& p) {
  Writer w;
  w.put(p.tick);
  w.put(p.echoUs);
  w.put(p.lastBlock);
  w.put(p.echoHoldUs);
  w.put(p.margin);
  w.put(p.upLoss);
  auto& o = p.own;
  auto& s = o.s;
  put(w, s.pos);
  put(w, s.vel);
  for (double v : {s.q.w, s.q.x, s.q.y, s.q.z}) w.put((float)v);
  put(w, s.w);
  for (double m : s.motorW) w.put((float)m);
  for (double x : s.wash) w.put((uint8_t)std::lround(x * 255));
  for (double v : {s.usedAh, s.vPol, s.vbat, s.amps}) w.put((float)v);
  for (float i : o.iterm) w.put(i);
  for (float a : o.attErr) w.put((int16_t)std::lround(clampv(a, -180.f, 180.f) * 100));
  w.put((uint8_t)((o.armed ? 1 : 0) | (s.crashed ? 2 : 0) | (s.onGround ? 4 : 0)));
  for (int i = 0; i < 4; i++) {
    w.put((uint16_t)std::lround(s.prop[i] * 65535));
    w.put((uint16_t)std::lround(s.arm[i] * 65535));
    w.put((uint8_t)std::lround(s.phase[i] / (2 * kPi) * 255));
  }
  w.put((uint16_t)std::lround(std::max(s.hull, 0.0) * 65535));
  w.put(s.fate);
  w.put(o.epoch);
  w.put(o.track);
  w.put((uint8_t)o.lap.next);
  w.put((uint16_t)o.lap.laps);
  w.put((int32_t)(o.lap.start));
  w.put((uint32_t)o.lap.last);
  w.put((uint32_t)o.lap.best);
  w.put(o.best);
  w.put(o.laps);
  w.put((uint8_t)p.others.size());
  for (auto& t : p.others) {
    w.put(t.id);
    put(w, t.pos);
    for (double v : {t.q.w, t.q.x, t.q.y, t.q.z}) w.put((int16_t)std::lround(v * 32767));
    for (int i = 0; i < 3; i++) w.put((int16_t)clampv(t.vel[i] * 100, -32767.0, 32767.0));
    w.raw(t.rpm, 4);
    w.put(t.flags);
    w.put(t.blades);
    w.put(t.best);
    w.put(t.laps);
  }
  return w.b;
}
inline bool decode(const Bytes& b, StatePacket& p) {
  Reader r(b);
  p.tick = r.get<uint32_t>();
  p.echoUs = r.get<uint32_t>();
  p.lastBlock = r.get<uint32_t>();
  p.echoHoldUs = r.get<uint16_t>();
  p.margin = r.get<int16_t>();
  p.upLoss = r.get<uint8_t>();
  auto& o = p.own;
  auto& s = o.s;
  s.pos = getV(r);
  s.vel = getV(r);
  s.q.w = r.get<float>();
  s.q.x = r.get<float>();
  s.q.y = r.get<float>();
  s.q.z = r.get<float>();
  s.w = getV(r);
  for (double& m : s.motorW) m = r.get<float>();
  for (double& x : s.wash) x = r.get<uint8_t>() / 255.0;
  s.usedAh = r.get<float>();
  s.vPol = r.get<float>();
  s.vbat = r.get<float>();
  s.amps = r.get<float>();
  for (float& i : o.iterm) i = r.get<float>();
  for (float& a : o.attErr) a = r.get<int16_t>() / 100.f;
  uint8_t f = r.get<uint8_t>();
  o.armed = f & 1;
  s.crashed = f & 2;
  s.onGround = f & 4;
  for (int i = 0; i < 4; i++) {
    s.prop[i] = r.get<uint16_t>() / 65535.0;
    s.arm[i] = r.get<uint16_t>() / 65535.0;
    s.phase[i] = r.get<uint8_t>() / 255.0 * 2 * kPi;
  }
  s.hull = r.get<uint16_t>() / 65535.0;
  s.fate = r.get<uint8_t>();
  o.epoch = r.get<uint8_t>();
  o.track = r.get<uint8_t>();
  o.lap.next = r.get<uint8_t>();
  o.lap.laps = r.get<uint16_t>();
  o.lap.start = r.get<int32_t>();
  o.lap.last = r.get<uint32_t>();
  o.lap.best = r.get<uint32_t>();
  o.best = r.get<uint32_t>();
  o.laps = r.get<uint16_t>();
  int n = r.get<uint8_t>();
  p.others.clear();
  for (int i = 0; i < n && r.ok; i++) {
    OtherState t;
    t.id = r.get<uint8_t>();
    t.pos = getV(r);
    t.q.w = r.get<int16_t>() / 32767.0;
    t.q.x = r.get<int16_t>() / 32767.0;
    t.q.y = r.get<int16_t>() / 32767.0;
    t.q.z = r.get<int16_t>() / 32767.0;
    for (int k = 0; k < 3; k++) t.vel[k] = r.get<int16_t>() / 100.0;
    for (auto& m : t.rpm) m = r.get<uint8_t>();
    t.flags = r.get<uint8_t>();
    t.blades = r.get<uint8_t>();
    t.best = r.get<uint32_t>();
    t.laps = r.get<uint16_t>();
    p.others.push_back(t);
  }
  return r.ok;
}
}  // namespace fpv
