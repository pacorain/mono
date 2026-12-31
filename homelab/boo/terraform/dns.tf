data "aws_route53_zone" "rwhq" {
  name = "rwhq.net"
}

resource "aws_route53_record" "boo" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "boo.rwhq.net"
  type    = "A"
  ttl     = 300
  records = [digitalocean_droplet.boo.ipv4_address]
}
