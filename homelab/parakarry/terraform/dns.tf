# Public DNS for the mail server's name: mail.rwhq.net -> home IP, where the
# router forwards 443 to Nginx Proxy Manager (cheep-cheep), which passes it to
# Stalwart's web admin and JMAP on 10.11.0.73:8080. Nothing else is forwarded
# yet, so SMTP and IMAP aren't reachable from outside. At home, luigi answers
# this name itself and points it at NPM (see homelab/luigi/dnsmasq.d).
#
# Mail addresses stay @rwhq.net; this is only the server's own name. No MX
# record yet: that comes when parakarry is ready to take mail from outside.
#
# Same pattern as homelab/goomba/terraform/dns.tf. The rwhq.net zone is
# managed by the Pulumi stack in infra/.

data "aws_route53_zone" "rwhq" {
  name = "rwhq.net"
}

# The home IP, kept by hand in 1Password (a Password item whose password field
# is the IP). Sensitive, so plans and the plan comment on PRs don't show it.
data "onepassword_item" "home_ip" {
  vault = local.secrets_vault
  title = "home-public-ip"
}

resource "aws_route53_record" "mail" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "mail.rwhq.net"
  type    = "A"
  ttl     = 300
  records = [data.onepassword_item.home_ip.password]
}
