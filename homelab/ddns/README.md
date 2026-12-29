# lab-ddns

Keeps the lab's public DNS on the home's public IP. When the eero gets a new
address (as it did after a restart on Dec 29), `*.lab.rwhq.net` (and so
`goomba.lab.rwhq.net`) follows it within about 5 minutes, with no 1Password item to
update and no workflow to re-run.

```
lab-ddns.sh       The updater: checks the IP, UPSERTs the records in Route53
lab-ddns.env      Zone, record names, TTL, how often to rewrite unchanged records
lab-ddns.service  systemd unit (runs as a throwaway user) and its timer, every 5 minutes
route53.tpl       op inject template for the access key
install.sh        Installs it on a node, by hand, as root
tests/            run.sh runs the updater against a fake Route53
```

## How it works

Every 5 minutes it asks the eero for its WAN address over UPnP (`upnpc -s`,
on the node's home port), with no outside service involved. If the
address changed, or it's been 6 hours since it last wrote the records, it
UPSERTs the A records in `NAMES` in one change, with a TTL of 60 seconds. Otherwise it
does nothing.

It signs Route53 calls with `curl --aws-sigv4`, so the node needs nothing but
curl. The key is passed to curl on stdin, so it never shows in `ps`.

### Least privilege

- **IAM:** the `lab-ddns` user (`terraform/bootstrap/lab_ddns.tf`) may find
  the zone by name and UPSERT the A record `*.lab.rwhq.net` in `rwhq.net`. It can't delete records, touch other names
  or types, or reach any other zone. To add a name, add it to `NAMES` here and
  to the policy.
- **On the node:** systemd runs it as a dynamic user with no capabilities and
  a read-only system. The key file stays root-only; systemd hands the service
  a copy (`LoadCredential`).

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

## If something goes wrong

- `journalctl -u lab-ddns` shows each run. `systemctl list-timers lab-ddns`
  shows the next one.
- `upnpc failed` / `Couldn't get a public IP from the eero`: the node can't
  find the eero over UPnP. Check UPnP is on in the eero app, and try
  `upnpc -m <home port> -s` by hand. Nothing changes in DNS until it answers.
- `Route53 refused the change` with `AccessDenied`: a name in `NAMES` isn't
  in the IAM policy, or the key in `/etc/lab-ddns/route53` is wrong.
- To force a write now: `rm /var/lib/lab-ddns/last-ip && systemctl start lab-ddns`.

## Tests

```sh
sh homelab/ddns/tests/run.sh
```

It runs the updater against a fake Route53 and a stand-in for `upnpc`: the first
write, no write when nothing changed, a new IP, no router answering, and
private, carrier-NAT or garbled addresses. CI runs it and shellcheck on changes here
(`.github/workflows/ddns.yaml`).
