#!/bin/sh
# One-time (and idempotent) setup of the parakarry container. CI runs this as
# root over SSH before every deploy; it changes nothing once it's all there.
# Same layout as Stalwart's own install script (get.stalw.art/install.sh).
set -eu

if ! id stalwart >/dev/null 2>&1; then
  useradd --system --user-group --no-create-home \
    --home-dir /nonexistent --shell /usr/sbin/nologin stalwart
fi

install -d -m 0750 -o stalwart -g stalwart /etc/stalwart /var/lib/stalwart /var/log/stalwart
