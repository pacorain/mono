# Lab gateway

How the lab (10.11.0.0/22) reaches the home network and the internet, and how
the home network reaches into the lab. Today rainbow-road does this alone; the
goal is for Peach Beach to take over when rainbow-road drops out, as it did on
Dec 21 and Dec 23 (see [the postmortem](../postmortem/2026-12-21-rainbow-road-nic.md)).

```
nodes/<hostname>.env   Per node: HOME_IFACE (port facing home), keepalived priority
gateway.env            Shared: gateway addresses, the eero, the nodes' lab addresses
forwards               Home-to-lab port forwards, one per line
home0.link             Names each node's USB adapter home0
nat/                   Script and systemd unit that load the NAT rules
keepalived/            keepalived config template and its health check
install.sh             Installs it on a node, by hand, as root
```

## The home port

Each gateway node needs its own way onto the home network. The plan is a USB
ethernet adapter (Acer 2.5 Gb/s) on each node, cabled to the eero node on top
of the lab, with `eno1` staying on the lab switch. A `.link` file names the
adapter `home0` on both nodes, so no MAC address lives in this repo.

Until the adapters arrive, Wi-Fi works: set `HOME_IFACE` to the node's Wi-Fi
port (`wlp2s0` on rainbow-road; `iw dev` shows Peach Beach's, if it has one)
and skip the adapter steps. Moving to the adapter later is a change to
`HOME_IFACE` in `nodes/<hostname>.env`, moving the address in
`/etc/network/interfaces`, and running the installer again. Once a node is on
its adapter, turn its Wi-Fi off, since two ports on the same home subnet
confuse routing.

## NAT and port forwards

`lab-gateway-nat` loads the rules into chains of its own (`LABGW-PRE`,
`LABGW-POST`, `LABGW-FWD`) and leaves every other rule alone, so it can run
next to `netfilter-persistent` and the Proxmox firewall. A systemd unit loads
them on every boot, so a reboot can't drop them as it did on Dec 21.

It loads:

- MASQUERADE for everything leaving through `HOME_IFACE`.
- The lab out to home and back (replies only).
- Each line of `forwards`, for traffic sent to `192.168.5.100` on
  `HOME_IFACE`.

Two changes from the hand-written rules on rainbow-road (Dec 20):

- **80, 443 and 81 now only match 192.168.5.100.** Before, they matched any
  address on `wlp2s0`. Today that's the same thing; with two gateway nodes it
  keeps the backup's own address (192.168.5.101) out of it.
- **21000-21999 is left out.** It matched UDP arriving on `eno1`, which is a
  bridge port, so it most likely never matched anything (the FORWARD rule was
  TCP). Add a line to `forwards` if those ports still matter.

To change a forward, edit `forwards` and run the installer again on each
gateway node. The task "Manage rainbow-road port forwards from mono" can reuse
this file and script to deploy from CI.

## Starting on Wi-Fi

Until the adapters arrive, both nodes use their Intel Wi-Fi (`iwlwifi`, port
`wlp2s0`). The firmware comes with `pve-firmware`, so only `wpasupplicant` and
a config are needed. rainbow-road already has this; for Peach Beach:

1. Install the tools while Peach Beach still reaches the internet through the
   lab: `apt install wpasupplicant iw`.
2. Copy `/etc/wpa_supplicant/wpa_supplicant.conf` from rainbow-road to the
   same path on Peach Beach (it holds the Wi-Fi password, so it stays on the
   hosts), then `chmod 600` it.
3. In `/etc/network/interfaces`, add the port like rainbow-road's, and delete
   the `gateway 10.11.0.1` line under `vmbr0` (DHCP gives the eero as the
   default gateway, and Peach Beach will hold 10.11.0.1 itself later):

   ```
   auto wlp2s0
   iface wlp2s0 inet dhcp
           wpa-conf /etc/wpa_supplicant/wpa_supplicant.conf
           post-up iw dev wlp2s0 set power_save off
   ```

   Then `ifreload -a`.
4. In the eero app, reserve `192.168.5.101` for Peach Beach, then
   `ifdown wlp2s0; ifup wlp2s0` to pick it up.
5. Check: `ip -4 addr show wlp2s0` shows 192.168.5.101; `ip route` shows the
   default via the eero on `wlp2s0` (if that isn't 192.168.4.1, change
   `HOME_GW` in `gateway.env`); `ping -c3 9.9.9.9` and `ping -c3 10.11.0.67`
   both answer.

Add the same `post-up` line to rainbow-road's `wlp2s0` stanza, so a dozing
Wi-Fi card doesn't look like an outage. Then load the NAT rules on
rainbow-road (steps 7, 10 and 11 below, with `wlp2s0` in place of `home0`).

## Wiring the adapters, at the desk

Have a screen and keyboard on rainbow-road. Don't warm-reboot rainbow-road
for any of this (that's what sticks `eno1`); everything below works without a
reboot. The eero needs a free port per adapter; with only one free port, a
small unmanaged switch between the eero and both adapters works.

### Peach Beach first

1. Plug the adapter into a USB 3 (blue) port and cable it to the eero.
   `ip -br link` shows a new `enx…` port (the name is its MAC). Check
   `ethtool -i enx… | head -1` says `r8152` (`cdc_ncm` also works, slower) and
   `ethtool enx… | grep -E 'Speed|Link'` shows 1000 or 2500 and `yes`.
2. Name it `home0`: copy `home0.link` to `/etc/systemd/network/10-home0.link`
   and set `MACAddress` from `cat /sys/class/net/enx…/address`. Run
   `update-initramfs -u`, then unplug and replug the adapter. `ip -br link`
   should now show `home0`.
3. In the eero app, find the new device by its MAC and reserve `192.168.5.101`
   for it.
4. In `/etc/network/interfaces`, add the port and drop the lab gateway, since
   Peach Beach will hold 10.11.0.1 itself later:

   ```
   auto home0
   iface home0 inet static
           address 192.168.5.101/22
           gateway 192.168.4.1
   ```

   (use the gateway rainbow-road has in `ip route` if it isn't 192.168.4.1)
   and delete the `gateway 10.11.0.1` line under `vmbr0`. Then `ifreload -a`.
5. Check: `ip route` shows `default via 192.168.4.1 dev home0`;
   `ping -c3 9.9.9.9` and `ping -c3 10.11.0.67` both answer; `pvecm status`
   is still quorate.

### Then rainbow-road

6. Plug in and name the adapter as in steps 1 and 2. Nothing uses it yet.
7. Load the NAT rules from mono (they wait on `home0`; the hand-written rules
   keep working on `wlp2s0` until the switch):

   ```sh
   iptables-save > /root/iptables-before-lab-gateway.txt
   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway/install.sh | sh
   iptables -t nat -S LABGW-PRE     # five DNAT lines on home0
   ```

8. Switch: move `192.168.5.100/22` and the default gateway from `wlp2s0` to a
   `home0` stanza like step 4 (wherever they're set today), and stop bringing
   up the Wi-Fi (comment out its `auto` line). Then
   `ifdown wlp2s0; ifreload -a`. Anything over Wi-Fi or the tailnet drops for
   a few seconds.
9. In the eero app, move the 192.168.5.100 reservation and the port forwards
   to the new wired device. eero ties both to a device, not the address, so
   home-to-lab traffic may not arrive until this is done.
10. Check: `ip route` shows `default via 192.168.4.1 dev home0`; from a lab
    container, `ping -c3 9.9.9.9`; from home, `dig @192.168.5.100
    parakarry.lab.rwhq.net`; from a phone off Wi-Fi,
    `https://goomba.lab.rwhq.net/healthz`.
11. Clean up: delete the old hand-written rules (the `-i wlp2s0` DNAT lines in
    PREROUTING, the MASQUERADE in POSTROUTING and the FORWARD lines;
    `iptables -t nat -S` and `iptables -S FORWARD` list them) and run
    `netfilter-persistent save`.

To undo before step 11: put `192.168.5.100` back on `wlp2s0`, `ifreload -a`,
and the hand-written rules take over again. After it,
`iptables-restore < /root/iptables-before-lab-gateway.txt` brings them back.

## Failover with keepalived

Do this after both adapters are wired (above). rainbow-road and Peach Beach
both run keepalived. Whichever is active holds both gateway addresses:

- `10.11.0.1` on `vmbr0`, the gateway every lab device already uses.
- `192.168.5.100` on the home port (`HOME_IFACE`), where the eero forwards to
  and home devices send DNS.

rainbow-road (priority 150) holds them normally. Peach Beach (100) takes them
within a few seconds when it stops hearing rainbow-road. Nothing in the lab
needs a new gateway.

- **One VRRP instance, heard on the lab switch.** Both addresses move
  together. keepalived announces each address with gratuitous ARP when it
  moves, and again every minute.
- **Health check** (`lab-gateway-check`, every 5 s, 3 failures in a row): fails
  when the lab port's RX counter stops moving, when no other node answers on
  `vmbr0`, or when the eero doesn't answer on the home port. A failing node gives up
  both addresses and stops announcing. This matters on rainbow-road: on Dec 21
  and 23 its home side was fine while `eno1` received nothing, so without the
  check it would keep 192.168.5.100 and send home traffic into the stuck card.
- **Taking back:** after a reboot, rainbow-road waits 2 minutes (and 30 s of
  good checks) before taking the addresses back from Peach Beach.
- **NAT on both:** `lab-gateway-nat` loads the same rules on both nodes all the
  time. On the backup they match nothing, since the addresses aren't there.

What to expect:

- **Open connections drop** when the addresses move, because the NAT state
  lives on the old node. Clients reconnect; lakitu queues mail meanwhile.
- **If VRRP can't get through** (Proxmox firewall on, or multicast blocked),
  both nodes would claim the addresses. Step 5 below checks this before Peach
  Beach is given anything to take. If the firewall is on
  (`pve-firewall status`), allow protocol 112 (VRRP) on `vmbr0`.
- **If both checks fail** (the eero rebooting, or the lab switch down), neither
  node holds the gateway until one passes again. The lab still talks to itself.
- **On Wi-Fi**, the address moves to Peach Beach's Wi-Fi MAC. Most access
  points accept that from the gratuitous ARP, but if home devices can't reach
  192.168.5.100 after a failover, the eero is holding on to the old MAC. A
  Wi-Fi blip of 15 s or more also counts as a failure and moves the addresses.
  Turning off Wi-Fi power saving (`iw dev <port> set power_save off`) helps.
- **SSH to 10.11.0.1** lands on whichever node is active, so after a failover
  your SSH client will warn about a changed host key. Use the nodes' own
  addresses for SSH.

### Why rainbow-road needs new addresses of its own

`10.11.0.1` is rainbow-road's own address today (corosync uses it, and so does
the Proxmox UI), and `192.168.5.100` is its own home address. A node's own
address can't move: if rainbow-road's home port dropped while `eno1` was fine,
Peach Beach would add `10.11.0.1` while rainbow-road still answered on it, and
the lab would have two gateways. So rainbow-road gets new addresses
(`10.11.0.6` in the lab and `192.168.5.102` at home in the steps below; check
they're free first), and keepalived alone owns the gateway addresses. The
installer refuses to start keepalived while either address is still static on
the node.

The Proxmox UI and API at `10.11.0.1:8006` keep working: whichever node is
active answers, and any node can manage the cluster. If you pick other
addresses, change `LAB_NODES` in `gateway.env`.

### Steps, in order

Do steps 1 to 3 at the desk, with a screen and keyboard on rainbow-road.

1. **Check the cluster first.** `pvecm status` on rainbow-road: quorate, 5
   votes. Check `ping -c2 10.11.0.6` and `ping -c2 192.168.5.102` get no
   answer, and that the eero app shows no device on 192.168.5.102.
2. **Move corosync to rainbow-road's new address.**
   - `ip addr add 10.11.0.6/22 dev vmbr0` on rainbow-road.
   - On every node, change rainbow-road's line in `/etc/hosts` to `10.11.0.6`.
   - Copy `/etc/pve/corosync.conf` to `/root/corosync.conf.bak` and to
     `/root/corosync.conf.new`. In the new one, set rainbow-road's
     `ring0_addr` to `10.11.0.6` and add one to `config_version`. Copy it back
     over `/etc/pve/corosync.conf`, then `systemctl restart corosync` on
     rainbow-road.
   - `corosync-cfgtool -s` shows every node connected and `pvecm status` shows
     5 votes. If not, copy the `.bak` back and restart corosync again.
3. **Hand the gateway addresses to keepalived on rainbow-road.**
   `apt install keepalived` (it starts with no config and does nothing), then
   write its config without starting it:
   `curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway/install.sh | sh -s -- --no-start`.
   In `/etc/network/interfaces`, set `vmbr0` to `10.11.0.6/22`, and change the
   home port from `dhcp` to `static` with `address 192.168.5.102/22` and
   `gateway 192.168.4.1` (keep its `wpa-conf` and `post-up` lines). Leave
   rainbow-road's 192.168.5.100 reservation in the eero app as it is: it keeps
   the eero from giving that address to another device, and the port forwards
   stay pointed at it. Then `ifreload -a && systemctl restart keepalived`.
   The lab has no gateway for a few seconds. `ip -4 addr` should show both
   gateway addresses back, and `journalctl -u keepalived` "Entering MASTER
   STATE".
4. **Check from home:** `dig @192.168.5.100 parakarry.lab.rwhq.net`, and
   `https://goomba.lab.rwhq.net/healthz` from a phone off Wi-Fi. If goomba
   doesn't load, look at where the eero's forward points now that
   192.168.5.100 is a second address on the adapter.
5. **Peach Beach.** `apt install keepalived`, then run the installer there.
   `journalctl -u keepalived` should say "Entering BACKUP STATE", and
   `tcpdump -ni vmbr0 vrrp` should show rainbow-road's announcements every
   second. If it says MASTER while rainbow-road is up, stop keepalived on Peach
   Beach (`systemctl disable --now keepalived`): VRRP isn't getting through.
6. **Test a failover.** On rainbow-road, `systemctl stop keepalived`. Within a
   few seconds Peach Beach should hold both addresses. From a lab container,
   `ping -c3 9.9.9.9`; from home, repeat step 4. Then
   `systemctl start keepalived` on rainbow-road; it takes the addresses back
   after 2 minutes.

### Not covered here

- **Tailscale.** If Pyrogeddon (10.11.1.11) runs on rainbow-road, the tailnet
  still loses the lab when rainbow-road drops out. Moving it, or a second
  subnet router, is a separate step.
- **boo** (draft PRs 51 and 52). The `rainbow-road` ping monitor at
  `10.11.0.1` becomes "the gateway", and rainbow-road's own address
  (`10.11.0.6`) needs a monitor and a place in the heartbeat's `PEERS`.
