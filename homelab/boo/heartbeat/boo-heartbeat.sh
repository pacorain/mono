#!/bin/sh
# Tells boo this node is alive and what it can see. Run by boo-heartbeat.timer.
# Settings live in /etc/default/boo-heartbeat (see install.sh).
set -u

PUSH_URL=""                                  # http://<boo>:3001/api/push/<token>
PEERS="10.11.0.1 10.11.0.2 10.11.0.3 10.11.0.4 10.11.0.5 10.11.0.6"
IFACE=""                                     # Empty: vmbr0's physical port
MIN_SPEED=1000                               # Mb/s; Dec 21's card fell to 10
STATE=/var/lib/boo-heartbeat
# shellcheck disable=SC1091
[ -r /etc/default/boo-heartbeat ] && . /etc/default/boo-heartbeat
[ -n "$PUSH_URL" ] || { echo "PUSH_URL isn't set" >&2; exit 1; }

if [ -z "$IFACE" ]; then
  for i in /sys/class/net/vmbr0/brif/*; do
    i=${i##*/}
    [ -e "/sys/class/net/$i/device" ] && { IFACE=$i; break; }
  done
fi

status=up
notes=""

# Peers: everyone in PEERS except this node's own addresses.
mine=$(ip -4 -o addr show | awk '{print $4}' | cut -d/ -f1)
total=0 seen=0
for p in $PEERS; do
  echo "$mine" | grep -qx "$p" && continue
  total=$((total + 1))
  ping -c1 -W2 "$p" >/dev/null 2>&1 && seen=$((seen + 1))
done
if [ "$total" -gt 0 ] && [ "$seen" -eq 0 ]; then
  status=down
  notes="$notes no peers;"
fi

# The physical card: link speed, and whether it's still receiving.
if [ -n "$IFACE" ] && [ -d "/sys/class/net/$IFACE" ]; then
  speed=$(cat "/sys/class/net/$IFACE/speed" 2>/dev/null || echo 0)
  rx=$(cat "/sys/class/net/$IFACE/statistics/rx_packets")
  mkdir -p "$STATE"
  last=$(cat "$STATE/rx_packets" 2>/dev/null || echo "")
  echo "$rx" > "$STATE/rx_packets"
  delta=$([ -n "$last" ] && echo $((rx - last)) || echo "?")
  [ "$speed" -lt "$MIN_SPEED" ] 2>/dev/null && { status=down; notes="$notes slow link;"; }
  [ "$delta" = 0 ] && { status=down; notes="$notes $IFACE receiving nothing;"; }
  card="$IFACE ${speed}Mb/s rx+$delta"
else
  card="no card found"
fi

msg="$(hostname): peers $seen/$total, $card;$notes"
curl -fsS -m 10 -o /dev/null -G "$PUSH_URL" \
  --data-urlencode "status=$status" --data-urlencode "msg=$msg"
