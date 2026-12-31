// Writes an MP4: H.264 pictures and AAC sound, on a thread of its own so that drawing the next picture need not wait.
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
namespace fpv {
struct FilmFormat {
  int w = 1920, h = 1080, fps = 60;
  int quality = 1;  // 0 small file, 1 good, 2 best
  bool sound = true;
  static constexpr int kRate = 48000;
};
bool filmWorks();  // false where the encoder was not built in
class FilmWriter {
 public:
  FilmWriter(const std::string& path, const FilmFormat&);  // throws
  ~FilmWriter();                                           // without finish(): what was written so far stays incomplete
  // rgba: w * h * 4 bytes from malloc(), lowest row first. It is freed here. Waits while three pictures are not done yet.
  void picture(void* rgba);
  void sound(const float* mono, int n);
  void finish();                // everything is in the file afterwards. Throws what went wrong, like the two above

 private:
  struct Work;
  std::unique_ptr<Work> w_;
};
}  // namespace fpv
