// Pipe format between fpv_server and fpv_render_worker (same machine).
#pragma once
#include <cstdint>
#include "osd.h"
namespace fpv {
constexpr uint32_t kWorkerMagic = 0x52575646;
constexpr int kWorkerQuads = 10;
struct WorkerQuad {
  float pos[3], q[4], w[4];
  uint8_t armGone, blades[4];
  char preset[20];
};
struct WorkerFrame {
  uint32_t magic, inputId, tick;
  char map[20];
  int count;
  WorkerQuad quads[kWorkerQuads];
  OsdData osd;
};
struct WorkerPacket {
  uint32_t magic, kind, inputId, key, size, renderUs, encodeUs;
};  // kind 1 decoder config, 2 frame
}  // namespace fpv
