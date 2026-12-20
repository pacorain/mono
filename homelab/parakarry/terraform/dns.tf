# mail.rwhq.net points at lakitu (mx.rwhq.net), which passes mail and HTTPS
# to Stalwart over the tailnet. At home, luigi answers it with parakarry's LAN IP.

data "aws_route53_zone" "rwhq" {
  name = "rwhq.net"
}

resource "aws_route53_record" "mail" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "mail.rwhq.net"
  type    = "CNAME"
  ttl     = 300
  records = ["mx.rwhq.net"]
}
