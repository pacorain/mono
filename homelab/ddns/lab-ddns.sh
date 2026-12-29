#!/bin/sh
# Keeps the lab's public A records (lab-ddns.env) on the home's public IP.
# Run by lab-ddns.timer; see README.md.
set -eu
set -f # NAMES has a literal *.

conf=${LAB_DDNS_CONF:-/etc/lab-ddns/lab-ddns.env}
creds=${CREDENTIALS_DIRECTORY:-/etc/lab-ddns}
ra_conf=${LAB_DDNS_RA_CONF:-/etc/lab-ddns/rolesanywhere.env}
helper=${AWS_SIGNING_HELPER:-/usr/local/bin/aws_signing_helper}
state=${STATE_DIRECTORY:-/var/lib/lab-ddns}
endpoint=${ROUTE53_ENDPOINT:-https://route53.amazonaws.com}
# shellcheck source=SCRIPTDIR/lab-ddns.env
. "$conf"
: "${ZONE:?}" "${NAMES:?}" "${TTL:=60}" "${REFRESH_MINUTES:=360}"
upnpc=${UPNPC:-upnpc}
# Ask the eero on the port facing home (the gateway's HOME_IFACE).
gateway_env=${LAB_GATEWAY_NODE_ENV:-/etc/lab-gateway/node.env}
: "${UPNP_IFACE:=$(sed -n 's/^HOME_IFACE=//p' "$gateway_env" 2>/dev/null || true)}"

log() { echo "$*" >&2; }
die() { log "$*"; exit 1; }

mkdir -p "$state"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

json_field() { sed -n "s/.*\"$1\" *: *\"\([^\"]*\)\".*/\1/p" "$tmp/session.json"; }

# Sets key_id, secret and token: 15-minute credentials from the TPM key
# (IAM Roles Anywhere) if the node has a certificate, else the access key.
load_creds() {
  if [ -s "$creds/node.pem" ]; then
    # shellcheck source=/dev/null
    . "$ra_conf"
    "$helper" credential-process --certificate "$creds/node.pem" --private-key "$creds/node.tss.pem" \
      --trust-anchor-arn "$TRUST_ANCHOR_ARN" --profile-arn "$PROFILE_ARN" --role-arn "$ROLE_ARN" \
      --session-duration 900 > "$tmp/session.json" || die "Roles Anywhere sign-in failed"
    key_id=$(json_field AccessKeyId)
    secret=$(json_field SecretAccessKey)
    token=$(json_field SessionToken)
  else
    key_id=$(sed -n 's/^AWS_ACCESS_KEY_ID=//p' "$creds/route53" 2>/dev/null || true)
    secret=$(sed -n 's/^AWS_SECRET_ACCESS_KEY=//p' "$creds/route53" 2>/dev/null || true)
    token=
  fi
  [ -n "$key_id" ] && [ -n "$secret" ] || die "No AWS credentials: set up a key or the TPM (README)"
}

# Route53 call, signed by curl. Secrets go in on stdin, not the command line.
r53() {
  { printf 'user = "%s:%s"\n' "$key_id" "$secret"
    [ -z "$token" ] || printf 'header = "x-amz-security-token: %s"\n' "$token"
  } |
    curl -sS --fail-with-body --max-time 30 -K - \
      --aws-sigv4 "aws:amz:us-east-1:route53" -X "$1" ${3:+-H "Content-Type: text/xml" --data-binary "@$3"} \
      "$endpoint$2"
}

# First <tag> value in an XML document on stdin.
xml_first() { tr '<' '\n' | sed -n "s|^$1>||p" | head -n 1; }

# A public IPv4 address: dotted quad, not private, loopback, link-local or CGNAT.
public_ipv4() {
  echo "$1" | awk -F. 'NF == 4 && $0 ~ /^[0-9.]+$/ {
    for (i = 1; i <= 4; i++) if ($i == "" || $i > 255) exit 1
    if ($1 == 0 || $1 == 10 || $1 == 127 || $1 >= 224) exit 1
    if ($1 == 169 && $2 == 254) exit 1
    if ($1 == 172 && $2 >= 16 && $2 <= 31) exit 1
    if ($1 == 192 && $2 == 168) exit 1
    if ($1 == 100 && $2 >= 64 && $2 <= 127) exit 1
    exit 0 } { exit 1 }'
}

# The home IP: the eero's WAN address, read over UPnP. This assumes it's the
# public one (no carrier NAT); public_ipv4 refuses it if that ever changes.
home_ip() {
  out=$(timeout 30 "$upnpc" ${UPNP_IFACE:+-m "$UPNP_IFACE"} -s 2>&1) || { log "upnpc failed: $(echo "$out" | tail -n 1)"; return 0; }
  ip=$(echo "$out" | sed -n 's/^ExternalIPAddress = //p' | head -n 1)
  if public_ipv4 "$ip"; then echo "$ip"; else log "The eero reports '$ip', which isn't a public address"; fi
}

zone_id() {
  if [ -s "$state/zone-id" ]; then cat "$state/zone-id"; return; fi
  r53 GET "/2013-04-01/hostedzonesbyname?dnsname=$ZONE&maxitems=1" > "$tmp/zones.xml" ||
    die "Zone lookup failed: $(cat "$tmp/zones.xml")"
  id=$(xml_first Id < "$tmp/zones.xml")
  [ "$(xml_first Name < "$tmp/zones.xml")" = "$ZONE." ] &&
    [ "$(xml_first PrivateZone < "$tmp/zones.xml")" = false ] && [ -n "$id" ] ||
    die "No public zone $ZONE in Route53"
  echo "${id#/hostedzone/}" | tee "$state/zone-id"
}

upsert() {
  load_creds
  {
    echo '<?xml version="1.0" encoding="UTF-8"?>'
    echo '<ChangeResourceRecordSetsRequest xmlns="https://route53.amazonaws.com/doc/2013-04-01/">'
    echo "<ChangeBatch><Comment>lab-ddns on $(hostname)</Comment><Changes>"
    for name in $NAMES; do
      echo "<Change><Action>UPSERT</Action><ResourceRecordSet><Name>$name</Name><Type>A</Type>"
      echo "<TTL>$TTL</TTL><ResourceRecords><ResourceRecord><Value>$1</Value></ResourceRecord></ResourceRecords>"
      echo "</ResourceRecordSet></Change>"
    done
    echo '</Changes></ChangeBatch></ChangeResourceRecordSetsRequest>'
  } > "$tmp/change.xml"
  zone=$(zone_id)
  r53 POST "/2013-04-01/hostedzone/$zone/rrset" "$tmp/change.xml" > "$tmp/change-result.xml" ||
    die "Route53 refused the change: $(cat "$tmp/change-result.xml")"
}

ip=$(home_ip)
[ -n "$ip" ] || die "Couldn't get a public IP from the eero"
last=$(cat "$state/last-ip" 2>/dev/null || true)

# Unchanged and written recently: nothing to do. Otherwise write it again,
# which also puts back a record someone changed by hand.
if [ "$ip" = "$last" ] && [ -n "$(find "$state/last-ip" -mmin -"$REFRESH_MINUTES")" ]; then
  exit 0
fi

upsert "$ip"
echo "$ip" > "$state/last-ip"
if [ "$ip" = "$last" ]; then
  log "Refreshed $NAMES at $ip"
else
  log "Home IP is now $ip (was ${last:-unknown}); updated $NAMES"
  if [ -n "${NOTIFY_URL:-}" ] && [ -n "$last" ]; then
    curl -fsS --max-time 10 -d "Home IP changed from $last to $ip. Lab DNS is updated; update the home-public-ip item and re-run Parakarry." \
      "$NOTIFY_URL" > /dev/null || log "Notify failed"
  fi
fi
