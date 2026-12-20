# Tailnet policy

The Tailscale policy file (tags, tag owners, grants, tests, and anything else
the policy file holds) lives in [`policy.hujson`](./policy.hujson). Change it
by PR instead of in the admin console.

## How it's deployed

The `Tailnet` workflow runs `terraform/` with the `tailscale/tailscale`
provider's `tailscale_acl` resource, which owns the **whole** policy file:

1. On a PR, `terraform plan` sends the policy to Tailscale to validate it,
   including the `tests` section, so a broken policy or a failing test fails
   the check.
2. The plan's view of the live policy is compared with the repo's file
   (`policy_diff.py`). A PR gets a comment with the diff, one line per rule,
   which also shows anything changed in the admin console since the last apply.
3. If the change removes or changes anything in the live policy (a rule,
   grant, tag owner, auto-approver, SSH rule, test), the check fails until the
   PR has the `tailnet-allow-removals` label. On push to `main`, the merged
   PR's label is checked again, so an unlabeled removal never reaches apply.
4. On push to `main`, the saved plan is applied (gated by the `production`
   environment).

The policy is marked sensitive in Terraform, so plans show
`acl = (sensitive value)` instead of the text; the diff comment is where to
read it. This repo is public, so that comment is too: anything added in the
admin console shows up there before a PR removes it.

Edits made in the admin console aren't kept: the next apply overwrites them,
and the next plan shows a change you didn't make in the PR.

The policy file is public here like the rest of the repo. It names only the
owner's login, which is already in the commit history; prefer autogroups and
tags over adding more addresses.

## Credentials

Two Tailscale federated identities (workload identity federation), so no
secret is stored anywhere. The provider fetches the GitHub Actions OIDC token
itself from `TAILSCALE_OAUTH_CLIENT_ID` and `TAILSCALE_AUDIENCE`.

| Used by | Subject | Scopes | Secrets |
| --- | --- | --- | --- |
| plan (any PR or branch) | `repo:pacorain/mono:*` | `policy_file:read`, `dns:read` | `TS_POLICY_READ_CLIENT_ID`, `TS_POLICY_READ_AUDIENCE` |
| apply | `repo:pacorain/mono:environment:production` | `policy_file`, `dns` | `TS_POLICY_WRITE_CLIENT_ID`, `TS_POLICY_WRITE_AUDIENCE` |

Tailscale adds the companion scopes each one needs (device read access) when
you pick them. Neither needs tags. They're separate from the `tag:ci`
identity that joins runners to the tailnet, so a PR can never write the policy.

State is in S3 at `lab/tailnet/terraform.tfstate`; the existing plan and apply
roles already cover it.

## Split DNS

`terraform/dns.tf` sends `mail.rwhq.net` lookups to luigi (`10.11.0.67`) on
every device that uses Tailscale DNS. Luigi answers with parakarry's LAN IP,
so while Tailscale is on, mail and `/admin` go straight to Stalwart over the
subnet route instead of through lakitu. Stalwart sees a lab or tailnet
address, which `/admin` allows and auto-ban never blocks. The certificate
already covers the name (`*.rwhq.net`).

- Only `mail.rwhq.net` is split, so nothing else in `rwhq.net` changes.
- A device needs subnet routes accepted (the default on macOS and iOS) and a
  grant to luigi on port 53 and parakarry; the policy's tests check both for
  the owner's login.
- Tagged machines that can't reach luigi (`tag:lakitu`, `tag:ci`) can't
  resolve `mail.rwhq.net` while Tailscale DNS is on. Nothing on them uses it.
- Devices without Tailscale keep using the public name, through lakitu.

Both identities need the `dns` scopes listed in the Credentials table. Add
them in the admin console (or make new identities and update the secrets)
before the first plan that includes `dns.tf`.

## First-time setup (by hand, once)

1. In the admin console, **Settings → Trust credentials → Credential →
   OpenID Connect**, issuer GitHub Actions
   (`https://token.actions.githubusercontent.com`), create the two identities
   in the table above. Copy each one's Client ID and Audience.
2. Add the read values as repository secrets and the write values as
   `production` environment secrets, so only the apply job can see them.
3. Make sure nobody has edited the policy in the admin console since it was
   copied into `policy.hujson` (Dec 13), or copy those edits in too.
4. Re-run the PR's plan. It should say `1 to import, 1 to change` (the change
   adds the lakitu grants and the tests). Merge, and the apply adopts the live
   policy and writes this file.

The `import` block in `terraform/import.tf` can stay; it does nothing once
the policy is in state.

## Undoing it

Run `terraform state rm tailscale_acl.policy`, then delete `homelab/tailnet/`
and the workflow. `reset_acl_on_destroy` is off, so even a destroy leaves the
tailnet's policy as it was.
