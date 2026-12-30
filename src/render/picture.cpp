// Reads the JPEG pictures of the photographic maps.
#include "real.h"
#include <cstring>
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "external/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
namespace fpv {
Picture loadPicture(const std::string& path, int shrink) {
  Picture p;
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return p;
  int n;
  uint8_t* d = stbi_load_from_file(f, &p.w, &p.h, &n, 3);
  fclose(f);
  if (!d) return Picture{};
  p.px.assign(d, d + size_t(p.w) * p.h * 3);
  stbi_image_free(d);
  for (; shrink > 1 && p.w > 1 && p.h > 1; shrink /= 2) {
    const int W = p.w / 2, H = p.h / 2;
    for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++)
        for (int k = 0; k < 3; k++) {
          const size_t a = (size_t(y) * 2 * p.w + x * 2) * 3 + k, b = a + size_t(p.w) * 3;
          p.px[(size_t(y) * W + x) * 3 + k] = uint8_t((p.px[a] + p.px[a + 3] + p.px[b] + p.px[b + 3] + 2) / 4);
        }
    p.w = W, p.h = H, p.px.resize(size_t(W) * H * 3);
  }
  return p;
}
}  // namespace fpv
