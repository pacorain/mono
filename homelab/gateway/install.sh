#!/bin/sh
# Installs the lab gateway on a Proxmox node, as root:
#   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway/install.sh | sh
# Add `-s -- --no-start` to write keepalived's config without starting it.
set -eu

start=yes
[ "${1:-}" = "--no-start" ] && start=no

src=${LAB_GATEWAY_SRC:-https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway}
node=$(hostname)
dir=/etc/lab-gateway
fetch() { curl -fsSL "$src/$1" -o "$2"; }

mkdir -p "$dir"
fetch gateway.env "$dir/gateway.env"
fetch "nodes/$node.env" "$dir/node.env" || { echo "No nodes/$node.env in mono" >&2; exit 1; }
fetch forwards "$dir/forwards"
. "$dir/gateway.env"
. "$dir/node.env"
[ -n "${HOME_IFACE:-}" ] || { echo "Set HOME_IFACE in nodes/$node.env first" >&2; exit 1; }

# Route between the lab and home.
echo 'net.ipv4.ip_forward = 1' > /etc/sysctl.d/90-lab-gateway.conf
sysctl -q -p /etc/sysctl.d/90-lab-gateway.conf

fetch nat/lab-gateway-nat.sh /usr/local/sbin/lab-gateway-nat
chmod 0755 /usr/local/sbin/lab-gateway-nat
fetch nat/lab-gateway-nat.service /etc/systemd/system/lab-gateway-nat.service
systemctl daemon-reload
systemctl enable lab-gateway-nat.service
systemctl restart lab-gateway-nat.service
echo "NAT loaded on $node ($HOME_IFACE). Check: iptables -t nat -S LABGW-PRE"

# keepalived: only once it's installed, and never over a static gateway address.
if ! command -v keepalived >/dev/null 2>&1; then
  echo "keepalived isn't installed, so it was skipped (apt install keepalived, then run this again)."
  exit 0
fi
if [ "$start" = yes ] && ! systemctl is-active -q keepalived; then
  for vip in "$LAB_VIP" "$HOME_VIP"; do
    if ip -4 -o addr show | awk '{print $4}' | cut -d/ -f1 | grep -qx "$vip"; then
      echo "$vip is a static address on $node. Move it off first (README), then run this again." >&2
      exit 1
    fi
  done
fi

fetch keepalived/lab-gateway-check.sh /usr/local/sbin/lab-gateway-check
chmod 0755 /usr/local/sbin/lab-gateway-check
fetch keepalived/keepalived.conf.tpl "$dir/keepalived.conf.tpl"
sed -e "s|@LAB_BRIDGE@|$LAB_BRIDGE|g" -e "s|@LAB_VIP@|$LAB_VIP|g" \
    -e "s|@HOME_VIP@|$HOME_VIP|g" -e "s|@HOME_IFACE@|$HOME_IFACE|g" \
    -e "s|@PRIORITY@|$PRIORITY|g" "$dir/keepalived.conf.tpl" > /etc/keepalived/keepalived.conf.new
keepalived -t -f /etc/keepalived/keepalived.conf.new
mv /etc/keepalived/keepalived.conf.new /etc/keepalived/keepalived.conf
systemctl enable keepalived
if [ "$start" = no ]; then
  echo "keepalived config written on $node, not started. Start it with: systemctl restart keepalived"
  exit 0
fi
systemctl restart keepalived
echo "keepalived running on $node (priority $PRIORITY). Watch: journalctl -fu keepalived"
