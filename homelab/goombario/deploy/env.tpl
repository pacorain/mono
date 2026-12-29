# Rendered by CI with `op inject` and written to /etc/mail-bridge/env
# (root:mail-bridge, 0640). Never commit the rendered file.
#
# Vault adcbsm44sq5jkjf5hh7jmhdtg4 is the one Terraform writes the other
# lab secrets to. mail-bridge-jmap and mail-bridge-github-oauth are made by
# hand (see ../README.md).

JMAP_USERNAME='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/mail-bridge-jmap/username }}'
JMAP_PASSWORD='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/mail-bridge-jmap/password }}'
GITHUB_CLIENT_ID='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/mail-bridge-github-oauth/username }}'
GITHUB_CLIENT_SECRET='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/mail-bridge-github-oauth/credential }}'
JWT_SIGNING_KEY='{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/mail-bridge-jwt-signing-key/password }}'

# Not secret. NPM proxies to 10.11.0.74:8000, so listen on all addresses.
HOST=0.0.0.0
PORT=8000
PUBLIC_URL=https://goombario.lab.rwhq.net
ALLOWED_GITHUB_LOGINS=pacorain
# Stalwart's certificate covers this name; the container asks luigi for it.
JMAP_URL=https://parakarry.lab.rwhq.net
MAIL_FROM_NAME='Austin Rainwater'
MAIL_FROM_ADDRESS=austin@rwhq.net
MAIL_TIMEZONE=America/Indiana/Indianapolis
FASTMCP_HOME=/var/lib/mail-bridge
