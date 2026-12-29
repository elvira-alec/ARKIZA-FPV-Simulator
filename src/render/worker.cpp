// HOST_RENDER worker: reads world state on stdin, renders without a display, encodes with libavcodec,
// writes framed H.264 on stdout. A separate process, so a GPU driver crash cannot stop the physics.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <poll.h>
#include <unistd.h>
#include <chrono>
#include <signal.h>
#include <GLES2/gl2.h>
#define RLGL_STANDALONE
#include "rlgl.h"
#include "scene.h"
#include "worker_proto.h"
#include "encoder.h"
using namespace fpv;
static uint64_t us() {
  return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static bool rd(int fd, void* p, size_t n) {
  size_t o = 0;
  while (o < n) {
    ssize_t r = read(fd, (char*)p + o, n - o);
    if (r <= 0) return false;
    o += r;
  }
  return true;
}
static bool wr(int fd, const void* p, size_t n) {
  size_t o = 0;
  while (o < n) {
    ssize_t r = write(fd, (const char*)p + o, n - o);
    if (r <= 0) return false;
    o += r;
  }
  return true;
}
static bool initGl(const std::string& pref) {
  auto tryDisplay = [&](EGLenum plat, const char* what) {
    auto get = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if (!get) return false;
    EGLDisplay d = get(plat, EGL_DEFAULT_DISPLAY, nullptr);
    if (d == EGL_NO_DISPLAY || !eglInitialize(d, nullptr, nullptr)) return false;
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ca[] = {EGL_SURFACE_TYPE, 0, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE};
    EGLConfig c;
    EGLint n = 0;
    if (!eglChooseConfig(d, ca, &c, 1, &n) || !n) return false;
    const EGLint xa[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLContext x = eglCreateContext(d, c, EGL_NO_CONTEXT, xa);
    if (x == EGL_NO_CONTEXT || !eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, x)) return false;
    (void)what;
    return true;
  };
  if (pref == "software") setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
  if (pref != "software" && tryDisplay(EGL_PLATFORM_GBM_KHR, "gbm")) return true;
  return tryDisplay(EGL_PLATFORM_SURFACELESS_MESA, "surfaceless");
}
int main(int argc, char** argv) {
  if (argc < 8) {
    fprintf(stderr, "usage: fpv_render_worker <data> <w> <h> <fps> <kbps> <encoder> <auto|software> [--bench N]\n");
    return 2;
  }
  signal(SIGPIPE, SIG_IGN);
  std::string data = argv[1], enc = argv[6];
  int W = atoi(argv[2]), H = atoi(argv[3]), fps = atoi(argv[4]), kbps = atoi(argv[5]);
  // --bench N: draw and encode N frames of a circling flight as fast as possible, then print timings.
  const int bench = argc > 9 && !strcmp(argv[8], "--bench") ? atoi(argv[9]) : 0;
  if (enc.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_") != std::string::npos) {
    fprintf(stderr, "bad encoder name\n");
    return 2;
  }
  if (!initGl(argv[7])) {
    fprintf(stderr, "render worker: no usable EGL/OpenGL ES driver\n");
    return 3;
  }
  rlLoadExtensions((void*)eglGetProcAddress);
  const char* ren = (const char*)glGetString(GL_RENDERER);
  fprintf(stderr, "render worker: OpenGL ES on %s\n", ren ? ren : "?");
  unsigned tex = rlLoadTexture(nullptr, W, H, RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1), dep = rlLoadTextureDepth(W, H, true),
           fb = rlLoadFramebuffer();
  rlglInit(W, H);
  rlFramebufferAttach(fb, tex, RL_ATTACHMENT_COLOR_CHANNEL0, RL_ATTACHMENT_TEXTURE2D, 0);
  rlFramebufferAttach(fb, dep, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_RENDERBUFFER, 0);
  if (!rlFramebufferComplete(fb)) {
    fprintf(stderr, "framebuffer incomplete\n");
    return 3;
  }
  Database db;
  db.load(data);
  std::map<std::string, QuadParams> prm;
  for (auto& [k, q] : db.quads) prm[k] = buildQuad(db, q);
  World world;
  std::string map;
  std::unique_ptr<H264Encoder> h264;
  try {
    h264 = std::make_unique<H264Encoder>(enc, W, H, fps, kbps);
  } catch (std::exception& e) {
    if (enc == "libx264") throw;
    fprintf(stderr, "render worker: %s; falling back to libx264\n", e.what());
    h264 = std::make_unique<H264Encoder>("libx264", W, H, fps, kbps);
  }
  bool configured = false, pipeOk = true;
  std::string px(W * H * 4, 0);
  double ang[kWorkerQuads][4] = {};
  WorkerFrame f;
  uint64_t sumR = 0, sumE = 0;
  int nf = 0;
  auto next = [&] {
    if (!bench) return rd(0, &f, sizeof f) && f.magic == kWorkerMagic;
    if (nf >= bench) return false;
    f = {};
    snprintf(f.map, sizeof f.map, "race");
    f.count = 4;
    for (int i = 0; i < f.count; i++) {
      double a = nf * 0.01 + i * 0.12;
      Quat h = Quat::axis({0, 0, 1}, a + kPi / 2);
      auto& s = f.quads[i];
      s.pos[0] = float(20 * std::cos(a));
      s.pos[1] = float(20 * std::sin(a));
      s.pos[2] = 14;
      s.q[0] = float(h.w);
      s.q[3] = float(h.z);
      for (float& w : s.w) w = 1500;
      snprintf(s.preset, sizeof s.preset, "%s", i & 1 ? "air75" : "freestyle5");
    }
    f.osd.cells = 6;
    f.osd.volts = 24;
    f.osd.armed = 1;
    f.osd.gates = 10;
    return true;
  };
  while (pipeOk && next()) {
    pollfd pf{0, POLLIN, 0};
    while (!bench && poll(&pf, 1, 0) > 0 && (pf.revents & POLLIN))
      if (!rd(0, &f, sizeof f)) break;  // skip stale frames when rendering falls behind
    uint64_t t0 = us();
    f.map[sizeof f.map - 1] = 0;
    std::string id = f.map;  // map#track
    size_t track = 0;
    if (size_t c = id.find('#'); c != std::string::npos) track = (size_t)std::max(0, std::atoi(id.c_str() + c + 1)), id.resize(c);
    if (map != id) {
      map = id;
      world = World::load(data + "/maps/" + map + ".json");
    }
    f.count = clampv(f.count, 0, kWorkerQuads);
    auto q0 = f.quads[0];
    Quat q{q0.q[0], q0.q[1], q0.q[2], q0.q[3]};
    V3 pos{q0.pos[0], q0.pos[1], q0.pos[2]};
    auto P = [&](const char* n) -> const QuadParams& {
      auto it = prm.find(n);
      return it == prm.end() ? prm.begin()->second : it->second;
    };
    rlEnableFramebuffer(fb);
    Camera cam = fpvCamera(pos, q, P(q0.preset));
    beginScene(cam, W, H, world);
    const Gate* gate = nullptr;
    if (f.osd.gates && track < world.tracks.size())
      if (auto& g = world.tracks[track].gates; f.osd.gate >= 0 && f.osd.gate < (int)g.size()) gate = &g[f.osd.gate];
    drawWorld(gate);
    for (int i = 1; i < f.count; i++) {
      auto& s = f.quads[i];
      DrawQuad d;
      d.pos = {s.pos[0], s.pos[1], s.pos[2]};
      d.q = {s.q[0], s.q[1], s.q[2], s.q[3]};
      for (int k = 0; k < 4; k++) {
        ang[i][k] = std::fmod(ang[i][k] + s.w[k] / fps, 2 * kPi);
        d.rotorAngle[k] = ang[i][k];
        d.rotorW[k] = s.w[k];
        d.bladesLost[k] = s.blades[k];
      }
      d.p = &P(s.preset);
      d.armGone = s.armGone;
      drawGroundShadow(d.pos, d.p->radius * 0.8);
      drawQuadModel(d);
    }
    endScene();
    beginOverlay(W, H);
    drawOsd(f.osd, W, H);
    endOverlay();
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    uint64_t t1 = us();
    sumR += t1 - t0;
    nf++;
    h264->encode((const uint8_t*)px.data(), [&](const uint8_t* d, size_t n, bool key) {
      auto send = [&](uint32_t kind, const uint8_t* b, size_t len) {
        WorkerPacket p{};
        p.magic = kWorkerMagic;
        p.kind = kind;
        p.key = key;
        p.size = (uint32_t)len;
        p.inputId = f.inputId;
        p.renderUs = uint32_t(t1 - t0);
        p.encodeUs = uint32_t(us() - t1);
        std::string o((char*)&p, sizeof p);
        o.append((const char*)b, len);
        if (!bench) pipeOk = pipeOk && wr(1, o.data(), o.size());
      };
      uint8_t cfg[4];
      if (!configured && spsProfile(d, n, cfg)) {
        configured = true;
        send(1, cfg, 4);
      }
      if (configured) send(2, d, n);
    });
    sumE += us() - t1;
  }
  if (nf)
    fprintf(bench ? stdout : stderr,
            "render worker: %dx%d, %d frames, render+readback %.2f ms, encode %.2f ms average, encoder %s\n", W, H, nf,
            sumR / 1000.0 / nf, sumE / 1000.0 / nf, h264->name().c_str());
  return 0;
}
