#!/usr/bin/env bash
# Measures this board and writes one text file.   ./pi_bench.sh [seconds per test]
# Run it from the unpacked server package (or the repository, after a build). Stop the server service first.
set -u
here=$(cd "$(dirname "$0")" && pwd); secs=${1:-20}
find_() { for d in "$here" "$here/../build/arm64" "$here/../build/x64" "$here/../build" /opt/fpvsim; do [ -x "$d/$1" ] && { echo "$d/$1"; return; }; done; }
srv=$(find_ fpv_server); wrk=$(find_ fpv_render_worker); sitl=$(find_ betaflight_sitl)
data=$here/data; [ -d "$data" ] || data=$here/../data
out=$PWD/pi_bench_$(date +%Y%m%d_%H%M).txt; tmp=$(mktemp -d)
h() { printf '\n===== %s\n' "$*"; }
t() { if command -v "$1" >/dev/null; then timeout 60 "$@" 2>&1; else echo "$1: not available"; fi; }
temps() { local z; for z in /sys/class/thermal/thermal_zone*; do [ -r "$z/temp" ] && echo "$(cat "$z/type") $(cat "$z/temp")"; done; }
usage() { # busy share of every core while a command runs, plus its peak memory
  local p m=0 r rc
  grep '^cpu[0-9]' /proc/stat >"$tmp/a"; "$@" & p=$!
  while kill -0 $p 2>/dev/null; do r=$(ps -o rss= -p "$p" --ppid "$p" 2>/dev/null | awk '{s+=$1}END{print s+0}'); [ "${r:-0}" -gt "$m" ] && m=$r; sleep 0.5; done
  wait $p; rc=$?; grep '^cpu[0-9]' /proc/stat >"$tmp/b"
  paste "$tmp/a" "$tmp/b" | awk '{n=NF/2;d=0;for(i=2;i<=n;i++)d+=$(i+n)-$i;id=$(n+5)+$(n+6)-$5-$6;printf "  %s %.0f%%",$1,d?100*(d-id)/d:0}END{print ""}'
  echo "  peak memory with children: $((m / 1024)) MB, exit code $rc"
}
main() {
  h "System"; date -u; tr -d '\0' </proc/device-tree/model 2>/dev/null; echo; uname -srm; grep PRETTY /etc/os-release
  h "Memory"; free -m
  h "CPU"; t lscpu
  for c in $(ls -d /sys/devices/system/cpu/cpu[0-9]* | sort -V); do echo "${c##*/}: max $(cat "$c/cpufreq/cpuinfo_max_freq" 2>/dev/null || echo '?') kHz, governor $(cat "$c/cpufreq/scaling_governor" 2>/dev/null || echo '?'), capacity $(cat "$c/cpu_capacity" 2>/dev/null || echo '?')"; done
  grep "CPU part" /proc/cpuinfo | sort | uniq -c   # 0xd0b is Cortex-A76, 0xd05 Cortex-A55
  temps
  h "GPU"; ls -l /dev/dri /dev/pvr* /dev/mali* 2>&1; lsmod 2>/dev/null | grep -iE "pvr|img|mali|panfrost|drm"
  dmesg 2>/dev/null | grep -iE "pvr|powervr|gpu" | tail -8
  t eglinfo -B; t vulkaninfo --summary
  h "Video encoders"; ls -l /dev/video* /dev/cedar* /dev/mpp* 2>&1; t v4l2-ctl --list-devices
  if command -v ffmpeg >/dev/null; then
    ffmpeg -hide_banner -encoders 2>/dev/null | grep -iE "264|265|hevc"
    for e in h264_v4l2m2m h264_vaapi h264_omx libx264; do # listed does not mean working: encode five seconds
      ffmpeg -hide_banner -encoders 2>/dev/null | grep -q " $e " || continue
      o=(); [ $e = libx264 ] && o=(-preset ultrafast -tune zerolatency); s=$(date +%s%N)
      if timeout 60 ffmpeg -v error -f lavfi -i testsrc2=s=854x480:r=60:d=5 -pix_fmt yuv420p -c:v $e "${o[@]}" -b:v 4M -f null - >"$tmp/e" 2>&1; then
        echo "$e: 300 frames 854x480 in $((($(date +%s%N) - s) / 1000000)) ms"; else echo "$e: FAILED: $(tail -1 "$tmp/e")"; fi
    done
  else echo "ffmpeg: not installed"; fi
  h "Physics and Betaflight at 1 kHz"
  if [ -n "$srv" ]; then
    best=-1; top=0; for c in $(ls -d /sys/devices/system/cpu/cpu[0-9]* | sort -V); do f=$(cat "$c/cpufreq/cpuinfo_max_freq" 2>/dev/null || echo 0); [ "$f" -gt 0 ] && [ "$f" -ge "$top" ] && top=$f && best=${c##*cpu}; done
    echo "{\"data_dir\":\"$data\",\"state_dir\":\"$tmp\",\"sitl_path\":\"$sitl\",\"sim_core\":$best}" >"$tmp/s.json"
    echo "physics thread on core $best"
    for n in 1 4; do echo "-- $n player(s)"; usage "$srv" --config "$tmp/s.json" --bench $n --bench-seconds "$secs"; done
  else echo "fpv_server not found"; fi
  h "HOST_RENDER worker (experimental)"
  if [ -n "$wrk" ]; then for m in "854 480 60 4000" "640 360 60 2500"; do
      # shellcheck disable=SC2086
      usage "$wrk" "$data" $m libx264 auto --bench 300; done
  else echo "not built, see build_worker.sh"; fi
  h "Temperature afterwards"; temps
}
main 2>&1 | tee "$out"
rm -rf "${tmp:?}"
echo; echo "Saved to $out"
