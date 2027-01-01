#!/usr/bin/env bash
# Builds release packages into dist/.   usage: tools/package.sh [linux|windows|pi|all]
#   linux    fpvsim-linux-x86_64.tar.gz and an AppImage (glibc 2.31 or newer)
#   windows  ARKIZA-Flight-Sim-Setup.exe and a portable ARKIZA-Flight-Sim-Portable.zip, cross-compiled with MinGW-w64
#   pi       arkiza-relay-install.run for a cloud server, arkiza-server-install.run (installs itself) and fpvsim-server-aarch64.tar.gz for the Orange Pi and other 64-bit ARM boards
# Needs: cmake g++ python3-venv zip git, X11 headers (libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev
# libxi-dev libgl-dev), g++-mingw-w64-x86-64 and nsis (windows), gcc-aarch64-linux-gnu (pi), squashfs-tools (AppImage).
set -euo pipefail
what=${1:-all}
root=$(cd "$(dirname "$0")/.." && pwd); cd "$root"
b=$root/build; dist=$root/dist; mkdir -p "$b" "$dist"
ver=$(head -1 VERSION)
jobs=$(nproc)
note() { printf '\n== %s\n' "$*"; }
fresh() { rm -rf "${b:?}/stage/${1:?}"; mkdir -p "$b/stage/$1"; }
export GIT_HTTP_LOW_SPEED_LIMIT=1000 GIT_HTTP_LOW_SPEED_TIME=30 # git gives up on a download that stands still
get() { # directory, address, tag; downloaded once for all builds, a stalled download is tried again
  local i t
  [ -d "$1" ] && return
  for i in 1 2 3 4; do
    t=$(mktemp -d "$b/get.XXXXXX")
    if timeout 240 git clone -q --depth 1 --recurse-submodules --shallow-submodules -c advice.detachedHead=false -b "$3" "$2" "$t/src"; then
      mv "$t/src" "$1"; rmdir "$t"; return
    fi
    echo "download of $2 failed, attempt $i"; rm -rf "${t:?}"; sleep $((i * 5))
  done
  exit 1
}
get "$b/mbedtls" https://github.com/Mbed-TLS/mbedtls mbedtls-3.6.8
get "$b/raylib" https://github.com/raysan5/raylib 5.5
deps=()
[ -f "$b/mbedtls/CMakeLists.txt" ] && deps+=("-DFETCHCONTENT_SOURCE_DIR_MBEDTLS=$b/mbedtls")
[ -f "$b/raylib/CMakeLists.txt" ] && deps+=("-DFETCHCONTENT_SOURCE_DIR_RAYLIB=$b/raylib")
build() { # dir, then cmake arguments
  local d=$1; shift
  cmake -S "$root" -B "$d" -DCMAKE_BUILD_TYPE=Release "${deps[@]}" "$@" >"$d.log" 2>&1 || { tail -30 "$d.log"; exit 1; }
  cmake --build "$d" -j"$jobs" ${only:+--target "$only"} >>"$d.log" 2>&1 || { grep -E "error|undefined|\*\*\*" "$d.log" | head -30; exit 1; }
}
zig_setup() { # clang and an old glibc from PyPI, so the programs also start on older systems
  zb=$b/zig-wrap; mkdir -p "$zb/inc" "$zb/lib"
  [ -x "$b/zigenv/bin/python" ] || python3 -m venv "$b/zigenv"
  "$b/zigenv/bin/python" -c 'import ziglang' 2>/dev/null || "$b/zigenv/bin/pip" -q install ziglang==0.13.0
  local z; z=$("$b/zigenv/bin/python" -c 'import ziglang,os;print(os.path.join(os.path.dirname(ziglang.__file__),"zig"))')
  for c in x86_64 aarch64; do for k in cc c++; do
    printf '#!/bin/sh\nexec "%s" %s -target %s-linux-gnu.2.31 -fno-sanitize=undefined "$@"\n' "$z" $k $c >"$zb/$k-$c"; done; done
  for k in ar ranlib; do printf '#!/bin/sh\nexec "%s" %s "$@"\n' "$z" $k >"$zb/$k"; done
  chmod +x "$zb"/{cc,c++}-* "$zb"/{ar,ranlib}
  for h in X11 GL KHR; do ln -sfn /usr/include/$h "$zb/inc/$h"; done
  [ -f "$zb/lib/libGL.a" ] || "$zb/ar" rcs "$zb/lib/libGL.a" # OpenGL is loaded when the program starts
}
zig_build() { # dir cpu, then cmake arguments
  local d=$1 c=$2; shift 2
  build "$d" -DCMAKE_TOOLCHAIN_FILE="$root/cmake/zig-linux.cmake" -DZIG_CPU="$c" -DZIG_BIN="$zb" "-DCMAKE_C_FLAGS=-idirafter $zb/inc" \
    "-DCMAKE_EXE_LINKER_FLAGS=-L$zb/lib -s" "$@"
}
sitl() { # output dir, compiler prefix; separate source copy, so other builds are not disturbed
  [ -x "$1/betaflight_sitl" ] && return
  get "$b/betaflight-pkg" https://github.com/betaflight/betaflight 4.5.2
  BF_SRC=$b/betaflight-pkg SITL_STATIC=1 tools/build_sitl.sh "$1" "${2:-}"
  "${2:-}strip" "$1/betaflight_sitl"
}
common() {
  cp -r data web LICENSE VERSION "$1/"
  if [ -f README.md ]; then cp README.md "$1/"; fi
  if [ -n "$(ls docs 2>/dev/null)" ]; then cp -r docs "$1/"; fi
}
needs() { objdump -T "$@" 2>/dev/null | grep -o 'GLIBC_[0-9.]*' | sort -Vu | tail -1; } # newest glibc symbol used

linux() {
  note "Linux x86_64"
  zig_setup; sitl "$b/sitl-x86_64"
  local x=(-DX11_X11_INCLUDE_PATH="$zb/inc" -DX11_X11_LIB=X11 -DOPENGL_INCLUDE_DIR="$zb/inc")
  for l in Xrandr Xinerama Xkb Xcursor Xi Xshape Xext; do x+=("-DX11_${l}_INCLUDE_PATH=$zb/inc" "-DX11_${l}_LIB=$l"); done
  zig_build "$b/pkg-linux" x86_64 "${x[@]}"
  "$b/pkg-linux/test_core" data "$b/sitl-x86_64/betaflight_sitl" | tail -1
  local n=fpvsim-linux-x86_64 o; o=$b/stage/$n; fresh "$n"
  cp "$b/pkg-linux"/{fpv_client,fpv_server,fpv_relay} "$b/sitl-x86_64/betaflight_sitl" "$o/"
  common "$o"
  # The HOST_RENDER worker uses the FFmpeg and EGL of the system it was built on.
  if pkg-config --exists libavcodec libavutil libswscale egl glesv2 2>/dev/null; then
    build "$b/pkg-worker" -DFPV_CLIENT=OFF
    if [ -x "$b/pkg-worker/fpv_render_worker" ]; then cp "$b/pkg-worker/fpv_render_worker" "$o/"; strip "$o/fpv_render_worker"; fi
  fi
  cp deploy/linux/* deploy/relay/{install_relay.sh,fpvsim-relay.service} deploy/server.example.json "$o/"; chmod +x "$o/fpvsim" "$o"/*.sh
  echo "programs need $(needs "$o/fpv_client" "$o/fpv_server" "$o/fpv_relay") or newer; libraries: $(ldd "$o/fpv_client" | awk '{print $1}' | tr '\n' ' ')"
  tar -C "$b/stage" -czf "$dist/$n.tar.gz" "$n"
  local t=$b/appimagetool r=$b/appimage-runtime u=https://github.com/AppImage
  [ -s "$t" ] || curl -fsSL --retry 3 --max-time 120 -o "$t" $u/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage || true
  [ -s "$r" ] || curl -fsSL --retry 3 --max-time 120 -o "$r" $u/type2-runtime/releases/download/continuous/runtime-x86_64 || true
  if [ -s "$t" ] && [ -s "$r" ]; then
    chmod +x "$t"; fresh AppDir; local a=$b/stage/AppDir
    cp -r "$o"/{fpv_client,betaflight_sitl,data,LICENSE,fpvsim.desktop,fpvsim.svg} "$a/"
    cp "$o/fpvsim" "$a/AppRun"
    ARCH=x86_64 "$t" --appimage-extract-and-run --runtime-file "$r" "$a" "$dist/fpvsim-x86_64.AppImage" >"$b/appimage.log" 2>&1 ||
      { echo "AppImage failed:"; tail -5 "$b/appimage.log"; }
  else echo "AppImage skipped: appimagetool could not be downloaded"; fi
}
windows() {
  note "Windows x86_64"
  build "$b/win" -DCMAKE_TOOLCHAIN_FILE="$root/cmake/mingw64.cmake"
  local n=ARKIZA-Flight-Sim-Portable o; o=$b/stage/$n; fresh "$n"
  cp "$b/win/fpv_client.exe" "$o/" # the game only, no server
  x86_64-w64-mingw32-strip "$o"/*.exe
  mv "$o/fpv_client.exe" "$o/ARKIZA Flight Sim.exe"
  x86_64-w64-mingw32-objcopy --subsystem windows "$o/ARKIZA Flight Sim.exe" # no console window behind the game
  cp -r data LICENSE VERSION "$o/"; sed 's/$/\r/' deploy/windows/README.txt >"$o/README.txt"
  makensis -V2 -NOCD "-DSRC=$o" "-DOUT=$dist/ARKIZA-Flight-Sim-Setup.exe" "-DVERSION=$ver" deploy/windows/installer.nsi
  rm -f "${dist:?}/${n:?}.zip"; (cd "$b/stage" && zip -qr "$dist/$n.zip" "$n")
}
pi() {
  note "Server for aarch64 boards"
  zig_setup; sitl "$b/sitl-aarch64" aarch64-linux-gnu-
  zig_build "$b/pkg-arm64" aarch64 -DFPV_CLIENT=OFF
  if command -v qemu-aarch64-static >/dev/null && [ -d /usr/aarch64-linux-gnu ]; then
    qemu-aarch64-static -L /usr/aarch64-linux-gnu "$b/pkg-arm64/test_core" data | tail -1; fi
  local n=fpvsim-server-aarch64 o; o=$b/stage/$n; fresh "$n"
  cp "$b/pkg-arm64"/{fpv_server,fpv_relay,fpv_bot,fpv_flighttest} "$b/sitl-aarch64/betaflight_sitl" "$o/"
  common "$o"; find "$o/data" -mindepth 1 -maxdepth 1 -type d ! -name maps -exec rm -r {} + # pictures are only for the game
  cp deploy/pi/* deploy/relay/{install_relay.sh,fpvsim-relay.service} deploy/server.example.json tools/pi_bench.sh "$o/"; chmod +x "$o"/*.sh "$o/arkiza-update" "$o/arkiza-online"
  # Sources for the render worker, which must be built against the board's own FFmpeg and GPU libraries.
  mkdir "$o/source"; tar -c CMakeLists.txt VERSION src third_party tests cmake | tar -x -C "$o/source"
  rm -f "$o/self_install.sh"
  echo "programs need $(needs "$o/fpv_server" "$o/fpv_relay") or newer"
  tar -C "$b/stage" -czf "$dist/$n.tar.gz" "$n"
  cat deploy/pi/self_install.sh "$dist/$n.tar.gz" >"$dist/arkiza-server-install.run" # one file that installs itself
  only=fpv_relay zig_build "$b/pkg-relay" x86_64 -DFPV_CLIENT=OFF # the cloud server in between can be of either kind
  fresh arkiza-relay; o=$b/stage/arkiza-relay
  cp "$b/pkg-relay/fpv_relay" "$o/fpv_relay-x86_64"; cp "$b/pkg-arm64/fpv_relay" "$o/fpv_relay-aarch64"
  cp deploy/relay/{install_relay.sh,fpvsim-relay.service} LICENSE VERSION "$o/"
  (cat deploy/relay/self_install.sh; tar -C "$b/stage" -cz arkiza-relay) >"$dist/arkiza-relay-install.run"
}
case $what in
  linux | windows | pi) $what ;;
  all) linux; windows; pi ;;
  *) echo "usage: tools/package.sh [linux|windows|pi|all]"; exit 2 ;;
esac
(cd "$dist" && rm -f SHA256SUMS update.json server.json && find . -maxdepth 1 -type f -printf "%P\0" | sort -z | xargs -0 sha256sum -- >/tmp/sums.$$ && mv /tmp/sums.$$ SHA256SUMS)
python3 tools/update_info.py "$dist" # what the game and the board read to find a new version
note "version $ver"; ls -lh "$dist"
