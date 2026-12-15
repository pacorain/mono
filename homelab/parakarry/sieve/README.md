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
