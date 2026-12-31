# Stalwart configuration

Stalwart 1.x keeps almost all of its settings in its own data store, not in
a config file. Two files here describe the server:

- `config.json` is the only file Stalwart reads at startup. It says where
  the data store is (RocksDB in `/var/lib/stalwart/`). CI copies it to
  `/etc/stalwart/config.json`.
- `plan.ndjson.tpl` is everything else, as a `stalwart-cli apply` plan: one
  JSON operation per line, applied in order. CI fills in the `{{ op://… }}`
  secrets with `op inject` and applies it on every deploy.

Plans can't have comments, so the notes live here.

## What the plan sets up

1. **DnsServer** for the rwhq.net zone in Route53, with the access key of
   the `parakarry-stalwart-dns` IAM user (`terraform/bootstrap`). That user
   may only write TXT records at `_acme-challenge.*` and `*._domainkey.*`.
   A second DnsServer, with the same key, is for the kc0vfe.net zone, where
   that user may only write DKIM records. It has no zone ID: Stalwart looks
   the zone up by name.
2. **AcmeProvider** for Let's Encrypt, using DNS-01 through that server.
3. **Domain** `rwhq.net`, the primary domain, with `austin@rwhq.net` as its
   catch-all: mail to any address on the domain that doesn't exist goes to
   Austin's mailbox. Upserted by name, so re-running it changes nothing.
   Stalwart gets one certificate for `rwhq.net`, `*.rwhq.net` and
   `parakarry.lab.rwhq.net`, and publishes and rotates its own DKIM keys.
   It publishes only DKIM records; Terraform owns MX, SPF and DMARC.
   **Domain** `kc0vfe.net`, Austin's callsign domain, works the same way:
   same catch-all, DKIM through the second DnsServer, records in lakitu's
   Terraform. It has no certificate of its own, since nobody connects to a
   kc0vfe.net host name. Mail to names other than cq, austin and postmaster
   goes to Junk, by Austin's Sieve script (`../sieve/`).
4. **SystemSettings**: the server calls itself `mail.rwhq.net` and
   uses rwhq.net by default.
5. **Account** `austin@rwhq.net`, Austin's mailbox, with the Admin role,
   so the same login reads mail and runs the server. Its password comes from
   the `parakarry-austin-password` 1Password item (Terraform makes it).
   Every deploy sets the password to that item's value again, so 1Password
   is the source of truth. There is no separate admin account: the deploy
   uses its own throwaway recovery login, and recovery mode is also the way
   back in if this login is ever lost. (The first deploys made
   `admin@rwhq.net`; Austin renamed it to `austin` in the web admin on
   Dec 13, which is the account this entry now matches by name.)
6. **AllowedIp** `10.11.0.0/22` (home lab LAN), `192.168.4.0/22` (home
   network) and `100.64.0.0/10` (tailnet). Stalwart's auto-ban blocks an
   address for good once it counts too many failed sign-ins or "scanning"
   requests from it; these ranges are never banned. Adding one lifts an
   existing ban once Stalwart restarts (every deploy does). Bans hit
   cheep-cheep and rainbow-road on Dec 7 and Austin's iPad on Dec 13.
   The home public IP is allowed too, read at deploy from the 1Password
   item `home-public-ip`: since mail.rwhq.net moved to lakitu, household
   devices arrive from it. If that IP changes, update the item and re-run
   Parakarry; the old entry stays until deleted in the web admin. lab-ddns
   logs each change and can send an ntfy message (`homelab/ddns`).
   It's a bare address, not `/32`: Stalwart saves `/32` as the bare
   address, so the next deploy can't match it and fails on a duplicate.
7. **Http**: Stalwart takes the client address from the connection itself.
   From outside, `mail.rwhq.net` reaches it through lakitu, whose PROXY header
   carries the real address; at home, luigi sends the name straight to
   parakarry. The admin pages (`/admin`) answer 404 unless that address is in
   one of the ranges above. Mail, webmail, `/account` and sign-in stay open to
   everyone. Requests from loopback and recovery mode skip the rule, so
   recovery mode is the way back in. (Until Dec 14 the name went through
   Nginx Proxy Manager and the address came from `X-Forwarded-For`.)
8. **Listeners** for mail coming through lakitu (`homelab/lakitu`). Lakitu
   reaches parakarry through Pyrogeddon, the tailnet's subnet router, so
   those connections come from `10.11.1.11`. On the listeners below, a
   connection from that address must start with a PROXY header, which
   carries the real client's address.
   - `smtp` (25), the default listener: lakitu forwards the public port 25
     here. Stalwart's spam, SPF and DMARC checks key on port 25, so mail from
     the internet has to arrive on 25 itself.
   - `relay-submissions` (10465), `relay-submission` (10587, STARTTLS) and
     `relay-imaps` (10993): mail apps from the internet. Tailnet devices use
     the plain 465 and 993, since they also come through Pyrogeddon without
     a PROXY header.
   - `relay-https` (10443): web admin, JMAP and `/account` from the internet.
9. **Outbound**: every message for a domain that isn't local goes to
   Postfix on lakitu (port 2525), which sends it as `out.rwhq.net`. Its
   tailnet address comes from the `lakitu-tailnet-ip` item, which lakitu's
   deploy writes. If lakitu is rebuilt, run the Parakarry workflow again.
10. **Backups**: a **SymmetricKey** "Mail backups" from the
    `parakarry-backup-key` item, and **DataRetention** set to back up the
    data store every day at 08:00 UTC to the S3 bucket in
    `parakarry-backup-s3`, encrypted with that key. Stalwart never changes
    a key it already has, so the deploy checks that the two still match.
    See `../BACKUPS.md`.

Stalwart's other default listeners stay as they were, on every interface:
submissions 465, IMAPS 993, POP3S 995, ManageSieve 4190, HTTPS 443 and plain
HTTP 8080 (web admin and JMAP).

## Adding another domain

`rwhq.net` and `kc0vfe.net` are named in the repo. Other domains live in
1Password, so their names stay out of mono:

- Item `parakarry-domains` (a Secure Note) in the vault Terraform writes to
  (`adcbsm44sq5jkjf5hh7jmhdtg4`).
- In the note, one domain per line, e.g. `example.org`. Commas work too.

On every deploy the Apply plan step reads the note, masks each name in the
logs, and adds one `Domain` upsert per name to the plan, each with
`austin@rwhq.net` as its catch-all like `rwhq.net`. If the item is
missing or empty, it adds nothing. An entry that isn't a domain name fails
the deploy before anything is applied.

`rwhq.net` stays the default domain. Taking a name out of the note doesn't
delete that domain from Stalwart (the plan only upserts); remove it in the
web admin.

## Changing it

Edit the plan and merge; the Parakarry workflow applies it. Operations
should stay idempotent (`upsert` with `matchOn`, or `update` for
singletons), because the whole plan runs on every deploy. `create` would add
a duplicate each time.

To see what's in the server now, as a plan:

```sh
stalwart-cli --url http://parakarry.lab.rwhq.net:8080 --user austin@rwhq.net \
  snapshot Domain Account
```

Object names and fields are in Stalwart's reference
(stalw.art/docs/ref/object/…) and the plan format at
stalw.art/docs/management/cli/plan-format.
