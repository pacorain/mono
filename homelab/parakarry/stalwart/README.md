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

1. **Domain** `rwhq.net`, the primary domain, with `austin@rwhq.net` as its
   catch-all: mail to any address on the domain that doesn't exist goes to
   Austin's mailbox. Upserted by name, so re-running it changes nothing. Certificates and DNS records stay manual (Stalwart's defaults),
   so nothing is published anywhere. DKIM management is Stalwart's default
   (automatic); it only matters once mail goes out.
2. **SystemSettings**: the server calls itself `mail.rwhq.net` and
   uses the domain above by default.
3. **Account** `austin@rwhq.net`, Austin's mailbox, with the Admin role,
   so the same login reads mail and runs the server. Its password comes from
   the `parakarry-austin-password` 1Password item (Terraform makes it).
   Every deploy sets the password to that item's value again, so 1Password
   is the source of truth. There is no separate admin account: the deploy
   uses its own throwaway recovery login, and recovery mode is also the way
   back in if this login is ever lost. (The first deploys made
   `admin@rwhq.net`; Austin renamed it to `austin` in the web admin on
   Dec 13, which is the account this entry now matches by name.)
4. **AllowedIp** `10.11.0.0/22`, the home lab LAN. Stalwart's auto-ban
   closes every connection from an address once it counts too many failed
   sign-ins or "scanning" requests from it, and bans don't expire. Nginx
   Proxy Manager (10.11.0.66) forwards every web visitor to `mail.rwhq.net`,
   and tailnet traffic usually arrives from the subnet router's LAN address
   (Tailscale's default source NAT), so one bad visitor or enough failed
   sign-ins would ban those for everyone. That happened on Dec 7: connections from cheep-cheep and rainbow-road were
   reset while 192.168 hosts worked. Allowed addresses are never banned, and
   adding one lifts an existing ban once Stalwart restarts (every deploy
   does). The trade-off: Stalwart doesn't ban anything that comes through NPM.
5. **AllowedIp** `100.64.0.0/10`, Tailscale addresses, for devices that reach
   parakarry from their own tailnet address. Austin's iPad was banned this way
   on Dec 13.

No listeners are in the plan, so Stalwart creates its defaults on first
start, all on every interface: SMTP 25, submissions 465, IMAPS 993, POP3S
995, ManageSieve 4190, HTTPS 443 and plain HTTP 8080 (web admin and JMAP).
That's fine while only the web admin faces out: `mail.rwhq.net` points at the
home IP, but the router forwards only 443, to Nginx Proxy Manager, so SMTP and
IMAP aren't reachable from outside. Before it faces the internet, the plan
should pin listeners down (`NetworkListener`, ideally with `reconcile` so
removed ones go away) and get real certificates.

## Adding another domain

Only `rwhq.net` is named in the repo. Other domains live in 1Password, so
their names stay out of mono:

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
