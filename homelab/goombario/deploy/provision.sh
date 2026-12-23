#!/bin/sh
# One-time (and idempotent) setup of the goombario container. CI runs this as
# root over SSH before every deploy; it changes nothing once it's all there.
set -eu

export DEBIAN_FRONTEND=noninteractive
if ! command -v python3 >/dev/null 2>&1; then
  apt-get update -q
  apt-get install -y -q --no-install-recommends python3 ca-certificates
fi

if ! id mail-bridge >/dev/null 2>&1; then
  useradd --system --user-group --no-create-home \
    --home-dir /var/lib/mail-bridge --shell /usr/sbin/nologin mail-bridge
fi

install -d -m 0750 -o root -g mail-bridge /etc/mail-bridge
