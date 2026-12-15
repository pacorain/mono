# goombario.lab.rwhq.net -> home IP, where the router forwards 443 to Nginx
# Proxy Manager, as for goomba. At home, luigi answers the name itself.

data "aws_route53_zone" "rwhq" {
  name = "rwhq.net"
}

data "onepassword_item" "home_ip" {
  vault = local.secrets_vault
  title = "home-public-ip"
}

resource "aws_route53_record" "goombario" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "goombario.lab.rwhq.net"
  type    = "A"
  ttl     = 300
  records = [data.onepassword_item.home_ip.password]
}
