#!/bin/sh
# Idempotent setup of boo. CI runs it as root over SSH before each deploy.
set -eu

# Lab checks go through the home subnet router. Public DNS only, so
# mail.rwhq.net is checked the way the internet sees it.
tailscale set --accept-routes --accept-dns=false

if ! command -v docker >/dev/null 2>&1; then
  DEBIAN_FRONTEND=noninteractive apt-get update -q
  DEBIAN_FRONTEND=noninteractive apt-get install -y -q docker.io docker-compose
fi
systemctl enable --quiet --now docker

install -d -m 0755 /opt/boo
install -d -m 0700 /etc/boo /etc/boo/autokuma /var/lib/uptime-kuma /var/lib/autokuma /var/lib/caddy
