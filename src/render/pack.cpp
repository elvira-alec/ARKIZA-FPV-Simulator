#include "pack.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include "squeeze.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOGDI
#define NOUSER
#include <windows.h>
#elif defined(__linux__)
#include <sys/resource.h>
#endif
namespace fpv {
namespace {
const char* const kLayers[13] = {"concrete", "floor", "plaster", "office", "brick",   "rust", "sheet",
                                 "wood",     "tiles", "roof",    "rubble", "asphalt", "grass"};
bool plain(const std::string& s) {  // a name, not a path
  for (char c : s)
    if (!isalnum((unsigned char)c) && c != '_') return false;
  return !s.empty() && s.size() < 64;
}
std::vector<uint8_t> four(const Picture& p, uint8_t a = 255) {
  std::vector<uint8_t> o(size_t(p.w) * p.h * 4);
  for (size_t i = 0; i < size_t(p.w) * p.h; i++)
    o[i * 4] = p.px[i * 3], o[i * 4 + 1] = p.px[i * 3 + 1], o[i * 4 + 2] = p.px[i * 3 + 2], o[i * 4 + 3] = a;
  return o;
}
}  // namespace
std::string packFolder(const std::string& data, const std::string& own) {
  static std::string found;
  static bool asked = false;
  if (asked && own.empty()) return found;
  asked = true;
  std::error_code e;
  const char* env = getenv("FPV_HD_PACK");
  for (const std::string& d : {std::string(env ? env : ""), data + "/../data_hd", own.empty() ? "" : own + "/data_hd"})
    if (!d.empty() && std::filesystem::exists(d + "/surfaces", e)) return found = d;
  return found;
}
Pack::Pack(const std::string& folder, const std::string& map, int detail, const std::string& plants, bool packed) : dir(folder), bc(packed) {
  size = detail > 1 && packed ? 4096 : 2048, slopeSize = detail > 1 ? 2048 : 1024;
  std::ifstream f(dir + "/" + map + ".txt");
  std::string line, k;
  while (std::getline(f, line)) {
    std::istringstream s(line);
    Row r;
    if (!(s >> k >> r.file >> r.keep >> r.gain[0] >> r.gain[1] >> r.gain[2]) || !plain(r.file)) continue;
    if (k == "sky") sky = r;
    for (int i = 0; i < 13; i++)
      if (k == kLayers[i]) row[i] = r;
  }
  for (auto& r : row) failed = failed || r.file.empty();
  // models.bin: see the end of tools/hd_models.py
  std::ifstream b(dir + "/models/models.bin", std::ios::binary);
  std::vector<char> d((std::istreambuf_iterator<char>(b)), std::istreambuf_iterator<char>());
  size_t at = 0;
  bool good = d.size() > 8 && !memcmp(d.data(), "HDM1", 4);
  auto get = [&](void* p, size_t n) {
    good = good && n <= d.size() - at;
    if (good) memcpy(p, &d[at], n), at += n;
  };
  uint32_t n = 0;
  at = 4, get(&n, 4);
  int rows = 0;
  for (uint32_t i = 0; good && i < std::min(n, 200u); i++) {
    GroveModel g;
    uint8_t v = 0, l = 0;
    char pic[9] = {};
    get(&g.kind, 1), get(&v, 1), get(&l, 1), get(pic, 8), get(&g.R, 4), get(&g.H, 4), get(g.mean, 12);
    g.variant = v;
    if (isalpha((unsigned char)g.kind) && g.kind != 'r' && g.kind != 't') g.row = rows++;
    for (int j = 0; good && j < l; j++) {
      uint32_t c[2] = {};
      GroveMesh q;
      get(c, 8), get(&q.unit, 4);
      if (!good || c[0] > 2000000 || c[1] > 6000000) {
        good = false;
        break;
      }
      std::vector<int16_t> p(size_t(c[0]) * 3);
      std::vector<int8_t> nn(size_t(c[0]) * 4);
      std::vector<uint16_t> uv(size_t(c[0]) * 2);
      std::vector<uint8_t> e(size_t(c[0]) * 2);
      q.v.resize(c[0]), q.i.resize(c[1]);
      get(p.data(), p.size() * 2), get(nn.data(), nn.size()), get(uv.data(), uv.size() * 2), get(e.data(), e.size()), get(q.i.data(), q.i.size() * 4);
      for (size_t a = 0; a < c[0]; a++)
        q.v[a] = {{p[a * 3], p[a * 3 + 1], p[a * 3 + 2], int16_t(nn[a * 4 + 3] > 0)},
                  {nn[a * 4], nn[a * 4 + 1], nn[a * 4 + 2], 0},
                  {uv[a * 2], uv[a * 2 + 1]},
                  {e[a * 2], e[a * 2 + 1], 0, 0}};
      for (uint32_t x : q.i) good = good && x < c[0];
      g.lod.push_back(std::move(q));
    }
    if (g.row < 0 || plants.find(g.kind) != std::string::npos) {
      g.pic = 0;
      while (g.pic < (int)pictures.size() && pictures[size_t(g.pic)] != pic) g.pic++;
      if (g.pic == (int)pictures.size()) pictures.push_back(plain(pic) ? pic : "none");
      models.push_back(std::move(g));
    }
  }
  if (!good) models.clear(), pictures.clear();
  if (!models.empty()) pictures.push_back("far");
  if (failed) return;
  const int n2 = clampv((int)std::thread::hardware_concurrency() / 2, 1, 4);
  busy = n2;
  for (int i = 0; i < n2; i++) th.emplace_back([this] { run(); });
}
Pack::~Pack() {
  stop = true;
  room.notify_all();
  for (auto& t : th) t.join();
}
void Pack::run() {
#ifdef _WIN32
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#elif defined(__linux__)
  setpriority(PRIO_PROCESS, 0, 10);  // this thread only
#endif
  const int all = 27 + (int)pictures.size();
  try {
    for (int i; !stop && (i = next++) < all;) {
      if (i < 26)
        surface(i % 13, i >= 13);
      else if (i == 26) {
        Picture p = sky.file.empty() ? Picture() : loadPicture(dir + "/surfaces/" + sky.file + ".jpg");
        if (p) {
          auto q = four(p);
          int w = p.w, h = p.h;
          if (size < 4096) q = halved(q, w, h, false), w /= 2, h /= 2;
          chain(kSky, 0, std::move(q), w, h, false);
        }
      } else
        model(i - 27);
    }
  } catch (const std::exception&) { failed = true; }
  if (--busy == 0) give(Piece{});
}
void Pack::give(Piece&& p) {
  std::unique_lock<std::mutex> l(m);
  room.wait(l, [&] { return stop || held < (96u << 20) || p.kind == kEnd; });
  held += p.px.size();
  out.push_back(std::move(p));
  news.notify_one();
}
bool Pack::take(Piece& p, bool wait) {
  std::unique_lock<std::mutex> l(m);
  if (wait && !failed) news.wait(l, [&] { return !out.empty(); });
  if (out.empty()) return false;
  p = std::move(out.front());
  out.pop_front();
  held -= p.px.size();
  room.notify_all();
  return true;
}
void Pack::chain(Kind k, int layer, std::vector<uint8_t> px, int w, int h, bool colour) {
  for (int level = 0; !stop; level++) {
    Piece p;
    p.kind = k, p.layer = layer, p.level = level, p.w = w, p.h = h, p.packed = bc && k != kRelief;
    if (k == kColour && w == 64)
      for (int c = 0; c < 3; c++) {
        double s = 0;
        for (size_t i = size_t(c); i < px.size(); i += 4) s += std::pow(px[i] / 255., 2.2);
        mean[layer][c] = float(std::max(s / (px.size() / 4), .004));
      }
    std::vector<uint8_t> less;
    if (w > 1 || h > 1) less = halved(px, w, h, colour);
    p.px = p.packed ? bc7(px.data(), w, h) : std::move(px);
    give(std::move(p));
    if (less.empty()) return;
    px = std::move(less), w = std::max(1, w / 2), h = std::max(1, h / 2);
  }
}
void Pack::surface(int i, bool relief) {
  const Row& r = row[i];
  const std::string f = dir + "/surfaces/" + r.file;
  Picture p = loadPicture(f + (relief ? "_n.jpg" : ".jpg"));
  const int want = relief ? slopeSize : size;
  if (!p || p.w != p.h || (p.w & (p.w - 1))) throw std::runtime_error("no " + f);
  std::vector<uint8_t> q;
  if (relief) {  // the fourth channel: roughness, 128 is the average
    q = four(p, 128);
    const Picture g = loadPicture(f + "_r.jpg");
    if (g)
      for (int y = 0; y < p.h; y++)
        for (int x = 0; x < p.w; x++) q[(size_t(y) * p.w + x) * 4 + 3] = g.px[(size_t(y * g.h / p.h) * g.w + x * g.w / p.w) * 3];
  } else {
    q = four(p);
    for (size_t k = 0; k < q.size(); k += 4) {
      const float l = q[k] * .299f + q[k + 1] * .587f + q[k + 2] * .114f;
      for (size_t c = 0; c < 3; c++) q[k + c] = uint8_t(clampv((l + (q[k + c] - l) * r.keep) * r.gain[c] + .5f, 0.f, 255.f));
    }
  }
  int w = p.w;
  p = {};
  while (w > want) q = halved(q, w, w, !relief), w /= 2;
  while (w < want) {  // the same size for every surface
    std::vector<uint8_t> b(size_t(w) * w * 16);
    for (int y = 0; y < w * 2; y++)
      for (int x = 0; x < w * 2; x++) memcpy(&b[(size_t(y) * w * 2 + x) * 4], &q[(size_t(y / 2) * w + x / 2) * 4], 4);
    q = std::move(b), w *= 2;
  }
  chain(relief ? kRelief : kColour, i, std::move(q), w, w, !relief);
}
void Pack::model(int i) {
  const std::string f = dir + "/models/" + pictures[size_t(i)];
  const Picture c = loadPicture(f + ".jpg"), s = loadPicture(f + "_m.jpg");
  if (!c || c.w != s.w || c.h != s.h) throw std::runtime_error("no " + f);
  auto a = four(c), b = four(s);
  for (size_t k = 0; k < a.size(); k += 4) a[k + 3] = s.px[k / 4 * 3 + 2], b[k + 2] = 128;
  chain(kLeaves, i, std::move(a), c.w, c.h, true), chain(kSlopes, i, std::move(b), c.w, c.h, false);
}
}  // namespace fpv
