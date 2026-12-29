#!/bin/sh
# Loads the secrets file and starts the bridge. Runs as the mail-bridge user
# under systemd (see mail-bridge.service).
set -eu
set -a
. /etc/mail-bridge/env
set +a
exec /opt/mail-bridge/.venv/bin/mail-bridge
