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

1. **Domain** `rwhq.net`, the primary domain. Upserted by name, so
   re-running it changes nothing. Certificates and DNS records stay manual (Stalwart's defaults),
   so nothing is published anywhere. DKIM management is Stalwart's default
   (automatic); it only matters once mail goes out.
2. **SystemSettings**: the server calls itself `parakarry.lab.rwhq.net` and
   uses the domain above by default.
3. **Account** `admin@rwhq.net` with the Admin role. Its password
   comes from the `parakarry-admin-password` 1Password item (Terraform makes
   it). Every deploy sets the password to that item's value again, so
   1Password is the source of truth.

No listeners are in the plan, so Stalwart creates its defaults on first
start, all on every interface: SMTP 25, submissions 465, IMAPS 993, POP3S
995, ManageSieve 4190, HTTPS 443 and plain HTTP 8080 (web admin and JMAP).
That's fine while parakarry is LAN and tailnet only: nothing forwards to it
and no public DNS points at it. Before it faces the internet, the plan
should pin listeners down (`NetworkListener`, ideally with `reconcile` so
removed ones go away) and get real certificates.

## Adding another domain

Stalwart serves any number of domains. Add one line per domain next to the
first, with its own `#id`:

```json
{"@type":"upsert","object":"Domain","matchOn":["name"],"value":{"dom2":{"name":"example.org"}}}
```

`rwhq.net` stays the default (`defaultDomainId`). Mailboxes on the new
domain are separate `Account` lines with `"domainId":"#dom2"`.

## Changing it

Edit the plan and merge; the Parakarry workflow applies it. Operations
should stay idempotent (`upsert` with `matchOn`, or `update` for
singletons), because the whole plan runs on every deploy. `create` would add
a duplicate each time.

To see what's in the server now, as a plan:

```sh
stalwart-cli --url http://parakarry.lab.rwhq.net:8080 --user admin@rwhq.net \
  snapshot Domain Account
```

Object names and fields are in Stalwart's reference
(stalw.art/docs/ref/object/…) and the plan format at
stalw.art/docs/management/cli/plan-format.
