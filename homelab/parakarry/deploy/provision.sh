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

# Lakitu sits on the tailnet, which the home router doesn't know about.
# Pyrogeddon (10.11.1.11) is the tailnet's subnet router, so send it there.
cat > /etc/systemd/system/tailnet-route.service <<'UNIT'
[Unit]
Description=Reach the tailnet through Pyrogeddon
After=network-online.target
Wants=network-online.target
Before=stalwart.service

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStart=/usr/sbin/ip route replace 100.64.0.0/10 via 10.11.1.11
ExecStop=/usr/sbin/ip route del 100.64.0.0/10 via 10.11.1.11

[Install]
WantedBy=multi-user.target
UNIT
systemctl daemon-reload
systemctl enable --quiet tailnet-route.service
systemctl restart tailnet-route.service
