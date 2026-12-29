#!/bin/sh
# Installs lab-ddns on a gateway node, as root, once its credentials are in
# /etc/lab-ddns (README: an access key, or the TPM certificate):
#   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/ddns/install.sh | sh
set -eu

src=${LAB_DDNS_SRC:-https://raw.githubusercontent.com/pacorain/mono/main/homelab/ddns}
fetch() { curl -fsSL "$src/$1" -o "$2"; }
# AWS's Roles Anywhere credential helper, pinned (sha256 from AWS's docs).
helper_url=https://rolesanywhere.amazonaws.com/releases/1.8.7/X86_64/Linux/Amzn2023/aws_signing_helper
helper_sha256=f11193c03ec71aec6f0f7523b734ba8d439f7c85dc09fa77011ea5e67ae33061
helper=/usr/local/bin/aws_signing_helper

command -v upnpc >/dev/null || { echo "No upnpc: apt install miniupnpc" >&2; exit 1; }

dir=/etc/lab-ddns
dropins=/etc/systemd/system/lab-ddns.service.d
if [ -s "$dir/node.pem" ] && [ -s "$dir/node.tss.pem" ] && [ -s "$dir/rolesanywhere.env" ]; then
  mode=tpm
elif [ -s "$dir/route53" ]; then
  mode=key
else
  echo "No credentials in $dir: write route53, or node.pem, node.tss.pem and rolesanywhere.env (README)" >&2
  exit 1
fi

mkdir -p "$dropins"
if [ "$mode" = tpm ]; then
  [ -c /dev/tpmrm0 ] || { echo "No /dev/tpmrm0 on $(hostname)" >&2; exit 1; }
  getent group tss >/dev/null || { echo "No tss group: apt install tpm-udev" >&2; exit 1; }
  chmod 0600 "$dir/node.tss.pem"
  if ! echo "$helper_sha256  $helper" | sha256sum -c --status 2>/dev/null; then
    curl -fsSL "$helper_url" -o "$helper.new"
    echo "$helper_sha256  $helper.new" | sha256sum -c --status ||
      { rm -f "$helper.new"; echo "aws_signing_helper checksum mismatch" >&2; exit 1; }
    chmod 0755 "$helper.new"
    mv "$helper.new" "$helper"
  fi
  fetch lab-ddns-tpm.conf "$dropins/tpm.conf"
  rm -f "$dropins/key.conf"
else
  chmod 0600 "$dir/route53"
  fetch lab-ddns-key.conf "$dropins/key.conf"
  rm -f "$dropins/tpm.conf"
fi

fetch lab-ddns.env "$dir/lab-ddns.env"
fetch lab-ddns.sh /usr/local/sbin/lab-ddns
chmod 0755 /usr/local/sbin/lab-ddns
fetch lab-ddns.service /etc/systemd/system/lab-ddns.service
fetch lab-ddns.timer /etc/systemd/system/lab-ddns.timer
systemctl daemon-reload
systemctl enable --now lab-ddns.timer
if systemctl start lab-ddns.service; then
  echo "lab-ddns running on $(hostname) ($mode mode). Its log: journalctl -u lab-ddns"
else
  echo "The first run failed; see journalctl -u lab-ddns. The timer tries again every 5 minutes." >&2
fi
