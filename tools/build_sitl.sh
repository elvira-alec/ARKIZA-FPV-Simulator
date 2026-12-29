#!/usr/bin/env bash
# Fetch Betaflight, apply the lockstep platform layer, build betaflight_sitl.
# usage: tools/build_sitl.sh [output-dir] [cross-prefix, e.g. aarch64-linux-gnu-]
# SITL_STATIC=1 links it statically, so that it runs on any Linux of that architecture.
# BF_SRC=<dir> uses another copy of the Betaflight sources.
set -euo pipefail
BF_TAG=4.5.2
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/build}
prefix=${2:-}
src=${BF_SRC:-$root/build/betaflight-$BF_TAG}
mkdir -p "$out"; out=$(cd "$out" && pwd)
[ -d "$src" ] || { mkdir -p "$(dirname "$src")"; git clone -q --depth 1 -b $BF_TAG https://github.com/betaflight/betaflight "$src"; }
ov=$root/third_party/betaflight_sitl
cd "$src"
git checkout -q -- src mk Makefile
cp "$ov/overlay_sitl.c" src/main/target/SITL/sitl.c
cp "$ov/overlay_serial.c" src/main/drivers/serial_tcp.c
cp "$ov/lockstep_protocol.h" src/main/target/SITL/
sed -i 's/^#define SIMULATOR_MULTITHREAD/\/\/ &/; s/^#undef USE_IMU_CALC/#define USE_IMU_CALC/' src/main/target/SITL/target.h
sed -i 's/^#undef USE_MAG$//; s/^#define USE_MAG$//; s/^#define USE_VIRTUAL_MAG$//' src/main/target/SITL/target.h
sed -i 's/ -Werror / /' Makefile
[ -z "${SITL_STATIC:-}" ] || grep -rl "^LD_FLAGS" src/main/target/SITL mk 2>/dev/null | xargs -r sed -i 's/^LD_FLAGS *:= *\\$/LD_FLAGS := -static \\/'
rm -rf obj
# Drop the check for the bare-metal ARM compiler; SITL is a host build.
sed -i '/\*\*ERROR\*\*/d' mk/tools.mk
# The ARM toolchain check does not apply to a host build.
make TARGET=SITL ARM_SDK_PREFIX="$prefix" -j"$(nproc)" >"$out/sitl_build.log" 2>&1 || { tail -40 "$out/sitl_build.log"; exit 1; }
cp "$(ls obj/main/*SITL.elf | head -1)" "$out/betaflight_sitl"
echo "built $out/betaflight_sitl"
