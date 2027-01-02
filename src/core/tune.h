#pragma once
#include <string>
#include <vector>
namespace fpv {
// PID and filter settings of a Betaflight tune, in CLI numbers. Without any settings: the defaults of 4.5.
struct Tune {
  float kp[3] = {45, 47, 45}, ki[3] = {80, 84, 80}, kd[3] = {40, 46, 0}, kf[3] = {120, 125, 120}, dMin[3] = {30, 34, 0};
  float gyro1[2] = {250, 500}, gyro2 = 500, dterm1[2] = {75, 150}, dterm2 = 150;  // Hz; the first ones move with the throttle
  float relax = 15, ffSmooth = 25, linear = 0, tpaFrom = 0.35f, tpaSlope = 1;
  bool ffAverage = false;  // over two packets of the radio
  void read(const std::vector<std::string>& cli);  // takes what it knows from "set name = value" lines
};
}  // namespace fpv
