#!/usr/bin/env bash
# Installs or updates the relay on a small cloud server.   sudo ./install_relay.sh
# fpv_relay for that machine must be next to this script (Linux package: x86_64, board package: ARM).
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "Run with sudo."; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)
systemctl stop fpvsim-relay 2>/dev/null || true
install -d /opt/fpvsim; install -m 755 "$here/fpv_relay" /opt/fpvsim/
install -m 644 "$here/fpvsim-relay.service" /etc/systemd/system/
systemctl daemon-reload; systemctl enable --now fpvsim-relay
s=
for _ in $(seq 20); do
  for f in /var/lib/private/fpvsim-relay/relay.secret /var/lib/fpvsim-relay/relay.secret; do [ -s "$f" ] && s=$(cat "$f") && break 2; done
  sleep 0.5; done
[ -n "$s" ] && systemctl is-active -q fpvsim-relay || { echo "The relay did not start:"; journalctl -u fpvsim-relay -n 10 --no-pager; exit 1; }
# This machine's own firewall, where one is running. Nothing but these two ports is opened.
if command -v ufw >/dev/null && ufw status | grep -q "Status: active"; then
  for p in 7777 7778; do ufw allow $p/tcp >/dev/null; ufw allow $p/udp >/dev/null; done; echo "Opened 7777 and 7778 in ufw."
elif command -v firewall-cmd >/dev/null && firewall-cmd --state >/dev/null 2>&1; then
  for p in 7777 7778; do for k in tcp udp; do firewall-cmd -q --permanent --add-port=$p/$k; done; done
  firewall-cmd -q --reload; echo "Opened 7777 and 7778 in firewalld."
elif command -v iptables >/dev/null && iptables -S INPUT 2>/dev/null | grep -Eq '^-P INPUT DROP|-j (REJECT|DROP)'; then
  for k in tcp udp; do iptables -C INPUT -p $k --dport 7777:7778 -j ACCEPT 2>/dev/null || iptables -I INPUT -p $k --dport 7777:7778 -j ACCEPT; done
  if command -v netfilter-persistent >/dev/null; then netfilter-persistent save >/dev/null 2>&1 || true
  else echo "Note: after a restart of this machine, run this installer again to open the ports."; fi
  echo "Opened 7777 and 7778 in iptables."
fi
cat <<T

The relay runs. Two things are left:

1. On the web page of your cloud provider, allow incoming TCP and UDP on ports 7777 and 7778.

2. On the board at home, with the public address of this cloud server:

     sudo arkiza-online ADDRESS

   It asks for this secret. Do not share it:

     $s
T
