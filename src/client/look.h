// The graphics settings as one block, so that a quality level sets every single one of them and a single change starts
// the pilot's own choice from there.
#pragma once
#include <string>
#include <vector>
#include "hd.h"
namespace fpv {
enum { kLow, kMedium, kHigh, kUltra, kOwnLook, kExtreme, kExtremePlus, kFrozen };  // as stored in the settings file, not in order of quality
struct LookValues {
  HdOptions hd;
  bool msaa = true, shadows = true, detail = true, textures = true;  // the last three only count without the enhanced renderer
  int scale = 100, range = 100;                                      // percent
  template <class F>
  void each(const std::string& pre, F f) {
    auto g = [&](const char* k, auto& v) { f((pre + k).c_str(), v); };
    g("msaa", msaa), g("shadows", shadows), g("grass", detail), g("textures", textures), g("render_scale", scale),
        g("view_distance", range);
    g("hd_shadows", hd.shadows), g("hd_shadow_size", hd.shadowSize), g("hd_reflections", hd.reflections), g("hd_ao", hd.ao),
        g("hd_gi", hd.gi), g("hd_rays", hd.rays), g("hd_displacement", hd.displacement), g("hd_texture_size", hd.texSize),
        g("hd_trees", hd.trees), g("hd_grass", hd.grass), g("hd_water", hd.water), g("hd_clouds", hd.clouds),
        g("hd_textures", hd.textures), g("hd_splat", hd.splat), g("hd_masks", hd.masks), g("hd_sss", hd.sss),
        g("hd_edge_wear", hd.wear), g("hd_wind", hd.wind), g("hd_fxaa", hd.fxaa), g("hd_bloom", hd.bloom),
        g("hd_exposure", hd.exposure), g("hd_sharpen", hd.sharpen), g("hd_motion_blur", hd.blur), g("hd_lens", hd.lens),
        g("hd_particles", hd.particles), g("hd_photo", hd.photo), g("hd_fine", hd.fine);
    g("hd_ray_shadows", hd.rayShadows), g("hd_ray_mirrors", hd.rayMirrors), g("hd_ray_light", hd.rayLight), g("hd_mist", hd.mist), g("hd_rain", hd.rain),
        g("hd_cloud_shadows", hd.cloudShadows), g("hd_frozen", hd.frozen), g("hd_frozen_passes", hd.frozenPasses);
  }
  void clamp() {
    auto c = [](int& v, int lo, int hi) { v = clampv(v, lo, hi); };
    c(scale, 25, 200), c(range, 30, 100);
    c(hd.shadows, 0, 4), c(hd.reflections, 0, 2), c(hd.ao, 0, 4), c(hd.gi, 0, 3), c(hd.rays, 0, 4), c(hd.displacement, 0, 4),
        c(hd.trees, 0, 3), c(hd.grass, 0, 6), c(hd.water, 0, 2), c(hd.clouds, 0, 3), c(hd.particles, 0, 4), c(hd.fine, 0, 3), c(hd.bloom, 0, 200),
        c(hd.exposure, 50, 200), c(hd.sharpen, 0, 100), c(hd.blur, 0, 100), c(hd.lens, 0, 100), c(hd.rayMirrors, 0, 2), c(hd.mist, 0, 100), c(hd.rain, 0, 100), c(hd.frozen, 0, 400), c(hd.frozenPasses, 1, 32);
    hd.shadowSize = hd.shadowSize < 1500 ? 1024 : hd.shadowSize < 3000 ? 2048 : 4096;
    hd.texSize = hd.texSize < 400 ? 256 : hd.texSize < 800 ? 512 : hd.texSize < 1500 ? 1024 : 2048;
  }
};
inline LookValues lookPreset(int level) {
  LookValues v;
  v.hd = hdPreset(level);
  if (level == kLow) v.range = 80;
  return v;
}
struct Look : LookValues {
  int gfx = kMedium;
  bool gfxAuto = true;   // go down by itself while the pilot has not chosen
  bool classic = false;  // the pilot's own choice started from the low level, without the enhanced renderer
  bool game = false;     // photographic maps with painted surfaces; belongs to no level and stays when the level changes
  int relief = 100;      // percent of the resolution that a slow computer keeps on the low level
  LookValues mine;       // the pilot's own choice, kept while a level is chosen
  bool enhanced() const { return gfx != kLow && !(gfx == kOwnLook && classic); }
  bool ownKept() const {  // a choice of single effects is stored, and it is none of the levels
    auto all = [](LookValues v) {
      std::vector<int> o;
      v.each("", [&](const char*, auto& x) { o.push_back(int(x)); });
      return o;
    };
    const auto m = all(mine);
    for (int k = 0; k < 7; k++)
      if (m == all(lookPreset(kOrder[k]))) return false;
    return m != all(LookValues());
  }
  int resolution() const { return std::max(25, scale * relief / 100); }
  LookValues& values() { return *this; }
  void level(int l) {  // sets everything
    if (gfx == kOwnLook && l != kOwnLook) mine = values();
    gfx = l, relief = 100;
    values() = l == kOwnLook ? mine : lookPreset(l);
  }
  static constexpr int kOrder[8] = {kLow, kMedium, kHigh, kUltra, kExtreme, kExtremePlus, kFrozen, kOwnLook};  // in the menu
  void next(int step) {
    const int* order = kOrder;
    int at = 0;
    while (order[at] != gfx) at++;
    const int to = clampv(at + step, 0, std::max(at, 6));  // ends at both sides; the pilot's own one is no step of quality
    if (to == at) return;
    level(order[to]);
    gfxAuto = false;
  }
  void touch() {  // before a single setting changes
    if (gfx != kOwnLook) classic = gfx == kLow;
    gfx = kOwnLook, gfxAuto = false, relief = 100;
  }
  int lower(bool far_too_slow) const {  // the level to try when this one is too slow
    return gfx == kExtremePlus ? kExtreme : far_too_slow ? kLow : gfx == kExtreme ? kUltra : gfx == kFrozen || gfx == kOwnLook ? kMedium : std::max(gfx - 1, (int)kLow);
  }
  template <class F>
  void prefs(F f) {
    f("graphics", gfx), f("graphics_auto", gfxAuto), f("graphics_classic", classic), f("graphics_relief", relief), f("graphics_game_look", game);
    each("", f), mine.each("own_", f);
  }
  // After reading a file. Up to 1.0.7 resolution, view distance and smoothing did not belong to the levels.
  void loaded(bool old) {
    gfx = clampv(gfx, 0, (int)kFrozen), relief = clampv(relief, 50, 100);
    if (old) {
      const LookValues d;
      const bool changed = msaa != d.msaa || scale != d.scale || range != d.range ||
                           (gfx == kLow && (shadows != d.shadows || detail != d.detail || textures != d.textures));
      if (gfx != kOwnLook && changed) hd = hdPreset(gfx), touch();
      if (gfx < kExtreme) mine = values();
    }
    if (gfx != kOwnLook) values() = lookPreset(gfx);
    clamp(), mine.clamp();
  }
};
}  // namespace fpv
