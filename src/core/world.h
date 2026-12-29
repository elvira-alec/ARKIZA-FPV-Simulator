#pragma once
#include <string>
#include <vector>
#include "math3.h"
namespace fpv {
struct Color3 {
  uint8_t r = 150, g = 150, b = 150;
};
struct Box {
  V3 c, h;
  double yaw = 0;
  Color3 col;
  double cs = 1, sn = 0;
};  // centre, half extents
struct Pole {
  V3 base;
  double r = 0.1, height = 3;
  Color3 col;
};
struct Gate {
  V3 c;
  double yaw = 0, w = 2, h = 2, t = 0.15;
  bool lap = false;
};  // yaw: direction of travel
struct World {
  std::string id, name;
  std::vector<Box> boxes;
  std::vector<Pole> poles;
  std::vector<Gate> gates;
  V3 spawn{0, 0, 0};
  double spawnYaw = 0, size = 100;
  Color3 ground{90, 120, 80};
  double restitution = 0.35, friction = 0.5;
  static World load(const std::string& path);
  // Deepest contact of a sphere with the world. Returns false when clear.
  bool contact(V3 p, double r, V3& n, double& depth) const;
};
// Sequential gate progress: gates must be taken in order and in the marked direction.
struct LapState {
  int next = 0;
  int laps = 0;
  int64_t start = -1, last = 0, best = 0;
};
void updateLap(const World&, LapState&, V3 from, V3 to, int64_t tick);
}  // namespace fpv
