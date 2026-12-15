# kc0vfe.net mail, the same as rwhq.net's: MX to lakitu, SPF allows only
# lakitu's sending IP, DMARC reports only. Stalwart publishes DKIM.
# The zone is made in terraform/bootstrap.

data "aws_route53_zone" "kc0vfe" {
  name = "kc0vfe.net"
}

resource "aws_route53_record" "kc0vfe_mx" {
  zone_id = data.aws_route53_zone.kc0vfe.zone_id
  name    = "kc0vfe.net"
  type    = "MX"
  ttl     = 300
  records = ["10 ${aws_route53_record.mx.fqdn}."]
}

resource "aws_route53_record" "kc0vfe_spf" {
  zone_id = data.aws_route53_zone.kc0vfe.zone_id
  name    = "kc0vfe.net"
  type    = "TXT"
  ttl     = 300
  records = ["v=spf1 a:${aws_route53_record.out.fqdn} -all"]
}

resource "aws_route53_record" "kc0vfe_dmarc" {
  zone_id = data.aws_route53_zone.kc0vfe.zone_id
  name    = "_dmarc.kc0vfe.net"
  type    = "TXT"
  ttl     = 300
  records = ["v=DMARC1; p=none; rua=mailto:postmaster@kc0vfe.net"]
}

# Senders that check TLS report failures here.
resource "aws_route53_record" "kc0vfe_tlsrpt" {
  zone_id = data.aws_route53_zone.kc0vfe.zone_id
  name    = "_smtp._tls.kc0vfe.net"
  type    = "TXT"
  ttl     = 300
  records = ["v=TLSRPTv1; rua=mailto:postmaster@kc0vfe.net"]
}
