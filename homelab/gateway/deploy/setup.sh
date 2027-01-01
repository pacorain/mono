#!/bin/sh
# Once per gateway node, as root, after install.sh: lets CI deploy forwards and nothing else.
#   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway/deploy/setup.sh | sh -s -- 'ssh-ed25519 AAAA… lab-gateway-deploy'
set -eu

key=${1:-}
# CI reaches the lab through the tailnet subnet router, which shows up as its own lab address.
from=${LABGW_DEPLOY_FROM:-10.11.1.11}
src=${LAB_GATEWAY_SRC:-https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway}
user=labgw-deploy
home=/var/lib/$user

case "$key" in
  ssh-ed25519\ *) ;;
  *) echo "Pass the public half of the lab-gateway-deploy SSH key (ssh-ed25519 …)" >&2; exit 1 ;;
esac
[ -f /etc/lab-gateway/gateway.env ] || { echo "Run install.sh on this node first" >&2; exit 1; }
command -v sudo >/dev/null 2>&1 || { echo "sudo isn't installed: apt install sudo, then run this again" >&2; exit 1; }

# A user with no password whose home, and so its SSH key, only root can change.
id "$user" >/dev/null 2>&1 || useradd --system --no-create-home --home-dir "$home" --shell /bin/sh "$user"
usermod -p '*' "$user"
install -d -m 0755 -o root -g root "$home" "$home/.ssh"

curl -fsSL "$src/deploy/lab-gateway-deploy.sh" -o /usr/local/sbin/lab-gateway-deploy.new
chmod 0755 /usr/local/sbin/lab-gateway-deploy.new
mv /usr/local/sbin/lab-gateway-deploy.new /usr/local/sbin/lab-gateway-deploy

# One command, no arguments.
rule=/etc/sudoers.d/lab-gateway-deploy
printf '%s ALL=(root) NOPASSWD: /usr/local/sbin/lab-gateway-deploy ""\n' "$user" > "$rule.new"
chmod 0440 "$rule.new"
visudo -cqf "$rule.new" || { rm -f "$rule.new"; echo "sudoers rule didn't check out" >&2; exit 1; }
mv "$rule.new" "$rule"

# Whatever command CI asks for, the key only runs the deploy script.
printf 'restrict,from="%s",command="sudo -n /usr/local/sbin/lab-gateway-deploy" %s\n' "$from" "$key" \
  > "$home/.ssh/authorized_keys"
chmod 0644 "$home/.ssh/authorized_keys"

echo "CI can deploy forwards to $(hostname) as $user, from $from."
echo "Test: sudo -u $user sudo -n /usr/local/sbin/lab-gateway-deploy < /etc/lab-gateway/forwards"
