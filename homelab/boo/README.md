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
  first boot. The DigitalOcean firewall lets in Tailscale's UDP port and web
  on 80/443; SSH is tailnet only. `boo.rwhq.net` points at it (Route53), and
  `status.rwhq.net` is a CNAME to it.
- **Tailnet** (`../tailnet/policy.hujson`): boo may ping the Proxmox nodes and
  Pyrogeddon and reach a few ports (8006, luigi's 53, NPM's 443, goomba's
  8000, parakarry's 25/443/993). No SSH anywhere. Tailscale DNS is off on boo,
  so `mail.rwhq.net` is checked the way the internet sees it.
- **Uptime Kuma** (`deploy/compose.yaml`): host networking, listening only on
  boo's tailnet IP, port 3001. Data in `/var/lib/uptime-kuma`.
- **Caddy** (`deploy/Caddyfile`): serves `https://boo.rwhq.net` and
  `https://status.rwhq.net` with Let's Encrypt certificates and passes them
  to Uptime Kuma. It starts only once the
  `boo-kuma-admin` item exists, so the first-run "create admin" page is never
  on the internet.
- **Monitors in code** (`monitors/`): [AutoKuma](https://github.com/BigBoot/AutoKuma)
  reads one TOML file per monitor and keeps Uptime Kuma in step. The file name
  is the monitor's ID; deleting a file deletes the monitor. Monitors you add
  by hand in the UI are left alone.
- **Alerts** (`notifications/`): each group alerts the `alerts`
  notification, which CI renders from `notifications/$ALERTS.json.tpl`.

CI checks the compose file and monitors on every PR, then plans, applies and
deploys over the tailnet on merge, like lakitu.

## What's watched

One group per service, with the lab's own infrastructure as a service too.

| Group | Check | Why |
| --- | --- | --- |
| Homelab infrastructure | ping Pyrogeddon `10.11.1.11` | If this fails, every lab check fails with it |
| Homelab infrastructure | ping and web UI (8006) for rainbow-road (`10.11.0.6`) and `10.11.0.2` to `.5` | Each Proxmox node. Only rainbow-road is named; rename the rest in their files |
| Homelab infrastructure | ping the gateway `10.11.0.1` | Whichever of rainbow-road or Peach Beach holds it (#54) |
| Homelab infrastructure | a push from each Proxmox node every minute | See below |
| DNS (luigi) | luigi DNS | Asks `10.11.0.67` for `parakarry.lab.rwhq.net` |
| Nginx Proxy Manager | cheep-cheep 443 | NPM itself |
| Calendar connector | goomba `/healthz` | Straight to the container |
| Calendar connector | `https://goomba.lab.rwhq.net/healthz` | The home internet, the port forward, NPM and goomba |
| Mail | parakarry 25, 993, 443 | Stalwart on its LAN address |
| Mail | `https://mail.rwhq.net/` | End to end: lakitu, the tailnet and Stalwart |
| Mail | `mx.rwhq.net` 25, 465, 587, 993 | lakitu's public ports (HAProxy answers even if parakarry is down) |

**Alerts:** each group alerts, not each check. A group is down when any check
in it is down, and Uptime Kuma alerts only when that changes, so a broken
service is one alert that names its failing checks, plus one "back up". A
home internet outage takes down every group, so it's one alert per service
(five today) instead of one per check. To add a service, add a group file
and point its checks' `parent_name` at it.

Each check runs every 60 seconds (Proxmox web UIs every 120) and counts as
down after three more failures a minute apart; its group then waits one more
minute. So an alert comes about 5 minutes into an outage, and a blip shorter
than that stays quiet. A heartbeat that reports trouble itself skips the
retries.

## Heartbeats from the nodes

Each Proxmox node runs `heartbeat/boo-heartbeat.sh` from a systemd timer
on the host (not in a container, so it sees the host's own card). Every
minute it pings its peers, looks at vmbr0's physical port, and pushes to its
push monitor on boo with a line like
`rainbow-road: peers 4/4, eno1 1000Mb/s rx+5321;`.

- **Missing push:** after two minutes with nothing, the monitor goes down.
  The node is off, or it can't get out.
- **Push that says down:** the node is up but sees trouble: no peers answer,
  the card is slower than 1000 Mb/s, or it received nothing since the last
  minute (Dec 21's fault). It alerts at once.

The nodes reach boo over the tailnet, through Pyrogeddon. That still rides
rainbow-road's Wi-Fi, the cluster's only way to the internet, so how to read
it today:

| What you see | Likely cause |
| --- | --- |
| One node's push stops; the others report it missing from their peers | That node |
| Every push stops and every lab check fails | The lab can't get out: rainbow-road, its Wi-Fi uplink, Pyrogeddon, or the home internet. Can't tell which yet |
| Every push stops, lab checks fail, `goomba.lab.rwhq.net` too | Same, but it includes the port forward through rainbow-road |
| Pushes arrive but say down | The node is talking but sees a problem; the message says what |

Once Peach Beach is on the home network (`192.168.5.101`, from the Dec 21
postmortem), install Tailscale on its host so it pushes over its own home
link. `install.sh` skips the Pyrogeddon route on any node with Tailscale.
Then "everything stopped but Peach Beach" points at rainbow-road's uplink,
and "Peach Beach stopped too" points at the home internet or power. That
host will need its own grant to `tag:boo:3001` in the tailnet policy.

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
   AutoKuma, which makes the monitors and the `alerts` notification, and
   Caddy, which opens `https://boo.rwhq.net`.
7. In the UI, use the `alerts` notification's Test button to check that your
   phone buzzes. While there, turn on two-factor sign-in (Settings,
   Security), since the login page is now public, and set Settings, Reverse
   Proxy, Trust Proxy to Yes so logs show real visitor addresses. To show a
   status page at `https://status.rwhq.net`, add that name under the page's
   Domain Names in its settings; otherwise the name opens the login page.
8. On each Proxmox node, as root, run the install line with the `push_url`
   field from that node's `boo-push-<node>` item (CI makes them on deploy):

   ```sh
   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/boo/heartbeat/install.sh | sh -s -- '<push_url>'
   ```

   It installs the script and timer, and on nodes without Tailscale a route
   to the tailnet through Pyrogeddon (`100.64.0.0/10 via 10.11.1.11`), like
   parakarry's. CI never logs in to the Proxmox hosts. Re-run it to update.

## Rebuilding

The monitors come back from the repo, but Uptime Kuma's history and admin
account live on the droplet. After a rebuild, delete `boo-ssh-host-key`, make
a new auth key, and redo steps 4 and 6 with the same login. boo's tailnet IP
may change, so re-run step 8 on each node with the new `push_url`.

## Not covered

- **Who watches boo:** if boo itself dies, nothing alerts. A free dead man's
  switch (for example healthchecks.io pinged by boo every few minutes) would
  cover that.
- **Incidents and on-call:** Uptime Kuma alerts and shows status pages, but
  it has no acknowledging, escalation or on-call schedule. PagerDuty's free
  plan does that, and the `pagerduty` template plugs into it.
