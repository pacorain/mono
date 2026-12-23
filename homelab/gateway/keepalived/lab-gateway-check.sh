#!/bin/sh
# keepalived runs this every 5 s. Three failures in a row and this node gives up
# both gateway addresses, so a node that can't reach the lab or home can't hold them.
set -u

dir=${LAB_GATEWAY_DIR:-/etc/lab-gateway}
. "$dir/gateway.env"
. "$dir/node.env"
state=${LAB_GATEWAY_STATE:-/run/lab-gateway}
mkdir -p "$state"

# 1. The lab card is still receiving. On Dec 21 and 23 eno1 had link but zero RX.
port=${LAB_PORT:-}
if [ -z "$port" ]; then
  for i in /sys/class/net/"$LAB_BRIDGE"/brif/*; do
    i=${i##*/}
    [ -e "/sys/class/net/$i/device" ] && { port=$i; break; }
  done
fi
if [ -n "$port" ]; then
  rx=$(cat "/sys/class/net/$port/statistics/rx_packets")
  last=$(cat "$state/rx_packets" 2>/dev/null || echo "")
  echo "$rx" > "$state/rx_packets"
  [ "$rx" = "$last" ] && { echo "$port received nothing in 5 s"; exit 1; }
fi

# 2. At least one other node answers over the lab.
mine=$(ip -4 -o addr show | awk '{print $4}' | cut -d/ -f1)
ok=""
for p in $LAB_NODES; do
  echo "$mine" | grep -qx "$p" && continue
  ping -c1 -W1 -I "$LAB_BRIDGE" "$p" >/dev/null 2>&1 && { ok=1; break; }
done
[ -n "$ok" ] || { echo "no other node answers on $LAB_BRIDGE"; exit 1; }

# 3. The eero answers on the home side.
ping -c1 -W1 -I "$HOME_IFACE" "$HOME_GW" >/dev/null 2>&1 \
  || { echo "$HOME_GW doesn't answer on $HOME_IFACE"; exit 1; }
exit 0
