#include "film.h"
#include <cstdlib>
#include <stdexcept>
#ifndef FPV_FILM
namespace fpv {
struct FilmWriter::Work {};
bool filmWorks() { return false; }
FilmWriter::FilmWriter(const std::string&, const FilmFormat&) { throw std::runtime_error("this version cannot write videos"); }
FilmWriter::~FilmWriter() = default;
void FilmWriter::picture(void* p) { std::free(p); }
void FilmWriter::sound(const float*, int) {}
void FilmWriter::finish() {}
}  // namespace fpv
#else
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
}
namespace fpv {
bool filmWorks() { return true; }
struct FilmWriter::Work {
  FilmFormat f;
  std::string path;
  AVFormatContext* file = nullptr;
  AVCodecContext *vc = nullptr, *ac = nullptr;
  AVStream *vs = nullptr, *as = nullptr;
  AVFrame *vf = nullptr, *af = nullptr;
  AVPacket* pk = nullptr;
  SwsContext* sws = nullptr;
  int64_t pictures = 0, samples = 0;
  std::vector<float> rest;
  struct Job {
    void* rgba;
    std::vector<float> pcm;
  };
  std::mutex m;
  std::condition_variable more, room;
  std::deque<Job> jobs;
  int waiting = 0;  // pictures among them
  bool end = false;
  std::string wrong;
  std::thread th;

  static void ok(int r, const char* what) {
    if (r >= 0) return;
    char e[AV_ERROR_MAX_STRING_SIZE] = "";
    av_strerror(r, e, sizeof e);
    throw std::runtime_error(std::string(what) + ": " + (r == AVERROR(ENOSPC) ? "the disk is full" : e));
  }
  AVCodecContext* codec(AVCodecID id, AVStream*& s) {
    const AVCodec* c = avcodec_find_encoder(id);
    if (!c) throw std::runtime_error("the encoder is missing");
    s = avformat_new_stream(file, nullptr);
    AVCodecContext* k = avcodec_alloc_context3(c);
    if (!s || !k) throw std::runtime_error("not enough memory");
    if (file->oformat->flags & AVFMT_GLOBALHEADER) k->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    return k;
  }
  void open() {
    ok(avformat_alloc_output_context2(&file, nullptr, "mp4", path.c_str()), "video");
    vc = codec(AV_CODEC_ID_H264, vs);
    vc->width = f.w, vc->height = f.h, vc->pix_fmt = AV_PIX_FMT_YUV420P;
    vc->time_base = {1, f.fps}, vc->framerate = {f.fps, 1}, vs->time_base = vc->time_base;
    vc->gop_size = f.fps * 2;
    vc->color_range = AVCOL_RANGE_MPEG, vc->colorspace = AVCOL_SPC_BT709, vc->color_primaries = AVCOL_PRI_BT709, vc->color_trc = AVCOL_TRC_BT709;
    static const char* const kCrf[] = {"27", "22", "17"};
    static const char* const kPreset[] = {"veryfast", "veryfast", "fast"};
    av_opt_set(vc->priv_data, "preset", kPreset[f.quality], 0);
    av_opt_set(vc->priv_data, "crf", kCrf[f.quality], 0);
    av_opt_set(vc->priv_data, "profile", "high", 0);
    ok(avcodec_open2(vc, nullptr, nullptr), "picture encoder");
    ok(avcodec_parameters_from_context(vs->codecpar, vc), "video");
    vs->avg_frame_rate = vc->framerate;
    vf = av_frame_alloc(), pk = av_packet_alloc();
    vf->format = vc->pix_fmt, vf->width = f.w, vf->height = f.h;
    ok(av_frame_get_buffer(vf, 0), "memory");
    sws = sws_getContext(f.w, f.h, AV_PIX_FMT_RGBA, f.w, f.h, AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!sws) throw std::runtime_error("this size does not work");
    sws_setColorspaceDetails(sws, sws_getCoefficients(SWS_CS_ITU709), 1, sws_getCoefficients(SWS_CS_ITU709), 0, 0, 1 << 16, 1 << 16);
    if (f.sound) {
      ac = codec(AV_CODEC_ID_AAC, as);
      ac->sample_rate = FilmFormat::kRate, ac->sample_fmt = AV_SAMPLE_FMT_FLTP, ac->bit_rate = 160000, ac->time_base = {1, FilmFormat::kRate};
      av_channel_layout_default(&ac->ch_layout, 2);
      ok(avcodec_open2(ac, nullptr, nullptr), "sound encoder");
      ok(avcodec_parameters_from_context(as->codecpar, ac), "sound");
      as->time_base = ac->time_base;
      af = av_frame_alloc();
      af->format = ac->sample_fmt, af->nb_samples = ac->frame_size, af->sample_rate = ac->sample_rate;
      av_channel_layout_copy(&af->ch_layout, &ac->ch_layout);
      ok(av_frame_get_buffer(af, 0), "memory");
    }
    ok(avio_open(&file->pb, path.c_str(), AVIO_FLAG_WRITE), "the file could not be created");
    AVDictionary* o = nullptr;
    av_dict_set(&o, "movflags", "+faststart", 0);  // plays in a browser before all of it has arrived
    const int r = avformat_write_header(file, &o);
    av_dict_free(&o);
    ok(r, "video");
  }
  void close() {
    if (file && file->pb) avio_closep(&file->pb);
    avcodec_free_context(&vc), avcodec_free_context(&ac), av_frame_free(&vf), av_frame_free(&af), av_packet_free(&pk);
    sws_freeContext(sws), sws = nullptr;
    avformat_free_context(file), file = nullptr;
  }
  void drain(AVCodecContext* c, AVStream* s, AVFrame* fr) {
    ok(avcodec_send_frame(c, fr), "encoder");
    for (;;) {
      const int r = avcodec_receive_packet(c, pk);
      if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return;
      ok(r, "encoder");
      if (c == vc) pk->duration = 1;
      av_packet_rescale_ts(pk, c->time_base, s->time_base);
      pk->stream_index = s->index;
      ok(av_interleaved_write_frame(file, pk), "the video could not be written");
      ok(file->pb->error, "the video could not be written");
    }
  }
  void soundOut(bool last) {
    const size_t n = ac->frame_size;
    if (last && rest.size() % n) rest.resize((rest.size() / n + 1) * n, 0.f);
    size_t at = 0;
    for (; at + n <= rest.size(); at += n) {
      ok(av_frame_make_writable(af), "memory");
      for (int c = 0; c < 2; c++) std::copy_n(&rest[at], n, (float*)af->data[c]);
      af->pts = samples, samples += (int64_t)n;
      drain(ac, as, af);
    }
    rest.erase(rest.begin(), rest.begin() + at);
  }
  void run() {
    for (;;) {
      Job j;
      {
        std::unique_lock<std::mutex> l(m);
        more.wait(l, [&] { return end || !jobs.empty(); });
        if (jobs.empty()) break;
        j = std::move(jobs.front()), jobs.pop_front();
      }
      try {
        if (wrong.empty()) {
          if (j.rgba) {
            ok(av_frame_make_writable(vf), "memory");
            const uint8_t* from[1] = {(uint8_t*)j.rgba + size_t(f.h - 1) * f.w * 4};
            const int step[1] = {-f.w * 4};
            sws_scale(sws, from, step, 0, f.h, vf->data, vf->linesize);
            vf->pts = pictures++;
            drain(vc, vs, vf);
          } else if (ac) {
            rest.insert(rest.end(), j.pcm.begin(), j.pcm.end());
            soundOut(false);
          }
        }
      } catch (std::exception& e) { stop(e.what()); }
      if (j.rgba) {
        std::free(j.rgba);
        std::lock_guard<std::mutex> l(m);
        waiting--;
      }
      room.notify_all();
    }
    try {
      if (wrong.empty() && good) {
        drain(vc, vs, nullptr);
        if (ac) soundOut(true), drain(ac, as, nullptr);
        ok(av_write_trailer(file), "the video could not be written");
        const int r = avio_closep(&file->pb);
        ok(r, "the video could not be written");
      }
    } catch (std::exception& e) { stop(e.what()); }
  }
  bool good = false;  // finish() was called
  void stop(const std::string& e) {
    std::lock_guard<std::mutex> l(m);
    if (wrong.empty()) wrong = e;
  }
  void check() {
    if (!wrong.empty()) throw std::runtime_error(wrong);
  }
};
FilmWriter::FilmWriter(const std::string& path, const FilmFormat& f) : w_(new Work) {
  av_log_set_level(AV_LOG_QUIET);
  w_->f = f, w_->path = path;
  try {
    w_->open();
  } catch (...) {
    w_->close();
    throw;
  }
  w_->th = std::thread([w = w_.get()] { w->run(); });
}
FilmWriter::~FilmWriter() {
  if (w_->th.joinable()) {
    {
      std::lock_guard<std::mutex> l(w_->m);
      w_->end = true;
      for (auto& j : w_->jobs) std::free(j.rgba);
      w_->jobs.clear();
    }
    w_->more.notify_all();
    w_->th.join();
  }
  w_->close();
}
void FilmWriter::picture(void* p) {
  std::unique_lock<std::mutex> l(w_->m);
  w_->room.wait(l, [&] { return w_->waiting < 3 || !w_->wrong.empty(); });
  if (!w_->wrong.empty()) std::free(p);
  w_->check();
  w_->jobs.push_back({p, {}}), w_->waiting++;
  w_->more.notify_all();
}
void FilmWriter::sound(const float* s, int n) {
  std::lock_guard<std::mutex> l(w_->m);
  w_->check();
  w_->jobs.push_back({nullptr, std::vector<float>(s, s + n)});
  w_->more.notify_all();
}
void FilmWriter::finish() {
  {
    std::lock_guard<std::mutex> l(w_->m);
    w_->good = w_->end = true;
  }
  w_->more.notify_all();
  w_->th.join();
  w_->check();
}
}  // namespace fpv
#endif
