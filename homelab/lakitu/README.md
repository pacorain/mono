# lakitu

The public face of the mail server. A small DigitalOcean droplet that takes mail
and web traffic for rwhq.net and passes it to parakarry over the tailnet.

- **Reserved IP** (`mx.rwhq.net`): takes mail and web in. It survives rebuilds.
- **Droplet's own IP** (`out.rwhq.net`): sends mail. DigitalOcean only gives this
  IP reverse DNS, taken from the droplet's name, so the droplet is named
  `out.rwhq.net`.
- **HAProxy** passes ports 25, 465, 587, 993 and 443 to parakarry's relay
  listeners (25, 10465, 10587, 10993, 10443) with PROXY protocol v2, so
  Stalwart sees the real client IP. TLS ends at Stalwart.
- **Postfix** listens on 2525 for parakarry only and sends mail out as
  `out.rwhq.net`. Port 2525 is closed on the public side. If a recipient's server
  isn't taking mail, Postfix keeps retrying for 5 days, tells the sender after
  4 hours that the message is still waiting, and bounces it after the 5 days.

Config lives in `deploy/`; CI checks it on every PR and deploys it over the
tailnet after apply.

`terraform/mail_dns.tf` publishes rwhq.net's MX (to `mx.rwhq.net`), SPF
(only `out.rwhq.net` may send) and DMARC (`p=none`, reports to
`postmaster@rwhq.net`, which the catch-all delivers to Austin). Other domains
move over one at a time later.
The name lakitu is a placeholder and easy to change.

Cost: about $6 a month for the droplet. The Reserved IP is free while assigned.
Region is `nyc3` in `main.tf`.
