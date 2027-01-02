# Mail backups

Stalwart backs up its whole data store every night to S3, encrypted. That
covers every mailbox on the server (and any added later), Sieve scripts,
accounts and passwords, DKIM keys and settings. It doesn't cover
`config.json` and the env file, which are in this repo.

## Choices to review

These are defaults; change any of them.

| What | Default | Where to change it |
| --- | --- | --- |
| Where | S3 bucket `parakarry-mail-backups-…` in us-east-1, under `parakarry/` | `terraform/bootstrap/mail_backups.tf` |
| When | Every day at 08:00 UTC (3 AM in Fort Wayne in winter, 4 AM in summer) | `backupSchedule` in `stalwart/plan.ndjson.tpl` |
| How long | 30 days, then deleted. A deleted or overwritten copy stays 14 more days as an old version | Lifecycle rule in `mail_backups.tf` |
| Encryption | Stalwart encrypts every chunk with AES-256-GCM before upload; S3 also encrypts at rest | `parakarry-backup-key` (see below) |
| Check after writing | `full`: Stalwart reads every chunk back and checks it before uploading | `backupVerify` in the plan |

Each backup is a full copy (compressed with zstd), so S3 holds about 44
copies at a time. At S3 Standard prices that's roughly $1 a month for each
GB of compressed mail. Stalwart stages each backup on parakarry's disk
before uploading, so the container needs free space equal to one
compressed backup.

## How it works

- Stalwart takes the backup itself while running: a RocksDB checkpoint
  (hard links, no downtime), then chunks it, compresses, encrypts and
  uploads. Each backup is a folder `backup-<UTC time>/` with a
  `manifest.json` written last; a folder without one is a failed backup.
- Stalwart's S3 access key may only upload under `parakarry/`. It can't
  read, list or delete backups, so a broken or compromised server can't
  wipe them, and versioning keeps anything it overwrites.
- Every deploy checks the setup and takes one backup straight away (steps
  "Check backup key" and "Back up now" in the Parakarry workflow), so a
  wrong bucket or key fails the deploy instead of failing quietly at night.

### The backup key

`parakarry-backup-key` in 1Password is the only way to read the backups.
The first deploy makes it (`openssl rand -base64 32`) and saves it; after
that it is never replaced. Stalwart keeps the key it was first given even
if the item changes, so the deploy checks that the item still matches
what the server uses and fails if not. Don't edit or delete the item. If
the deploy says the item is missing, restore it from 1Password's Recently
Deleted. A rebuilt container gets the same key back from the item.

## Set up (once, before merging)

1. Apply `terraform/bootstrap` by hand. It adds the bucket and the
   `parakarry-mail-backup` IAM user, and prints the bucket name as
   `mail_backups_bucket`.
2. Make the user's access key and save it with the bucket name:

   ```sh
   bucket=$(terraform -chdir=terraform/bootstrap output -raw mail_backups_bucket)
   read -r id secret < <(aws iam create-access-key --user-name parakarry-mail-backup \
     --query 'AccessKey.[AccessKeyId,SecretAccessKey]' --output text)
   op item create --category "API Credential" --vault adcbsm44sq5jkjf5hh7jmhdtg4 \
     --title parakarry-backup-s3 "username=$id" "credential=$secret" "bucket[text]=$bucket"
   ```

3. Merge. The deploy makes `parakarry-backup-key`, sets up the nightly
   backup and takes the first one.

## Checking on backups

- `journalctl -u stalwart | grep data-store-backed-up` on parakarry shows
  each finished backup with its name and size.
- `aws s3 ls "s3://$bucket/parakarry/"` (with your own AWS login) lists
  them.
- Actions → Parakarry → Run workflow takes one on demand.

Nothing alerts you if a nightly backup fails yet; a failed one stays as a
retrying task in the web admin (Tasks). An outside check is a later piece.

## Restoring

A restore replaces the whole data store with the backup, so mail that
arrived after it is lost. To keep it, run the workflow first so there's a
newer backup to fall back to. (To get back a single message or folder,
restore into a spare container instead and copy it over IMAP.)

If the container itself is gone, merge or re-run the Parakarry workflow
first so it's rebuilt, then restore.

1. On your machine, with your own AWS login, download the backup you want:

   ```sh
   bucket=$(op read op://adcbsm44sq5jkjf5hh7jmhdtg4/parakarry-backup-s3/bucket)
   aws s3 ls "s3://$bucket/parakarry/"        # pick one, e.g. backup-20261216T080000Z
   b=backup-20261216T080000Z
   aws s3 cp --recursive "s3://$bucket/parakarry/$b" "./$b"
   ls "./$b/manifest.json"                    # missing means an unfinished backup
   ```

2. Copy it and the key to parakarry:

   ```sh
   scp -r "./$b" root@10.11.0.73:/root/
   op read op://adcbsm44sq5jkjf5hh7jmhdtg4/parakarry-backup-key/password \
     | ssh root@10.11.0.73 'umask 077; cat > /run/backup.key'
   ```

3. On parakarry, as root:

   ```sh
   b=backup-20261216T080000Z
   systemctl stop stalwart
   chown -R stalwart:stalwart "/root/$b" /run/backup.key
   mv "/root/$b" /var/lib/
   runuser -u stalwart -- /usr/local/bin/stalwart --config=/etc/stalwart/config.json \
     --restore-backup "/var/lib/$b" --backup-key-file /run/backup.key --force
   rm -rf "/var/lib/$b" /run/backup.key
   systemctl start stalwart
   ```

   Stalwart checks the key and every chunk before touching the current
   data; if anything is wrong it stops and leaves the data as it was. It
   needs free space equal to the data store while it restores.

4. Re-run the Parakarry workflow, so passwords and settings match 1Password
   and the repo again (the backup carries the values from when it was
   taken).

Tested on Dec 15, 2026 with Stalwart v1.2.3 against a local stand-in for
S3: a message added before the backup came back after the restore, one
added after it was gone, and a wrong key was refused before anything was
written.

Tested again on Dec 30, 2026 after the upgrade to v1.3.2: a backup taken
by v1.3.2 restored the same way, and so did one taken by v1.2.3.
