# Stalwart on parakarry publishes its own ACME challenge and DKIM records
# (DKIM only for kc0vfe.net).
# Its access key is made by hand and kept in 1Password (homelab/parakarry/README.md).
resource "aws_iam_user" "stalwart_dns" {
  name = "parakarry-stalwart-dns"
}

data "aws_iam_policy_document" "stalwart_dns" {
  statement {
    sid       = "Route53List"
    actions   = local.route53_list_actions
    resources = ["*"]
  }

  statement {
    sid       = "Route53ZoneRead"
    actions   = local.route53_zone_read_actions
    resources = local.mail_zone_arns
  }

  # TXT records for certificate challenges and DKIM keys, nothing else.
  statement {
    sid       = "Route53ChallengeAndDkim"
    actions   = ["route53:ChangeResourceRecordSets"]
    resources = local.mail_zone_arns

    condition {
      test     = "ForAllValues:StringLike"
      variable = "route53:ChangeResourceRecordSetsNormalizedRecordNames"
      values = [
        "_acme-challenge.${var.domain_name}",
        "_acme-challenge.*.${var.domain_name}",
        "*._domainkey.${var.domain_name}",
        "*._domainkey.${aws_route53_zone.kc0vfe.name}",
      ]
    }

    condition {
      test     = "ForAllValues:StringEquals"
      variable = "route53:ChangeResourceRecordSetsRecordTypes"
      values   = ["TXT"]
    }
  }
}

resource "aws_iam_user_policy" "stalwart_dns" {
  name   = "route53-challenge-and-dkim"
  user   = aws_iam_user.stalwart_dns.name
  policy = data.aws_iam_policy_document.stalwart_dns.json
}
