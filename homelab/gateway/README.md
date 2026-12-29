# Lab gateway

How the lab (10.11.0.0/22) reaches the home network and the internet, and how
the home network reaches into the lab. Today rainbow-road does this alone; the
goal is for Peach Beach to take over when rainbow-road drops out, as it did on
Dec 21 and Dec 23 (see [the postmortem](../postmortem/2026-12-21-rainbow-road-nic.md)).

```
nodes/<hostname>.env   Per node: HOME_IFACE, the port facing the home network
gateway.env            Shared: lab bridge, home address (192.168.5.100)
forwards               Home-to-lab port forwards, one per line
home0.link             Names each node's USB adapter home0
nat/                   Script and systemd unit that load the NAT rules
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
