#!/bin/sh
# Runs lab-ddns.sh against mock_route53.py: sh homelab/ddns/tests/run.sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
mock=$(mktemp -d)
trap 'kill "$pid" 2>/dev/null || true; rm -rf "$work" "$mock"' EXIT
export NO_PROXY=127.0.0.1 no_proxy=127.0.0.1

MOCK_DIR=$mock python3 -I "$here/mock_route53.py" > "$mock/port" &
pid=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do [ -s "$mock/port" ] && break; sleep 0.2; done
url=http://127.0.0.1:$(cat "$mock/port")

cat > "$work/env" <<CONF
ZONE=rwhq.net
NAMES="goomba.lab.rwhq.net *.lab.rwhq.net"
TTL=60
REFRESH_MINUTES=360
CONF
printf 'AWS_ACCESS_KEY_ID=AKIDTEST\nAWS_SECRET_ACCESS_KEY=secret\n' > "$work/route53"
# A file named like the wildcard: the script mustn't glob it.
touch "$work/x.lab.rwhq.net"
# Stand-in for upnpc: answers like the eero with the address in $work/ip,
# or like upnpc with no router when that file is empty.
echo "HOME_IFACE=wlp2s0" > "$work/gateway.env"
cat > "$work/upnpc" <<STUB
#!/bin/sh
echo "\$*" > "$work/upnpc-args"
ip=\$(cat "$work/ip")
if [ -z "\$ip" ]; then echo "No IGD UPnP Device found on the network !"; exit 1; fi
printf 'Found valid IGD : http://192.168.4.1:5000/ctl\nLocal LAN ip address : 192.168.5.102\n'
printf 'Connection Type : IP_Routed\nStatus : Connected, uptime=600s\nExternalIPAddress = %s\n' "\$ip"
STUB
chmod +x "$work/upnpc"

run() {
  (cd "$work" && LAB_DDNS_CONF=$work/env CREDENTIALS_DIRECTORY=$work STATE_DIRECTORY=$work/state \
    ROUTE53_ENDPOINT=$url UPNPC=$work/upnpc LAB_GATEWAY_NODE_ENV=$work/gateway.env \
    sh "$here/../lab-ddns.sh")
}
eero() { echo "$1" > "$work/ip"; }
posts() { grep -c '^POST' "$mock/requests" || true; }
fail() { echo "FAIL: $*" >&2; exit 1; }

eero 203.0.113.7
run || fail "first run"
[ "$(cat "$work/upnpc-args")" = "-m wlp2s0 -s" ] || fail "upnpc should ask on the home port"
[ "$(posts)" = 1 ] || fail "first run should write once"
grep -q '<Name>goomba.lab.rwhq.net</Name>.*<Value>203.0.113.7</Value>' "$mock/requests" || fail "named record"
grep -q '<Name>\*.lab.rwhq.net</Name>.*<Value>203.0.113.7</Value>' "$mock/requests" || fail "wildcard record"
grep -q '<Action>UPSERT</Action>' "$mock/requests" || fail "action"
grep -q 'token=- ' "$mock/requests" || fail "no token with an access key"
[ "$(cat "$work/state/zone-id")" = ZTEST ] || fail "zone id cached"

run || fail "same IP"
[ "$(posts)" = 1 ] || fail "same IP shouldn't write"

eero 198.51.100.9
run || fail "new IP"
[ "$(posts)" = 2 ] || fail "new IP should write"
tail -n 1 "$mock/requests" | grep -q '198.51.100.9' || fail "new IP value"
[ "$(grep -c '^GET /2013-04-01/hostedzonesbyname' "$mock/requests")" = 1 ] || fail "zone looked up once"

eero ""
if run 2>/dev/null; then fail "no router should fail"; fi
[ "$(posts)" = 2 ] || fail "no router shouldn't write"

for addr in 100.64.0.1 192.168.4.1 10.0.0.1 not-an-ip; do
  eero "$addr"
  if run 2>/dev/null; then fail "$addr should fail"; fi
  [ "$(posts)" = 2 ] || fail "$addr shouldn't write"
done

# TPM mode: a node certificate switches to Roles Anywhere credentials.
tpm=$work/tpm
mkdir -p "$tpm"
cp "$work/route53" "$tpm/route53"
echo cert > "$tpm/node.pem"
echo key > "$tpm/node.tss.pem"
printf 'TRUST_ANCHOR_ARN=arn:ta\nPROFILE_ARN=arn:profile\nROLE_ARN=arn:role\n' > "$work/ra.env"
cat > "$work/helper" <<HELPER
#!/bin/sh
echo "\$*" > "$work/helper-args"
echo '{"Version":1,"AccessKeyId":"ASIATEMP","SecretAccessKey":"tempsecret","SessionToken":"TEMPTOKEN","Expiration":"2026-12-29T13:30:00Z"}'
HELPER
chmod +x "$work/helper"
run_tpm() {
  (cd "$work" && LAB_DDNS_CONF=$work/env CREDENTIALS_DIRECTORY=$tpm STATE_DIRECTORY=$work/state \
    LAB_DDNS_RA_CONF=$work/ra.env AWS_SIGNING_HELPER=$work/helper ROUTE53_ENDPOINT=$url \
    UPNPC=$work/upnpc LAB_GATEWAY_NODE_ENV=$work/gateway.env \
    sh "$here/../lab-ddns.sh")
}
eero 203.0.113.50
run_tpm || fail "TPM mode run"
[ "$(posts)" = 3 ] || fail "TPM mode should write"
tail -n 1 "$mock/requests" | grep -q 'token=TEMPTOKEN.*203.0.113.50' || fail "TPM mode token"
grep -q -- '--certificate '"$tpm"'/node.pem --private-key '"$tpm"'/node.tss.pem --trust-anchor-arn arn:ta --profile-arn arn:profile --role-arn arn:role' "$work/helper-args" ||
  fail "helper arguments"

printf '#!/bin/sh\nexit 1\n' > "$work/helper"
eero 203.0.113.51
if run_tpm 2>/dev/null; then fail "a failed TPM sign-in should fail"; fi
[ "$(posts)" = 3 ] || fail "a failed TPM sign-in shouldn't write"

rm "$work/route53"
if run 2>/dev/null; then fail "no credentials should fail"; fi
[ "$(posts)" = 3 ] || fail "no credentials shouldn't write"

echo "lab-ddns tests passed"
