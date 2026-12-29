#!/usr/bin/env bash
# Installs or updates the server on the board.   sudo ./install_server.sh
# Settings in /etc/fpvsim and tokens in /var/lib/fpvsim are never overwritten.
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "Run with sudo."; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
id fpvsim >/dev/null 2>&1 || useradd --system --home-dir /var/lib/fpvsim --shell /usr/sbin/nologin fpvsim
# Tell the pilots who are online. Servers before 1.0.14 do not know the signal and would end by it.
old=$(cat /opt/fpvsim/VERSION 2>/dev/null || echo 0)
if systemctl is-active --quiet fpvsim-server && [ "$(printf '%s\n1.0.14\n' "$old" | sort -V | head -1)" = 1.0.14 ]; then
  systemctl kill --kill-who=main -s USR1 fpvsim-server && sleep 6; fi
systemctl stop fpvsim-server 2>/dev/null || true
install -d /opt/fpvsim /etc/fpvsim; install -d -o fpvsim -g fpvsim -m 700 /var/lib/fpvsim
for f in fpv_server fpv_relay fpv_bot fpv_flighttest fpv_render_worker betaflight_sitl pi_bench.sh; do
  if [ -f "$here/$f" ]; then install -m 755 "$here/$f" /opt/fpvsim/; fi; done
rm -rf /opt/fpvsim/data /opt/fpvsim/web; cp -r "$here/data" "$here/web" /opt/fpvsim/
install -m 644 "$here/VERSION" /opt/fpvsim/VERSION; install -m 755 "$here/arkiza-update" "$here/arkiza-online" /usr/local/bin/
chmod -R a+rX /opt/fpvsim
if [ ! -f /etc/fpvsim/server.json ]; then
  install -m 644 "$here/server.example.json" /etc/fpvsim/server.json
  # The physics thread belongs on the fastest core. Take the last core with the highest clock.
  best=-1; top=0
  for c in /sys/devices/system/cpu/cpu[0-9]*; do
    f=$(cat "$c/cpufreq/cpuinfo_max_freq" 2>/dev/null || echo 0); n=${c##*cpu}
    if [ "$f" -gt "$top" ] || { [ "$f" = "$top" ] && [ "$f" -gt 0 ] && [ "$n" -gt "$best" ]; }; then top=$f; best=$n; fi
  done
  if [ "$best" -ge 0 ]; then
    sed -i "s/\"sim_core\": -1/\"sim_core\": $best/" /etc/fpvsim/server.json
    echo "Physics thread on core $best ($((top / 1000)) MHz)."; fi
fi
install -m 644 "$here/fpvsim-server.service" /etc/systemd/system/
systemctl daemon-reload; systemctl enable --now fpvsim-server
for _ in $(seq 20); do [ -s /var/lib/fpvsim/owner.token ] && break; sleep 0.5; done
systemctl --no-pager --lines 5 status fpvsim-server || true
echo; echo "Owner token (enter it in the client under \"Online\", never share it):"
cat /var/lib/fpvsim/owner.token
echo; echo "In the game choose \"Online\" and enter this address: $(hostname -I 2>/dev/null | awk '{print $1}')  port 7777"
echo; echo "Reachable from anywhere, also behind a phone hotspot:  sudo arkiza-online"
echo; echo "Update later with:  sudo arkiza-update      every night by itself:  sudo arkiza-update --auto on"
echo; echo "Only port 7777 (TCP and UDP) has to be reachable. Never forward SSH."
