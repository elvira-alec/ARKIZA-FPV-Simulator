#!/usr/bin/env bash
# ARKIZA Flight Sim relay for a small cloud server.   sudo bash arkiza-relay-install.run
# Players connect here, and the server at home dials in, so it needs no open port and works behind a phone hotspot.
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "Please run:  sudo bash $0"; exit 1; }
case $(uname -m) in x86_64 | aarch64) ;; *) echo "This needs a 64-bit machine, but this one is $(uname -m)."; exit 1 ;; esac
command -v systemctl >/dev/null || { echo "This installer needs a Linux with systemd."; exit 1; }
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
tail -n +"$(($(grep -an '^__FILES__$' "$0" | head -1 | cut -d: -f1) + 1))" "$0" | tar -xz -C "$t"
cp "$t/arkiza-relay/fpv_relay-$(uname -m)" "$t/arkiza-relay/fpv_relay"
bash "$t"/arkiza-relay/install_relay.sh
exit 0
__FILES__
