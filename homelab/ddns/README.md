# lab-ddns

Keeps the lab's public DNS on the home's public IP. When the eero gets a new
address (as it did after a restart on Dec 29), `*.lab.rwhq.net` (and so
`goomba.lab.rwhq.net`) follows it within about 5 minutes, with no 1Password item to
update and no workflow to re-run.

```
lab-ddns.sh       The updater: checks the IP, UPSERTs the records in Route53
lab-ddns.env      Zone, record names, TTL, how often to rewrite unchanged records
lab-ddns.service  systemd unit (runs as a throwaway user) and its timer, every 5 minutes
lab-ddns-*.conf   Drop-ins for the two ways to sign in: an access key, or the TPM
route53.tpl       op inject template for the access key
rolesanywhere/    The lab CA's certificate and the extensions for node certificates
install.sh        Installs it on a node, by hand, as root
tests/            run.sh runs the updater against a fake Route53
```

## How it works

Every 5 minutes it asks the eero for its WAN address over UPnP (`upnpc -s`,
on the node's home port), with no outside service involved. If the
address changed, or it's been 6 hours since it last wrote the records, it
UPSERTs the A records in `NAMES` in one change, with a TTL of 60 seconds. Otherwise it
does nothing.

It signs Route53 calls with `curl --aws-sigv4`. Secrets are passed to curl on
stdin, so they never show in `ps`. It signs in one of two ways:

- **An access key** for the `lab-ddns` IAM user (`/etc/lab-ddns/route53`).
  Simple, and the way to start.
- **The node's TPM**, through IAM Roles Anywhere: AWS's `aws_signing_helper`
  proves the node holds a key that never leaves its TPM, using a certificate
  from the lab CA, and gets 15-minute credentials. It only signs in when a
  record needs writing, so most runs make no AWS call at all. See
  "Sign in with the TPM" below.

### Least privilege

- **IAM:** the `lab-ddns` user (`terraform/bootstrap/lab_ddns.tf`) may find
  the zone by name and UPSERT the A record `*.lab.rwhq.net` in `rwhq.net`. It can't delete records, touch other names
  or types, or reach any other zone. To add a name, add it to `NAMES` here and
  to the policy.
- **TPM:** the `lab-ddns-tpm` role has the same policy, and only a
  certificate from the lab CA with CN `rainbow-road` or `peach-beach` can
  assume it.
- **On the node:** systemd runs it as a dynamic user with no capabilities and
  a read-only system. Key files stay root-only; systemd hands the service a
  copy (`LoadCredential`). In TPM mode it can also open `/dev/tpmrm0`, and no
  other device.

### The eero's address is the public one

lab-ddns assumes the eero's WAN address is the address the internet sees,
which holds as long as Frontier doesn't put the line behind its own NAT
(carrier-grade NAT, `100.64.0.0/10`). If that ever happens, the script refuses
the address and logs `The eero reports '…', which isn't a public address`
instead of writing it, and DNS stays as it was. With a static IP from
Frontier, lab-ddns just has nothing to do.

UPnP is on by default on eero (Advanced networking in the eero app). lab-ddns
only reads the status; it never adds port mappings.

### Where it runs, and why

On both gateway nodes, rainbow-road and Peach Beach, the same as
`homelab/gateway`.

- **They have their own way out.** rainbow-road reaches the internet through
  its home port, not through `10.11.0.1`, and Peach Beach will once its home
  port is its default route (`homelab/gateway/README.md`). So the updater
  keeps working while the lab gateway is failing over or stuck. A container
  would depend on the gateway it's meant to outlast.
- **Two copies cover one node being down.** Both see the same public IP (the
  eero has one), so they write the same value; a second write changes nothing.
- **No new container to keep.** The nodes already get files from mono the
  same way.

### Terraform

Terraform no longer manages the wildcard: `homelab/goomba/terraform/dns.tf`
forgets it with a `removed` block, without deleting it, so the goomba
workflow and lab-ddns can't overwrite each other. The explicit
`goomba.lab.rwhq.net` record is deleted, because a named record would win
over the wildcard and go stale. Give a lab name its own record only if it
should point somewhere else.

### The `home-public-ip` item

DNS doesn't read it any more, but Parakarry still does: Stalwart allows the
home IP so household devices aren't banned (`homelab/parakarry/stalwart/README.md`).
When the IP changes, the journal says so (`Home IP is now …`). Set
`NOTIFY_URL` in `lab-ddns.env` to an ntfy topic URL to get a message instead;
then update the item and re-run Parakarry.

## Set it up

1. **Apply `terraform/bootstrap` by hand.** It adds the `lab-ddns` IAM user.
   Check the plan adds only `aws_iam_user.lab_ddns` and
   `aws_iam_user_policy.lab_ddns`.
2. **Make its access key** and save it in 1Password:

   ```sh
   read -r id secret < <(aws iam create-access-key --user-name lab-ddns \
     --query 'AccessKey.[AccessKeyId,SecretAccessKey]' --output text)
   op item create --category "API Credential" --vault Homelab \
     --title lab-ddns-route53 "username=$id" "credential=$secret"
   ```

3. **Merge this.** The goomba workflow forgets the wildcard (its value
   doesn't change) and deletes the goomba record, so goomba resolves through
   the wildcard from then on.
4. **Put the key on each gateway node** from a machine with `op` and SSH to
   the nodes (rainbow-road `10.11.0.6`, Peach Beach `10.11.0.2`):

   ```sh
   for node in 10.11.0.6 10.11.0.2; do
     op inject -i homelab/ddns/route53.tpl | ssh root@$node \
       'install -d -m 700 /etc/lab-ddns && umask 077 && cat > /etc/lab-ddns/route53'
   done
   ```

5. **Install on each node**, as root:

   ```sh
   apt install miniupnpc
   upnpc -m wlp2s0 -s | grep ExternalIPAddress   # the home IP, from the eero
   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/ddns/install.sh | sh
   journalctl -u lab-ddns
   ```

   The first run writes the records, even if they're already right:
   `Home IP is now <ip> (was unknown); updated …`.
6. **Check from outside:** `dig +short goomba.lab.rwhq.net @1.1.1.1` shows the
   home IP, and `https://goomba.lab.rwhq.net/healthz` loads from a phone off
   Wi-Fi.

To change a setting, edit `lab-ddns.env` and run the installer again.

## Sign in with the TPM

Optional, and done after the steps above work. It replaces the access key with
a key each node's TPM keeps to itself, so there's no long-lived AWS secret on
disk. The CA key is the one secret, and it stays in 1Password.

Use OpenSSL 3 for the CA steps (`brew install openssl@3` on a Mac; the
`openssl` macOS ships is LibreSSL). Run them from the root of mono.

1. **Make the lab CA**, keep its key in 1Password, and commit its certificate
   (a PR; the certificate isn't secret):

   ```sh
   openssl genpkey -algorithm EC -pkeyopt ec_paramgen_curve:P-256 -out lab-ca.key
   openssl req -x509 -new -key lab-ca.key -sha256 -days 3650 -subj "/CN=rwhq lab CA" \
     -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign" \
     -out homelab/ddns/rolesanywhere/lab-ca.pem
   op document create lab-ca.key --title lab-ca-key --vault Homelab && rm lab-ca.key
   ```

2. **Apply `terraform/bootstrap` by hand** once that's merged. With the CA
   certificate in place it adds the trust anchor, the `lab-ddns-tpm` role and
   the profile. `terraform output -raw lab_ddns_rolesanywhere_env` prints the
   three ARNs the nodes need.
3. **Make each node's key in its TPM.** On the node, as root (`tpm-udev` adds
   the `tss` group that may open the TPM):

   ```sh
   apt install tpm2-openssl tpm-udev
   cd /etc/lab-ddns
   openssl genpkey -provider tpm2 -algorithm EC -pkeyopt group:P-256 -out node.tss.pem
   openssl req -provider tpm2 -provider default -propquery '?provider=tpm2' \
     -new -key node.tss.pem -subj "/CN=$(hostname)" -out node.csr
   ```

   `node.tss.pem` holds the key wrapped by this TPM: it's useless on any
   other machine, and nothing outside the TPM ever sees the key itself.
4. **Sign each node's certificate** on your machine, then send it and the ARNs
   back (rainbow-road shown; Peach Beach is `10.11.0.2`):

   ```sh
   node=rainbow-road ip=10.11.0.6
   ssh root@$ip cat /etc/lab-ddns/node.csr > $node.csr
   openssl req -in $node.csr -noout -subject      # check: CN = rainbow-road
   op document get lab-ca-key --vault Homelab --out-file lab-ca.key
   openssl x509 -req -in $node.csr -CA homelab/ddns/rolesanywhere/lab-ca.pem -CAkey lab-ca.key \
     -set_serial 0x$(openssl rand -hex 16) -days 825 -sha256 \
     -extfile homelab/ddns/rolesanywhere/node.ext -out $node.pem
   rm lab-ca.key
   ssh root@$ip 'cat > /etc/lab-ddns/node.pem' < $node.pem
   (cd terraform/bootstrap && terraform output -raw lab_ddns_rolesanywhere_env) |
     ssh root@$ip 'cat > /etc/lab-ddns/rolesanywhere.env'
   ```

5. **Run the installer again** on the node. It sees the certificate, installs
   `aws_signing_helper` (pinned, checksum checked) and switches to TPM mode.
   Then force a write to prove the sign-in works:

   ```sh
   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/ddns/install.sh | sh
   rm /var/lib/lab-ddns/last-ip && systemctl start lab-ddns && journalctl -u lab-ddns -n 5
   ```

6. **Retire the access key** once both nodes log a write in TPM mode: delete
   `/etc/lab-ddns/route53` on both, then
   `aws iam delete-access-key --user-name lab-ddns --access-key-id <id>` and
   archive the `lab-ddns-route53` item. A later PR can drop the `lab-ddns`
   user.

The node certificates last 825 days; renew with steps 3 to 5. If a node's TPM
is ever cleared (a BIOS reset can do it), its key is gone: make a new one the
same way.

## If something goes wrong

- `journalctl -u lab-ddns` shows each run. `systemctl list-timers lab-ddns`
  shows the next one.
- `upnpc failed` / `Couldn't get a public IP from the eero`: the node can't
  find the eero over UPnP. Check UPnP is on in the eero app, and try
  `upnpc -m <home port> -s` by hand. Nothing changes in DNS until it answers.
- `Route53 refused the change` with `AccessDenied`: a name in `NAMES` isn't
  in the IAM policy, or the key in `/etc/lab-ddns/route53` is wrong.
- `Roles Anywhere sign-in failed`: run the helper by hand to see AWS's
  reason, with the values from `/etc/lab-ddns/rolesanywhere.env`:
  `aws_signing_helper credential-process --certificate /etc/lab-ddns/node.pem --private-key /etc/lab-ddns/node.tss.pem --trust-anchor-arn … --profile-arn … --role-arn …`.
  An `AccessDenied` usually means the certificate's CN isn't one of the
  nodes in `lab_ddns_nodes`.
- To force a write now: `rm /var/lib/lab-ddns/last-ip && systemctl start lab-ddns`.

## Tests

```sh
sh homelab/ddns/tests/run.sh
```

It runs the updater against a fake Route53 and a stand-in for `upnpc`: the first
write, no write when nothing changed, a new IP, no router answering,
private, carrier-NAT or garbled addresses, TPM mode with a stand-in for
`aws_signing_helper`, and no credentials at all. CI runs it and shellcheck on changes here
(`.github/workflows/ddns.yaml`).
