# Lab gateway

How the lab (10.11.0.0/22) reaches the home network and the internet, and how
the home network reaches into the lab. Today rainbow-road does this alone; the
goal is for Peach Beach to take over when rainbow-road drops out, as it did on
Dec 21 and Dec 23 (see [the postmortem](../postmortem/2026-12-21-rainbow-road-nic.md)).

```
nodes/<hostname>.env   Per node: HOME_IFACE, the port facing the home network
gateway.env            Shared: lab bridge, home address (192.168.5.100)
forwards               Home-to-lab port forwards, one per line
nat/                   Script and systemd unit that load the NAT rules
install.sh             Installs it on a node, by hand, as root
```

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

## Installing on rainbow-road

On rainbow-road, as root:

```sh
iptables-save > /root/iptables-before-lab-gateway.txt
curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway/install.sh | sh
iptables -t nat -S LABGW-PRE     # five DNAT lines
```

Check from home: `dig @192.168.5.100 parakarry.lab.rwhq.net` and open
`https://goomba.lab.rwhq.net/healthz`. Then remove the old hand-written rules
(the `-i wlp2s0` DNAT lines in PREROUTING, the MASQUERADE in POSTROUTING and
the FORWARD lines; `iptables -t nat -S` and `iptables -S FORWARD` list them)
and save with `netfilter-persistent save`, so only the `LABGW` chains are left.
To undo, `iptables-restore < /root/iptables-before-lab-gateway.txt` and
`systemctl disable --now lab-gateway-nat`.
