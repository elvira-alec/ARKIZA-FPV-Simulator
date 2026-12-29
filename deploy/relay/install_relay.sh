#!/usr/bin/env bash
# Installs the relay on a small cloud server.   sudo ./install_relay.sh
# fpv_relay for that machine must be next to this script (Linux package: x86_64, board package: ARM).
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "Run with sudo."; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
install -d /opt/fpvsim; install -m 755 "$here/fpv_relay" /opt/fpvsim/
install -m 644 "$here/fpvsim-relay.service" /etc/systemd/system/
systemctl daemon-reload; systemctl enable --now fpvsim-relay; sleep 2
echo "Copy this secret to /var/lib/fpvsim/relay.secret on the simulator server (owner fpvsim, mode 600):"
cat /var/lib/private/fpvsim-relay/relay.secret 2>/dev/null || cat /var/lib/fpvsim-relay/relay.secret
echo; echo "Open TCP and UDP 7777 (players) and 7778 (tunnel) in the cloud firewall."
