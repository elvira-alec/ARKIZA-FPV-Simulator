// The optional HD pack: larger photographs, trees and plants in a folder of its own (data_hd), built by tools/photographs.py --hd and
// tools/hd_models.py. The game runs without it. Everything is read, scaled and compressed in the background and handed over in small
// pieces, so that no picture in flight waits for it. No OpenGL here.
#pragma once
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include "real.h"
namespace fpv {
// Where the pack is: next to the data folder or in the pilot's own folder. Empty when there is none. The answer is remembered.
std::string packFolder(const std::string& data, const std::string& own = "");
struct GroveVtx {
  int16_t p[4];  // times unit: metres. The last one: 1 for leaves
  int8_t n[4];
  uint16_t uv[2];
  uint8_t e[4];  // how much of the sky it sees, how much it sways
};
struct GroveMesh {
  std::vector<GroveVtx> v;
  std::vector<uint32_t> i;
  float unit = 1;
};
struct GroveModel {
  char kind = 0;
  int variant = 0, pic = 0, row = -1;  // row: line on the picture of the far ones, or none
  float R = 1, H = 1, mean[3] = {1, 1, 1};
  std::vector<GroveMesh> lod;
};
class Pack {
 public:
  enum Kind { kColour, kRelief, kSky, kLeaves, kSlopes, kModels, kEnd };
  struct Piece {
    Kind kind = kEnd;
    int layer = 0, level = 0, w = 0, h = 0;
    bool packed = false;  // BC7
    std::vector<uint8_t> px;
  };
  // detail 1 or 2; plants: the kinds the map needs; packed: the graphics card reads BC7
  Pack(const std::string& folder, const std::string& map, int detail, const std::string& plants, bool packed);
  ~Pack();
  bool take(Piece&, bool wait);  // the next one; kEnd comes once, after everything else
  int size, slopeSize;           // pixels per surface: colour, relief
  float mean[13][3] = {};        // average colour of each surface, linear
  std::vector<GroveModel> models;
  std::vector<std::string> pictures;  // of the models
  bool failed = false;                // something is missing or broken: go on without

 private:
  void run();
  void surface(int layer, bool relief);
  void chain(Kind, int layer, std::vector<uint8_t> px, int w, int h, bool colour);
  void give(Piece&&);
  void model(int);
  std::string dir;
  struct Row {
    std::string file;
    float keep = 1, gain[3] = {1, 1, 1};
  } row[13], sky;
  bool bc;
  std::atomic<int> next{0}, busy{0};
  std::atomic<bool> stop{false};
  std::mutex m;
  std::condition_variable room, news;
  std::deque<Piece> out;
  size_t held = 0;
  std::vector<std::thread> th;
};
}  // namespace fpv
