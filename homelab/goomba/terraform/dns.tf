# Public DNS for lab names: goomba.lab.rwhq.net and *.lab.rwhq.net -> home
# IP, where rainbow-road forwards 80 and 443 to Nginx Proxy Manager
# (cheep-cheep, 10.11.0.66). At home, luigi answers lab.rwhq.net itself (see
# homelab/luigi/dnsmasq.d), so these only matter from outside.
#
# The rwhq.net zone is managed by the Pulumi stack in infra/.

data "aws_route53_zone" "rwhq" {
  name = "rwhq.net"
}

# The home IP is kept by hand in 1Password for now: a Password item whose
# password field is the IP. It's sensitive, so plans (and the plan comment on
# PRs) don't show it.
#
# Later a daemon may keep this record up to date instead. When that happens,
# drop this item and either remove the record from Terraform or add
# lifecycle { ignore_changes = [records] }, so the two don't fight.
data "onepassword_item" "home_ip" {
  vault = local.secrets_vault
  title = "home-public-ip"
}

resource "aws_route53_record" "goomba" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "goomba.lab.rwhq.net"
  type    = "A"
  ttl     = 300
  records = [data.onepassword_item.home_ip.password]
}

# Lets NPM get Let's Encrypt certs (HTTP-01) for any lab name, such as
# cheepcheep.lab.rwhq.net. Named records like goomba still win over this.
resource "aws_route53_record" "lab_wildcard" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "*.lab.rwhq.net"
  type    = "A"
  ttl     = 300
  records = [data.onepassword_item.home_ip.password]
}
