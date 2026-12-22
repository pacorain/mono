#!/bin/sh
# Installs boo's heartbeat on a Proxmox node, as root:
#   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/boo/heartbeat/install.sh | sh -s -- '<push URL>'
set -eu

url=${1:?usage: install.sh <push URL from the boo-push-<node> 1Password item>}
src=${BOO_HEARTBEAT_SRC:-https://raw.githubusercontent.com/pacorain/mono/main/homelab/boo/heartbeat}

fetch() { curl -fsSL "$src/$1" -o "$2"; }
fetch boo-heartbeat.sh /usr/local/sbin/boo-heartbeat
chmod 0755 /usr/local/sbin/boo-heartbeat
fetch boo-heartbeat.service /etc/systemd/system/boo-heartbeat.service
fetch boo-heartbeat.timer /etc/systemd/system/boo-heartbeat.timer

# Keep any settings already there; only the URL is replaced.
conf=/etc/default/boo-heartbeat
touch "$conf" && chmod 0600 "$conf"
grep -v '^PUSH_URL=' "$conf" > "$conf.new" || true
printf "PUSH_URL='%s'\n" "$url" >> "$conf.new"
mv "$conf.new" "$conf"

# A node running Tailscale itself (like Peach Beach on the home network,
# later) reaches boo on its own; the rest go through Pyrogeddon.
if command -v tailscale >/dev/null 2>&1; then
  echo "Tailscale is here, so no route through Pyrogeddon."
else
  fetch boo-heartbeat-route.service /etc/systemd/system/boo-heartbeat-route.service
  systemctl daemon-reload
  systemctl enable --now boo-heartbeat-route.service
fi

systemctl daemon-reload
systemctl enable --now boo-heartbeat.timer
/usr/local/sbin/boo-heartbeat && echo "Pushed a first heartbeat to boo."
