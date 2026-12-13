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

Cost: about $6 a month for the droplet. The Reserved IP is free while assigned.
Region is `nyc3` in `main.tf`.
