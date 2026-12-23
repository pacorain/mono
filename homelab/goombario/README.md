# Goombario

Goombario runs the mail bridge: a small MCP server that lets Claude read,
file and draft mail in my rwhq.net mailbox. It talks JMAP to Stalwart on
parakarry, runs in a Debian 13 LXC on Proxmox, and is reachable from Claude
through Nginx Proxy Manager (NPM) at `https://goombario.lab.rwhq.net`. It's
built the same way as goomba (`homelab/goomba`), so most of this will look
familiar.

Tools:

- `list_mailboxes`: folders with their ids, roles and unread counts.
- `search_emails`: newest first, by words, sender, recipient, subject,
  folder, dates, unread, flagged or attachments. Summaries with a preview.
- `get_email`: one message's headers, text body (HTML turned into text) and
  attachment names. Reading doesn't mark it read.
- `get_thread`: every message in a conversation.
- `move_emails`: into one folder, e.g. Archive or Deleted Items.
- `set_flags`: read or unread, flagged or not.
- `create_draft`: a plain-text draft in Drafts, optionally as a reply in its
  thread. I send it myself from a mail app.

Left out on purpose, for now: sending, deleting for good, creating folders,
downloading attachments, and Sieve rules. The app password below doesn't
allow any of them, so even a bug in the bridge can't do them. Sieve stays a
PR-reviewed change in `homelab/parakarry/sieve/`.

## How auth works

Claude signs in to the bridge exactly as it does to goomba: FastMCP's
`GitHubProvider` OAuth proxy, with `AllowlistGitHubProvider` refusing every
GitHub login but `pacorain`, and NPM letting only Anthropic's published
ranges reach `/mcp`. See goomba's README for the details.

The bridge signs in to Stalwart with an **app password** on
`austin@rwhq.net`, never the account's real password. Stalwart makes the
secret itself and shows it once, so it can't come from Terraform; I make it
by hand (step 2). It's limited to these permissions:

`authenticate`, `jmapMailboxGet`, `jmapEmailGet`, `jmapEmailQuery`,
`jmapThreadGet`, `jmapSearchSnippetGet`, `jmapEmailUpdate`, `jmapEmailCreate`

and only works from goombario's address (`10.11.0.74`). With those, a
request to delete mail, make folders or send is refused by Stalwart itself
(checked against Stalwart 1.2.3 on Dec 15).

The bridge reaches Stalwart at `https://parakarry.lab.rwhq.net`, which
Stalwart's certificate covers. The container asks luigi for DNS, since only
luigi knows that name. `10.11.0.0/22` is on Stalwart's never-ban list, so a
wrong password here can't get goombario banned.

## Layout

```
app/          Python package (uv): JMAP client, mail operations, MCP server, tests
deploy/       systemd unit, start script, provision script, secrets template (op inject), NPM snippet
terraform/    The LXC, its root password, the JWT signing key, and the DNS record
```

CI is `.github/workflows/goombario.yaml`: tests and `terraform plan` on PRs;
on `main`, apply, then trust the host key on first sight (as on parakarry),
copy the app, write its secrets and restart it.

## Secrets

All in the vault Terraform already writes to (`adcbsm44sq5jkjf5hh7jmhdtg4`):

| Item | Made by | Fields |
| --- | --- | --- |
| `mail-bridge-jmap` | me, Login item | username = `austin@rwhq.net`, password = the app password |
| `mail-bridge-github-oauth` | me, API Credential item | username = client ID, credential = client secret |
| `mail-bridge-jwt-signing-key` | Terraform | password |
| `goombario-root-password` | Terraform | password |
| `goombario-ssh-host-key` | First deploy | goombario's SSH host key, trusted on first sight |
| `home-public-ip` | me (already there for goomba) | home public IP, for the DNS record |

## Steps to set it up

### 1. Before merging

- Check `10.11.0.74` is free (it's set in `terraform/main.tf`).
- The container goes on `rainbow-road`, next to goomba, which already has
  the Debian 13 template.

### 2. App password

In Stalwart's Account Manager (`https://mail.rwhq.net/account`, signed in as
`austin@rwhq.net`), under Credentials → App Passwords, add one:

- Description: `Claude mail connector (goombario)`
- Permissions: Replace, with the eight permissions listed above
- Allowed IPs: `10.11.0.74`

Or from a machine with `stalwart-cli`:

```sh
STALWART_URL=https://mail.rwhq.net STALWART_USER=austin@rwhq.net \
STALWART_PASSWORD="$(op read 'op://adcbsm44sq5jkjf5hh7jmhdtg4/parakarry-austin-password/password')" \
stalwart-cli create AppPassword \
  --field description='Claude mail connector (goombario)' \
  --field 'permissions={"@type":"Replace","permissions":{"authenticate":true,"jmapMailboxGet":true,"jmapEmailGet":true,"jmapEmailQuery":true,"jmapThreadGet":true,"jmapSearchSnippetGet":true,"jmapEmailUpdate":true,"jmapEmailCreate":true}}' \
  --field 'allowedIps={"10.11.0.74":true}'
```

Save the secret it shows (`app_…`) as the `mail-bridge-jmap` Login item.
To cut Claude off from mail at once, delete this app password.

To try it from home before goombario exists, make a second one without the
IP limit (or with your Mac's address), then from `app/`:

```sh
JMAP_URL=https://parakarry.lab.rwhq.net JMAP_USERNAME=austin@rwhq.net \
JMAP_PASSWORD=app_… uv run python -m mail_bridge.check
```

It lists the folders and the three newest messages, and changes nothing.
Delete that test password afterwards.

### 3. GitHub OAuth app

At github.com/settings/developers, create a new OAuth App:

- Homepage URL: `https://goombario.lab.rwhq.net`
- Authorization callback URL: `https://goombario.lab.rwhq.net/auth/callback`

Generate a client secret and save the ID and secret as the
`mail-bridge-github-oauth` API Credential item.

### 4. Merge

CI creates the container, the generated secrets and the public
`goombario.lab.rwhq.net` record, then deploys the bridge. The luigi workflow
points `goombario.lab.rwhq.net` at NPM at home, and the tailnet workflow lets
`tag:ci` reach `10.11.0.74:22`. The deploy fails until both items from steps
2 and 3 exist; re-run it with Actions → Goombario → Run workflow.

### 5. Nginx Proxy Manager

Add a proxy host, as for goomba:

- Domain name: `goombario.lab.rwhq.net`
- Scheme `http`, forward to `10.11.0.74`, port `8000`
- Access List: none. The `/mcp` limit is in the Advanced tab.
- SSL: request a certificate and turn on Force SSL.
- Advanced: paste [`deploy/npm-advanced.conf`](deploy/npm-advanced.conf).

Check from home:

```sh
curl https://goombario.lab.rwhq.net/healthz                                  # ok
curl https://goombario.lab.rwhq.net/.well-known/oauth-protected-resource/mcp  # JSON
curl -i -X POST https://goombario.lab.rwhq.net/mcp                           # 403 from NPM
```

### 6. Connect Claude

In Claude, Settings → Connectors → Add custom connector, URL
`https://goombario.lab.rwhq.net/mcp`. Sign in with GitHub as `pacorain`.

## Running locally

```sh
cd app
uv run pytest
```

The tests use a fake JMAP server. Nothing in them talks to Stalwart.
