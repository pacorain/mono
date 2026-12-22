# 2026-12-21: Lab unreachable, rainbow-road's NIC stuck after reboot

- **Status:** Draft
- **Started:** unknown, noticed around 10:20 PM
- **Resolved:** 10:48 PM
- **Detected by:** noticed while trying to use the lab (no monitoring)
- **Affected:** rainbow-road (cut off from the other four nodes and from the
  lab network), and the whole lab as seen from the home network

## Summary

The homelab couldn't be reached from home. After restarting all five Proxmox
nodes, rainbow-road came back on its own: its onboard NIC (`eno1`, Intel
`e1000e`) showed link up but received nothing, so it couldn't see the other
nodes and lost quorum. The other four nodes were fine and kept quorum among
themselves. Cutting power to rainbow-road for a minute or two cleared the NIC
and the cluster rejoined. This is the same failure as an incident in June 2026.

Because rainbow-road is the only node with a connection to the home network,
it being cut off made the whole lab unreachable from home.

## Timeline

All times Mon Dec 21, 2026, local (America/Indiana/Indianapolis).

| Time     | What happened |
| -------- | ------------- |
| unknown  | The lab stopped being reachable. When and why is unknown (see open questions). |
| ~10:20 PM | Noticed the lab was unreachable. Restarted all five nodes from the Proxmox web UI. |
| 10:24 PM | After the reboot, could log in to rainbow-road. The UI showed moo-moo-meadows, peach-beach, sherbert-land and toads-turnpike as offline. rainbow-road saw 1 of 5 nodes and had lost quorum. |
| 10:27 PM | On rainbow-road, `corosync-cfgtool -s` showed nodes 2-5 disconnected (knet, rainbow-road on 10.11.0.1, ring0 10.11.0.1-.5). `ping 10.11.0.3`: "Destination Host Unreachable". |
| 10:28 PM | `eno1` UP with `LOWER_UP`; `vmbr0` UP with 10.11.0.1/22; `wlp2s0` 192.168.5.100/22. `ip neigh` on `vmbr0`: .2-.5 `INCOMPLETE`, 10.11.0.66 `FAILED`. `tcpdump` on `vmbr0` showed only rainbow-road's own ARP requests, no replies. |
| 10:32 PM | Checked the unmanaged switch: powered, restarted it, link lights on all five nodes' ports. sherbert-land's console showed the normal login prompt. |
| 10:37 PM | From sherbert-land (10.11.0.5), every node answered ping except rainbow-road. The other four had each other and quorum (4 of 5). |
| 10:43 PM | Cable tester (Southwire M400TP) passed all 8 wires, including while bending the cable. rainbow-road's `eno1` RX counter was still zero. |
| 10:44 PM | Matched the June 2026 incident on the same NIC: `e1000e`, zero RX, link at 10 Mb/s, `NETDEV WATCHDOG` transmit timeout and "Reset adapter unexpectedly" in `dmesg`. A new cable and switch port didn't help then either. |
| 10:48 PM | Shut rainbow-road down and unplugged its power for a minute or two. After a cold boot, the other nodes rejoined. **Resolved.** |
| 10:49 PM | rainbow-road's iptables came back with only an older saved set (the NPM forwards to cheep-cheep, 10.11.0.66). The four hand-written DNS rules from Dec 20 (192.168.5.100:53 udp/tcp to luigi, 10.11.0.67) were missing and had to be added again and saved with `netfilter-persistent save`. |

## Root cause

rainbow-road's onboard Intel NIC (`eno1`, `e1000e` driver) can get stuck in a
state where the link shows up but nothing is received. A warm reboot doesn't
clear it; only removing power does. Confidence: high that this is what kept
rainbow-road isolated after the reboot (zero RX with a good cable, switch and
peers, and the same symptoms as June). Why the NIC gets stuck is not known.

It isn't known whether the same NIC problem caused the original outage before
the reboot, or whether the reboot set it off.

## Contributing factors

- **One way in from home.** rainbow-road is the only node with a connection to
  the home network (Wi-Fi, 192.168.5.100), and it holds the NAT rules that
  forward home traffic into the lab. When it's cut off from the lab network,
  every service is unreachable from home, even though the other four nodes
  were healthy.
- **Tailscale likely went down too.** Tailscale couldn't reach any server
  either. The subnet router, Pyrogeddon (10.11.1.11), is likely on
  rainbow-road, though that isn't confirmed. If so, it's a second single point
  of failure on the same node.
- **No outside monitoring.** The outage was found by trying to use the lab, so
  there's no record of when it started or what failed first.
- **NAT rules not fully saved.** The Dec 20 hand-written DNS forwards weren't
  persisted, so the reboot dropped them and they had to be redone afterwards.
- **Same-node services.** luigi (DNS) and goomba run on rainbow-road, so they
  were cut off from the rest of the lab too.
- **Known gremlin, no runbook.** The June incident had the same fix, but it
  wasn't written down, so cables and the switch were checked first again.

## What went well

- The other four nodes kept quorum, so nothing on them needed fixing.
- Checking from sherbert-land quickly showed the problem was only rainbow-road.
- The cable tester and switch check ruled out the cheap suspects.
- The June notes made the match, and the fix, quick once found.

## Action items

- [ ] Give peach-beach a home-network connection at 192.168.5.101 as a
  failover, so the lab is still reachable from home if rainbow-road drops out.
  (Austin)
- [ ] Find which node Pyrogeddon runs on. If it's rainbow-road, move it to
  another node, and consider a second Tailscale subnet router on a different
  node. (Austin)
- [ ] Set up outside monitoring with Uptime Kuma (task "Set up Uptime Kuma to
  watch the homelab", in progress). If it's practical, alert when
  rainbow-road's `eno1` RX stops increasing or its link drops to 10 Mb/s.
  (Austin)
- [ ] Confirm the four DNS forwards on rainbow-road are back and saved with
  `netfilter-persistent save`. (Austin)
- [ ] Move rainbow-road's NAT rules into this repo so a reboot or rebuild
  restores them (task "Manage rainbow-road port forwards from mono"). (Austin)
- [ ] Add a runbook line: if rainbow-road is isolated after a reboot, cold boot
  it (pull the power for a minute) before checking cables or the switch.
  (Austin)
- [ ] Look for a lasting fix for the `e1000e` hang, such as BIOS or NIC
  firmware updates, known `e1000e` driver issues and offload settings, or a
  separate NIC. Not fixed yet. (Austin)
- [ ] Fix the 21000-21999 forward if those ports still matter: the DNAT rule
  matches UDP on `eno1`, but the FORWARD rule allows TCP. It looks like an
  older leftover. (Austin)

## Open questions

- Which node does Pyrogeddon run on?
- When did the lab first become unreachable, and was the NIC already stuck
  before the reboot?
- What gets the `e1000e` NIC stuck, and why does only a power pull clear it?
- Did anything outside the lab notice? For example, did mail through lakitu
  to parakarry queue up, or did home devices using 192.168.5.100 for DNS fail?
