#!/bin/sh
# Installs lab-ddns on a gateway node, as root, once /etc/lab-ddns/route53 exists (README):
#   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/ddns/install.sh | sh
set -eu

src=${LAB_DDNS_SRC:-https://raw.githubusercontent.com/pacorain/mono/main/homelab/ddns}
fetch() { curl -fsSL "$src/$1" -o "$2"; }

[ -s /etc/lab-ddns/route53 ] || { echo "Write /etc/lab-ddns/route53 first (README)" >&2; exit 1; }
command -v upnpc >/dev/null || { echo "No upnpc: apt install miniupnpc" >&2; exit 1; }
chmod 0600 /etc/lab-ddns/route53
fetch lab-ddns.env /etc/lab-ddns/lab-ddns.env
fetch lab-ddns.sh /usr/local/sbin/lab-ddns
chmod 0755 /usr/local/sbin/lab-ddns
fetch lab-ddns.service /etc/systemd/system/lab-ddns.service
fetch lab-ddns.timer /etc/systemd/system/lab-ddns.timer
systemctl daemon-reload
systemctl enable --now lab-ddns.timer
if systemctl start lab-ddns.service; then
  echo "lab-ddns running on $(hostname). Its log: journalctl -u lab-ddns"
else
  echo "The first run failed; see journalctl -u lab-ddns. The timer tries again every 5 minutes." >&2
fi
