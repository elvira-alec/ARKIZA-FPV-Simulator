// Flying line between checkpoints: the smoothest curve that keeps its distance from everything a quad can hit. Where
// something is in the way, it starts from the shortest way round (A* on a grid) and is bent into shape from there.
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>
#include "world.h"
namespace fpv {
// Empty when no way was found. da and db: direction of flight at the ends, da zero if free. want: distance kept from
// everything on the way, atA and atB: what the openings at the ends allow.
std::vector<V3> planLeg(const World&, V3 a, V3 da, V3 b, V3 db, double want, double atA, double atB,
                        const std::atomic<bool>* stop = nullptr);
std::vector<V3> planLeg(const World&, const Gate& a, const Gate& b, double want, const std::atomic<bool>* stop = nullptr);
double tightest(const std::vector<V3>&);  // smallest radius of turn on a line
// Plans the legs of all tracks in the background. Leg i leads to gate i.
class RoutePlanner {
 public:
  ~RoutePlanner() { cancel(); }
  void start(const World&, std::vector<std::vector<Gate>> tracks, double clearance);
  void use(int track);
  void forget() {  // the checkpoint was passed, next lap uses the planned line again
    std::lock_guard<std::mutex> l(mu_);
    own_ = nullptr, ownGate_ = -1;
  }
  void detour(V3 from, int gate);  // a new line from here, after the pilot left the old one
  std::shared_ptr<const std::vector<V3>> leg(int gate);
  std::shared_ptr<const std::vector<V3>> planned(int gate);  // the ideal line, never a detour
  void cancel();
  bool busy() const { return detouring_; }

 private:
  std::shared_ptr<const World> w_;
  std::vector<std::vector<Gate>> g_;
  double r_ = 1;
  size_t on_ = 0;  // the track being flown
  std::vector<std::vector<std::shared_ptr<const std::vector<V3>>>> legs_;
  std::shared_ptr<const std::vector<V3>> own_;
  int ownGate_ = -1;
  std::mutex mu_;
  std::thread t_, d_;
  std::atomic<bool> stop_{false}, detouring_{false};
};
}  // namespace fpv
