# rwhq.net mail: MX to lakitu, SPF allows only lakitu's sending IP,
# DMARC reports only (p=none) until delivery looks right.

resource "aws_route53_record" "rwhq_mx" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "rwhq.net"
  type    = "MX"
  ttl     = 300
  records = ["10 ${aws_route53_record.mx.fqdn}."]
}

resource "aws_route53_record" "rwhq_spf" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "rwhq.net"
  type    = "TXT"
  ttl     = 300
  records = ["v=spf1 a:${aws_route53_record.out.fqdn} -all"]
}

# Receivers also check SPF for the HELO name, which is out.rwhq.net.
resource "aws_route53_record" "out_spf" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "out.rwhq.net"
  type    = "TXT"
  ttl     = 300
  records = ["v=spf1 a -all"]
}

resource "aws_route53_record" "rwhq_dmarc" {
  zone_id = data.aws_route53_zone.rwhq.zone_id
  name    = "_dmarc.rwhq.net"
  type    = "TXT"
  ttl     = 300
  records = ["v=DMARC1; p=none; rua=mailto:postmaster@rwhq.net"]
}
