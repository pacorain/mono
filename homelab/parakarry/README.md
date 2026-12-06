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
terraform/   The Debian 13 LXC (10.11.0.73), its root password, the Stalwart admin password
deploy/      systemd unit, env file, provision script
stalwart/    config.json (where the data lives) and plan.ndjson.tpl (everything else), see stalwart/README.md
sieve/       Mail rules, one day deployed per mailbox; see sieve/README.md
```

CI is `.github/workflows/parakarry.yaml`: on PRs it checks the plan file and
runs `terraform plan`; on `main` it applies, then deploys Stalwart:

1. Provision the `stalwart` user and its directories.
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
| `parakarry-admin-password` | Terraform | `admin@rwhq.net` in Stalwart |
| `parakarry-domains` (optional) | You | Extra mail domains, one per line in the note; see `stalwart/README.md` |

## Steps to set it up

### 1. Before merging

- `10.11.0.73` is set in `terraform/main.tf` (.70 was taken).
- The tailnet policy lets `tag:ci` reach `10.11.0.73:22`, like goomba (added Dec 6).
- parakarry runs on `peach-beach`. That node needs the Debian 13 template
  goomba uses (`local` storage is per node), so on peach-beach run
  `pveam update && pveam download local debian-13-standard_13.1-2_amd64.tar.zst`.
- peach-beach needs a `local-lvm` storage (the container's disk) and the
  `vmbr0` bridge, and CI's Proxmox token needs the same rights there as on
  rainbow-road.

### 2. Merge

CI creates the container and the admin password. The luigi workflow adds
`parakarry.lab.rwhq.net` → `10.11.0.73` to home DNS. The deploy job is
skipped until step 3 is done.

### 3. Pin parakarry's SSH host key (once per container)

From the tailnet, run `ssh-keyscan -t ed25519 10.11.0.73`, check the
fingerprint against
`pct exec <parakarry vmid> -- ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub`
on the Proxmox host, and save the output as the `PARAKARRY_KNOWN_HOSTS` repo
variable.

### 4. Deploy

Actions → Parakarry → Run workflow.

### 5. Look around

Open `http://parakarry.lab.rwhq.net:8080/admin` from home or the tailnet and
sign in as `admin@rwhq.net` with the `parakarry-admin-password`
item. HTTPS on 443 and IMAPS on 993 work too, but with whatever certificate
Stalwart makes up until certificates are set up, so expect a warning.

## If something goes wrong

- `journalctl -u stalwart` on the container.
- If the deploy job died between "Start in recovery mode" and "Leave recovery
  mode", Stalwart may still be in recovery mode with the throwaway login:
  `rm -f /run/stalwart-deploy.env && systemctl restart stalwart` (a reboot
  does the same, since `/run` is cleared).
