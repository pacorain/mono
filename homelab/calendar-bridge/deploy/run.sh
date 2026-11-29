#!/bin/sh
# Loads the secrets file and starts the bridge. Runs as the calendar-bridge
# user under supervise-daemon (see calendar-bridge.initd).
set -eu
set -a
. /etc/calendar-bridge/env
set +a
exec /opt/calendar-bridge/.venv/bin/calendar-bridge
