# Sieve scripts

Mail-filtering rules for parakarry, kept in the repo and changed by PR.

- One folder per mailbox, named after the address, e.g.
  `austin@rwhq.net/`. Each `.sieve` file in it is one user script, named
  after the file.
- On every deploy, the Parakarry workflow uploads them over JMAP
  (`SieveScript/set`, by `deploy/upload-sieve.sh`) and activates
  `main.sieve`. Only one script can be active; it can `include` the others.
  Stalwart checks each script when it's saved, so a broken one fails the
  deploy with Stalwart's reason. Deleting a file here doesn't delete the
  script on the server; do that in the web admin.
- Only `austin@rwhq.net` is deployed, since CI has only that password.
- The small agent service on top of Stalwart will read mail over JMAP and
  propose changes here as PRs instead of writing to the server directly,
  so every rule change gets reviewed.

Stalwart runs these in its untrusted (user) interpreter: `fileinto`,
`vacation` and friends work, loops and external lookups don't. Server-wide
rules that run during the SMTP session are system scripts
(`SieveSystemScript`), which belong in the plan instead.

## Private rules

Rules that name real people, senders or addresses don't belong in this
public repo. They live in the private `pacorain/mailrules` repo, in the same
layout: `austin@rwhq.net/private.sieve`, plus any other scripts it includes.

- `main.sieve` starts with `include :personal :optional "private";`, so the
  private rules run first. `:optional` skips them when that script isn't on
  the server. A `stop` in them ends all filtering for that message.
- The deploy's "Fetch private Sieve rules" step clones mailrules with the
  read-only token in `parakarry-mailrules-token`. "Upload Sieve scripts" then
  uploads the private scripts with the public ones.
- The logs never show a private script: no content, no file names. If
  Stalwart refuses one, the log says only `{"private": "<error type>"}`; check
  the script over JMAP (`SieveScript/validate`) for the reason.
- A private file can't share a name with a script here (`main` included);
  the deploy fails if one does.
- No token, or a clone that fails, deploys the public rules only, with a
  warning. The private scripts already on the server stay as they were.
- Changing mailrules doesn't start a deploy. Re-run the Parakarry workflow
  by hand afterwards.

To set up the token: on GitHub, Settings > Developer settings > Fine-grained
tokens, make one with access to only `pacorain/mailrules` and the repository
permission Contents: Read-only. Save it as a Password item named
`parakarry-mailrules-token`, token in the `password` field, in the vault
Terraform writes to (`adcbsm44sq5jkjf5hh7jmhdtg4`). The 1Password app keeps it
out of your shell history. When the token expires, the deploy warns and
keeps the private scripts already on the server; make a new one and update
the item.

## austin@rwhq.net

`main.sieve` sends mail for kc0vfe.net to Junk unless it was sent to cq,
austin or postmaster. Every kc0vfe.net address reaches this mailbox through
the catch-all, which rewrites the recipient to `austin@rwhq.net`, so the
script reads the address the sender used from the envelope's original
recipient (`orcpt`). To let another name through, add it to the list.

To check it after a deploy, send mail from outside to `cq@kc0vfe.net`
(should land in the Inbox) and to a made-up name like
`nobody123@kc0vfe.net` (should land in Junk). If both land in the Inbox,
Stalwart isn't filling in `orcpt` for catch-all mail; the fallback is a
system script in the plan, which runs before the catch-all.
