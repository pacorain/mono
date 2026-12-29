#!/bin/sh
# Loads the lab's NAT and port forwards into chains of its own (LABGW-*).
# Safe to re-run: it rebuilds those chains and leaves every other rule alone.
set -eu

dir=${LAB_GATEWAY_DIR:-/etc/lab-gateway}
. "$dir/gateway.env"
. "$dir/node.env"
[ -n "${HOME_IFACE:-}" ] || { echo "HOME_IFACE isn't set in $dir/node.env" >&2; exit 1; }

chain() { # table chain parent
  iptables -t "$1" -N "$2" 2>/dev/null || iptables -t "$1" -F "$2"
  iptables -t "$1" -C "$3" -j "$2" 2>/dev/null || iptables -t "$1" -I "$3" 1 -j "$2"
}
chain nat LABGW-PRE PREROUTING
chain nat LABGW-POST POSTROUTING
chain filter LABGW-FWD FORWARD

# The lab out to the internet, and replies back in.
iptables -t nat -A LABGW-POST -o "$HOME_IFACE" -j MASQUERADE
iptables -A LABGW-FWD -i "$LAB_BRIDGE" -o "$HOME_IFACE" -j ACCEPT
iptables -A LABGW-FWD -i "$HOME_IFACE" -o "$LAB_BRIDGE" -m conntrack --ctstate RELATED,ESTABLISHED -j ACCEPT

# Home to lab: anything arriving on the home port, so the eero can forward
# to the node's own address or to the gateway address.
grep -v '^\s*#' "$dir/forwards" | while read -r proto port dest _; do
  [ -n "${dest:-}" ] || continue
  port=$(echo "$port" | tr - :)
  iptables -t nat -A LABGW-PRE -i "$HOME_IFACE" -p "$proto" --dport "$port" \
    -j DNAT --to-destination "$dest"
  iptables -A LABGW-FWD -i "$HOME_IFACE" -d "$dest" -p "$proto" --dport "$port" -j ACCEPT
done

echo "lab-gateway-nat: loaded for $HOME_IFACE"
