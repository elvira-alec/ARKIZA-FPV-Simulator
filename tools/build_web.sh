#!/usr/bin/env bash
# Builds the browser version, one file: dist/arkiza-web.html.   Needs the Emscripten SDK (EMSDK, or build/emsdk).
set -euo pipefail
cd "$(dirname "$0")/.."; source "${EMSDK:-build/emsdk}/emsdk_env.sh" >/dev/null 2>&1
o=build/web; mkdir -p $o dist; ray=${RAYLIB:-$(ls -d build/raylib build/*/_deps/raylib-src 2>/dev/null | head -1 || true)}
flags=(-std=c++17 -O3 -fexceptions -Isrc/core -Isrc/net -Isrc/client -Isrc/render -Isrc/server -Ithird_party "-I$ray/src" "-DFPV_VERSION=\"$(head -1 VERSION)\"")
pids=()
for f in rcore rshapes rtextures rtext rmodels raudio utils; do
  [ $o/r_$f.o -nt "$ray/src/$f.c" ] || { emcc -O2 -w -DPLATFORM_WEB -DGRAPHICS_API_OPENGL_ES2 -c "$ray/src/$f.c" -o $o/r_$f.o & pids+=($!); }; done
for p in ${pids[@]+"${pids[@]}"}; do wait "$p"; done; pids=()
src=(src/core/{components,world,route,scenery,buildings,landmarks,factory,town2,neon,photograph,fc,sitl,physics}.cpp src/render/{scene,osd,real,things,relief,trim,picture}.cpp src/client/{main,input,audio,web,missions,story}.cpp)
for f in "${src[@]}"; do
  t=$o/$(basename "$f" .cpp).o; if [ "$t" -nt "$f" ] && [ -z "$(find src VERSION -newer "$t" \( -name "*.h" -o -name VERSION \) | head -1)" ]; then continue; fi
  em++ "${flags[@]}" -c "$f" -o "$t" & pids+=($!)
  if [ ${#pids[@]} -ge "$(nproc)" ]; then wait "${pids[0]}"; pids=("${pids[@]:1}"); fi; done
for p in ${pids[@]+"${pids[@]}"}; do wait "$p"; done
em++ -O3 -fexceptions $o/*.o -o $o/index.html --shell-file deploy/web/shell.html --embed-file data@/data -sUSE_GLFW=3 -sSINGLE_FILE=1 \
  -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=128MB -sSTACK_SIZE=2MB -sENVIRONMENT=web -sEXPORTED_RUNTIME_METHODS=callMain,FS -sFORCE_FILESYSTEM=1 -sMINIFY_HTML=0
cp $o/index.html dist/arkiza-web.html; ls -lh dist/arkiza-web.html
