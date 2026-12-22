# boo

[Uptime Kuma](https://github.com/louislam/uptime-kuma) on a small
DigitalOcean droplet, watching the lab from outside the house. When the lab,
the home internet or the mail relay goes down, boo is still up to say so.
The name boo is a placeholder and easy to change.

## Why its own droplet

- **Outside the house:** a monitor inside the lab goes dark with it, as on
  Dec 21 when rainbow-road's NIC stopped passing traffic.
- **Not on lakitu:** lakitu is one of the things to watch. If Uptime Kuma ran
  there, a lakitu outage would take down both the relay and its alarm.
- **Another region:** boo is in `tor1`, lakitu in `nyc3`, so one DigitalOcean
  region having a bad day can't hide the other.

Cost: about $6 a month (`s-1vcpu-1gb`). 512 MB is tight for Docker plus
Uptime Kuma 2.

## How it's built

- **Droplet** (`terraform/`): Debian 13, joins the tailnet as `tag:boo` on
  first boot. The DigitalOcean firewall lets nothing in but Tailscale's UDP
  port, so SSH and the web UI are tailnet only.
- **Tailnet** (`../tailnet/policy.hujson`): boo may ping the Proxmox nodes and
  Pyrogeddon and reach a few ports (8006, luigi's 53, NPM's 443, goomba's
  8000, parakarry's 25/443/993). No SSH anywhere. Tailscale DNS is off on boo,
  so `mail.rwhq.net` is checked the way the internet sees it.
- **Uptime Kuma** (`deploy/compose.yaml`): host networking, listening only on
  boo's tailnet IP, port 3001. Data in `/var/lib/uptime-kuma`.
- **Monitors in code** (`monitors/`): [AutoKuma](https://github.com/BigBoot/AutoKuma)
  reads one TOML file per monitor and keeps Uptime Kuma in step. The file name
  is the monitor's ID; deleting a file deletes the monitor. Monitors you add
  by hand in the UI are left alone.
- **Alerts** (`notifications/`): every monitor alerts the `alerts`
  notification, which CI renders from `notifications/$ALERTS.json.tpl`.

CI checks the compose file and monitors on every PR, then plans, applies and
deploys over the tailnet on merge, like lakitu.

## What's watched

| Group | Check | Why |
| --- | --- | --- |
| Lab | ping Pyrogeddon `10.11.1.11` | If this fails, every Lab check fails with it |
| Lab | ping and web UI (8006) for `10.11.0.1` to `.5` | Each Proxmox node. Only `.1` is named (rainbow-road); rename the rest in their files |
| Lab | luigi DNS | Asks `10.11.0.67` for `parakarry.lab.rwhq.net` |
| Lab | cheep-cheep 443 | Nginx Proxy Manager |
| Lab | goomba `/healthz` | The calendar connector, straight to the container |
| Lab | parakarry 25, 993, 443 | Stalwart on its LAN address |
| From the internet | `mx.rwhq.net` 25, 465, 587, 993 | lakitu's public ports (HAProxy answers even if parakarry is down) |
| From the internet | `https://mail.rwhq.net/` | End to end: lakitu, the tailnet and Stalwart |
| From the internet | `https://goomba.lab.rwhq.net/healthz` | The home internet, the port forward, NPM and goomba |

Each check runs every 60 seconds (Proxmox web UIs every 120) and alerts after
two retries 30 seconds apart, so a blip doesn't page you.

## Alerts

`ALERTS` at the top of `.github/workflows/boo.yaml` picks the template:

- **`ntfy` (default):** push notifications through the public ntfy.sh server.
  CI makes a random topic in the 1Password item `boo-ntfy-topic` on the first
  deploy; subscribe to it in the ntfy app. Downs are sent as urgent,
  recoveries as high. Anyone who knows the topic can read it, which is why
  it's random and only in 1Password.
- **`pagerduty`:** make an Events API v2 integration on a PagerDuty service,
  save its integration key as an API Credential item `boo-pagerduty`, then
  change `ALERTS` to `pagerduty`. Recoveries resolve the incident.

To send to both, render the second template as another file in the deploy
job's copy step and add its ID to `notification_name_list` in
`deploy/compose.yaml`.

## Setting it up (by hand, once)

1. Merge the tailnet PR that adds `tag:boo`.
2. In the Tailscale admin console, make a one-time, pre-approved auth key
   tagged `tag:boo` and save it as an API Credential item
   `boo-tailscale-authkey` in the same vault as `lakitu-tailscale-authkey`.
3. Merge this. CI makes the droplet, joins it to the tailnet, starts Uptime
   Kuma and makes `boo-ntfy-topic`. AutoKuma stays off, so no monitors yet.
4. Open `http://boo:3001` over Tailscale and create the admin account. Save
   the user name and password as a Login item `boo-kuma-admin` in that vault.
5. Subscribe to the `boo-ntfy-topic` value in the ntfy app on your phone.
6. Run the Boo workflow again (Actions, Boo, Run workflow). It turns on
   AutoKuma, which makes the monitors and the `alerts` notification.
7. In the UI, use the `alerts` notification's Test button to check that your
   phone buzzes.

## Rebuilding

The monitors come back from the repo, but Uptime Kuma's history and admin
account live on the droplet. After a rebuild, delete `boo-ssh-host-key`, make
a new auth key, and redo steps 4 and 6 with the same login.

## Not covered

- **Who watches boo:** if boo itself dies, nothing alerts. A free dead man's
  switch (for example healthchecks.io pinged by boo every few minutes) would
  cover that.
- **Incidents and on-call:** Uptime Kuma alerts and shows status pages, but
  it has no acknowledging, escalation or on-call schedule. PagerDuty's free
  plan does that, and the `pagerduty` template plugs into it.
