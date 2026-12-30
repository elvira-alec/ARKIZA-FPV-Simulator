// Some courses of the first five maps can be flown the other way round, a reward for a silver medal. They need no new
// geometry: the same gates, begun where a quad can stand on the ground in front of one of them. tests/test_tracks.cpp
// flies all of them.
#pragma once
#include "world.h"
namespace fpv {
struct Backwards {
  const char *map, *track;
  int gate;     // where a lap begins
  double away;  // from there to the place on the ground, metres
};
inline const std::vector<Backwards>& backwards() {
  static const std::vector<Backwards> v{
      {"race", "abbey", 0, 14}, {"race", "arches", 0, 8},  {"race", "cable", 6, 8},     {"race", "cross", 11, 8},
      {"race", "farm", 0, 8},   {"race", "round", 0, 8},   {"park", "church", 0, 8},    {"park", "cross", 0, 8},
      {"park", "keep", 0, 12},  {"park", "round", 0, 8},   {"park", "ruin", 0, 8},      {"park", "village", 0, 8},
      {"open", "arches", 0, 8}, {"open", "bando", 0, 8},   {"open", "cross", 0, 8},     {"open", "harbour", 0, 8},
      {"open", "light", 0, 8},  {"open", "round", 0, 8},   {"site", "crane", 0, 8},     {"site", "gantry", 0, 8},
      {"site", "hall", 0, 8},   {"site", "north", 0, 8},   {"site", "round", 0, 8},     {"site", "shell", 7, 8},
      {"town", "attic", 0, 8},  {"town", "belfry", 0, 12}, {"town", "cathedral", 0, 8}, {"town", "cross", 0, 8},
      {"town", "round", 8, 8},  {"town", "wall", 0, 8},
  };
  return v;
}
inline bool turnRound(const World& w, const Track& t, int gate, double away, Track& out) {
  const int n = (int)t.gates.size();
  if (gate < 0 || gate >= n) return false;
  out = {};
  out.id = t.id + "-r", out.name = t.name + " reversed", out.pad = true;
  for (int i = 0; i < n; i++) {
    Gate g = t.gates[(gate - i + 2 * n) % n];
    g.yaw += kPi, g.pitch = -g.pitch, g.lap = i == 0;
    out.gates.push_back(g);
  }
  const Gate& a = out.gates[0];
  out.start = a.c - V3{std::cos(a.yaw), std::sin(a.yaw), 0} * away;
  out.start.z = w.ground(out.start.x, out.start.y), out.startYaw = a.yaw;
  return true;
}
inline bool turnRound(const World& w, const std::string& map, const std::string& track, Track& out) {
  for (auto& b : backwards())
    if (map == b.map && track == b.track)
      for (auto& t : w.tracks)
        if (t.id == track) return turnRound(w, t, b.gate, b.away, out);
  return false;
}
}  // namespace fpv
