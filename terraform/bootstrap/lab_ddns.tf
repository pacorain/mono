# lab-ddns on the gateway nodes keeps the lab's public A records on the home
# IP (homelab/ddns). Its access key is made by hand and kept in 1Password.
resource "aws_iam_user" "lab_ddns" {
  name = "lab-ddns"
}

data "aws_iam_policy_document" "lab_ddns" {
  # Finds the zone's id by name. This action can't be limited to one zone.
  statement {
    sid       = "Route53FindZone"
    actions   = ["route53:ListHostedZonesByName"]
    resources = ["*"]
  }

  # UPSERT of these A records in rwhq.net, nothing else. \052 is the DNS
  # wildcard, written the way IAM compares it.
  statement {
    sid       = "Route53LabARecords"
    actions   = ["route53:ChangeResourceRecordSets"]
    resources = [data.aws_route53_zone.main.arn]

    condition {
      test     = "ForAllValues:StringEquals"
      variable = "route53:ChangeResourceRecordSetsNormalizedRecordNames"
      values = [
        "goomba.lab.${var.domain_name}",
        "\\052.lab.${var.domain_name}",
      ]
    }

    condition {
      test     = "ForAllValues:StringEquals"
      variable = "route53:ChangeResourceRecordSetsRecordTypes"
      values   = ["A"]
    }

    condition {
      test     = "ForAllValues:StringEquals"
      variable = "route53:ChangeResourceRecordSetsActions"
      values   = ["UPSERT"]
    }
  }
}

resource "aws_iam_user_policy" "lab_ddns" {
  name   = "route53-lab-a-records"
  user   = aws_iam_user.lab_ddns.name
  policy = data.aws_iam_policy_document.lab_ddns.json
}
