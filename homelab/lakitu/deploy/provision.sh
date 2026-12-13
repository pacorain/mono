#!/bin/sh
# Idempotent setup of lakitu. CI runs it as root over SSH before each deploy.
set -eu

# Replies to parakarry (10.11.0.73) go back through the home subnet router.
tailscale set --accept-routes

if ! dpkg -s haproxy postfix >/dev/null 2>&1; then
  # "No configuration": deploy writes main.cf and master.cf itself.
  echo "postfix postfix/main_mailer_type select No configuration" | debconf-set-selections
  DEBIAN_FRONTEND=noninteractive apt-get update -q
  DEBIAN_FRONTEND=noninteractive apt-get install -y -q haproxy postfix
fi
