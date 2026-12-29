// Flying line between checkpoints: shortest way through the free air (A* on a grid), pulled tight and
// rounded, with every point kept clear of everything a quad can hit.
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "world.h"
namespace fpv {
// Empty when no way was found. dirA and dirB: direction of flight at the ends, zero if free.
std::vector<V3> planLeg(const World&, V3 a, V3 dirA, V3 b, V3 dirB, double clearance, const std::atomic<bool>* stop = nullptr);
// Plans the legs of a course in the background. Leg i leads to gate i.
class RoutePlanner {
 public:
  ~RoutePlanner() { cancel(); }
  void start(const World&, std::vector<Gate>, double clearance);
  void forget() {  // the checkpoint was passed, next lap uses the planned line again
    std::lock_guard<std::mutex> l(mu_);
    own_ = nullptr, ownGate_ = -1;
  }
  void detour(V3 from, int gate);  // a new line from here, after the pilot left the old one
  std::shared_ptr<const std::vector<V3>> leg(int gate, bool firstLap);
  std::shared_ptr<const std::vector<V3>> planned(int gate);  // the ideal line, never a detour
  void cancel();
  bool busy() const { return detouring_; }

 private:
  std::shared_ptr<const World> w_;
  std::vector<Gate> g_;
  double r_ = 1;
  std::vector<std::shared_ptr<const std::vector<V3>>> legs_;  // last entry: from the spawn point to gate 0
  std::shared_ptr<const std::vector<V3>> own_;
  int ownGate_ = -1;
  std::mutex mu_;
  std::thread t_, d_;
  std::atomic<bool> stop_{false}, detouring_{false};
};
}  // namespace fpv
