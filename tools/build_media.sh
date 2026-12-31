#!/usr/bin/env bash
# The encoder for "Save as video": x264 and the few parts of FFmpeg that write an MP4 with sound. Both are built here from
# their sources, static and small. usage: tools/build_media.sh <where to> [cross prefix, x86_64-w64-mingw32 for Windows]
set -euo pipefail
OUT=$(mkdir -p "$1" && cd "$1" && pwd); HOST=${2:-}; J=$(nproc)
X264=31e19f92f00c7003fa115047ce50978bc98c3a0d; FF=n7.1.1
[ -f "$OUT/done-$X264-$FF" ] && exit 0
cd "$OUT"; rm -rf src lib include; mkdir -p src/x264 src/ffmpeg
get() { for i in 1 2 3 4; do curl -fsSL --retry 3 -m 120 "$1" | tar xz -C "$2" --strip-components 1 && return; sleep $((i*4)); done; return 1; }
get https://codeload.github.com/mirror/x264/tar.gz/$X264 src/x264 & a=$!
get https://codeload.github.com/FFmpeg/FFmpeg/tar.gz/refs/tags/$FF src/ffmpeg & b=$!
wait $a; wait $b
(cd src/x264; ./configure --prefix="$OUT" --enable-static --disable-cli --disable-opencl --bit-depth=8 --chroma-format=420 \
  --disable-interlaced --enable-pic ${HOST:+--host=$HOST --cross-prefix=$HOST-} >/dev/null; make -j$J >/dev/null 2>&1; make install >/dev/null)
(cd src/ffmpeg; PKG_CONFIG_PATH="$OUT/lib/pkgconfig" PKG_CONFIG_LIBDIR="$OUT/lib/pkgconfig" ./configure --prefix="$OUT" --enable-gpl --enable-libx264 \
  --disable-everything --disable-programs --disable-doc --disable-network --disable-autodetect --disable-avdevice --disable-avfilter \
  --disable-postproc --disable-debug --enable-small --enable-pic --enable-swscale --enable-swresample --pkg-config=pkg-config --pkg-config-flags=--static \
  --enable-encoder=libx264,aac --enable-muxer=mp4 --enable-protocol=file \
  $( [ -n "$HOST" ] && echo "--enable-cross-compile --cross-prefix=$HOST- --arch=x86_64 --target-os=mingw32 --enable-w32threads" || echo "--enable-pthreads" ) \
  >/dev/null || { tail -20 ffbuild/config.log; exit 1; }; make -j$J >/dev/null 2>&1; make install >/dev/null)
rm -rf src; touch "done-$X264-$FF"
