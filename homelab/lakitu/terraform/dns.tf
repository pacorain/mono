# mx.rwhq.net takes mail in (Reserved IP). out.rwhq.net is the sending name:
# the droplet's own IP, whose PTR is out.rwhq.net. MX and SPF: mail_dns.tf.

data "aws_route53_zone" "rwhq" {
  name = "rwhq.net"
}

resource "aws_route53_record" "mx" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "mx.rwhq.net"
  type    = "A"
  ttl     = 300
  records = [digitalocean_reserved_ip.lakitu.ip_address]
}

resource "aws_route53_record" "out" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "out.rwhq.net"
  type    = "A"
  ttl     = 300
  records = [digitalocean_droplet.lakitu.ipv4_address]
}
