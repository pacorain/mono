# Parakarry

Parakarry runs [Stalwart](https://stalw.art), my mail server. For now it's
reachable only on the LAN and over the tailnet: no port forwards, no public
DNS, no Nginx Proxy Manager host, and it neither receives nor sends mail on
the internet. This is the first piece of moving mail off the DigitalOcean
server.

Later pieces: real certificates and pinned listeners, my own mailbox, Sieve
rules deployed from `sieve/`, a small service that reads mail over JMAP and
proposes Sieve rules as PRs, and finally MX records and outbound delivery.

## Layout

```
terraform/   The Debian 13 LXC (10.11.0.73), its root password, the Stalwart account password
deploy/      systemd unit, env file, provision script
stalwart/    config.json (where the data lives) and plan.ndjson.tpl (everything else), see stalwart/README.md
sieve/       Mail rules, one day deployed per mailbox; see sieve/README.md
```

CI is `.github/workflows/parakarry.yaml`: on PRs it checks the plan file and
runs `terraform plan`; on `main` it applies, then deploys Stalwart:

1. Trust parakarry's SSH host key on first sight (saved in 1Password), then
   provision the `stalwart` user and its directories.
2. Copy the pinned Stalwart binary (checked against a sha256 in the
   workflow), `config.json`, the env file and the systemd unit.
3. Restart Stalwart in recovery mode with an admin login made up for this
   run (only in `/run/stalwart-deploy.env`), and apply the plan with
   `stalwart-cli` through an SSH tunnel.
4. Remove that file, restart normally, and check ports 8080, 25 and 993.

So every deploy has a few seconds of downtime, and the plan runs in full
each time.

## Secrets

Nothing secret is in this repo. In the vault Terraform already writes to
(`adcbsm44sq5jkjf5hh7jmhdtg4`):

| Item | Made by | Used for |
| --- | --- | --- |
| `parakarry-root-password` | Terraform | root on the container |
| `parakarry-austin-password` | Terraform | Login for `austin@rwhq.net` (mailbox and admin), fills in on mail.rwhq.net |
| `parakarry-admin-password` | Terraform | Nothing now; the old `admin@rwhq.net` login. Safe to remove once `austin@rwhq.net` signs in |
| `parakarry-ssh-host-key` | First deploy | parakarry's SSH host key, trusted on first sight |
| `parakarry-domains` (optional) | You | Extra mail domains, one per line in the note; see `stalwart/README.md` |

## Steps to set it up

### 1. Before merging

- `10.11.0.73` is set in `terraform/main.tf` (.70 was taken).
- The tailnet policy lets `tag:ci` reach `10.11.0.73:22`, like goomba (added Dec 6).
- parakarry runs on `peach-beach`. That node needs the Debian 13 template
  goomba uses (`local` storage is per node), so on peach-beach run
  `pveam update && pveam download local debian-13-standard_13.1-2_amd64.tar.zst`.
- CI's apply role may only change `mail.rwhq.net` once `terraform/bootstrap`
  is applied with the `mail.<domain>` entry in `github_oidc.tf`. Bootstrap
  keeps its state locally, so apply it by hand from `terraform/bootstrap`
  before merging a change that touches `terraform/dns.tf`.
- peach-beach needs a `local-lvm` storage (the container's disk) and the
  `vmbr0` bridge, and CI's Proxmox token needs the same rights there as on
  rainbow-road.

### 2. Merge

CI creates the container, the account password and the public
`mail.rwhq.net` record (home IP, from the `home-public-ip` item), then deploys
Stalwart right away. The luigi workflow adds `parakarry.lab.rwhq.net` →
`10.11.0.73` and `mail.rwhq.net` → `10.11.0.66` (NPM) to home DNS.

### 3. Host key (automatic)

The deploy trusts parakarry's SSH host key the first time it sees it, right
after the container is created, and saves it as the
`parakarry-ssh-host-key` Secure Note in the same vault. Every later deploy
checks against that note. If the container is ever destroyed and rebuilt,
the deploy will fail with "Host key verification failed"; delete that
note and re-run the workflow (Actions → Parakarry → Run workflow).

### 4. Re-deploying

Changes under `homelab/parakarry/` deploy when they merge. To deploy again
without a change, use Actions → Parakarry → Run workflow.

### 5. Look around

Open `https://mail.rwhq.net/admin` once Nginx Proxy Manager has a proxy
host for it (`mail.rwhq.net` → `http://10.11.0.73:8080`, websockets on, with a
Let's Encrypt certificate). Opening the web admin by IP gave "Unknown client
id"; reaching it by the server's own name should avoid that. Sign in as
`austin@rwhq.net` with the `parakarry-austin-password` item. Stalwart's own
HTTPS on 443 and IMAPS on 993 (at `parakarry.lab.rwhq.net`) work too, but with
whatever certificate Stalwart makes up until certificates are set up, so
expect a warning.

## If something goes wrong

- `journalctl -u stalwart` on the container.
- If the deploy job died between "Start in recovery mode" and "Leave recovery
  mode", Stalwart may still be in recovery mode with the throwaway login:
  `rm -f /run/stalwart-deploy.env && systemctl restart stalwart` (a reboot
  does the same, since `/run` is cleared).
