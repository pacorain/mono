# Goomba

Goomba runs the calendar bridge: a small MCP server that lets Claude read
and add events in my iCloud Calendar. It talks CalDAV to iCloud, runs in an
Debian 13 LXC on Proxmox, and is reachable from Claude through Nginx Proxy
Manager (NPM) at `https://goomba.lab.rwhq.net`.

Tools:

- `list_calendars`: the event calendars and their ids.
- `list_events`: events in a date range, with recurring events split into
  single occurrences.
- `create_event`: adds a new event. There is no update or delete on purpose.

## How auth works

Claude's custom connectors sign in with OAuth: Claude registers itself with
the server (dynamic client registration, or Claude's published client
metadata document), then sends me through a browser sign-in.

The server uses FastMCP's `GitHubProvider`, an OAuth proxy. Claude talks
OAuth to the bridge, and the bridge sends me to GitHub to sign in, so there's
no user database or password here. GitHub only proves who I am; anyone can
sign in with GitHub, so `AllowlistGitHubProvider` checks the GitHub login
behind every request against `ALLOWED_GITHUB_LOGINS` and answers 401 for
anyone else. The GitHub OAuth app only asks for `read:user`.

Other guards:

- NPM only lets Anthropic's published outbound ranges reach `/mcp`
  (`160.79.104.0/21` and `153.61.208.0/20`, from
  platform.claude.com/docs/en/api/ip-addresses). The sign-in pages stay open
  to any address, because my own browser opens them. Anthropic lists those
  ranges for MCP tool calls without naming claude.ai connectors, so if Claude
  can't reach the tools, check the NPM log for the address it came from.
- Only Claude's redirect URIs can register as clients
  (`https://claude.ai/api/mcp/auth_callback`, and loopback for Claude Code).
- FastMCP shows a consent page before it sends you to GitHub.
- To sign Claude out everywhere, regenerate the
  `calendar-bridge-jwt-signing-key` item and redeploy, or revoke the OAuth app
  at github.com/settings/applications.

## Layout

```
app/          Python package (uv): CalDAV wrapper, MCP server, tests
deploy/       systemd unit, start script, provision script, secrets template (op inject), NPM snippet
terraform/    The LXC, its root password, the JWT signing key, and the DNS record
```

CI is `.github/workflows/goomba.yaml`: tests and `terraform plan` on
PRs; on `main`, apply, then copy the app to the container, write its
secrets, and restart it, the same way the Luigi workflow does.

## Secrets

Nothing secret is in this repo. The service reads `/etc/calendar-bridge/env`
(root and the service user only), which CI renders from `deploy/env.tpl` with
`op inject`. All items live in the 1Password vault Terraform already writes
`luigi-root-password` to (`adcbsm44sq5jkjf5hh7jmhdtg4`):

| Item | Made by | Fields |
| --- | --- | --- |
| `calendar-bridge-icloud` | me, Login item | username = Apple ID email, password = app-specific password |
| `calendar-bridge-github-oauth` | me, API Credential item | username = client ID, credential = client secret |
| `calendar-bridge-jwt-signing-key` | Terraform | password |
| `goomba-root-password` | Terraform | password |
| `home-public-ip` | me, Password item | password = home public IP (Terraform puts it in the DNS record) |

## Steps to set it up

### 1. Prove CalDAV

1. At account.apple.com, go to Sign-In and Security, then App-Specific
   Passwords, and make one called `calendar-bridge`.
2. Save it in 1Password as the `calendar-bridge-icloud` Login item above.
3. Run the read-only check from `app/`:

   ```sh
   ICLOUD_APPLE_ID="$(op read 'op://adcbsm44sq5jkjf5hh7jmhdtg4/calendar-bridge-icloud/username')" \
   ICLOUD_APP_PASSWORD="$(op read 'op://adcbsm44sq5jkjf5hh7jmhdtg4/calendar-bridge-icloud/password')" \
   uv run python -m calendar_bridge.check
   ```

   It should list your calendars and count the next 7 days of events.

### 2. Public hostname

The bridge lives at `https://goomba.lab.rwhq.net`.

1. Public DNS: Terraform (`terraform/dns.tf`) makes the A record for
   `goomba.lab.rwhq.net` in the `rwhq.net` Route53 zone, using the home IP
   from the `home-public-ip` 1Password item. Before merging:
   - Make that item (see Secrets).
   - Apply `terraform/bootstrap` by hand, which lets the CI roles read
     Route53 and lets the apply role change `lab.rwhq.net` records. Until
     then the goomba plan job fails on the Route53 lookup.
2. Home DNS: luigi answers every `lab.rwhq.net` name itself
   (`local=/lab.rwhq.net/`), so at home the public record is never seen.
   luigi's `lab_hosts.hosts` points `goomba` at NPM (`10.11.0.66`), not at
   the container (`10.11.0.69`, nothing on 443), so my browser can open the
   sign-in page from home. CI and SSH use `10.11.0.69` directly.
3. Make sure the router forwards 443 (and 80, if NPM gets its certificates
   with the HTTP challenge) to NPM.
4. Save `https://goomba.lab.rwhq.net` as the `GOOMBA_PUBLIC_URL` repo
   variable (no trailing slash).
5. Make sure the tailnet ACL lets `tag:ci` reach `10.11.0.69:22`, like luigi.

### 3. GitHub OAuth app

1. At github.com/settings/developers, create a new OAuth App:
   - Homepage URL: `https://goomba.lab.rwhq.net`
   - Authorization callback URL: `https://goomba.lab.rwhq.net/auth/callback`
2. Generate a client secret and save the client ID and secret as the
   `calendar-bridge-github-oauth` API Credential item.

### 4. Create the container

On the Proxmox host (`rainbow-road`), download the Debian 13 template:

```sh
pveam update
pveam available --section system | grep debian-13
pveam download local debian-13-standard_13.1-2_amd64.tar.zst
```

If the listed name differs, download that one and update
`local.debian_template` in `terraform/main.tf`.

Check that `10.11.0.69` is free (it's set in `terraform/main.tf`), then merge.
CI creates the container, the generated secrets and the DNS record. The
deploy job is skipped until step 5 is done.

The bridge listens on `10.11.0.69:8000`, so anything on the LAN can reach it
directly. OAuth still guards every tool call.

### 5. Pin goomba's SSH host key (once per container)

The Debian template ships SSH and Terraform authorizes the services key for
root, so CI does the rest of the setup (`deploy/provision.sh`: Python, the
`calendar-bridge` user, the config dir). It only needs to trust the host key
first, as for luigi: from the tailnet, run
`ssh-keyscan -t ed25519 10.11.0.69`, check the fingerprint against
`pct exec <goomba vmid> -- ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub`
on the Proxmox host, and save the output as the `GOOMBA_KNOWN_HOSTS` repo
variable.

### 6. Deploy

Actions → Goomba → Run workflow.

### 7. Nginx Proxy Manager

Add a proxy host:

- Domain name: `goomba.lab.rwhq.net`
- Scheme `http`, forward to `10.11.0.69`, port `8000`
- Access List: none (publicly accessible). The `/mcp` limit is in the
  Advanced tab below, so the sign-in pages stay reachable.
- SSL: request a certificate and turn on Force SSL.
- Advanced: paste [`deploy/npm-advanced.conf`](deploy/npm-advanced.conf).

Then check from home:

```sh
curl https://goomba.lab.rwhq.net/healthz                                  # ok
curl https://goomba.lab.rwhq.net/.well-known/oauth-protected-resource/mcp  # JSON
curl -i -X POST https://goomba.lab.rwhq.net/mcp                           # 403 from NPM (home isn't an Anthropic address)
```

To test `/mcp` from home, add an `allow <home IP>/32;` line to the Advanced
snippet for a while.

### 8. Connect Claude

In Claude, Settings → Connectors → Add custom connector:

- URL: `https://goomba.lab.rwhq.net/mcp`
- Leave the OAuth client settings on their default.

Claude opens the consent page, then GitHub. Sign in as the allowlisted user.
Claude Code can't use this connector from home, since `/mcp` only admits
Anthropic's addresses.

## Running locally

```sh
cd app
uv run pytest
```
