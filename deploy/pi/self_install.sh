#!/usr/bin/env bash
# ARKIZA Flight Sim server for 64-bit ARM boards such as the Orange Pi 4 Pro.   sudo bash arkiza-server-install.run
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "Please run:  sudo bash $0"; exit 1; }
[ "$(uname -m)" = aarch64 ] || { echo "This is for 64-bit ARM boards, but this machine is $(uname -m)."; exit 1; }
command -v systemctl >/dev/null || { echo "This installer needs a Linux with systemd."; exit 1; }
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
tail -n +"$(($(grep -an '^__FILES__$' "$0" | head -1 | cut -d: -f1) + 1))" "$0" | tar -xz -C "$t"
bash "$t"/fpvsim-server-aarch64/install_server.sh
exit 0
__FILES__
