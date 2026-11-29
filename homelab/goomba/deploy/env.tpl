# Rendered by CI with `op inject` and written to /etc/calendar-bridge/env
# (root:calendar-bridge, 0640). CI appends PUBLIC_URL from the
# GOOMBA_PUBLIC_URL repo variable. Never commit the rendered file.
#
# Vault adcbsm44sq5jkjf5hh7jmhdtg4 is the one Terraform writes
# luigi-root-password to. The calendar-bridge-icloud and
# calendar-bridge-github-oauth items are made by hand (see ../README.md).

ICLOUD_APPLE_ID='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/calendar-bridge-icloud/username }}'
ICLOUD_APP_PASSWORD='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/calendar-bridge-icloud/password }}'
GITHUB_CLIENT_ID='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/calendar-bridge-github-oauth/username }}'
GITHUB_CLIENT_SECRET='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/calendar-bridge-github-oauth/credential }}'
JWT_SIGNING_KEY='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/calendar-bridge-jwt-signing-key/password }}'

# Not secret. NPM proxies to 10.11.0.68:8000, so listen on all addresses.
HOST=0.0.0.0
PORT=8000
ALLOWED_GITHUB_LOGINS=pacorain
CALENDAR_TIMEZONE=America/Indiana/Indianapolis
FASTMCP_HOME=/var/lib/calendar-bridge
