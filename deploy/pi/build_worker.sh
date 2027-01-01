#!/usr/bin/env bash
# Optional and experimental: builds the HOST_RENDER worker on the board, against its own FFmpeg and GPU libraries.
# The server package has no photographs, so maps made of them are drawn in the painted look.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
sudo apt-get update
sudo apt-get install -y cmake g++ git pkg-config libegl-dev libgles-dev libavcodec-dev libavutil-dev libswscale-dev
cmake -S "$here/source" -B "$here/source/build" -DFPV_CLIENT=OFF
cmake --build "$here/source/build" -j"$(nproc)" --target fpv_render_worker
cp "$here/source/build/fpv_render_worker" "$here/"
echo "Built. Measure it with ./pi_bench.sh, run install_server.sh again, then set modes.host_render to true in /etc/fpvsim/server.json."
