# lakitu

The public face of the mail server. A small DigitalOcean droplet that takes mail
and web traffic for rwhq.net and passes it to parakarry over the tailnet.

- **Reserved IP** (`mx.rwhq.net`): takes mail and web in. It survives rebuilds.
- **Droplet's own IP** (`out.rwhq.net`): sends mail. DigitalOcean only gives this
  IP reverse DNS, taken from the droplet's name, so the droplet is named
  `out.rwhq.net`.

This first step only makes the droplet, its IPs, the firewall and the two DNS
names. HAProxy and Postfix come next, and no MX record moves until the end.
The name lakitu is a placeholder and easy to change.

## Before merging

1. Apply `terraform/bootstrap` by hand, so CI may write `mx.` and `out.` records.
2. In the Homelab vault, add an item `digitalocean` with a `credential` field
   holding a DigitalOcean API token with write access.
3. In the secrets vault, add a password item `lakitu-tailscale-authkey` holding
   a one-time, pre-approved Tailscale auth key tagged `tag:lakitu`.
4. In the Tailscale policy, let `tag:ci` own `tag:lakitu`. Deploys will later
   need `tag:ci` to reach `tag:lakitu:22`.

Cost: about $6 a month for the droplet. The Reserved IP is free while assigned.
Region is `nyc3` in `main.tf`.
