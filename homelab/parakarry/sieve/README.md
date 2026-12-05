# Sieve scripts

Mail-filtering rules for parakarry, kept in the repo and changed by PR.

Nothing deploys these yet. They need a mailbox to belong to, and this first
piece only creates the admin account. The plan for later:

- One folder per mailbox, named after the address, e.g.
  `austin@rainwater.family/`. Each `.sieve` file in it is one user script.
- CI uploads them over JMAP (`SieveScript/set`) and activates the one named
  `main.sieve` (only one script can be active; it can `include` the others).
- The small agent service on top of Stalwart reads mail over JMAP and
  proposes changes here as PRs instead of writing to the server directly,
  so every rule change gets reviewed.

Stalwart runs these in its untrusted (user) interpreter: `fileinto`,
`vacation` and friends work, loops and external lookups don't. Server-wide
rules that run during the SMTP session are system scripts
(`SieveSystemScript`), which belong in the plan instead.
