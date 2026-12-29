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

  # UPSERT of the *.lab A record in rwhq.net, nothing else. \052 is the
  # DNS wildcard, written the way IAM compares it.
  statement {
    sid       = "Route53LabARecords"
    actions   = ["route53:ChangeResourceRecordSets"]
    resources = [data.aws_route53_zone.main.arn]

    condition {
      test     = "ForAllValues:StringEquals"
      variable = "route53:ChangeResourceRecordSetsNormalizedRecordNames"
      values   = ["\\052.lab.${var.domain_name}"]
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

# ==========
# TPM sign-in (IAM Roles Anywhere)
#
# Gateway nodes sign in with a key held in their TPM and a certificate from
# the lab CA, instead of the access key above. Nothing here exists until the
# CA's certificate is committed at the path below (homelab/ddns/README.md).
# ==========

locals {
  lab_ca_path  = "${path.module}/../../homelab/ddns/rolesanywhere/lab-ca.pem"
  lab_ca_count = fileexists(local.lab_ca_path) ? 1 : 0
  # Certificate CNs allowed to update DNS.
  lab_ddns_nodes = ["rainbow-road", "peach-beach"]
}

resource "aws_rolesanywhere_trust_anchor" "lab" {
  count   = local.lab_ca_count
  name    = "lab-ca"
  enabled = true

  source {
    source_type = "CERTIFICATE_BUNDLE"
    source_data {
      x509_certificate_data = file(local.lab_ca_path)
    }
  }
}

data "aws_iam_policy_document" "lab_ddns_assume" {
  count = local.lab_ca_count

  statement {
    actions = ["sts:AssumeRole", "sts:TagSession", "sts:SetSourceIdentity"]

    principals {
      type        = "Service"
      identifiers = ["rolesanywhere.amazonaws.com"]
    }

    # Only certificates from the lab CA, and only the gateway nodes'.
    condition {
      test     = "ArnEquals"
      variable = "aws:SourceArn"
      values   = [aws_rolesanywhere_trust_anchor.lab[0].arn]
    }

    condition {
      test     = "StringEquals"
      variable = "aws:PrincipalTag/x509Subject/CN"
      values   = local.lab_ddns_nodes
    }
  }
}

resource "aws_iam_role" "lab_ddns" {
  count                = local.lab_ca_count
  name                 = "lab-ddns-tpm"
  assume_role_policy   = data.aws_iam_policy_document.lab_ddns_assume[0].json
  max_session_duration = 3600
}

# Same narrow policy as the access key's user.
resource "aws_iam_role_policy" "lab_ddns" {
  count  = local.lab_ca_count
  name   = "route53-lab-a-records"
  role   = aws_iam_role.lab_ddns[0].name
  policy = data.aws_iam_policy_document.lab_ddns.json
}

resource "aws_rolesanywhere_profile" "lab_ddns" {
  count            = local.lab_ca_count
  name             = "lab-ddns"
  enabled          = true
  role_arns        = [aws_iam_role.lab_ddns[0].arn]
  duration_seconds = 900
}

output "lab_ddns_rolesanywhere_env" {
  description = "Contents of /etc/lab-ddns/rolesanywhere.env on each gateway node."
  value = local.lab_ca_count == 0 ? null : join("\n", [
    "TRUST_ANCHOR_ARN=${aws_rolesanywhere_trust_anchor.lab[0].arn}",
    "PROFILE_ARN=${aws_rolesanywhere_profile.lab_ddns[0].arn}",
    "ROLE_ARN=${aws_iam_role.lab_ddns[0].arn}",
  ])
}
