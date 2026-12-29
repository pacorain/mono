#!/bin/sh
# Takes a new forwards file on stdin, checks it, installs it and reloads lab-gateway-nat.
# The labgw-deploy user's only sudo rule; `--check FILE` only checks (used by CI on PRs).
set -eu
export PATH=/usr/sbin:/usr/bin:/sbin:/bin LC_ALL=C

dir=/etc/lab-gateway
max=65536

die() { echo "$(hostname): $*" >&2; exit 1; }

# Each line: tcp|udp, a port or range (8000-8010), an address in the lab (10.11.0.0/22),
# then nothing but an optional # comment.
check() {
  awk '
    function bad(msg) { printf "forwards line %d: %s\n", NR, msg > "/dev/stderr"; err = 1 }
    /[^\t -~]/ { bad("only plain printable characters are allowed"); next }
    /^[ \t]*(#|$)/ { next }
    {
      if (NF < 3) { bad("needs a protocol, port(s) and a lab address"); next }
      if (NF > 3 && $4 !~ /^#/) { bad("only a # comment can follow the address"); next }
      if ($1 != "tcp" && $1 != "udp") { bad("protocol must be tcp or udp"); next }

      if ($2 ~ /^[1-9][0-9]*$/) { lo = $2 + 0; hi = lo }
      else if ($2 ~ /^[1-9][0-9]*-[1-9][0-9]*$/) { split($2, p, "-"); lo = p[1] + 0; hi = p[2] + 0 }
      else { bad("port must be a number or a range like 8000-8010"); next }
      if (hi > 65535 || lo > hi) { bad("port " $2 " is out of range"); next }

      if ($3 !~ /^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$/ || $3 ~ /(^|\.)0[0-9]/) {
        bad("address must be a plain IPv4 address"); next
      }
      split($3, o, ".")
      if (o[1] != 10 || o[2] != 11 || o[3] > 3 || o[4] > 255) { bad($3 " is not in the lab (10.11.0.0/22)"); next }
      if ($3 == "10.11.0.0" || $3 == "10.11.3.255") { bad($3 " is the lab network or broadcast address"); next }

      for (i = 1; i <= n; i++)
        if (sp[i] == $1 && slo[i] <= hi && lo <= shi[i]) { bad($1 " " $2 " overlaps line " sl[i]); next }
      n++; sp[n] = $1; slo[n] = lo; shi[n] = hi; sl[n] = NR
    }
    END { exit err }
  ' "$1"
}

if [ "${1:-}" = "--check" ]; then
  [ -f "${2:-}" ] || die "usage: $0 --check FILE"
  check "$2" && echo "forwards OK"
  exit
fi
[ "$#" -eq 0 ] || die "takes no arguments, only the forwards file on stdin"
[ "$(id -u)" = 0 ] || die "must run as root"
[ -f "$dir/gateway.env" ] && [ -f "$dir/node.env" ] || die "the lab gateway isn't installed here (run install.sh first)"

tmp=$(mktemp "$dir/.forwards.XXXXXX")
trap 'rm -f "$tmp"' EXIT
head -c $((max + 1)) > "$tmp"
[ "$(wc -c < "$tmp")" -le "$max" ] || die "forwards is over $max bytes"
check "$tmp" || die "forwards rejected, nothing changed"
chmod 0644 "$tmp"

if cmp -s "$tmp" "$dir/forwards" && systemctl is-active -q lab-gateway-nat; then
  echo "$(hostname): forwards unchanged"
  exit 0
fi
[ -f "$dir/forwards" ] && cp -p "$dir/forwards" "$dir/forwards.prev"
mv "$tmp" "$dir/forwards"

if systemctl restart lab-gateway-nat; then
  echo "$(hostname): forwards loaded"
  iptables -t nat -S LABGW-PRE
else
  journalctl -u lab-gateway-nat -n 20 --no-pager >&2 || true
  if [ -f "$dir/forwards.prev" ]; then
    cp -p "$dir/forwards.prev" "$dir/forwards"
    systemctl restart lab-gateway-nat || true
    die "lab-gateway-nat failed with the new forwards; the previous ones are back"
  fi
  die "lab-gateway-nat failed with the new forwards"
fi
