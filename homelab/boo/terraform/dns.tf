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

# For a public status page. Caddy serves this name too.
resource "aws_route53_record" "status" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "status.rwhq.net"
  type    = "CNAME"
  ttl     = 300
  records = [aws_route53_record.boo.fqdn]
}
