// H.264 encoder on top of libavcodec, tuned for the lowest delay. The ffmpeg command-line tool is
// not used because it always holds back one frame (17 ms at 60 fps).
#pragma once
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
}
#include <cstdint>
#include <stdexcept>
#include <string>
namespace fpv {
class H264Encoder {
 public:
  H264Encoder(const std::string& name, int w, int h, int fps, int kbps) : w_(w), h_(h) {
    const AVCodec* c = avcodec_find_encoder_by_name(name.c_str());
    if (!c || c->id != AV_CODEC_ID_H264) throw std::runtime_error("no H.264 encoder named " + name);
    c_ = avcodec_alloc_context3(c);
    c_->width = w;
    c_->height = h;
    c_->time_base = {1, fps};
    c_->framerate = {fps, 1};
    c_->pix_fmt = name == "libx264" || name == "libopenh264" ? AV_PIX_FMT_YUV420P : AV_PIX_FMT_NV12;
    c_->bit_rate = c_->rc_max_rate = kbps * 1000LL;
    c_->rc_buffer_size = kbps * 1000 / 8;
    c_->gop_size = fps * 2;
    c_->max_b_frames = 0;
    c_->flags |= AV_CODEC_FLAG_LOW_DELAY;
    if (name == "libx264") {
      c_->thread_count = 2;
      av_opt_set(c_->priv_data, "preset", "ultrafast", 0);
      av_opt_set(c_->priv_data, "tune", "zerolatency", 0);
      av_opt_set(c_->priv_data, "profile", "baseline", 0);
    }
    if (avcodec_open2(c_, c, nullptr) < 0) throw std::runtime_error("cannot open encoder " + name);
    f_ = av_frame_alloc();
    f_->format = c_->pix_fmt;
    f_->width = w;
    f_->height = h;
    if (av_frame_get_buffer(f_, 0) < 0) throw std::runtime_error("cannot allocate a video frame");
    p_ = av_packet_alloc();
    s_ = sws_getContext(w, h, AV_PIX_FMT_RGBA, w, h, c_->pix_fmt, SWS_POINT, nullptr, nullptr, nullptr);
    if (!s_) throw std::runtime_error("cannot set up colour conversion");
  }
  ~H264Encoder() {
    sws_freeContext(s_);
    av_packet_free(&p_);
    av_frame_free(&f_);
    avcodec_free_context(&c_);
  }
  H264Encoder(const H264Encoder&) = delete;
  // rgba is stored bottom row first, as OpenGL returns it. Calls out(data, size, key) for each finished packet.
  template <class F>
  void encode(const uint8_t* rgba, F out) {
    if (av_frame_make_writable(f_) < 0) throw std::runtime_error("video frame is not writable");
    const uint8_t* src[1] = {rgba + (h_ - 1) * w_ * 4};
    const int stride[1] = {-w_ * 4};
    sws_scale(s_, src, stride, 0, h_, f_->data, f_->linesize);
    f_->pts = n_++;
    if (avcodec_send_frame(c_, f_) < 0) throw std::runtime_error("encoder refused a frame");
    int r;
    while ((r = avcodec_receive_packet(c_, p_)) == 0) {
      out(p_->data, (size_t)p_->size, (p_->flags & AV_PKT_FLAG_KEY) != 0);
      av_packet_unref(p_);
    }
    if (r != AVERROR(EAGAIN)) throw std::runtime_error("encoder failed");
  }

  std::string name() const { return c_->codec->name; }

 private:
  int w_, h_;
  int64_t n_ = 0;
  AVCodecContext* c_ = nullptr;
  AVFrame* f_ = nullptr;
  AVPacket* p_ = nullptr;
  SwsContext* s_ = nullptr;
};
// Finds profile, constraints and level in an Annex B stream. Returns false if there is no SPS.
inline bool spsProfile(const uint8_t* d, size_t n, uint8_t out[4]) {
  for (size_t i = 0; i + 7 < n; i++)
    if (d[i] == 0 && d[i + 1] == 0 && d[i + 2] == 1 && (d[i + 3] & 31) == 7) {
      out[0] = 1;
      for (int k = 0; k < 3; k++) out[k + 1] = d[i + 4 + k];
      return true;
    }
  return false;
}
}  // namespace fpv
