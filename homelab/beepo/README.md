# Beepo

Beepo is my always-on agent: a small Go service (SQLite inbox, timers,
outbox) that starts Pi over RPC for each run and calls the Anthropic API.
The code lives in the `pacorain/beepo` repo. This folder only holds its
container.

## Layout

```
terraform/   The Debian 13 LXC (10.11.0.75 on sherbert-land) and its root password
```

CI is `.github/workflows/beepo.yaml`: `terraform plan` on PRs, apply on
`main`. There's no deploy job yet; the beepo repo will build the binary and
deploy it over SSH once there's something to run.

The container only needs outbound HTTPS (Anthropic, npm). Nothing listens
publicly, so there's no DNS record or NPM host. At home, luigi answers
`beepo.lab.rwhq.net` with `10.11.0.75`.

## Secrets

Nothing secret is in this repo. In the vault Terraform already writes to
(`adcbsm44sq5jkjf5hh7jmhdtg4`):

| Item | Made by | Used for |
| --- | --- | --- |
| `beepo-root-password` | Terraform | root on the container |
| `beepo-anthropic-api-key` | You, later | The API key for Pi, once the deploy exists |

## Before merging

1. Check `10.11.0.75` is free (`ping` it from the lab).
2. sherbert-land needs the Debian 13 template goomba uses (`local` storage
   is per node). On sherbert-land:

   ```sh
   pveam update
   pveam download local debian-13-standard_13.1-2_amd64.tar.zst
   ```

   If the listed name differs, download that one and update
   `local.debian_template` in `terraform/main.tf`.

## Before the first deploy (later)

- Let `tag:ci` reach `10.11.0.75:22` in `homelab/tailnet/policy.hujson`
  (rule and test), like goomba and parakarry.
- Pin the host key as for goomba (README step 5), or trust on first use
  as parakarry does.
