# kc0vfe.net, Austin's callsign domain for mail. Bought by hand on Porkbun;
# terraform/domains points its name servers here.
resource "aws_route53_zone" "kc0vfe" {
  name    = "kc0vfe.net"
  comment = "Mail domain; records in homelab/lakitu, DKIM from Stalwart"

  lifecycle {
    prevent_destroy = true
  }
}

locals {
  # Zones that CI and Stalwart may change records in.
  mail_zone_arns = [data.aws_route53_zone.main.arn, aws_route53_zone.kc0vfe.arn]
}

output "kc0vfe_zone_id" {
  value = aws_route53_zone.kc0vfe.zone_id
}

output "kc0vfe_name_servers" {
  value = aws_route53_zone.kc0vfe.name_servers
}
