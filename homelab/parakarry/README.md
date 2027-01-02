# Parakarry

Parakarry runs [Stalwart](https://stalw.art), my mail server, for rwhq.net.
From the internet it's reached through lakitu (`homelab/lakitu`) at
`mail.rwhq.net`; at home that name goes straight to parakarry. Other domains
still live on the old DigitalOcean server and move over one at a time.

Later pieces: pinned listeners, Sieve rules deployed from `sieve/`, and a
small service that reads mail over JMAP and proposes Sieve rules as PRs.

## Layout

```
terraform/   The Debian 13 LXC (10.11.0.73), its root password, the Stalwart account password
deploy/      systemd unit, env file, provision script
stalwart/    config.json (where the data lives) and plan.ndjson.tpl (everything else), see stalwart/README.md
sieve/       Mail rules, one day deployed per mailbox; see sieve/README.md
BACKUPS.md   Nightly encrypted backups to S3, and how to restore one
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
4. Swap that file for `STALWART_UPDATE_ROLE_PERMISSIONS=true`, restart
   normally, check ports 8080, 25 and 993, then remove the file. The flag
   gives the default roles any permissions a new Stalwart version adds.
5. Take a backup and wait for it to reach S3 (see `BACKUPS.md`).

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
| `parakarry-mailrules-token` (optional) | You | Read-only GitHub token for the private `pacorain/mailrules` repo, in the `password` field: private Sieve rules; see `sieve/README.md` |
| `parakarry-route53` | You | Access key for the `parakarry-stalwart-dns` IAM user (username = key ID, credential = secret): Stalwart's certificate and DKIM records |
| `lakitu-tailnet-ip` | Lakitu's deploy | Where Stalwart hands outgoing mail (Postfix on lakitu, port 2525) |
| `parakarry-backup-s3` | You | Access key for the `parakarry-mail-backup` IAM user, plus a `bucket` field: where backups go (`BACKUPS.md`) |
| `parakarry-backup-key` | First deploy | Encrypts the backups; the only way to read them. Never edit or delete it |

## Steps to set it up

### 1. Before merging

- `10.11.0.73` is set in `terraform/main.tf` (.70 was taken).
- The tailnet policy lets `tag:ci` reach `10.11.0.73:22`, like goomba (added Dec 6).
- parakarry runs on `peach-beach`. That node needs the Debian 13 template
  goomba uses (`local` storage is per node), so on peach-beach run
  `pveam update && pveam download local debian-13-standard_13.1-2_amd64.tar.zst`.
- CI's apply role may change any record in the rwhq.net zone (see
  `terraform/bootstrap/github_oidc.tf`). Bootstrap keeps its state locally,
  so apply it by hand from `terraform/bootstrap` after changing it.
- peach-beach needs a `local-lvm` storage (the container's disk) and the
  `vmbr0` bridge, and CI's Proxmox token needs the same rights there as on
  rainbow-road.

### 2. Merge

CI creates the container, the account password and the public
`mail.rwhq.net` record (a CNAME to lakitu's `mx.rwhq.net`), then deploys
Stalwart right away. The luigi workflow adds `parakarry.lab.rwhq.net` and
`mail.rwhq.net` → `10.11.0.73` to home DNS.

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

Open `https://mail.rwhq.net/admin` and sign in as `austin@rwhq.net` with the
`parakarry-austin-password` item. Mail apps use `mail.rwhq.net` too: IMAP 993
and submission 465, both with TLS. Stalwart's Let's Encrypt certificate covers
`*.rwhq.net`, so there's no warning from outside or at home.

## Mail through lakitu

Lakitu (`homelab/lakitu`) is the public face: it passes mail ports to
Stalwart with the PROXY protocol and sends Stalwart's outgoing mail. The
Stalwart side is in `stalwart/README.md`. On parakarry, a small
`tailnet-route` unit sends tailnet addresses through Pyrogeddon
(`10.11.1.11`), so Stalwart can reach lakitu.

The deploy fails until both 1Password items exist, so set up in this order:

1. Apply `terraform/bootstrap` by hand (it adds the `parakarry-stalwart-dns`
   IAM user), then make its access key and save it:

   ```sh
   read -r id secret < <(aws iam create-access-key --user-name parakarry-stalwart-dns \
     --query 'AccessKey.[AccessKeyId,SecretAccessKey]' --output text)
   op item create --category "API Credential" --vault Homelab \
     --title parakarry-route53 "username=$id" "credential=$secret"
   ```

2. Merge and deploy lakitu, which writes `lakitu-tailnet-ip`.
3. Merge this. Stalwart asks Let's Encrypt for its certificate and publishes
   DKIM keys within a few minutes of the deploy.

Nothing points at lakitu yet: MX, SPF and DMARC records come later, so no
mail from the internet arrives this way until then. Outgoing mail does go
through lakitu as soon as this deploys.

## If something goes wrong

- `journalctl -u stalwart` on the container.
- If the deploy job died between "Start in recovery mode" and "Leave recovery
  mode", Stalwart may still be in recovery mode with the throwaway login:
  `rm -f /run/stalwart-deploy.env && systemctl restart stalwart` (a reboot
  does the same, since `/run` is cleared).

## Upgrading Stalwart

Change the version and sha256 pins at the top of the workflow, for the
server and the CLI. Read the upgrade notes in Stalwart's CHANGELOG for every
version in between first. The deploy already restarts with
`STALWART_UPDATE_ROLE_PERMISSIONS=true`, and Stalwart fetches the newest
2.x web admin by itself on start. After a big jump, test that an older
backup still restores (see `BACKUPS.md`).
