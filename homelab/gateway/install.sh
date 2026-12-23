#!/bin/sh
# Installs the lab gateway on a Proxmox node, as root:
#   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway/install.sh | sh
set -eu

src=${LAB_GATEWAY_SRC:-https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway}
node=$(hostname)
dir=/etc/lab-gateway
fetch() { curl -fsSL "$src/$1" -o "$2"; }

mkdir -p "$dir"
fetch gateway.env "$dir/gateway.env"
fetch "nodes/$node.env" "$dir/node.env" || { echo "No nodes/$node.env in mono" >&2; exit 1; }
fetch forwards "$dir/forwards"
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
