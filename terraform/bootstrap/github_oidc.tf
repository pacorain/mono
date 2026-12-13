# GitHub Actions OIDC federation

# ==========
# OIDC Setup
# ==========

data "tls_certificate" "github" {
  url = "https://token.actions.githubusercontent.com/.well-known/openid-configuration"
}

resource "aws_iam_openid_connect_provider" "github" {
  url             = "https://token.actions.githubusercontent.com"
  client_id_list  = ["sts.amazonaws.com"]
  thumbprint_list = [data.tls_certificate.github.certificates[0].sha1_fingerprint]
}

# The zone itself lives in the infra/ Pulumi stack.
data "aws_route53_zone" "main" {
  name = var.domain_name
}

locals {
  # These don't take a zone ARN, so they need "*".
  route53_list_actions = [
    "route53:ListHostedZones",
    "route53:ListHostedZonesByName",
    "route53:GetChange",
  ]

  # These are limited to the one zone.
  route53_zone_read_actions = [
    "route53:GetHostedZone",
    "route53:ListResourceRecordSets",
    "route53:ListTagsForResource",
  ]
}

# ==========
# Plan role
# 
# Allows read-only access to AWS resources from anywhere in the repo for plan jobs.
# ==========

data "aws_iam_policy_document" "plan_assume" {
  statement {
    actions = ["sts:AssumeRoleWithWebIdentity"]
    effect  = "Allow"

    principals {
      type        = "Federated"
      identifiers = [aws_iam_openid_connect_provider.github.arn]
    }

    condition {
      test     = "StringEquals"
      variable = "token.actions.githubusercontent.com:aud"
      values   = ["sts.amazonaws.com"]
    }

    condition {
      test     = "StringLike"
      variable = "token.actions.githubusercontent.com:sub"
      values   = ["repo:${var.github_repo}:*"]
    }
  }
}

resource "aws_iam_role" "plan" {
  name               = "github-actions-terraform-plan"
  assume_role_policy = data.aws_iam_policy_document.plan_assume.json
}

data "aws_iam_policy_document" "plan_permissions" {
  statement {
    actions = [
      "s3:ListBucket",
      "s3:GetObject"
    ]
    resources = [
      aws_s3_bucket.terraform_state.arn,
      "${aws_s3_bucket.terraform_state.arn}/*"
    ]
  }

  # Lets plans read Route53 records (e.g. goomba.lab.rwhq.net).
  statement {
    sid       = "Route53List"
    actions   = local.route53_list_actions
    resources = ["*"]
  }

  statement {
    sid       = "Route53ZoneRead"
    actions   = local.route53_zone_read_actions
    resources = [data.aws_route53_zone.main.arn]
  }
}

resource "aws_iam_role_policy" "plan" {
  name   = "terraform-plan"
  role   = aws_iam_role.plan.id
  policy = sensitive(data.aws_iam_policy_document.plan_permissions.json)
}

# ==========
# Apply role
# ==========

data "aws_iam_policy_document" "apply_assume" {
  statement {
    actions = ["sts:AssumeRoleWithWebIdentity"]
    effect  = "Allow"

    principals {
      type        = "Federated"
      identifiers = [aws_iam_openid_connect_provider.github.arn]
    }

    condition {
      test     = "StringEquals"
      variable = "token.actions.githubusercontent.com:aud"
      values   = ["sts.amazonaws.com"]
    }

    condition {
      test     = "StringEquals"
      variable = "token.actions.githubusercontent.com:sub"
      values   = ["repo:${var.github_repo}:environment:${var.github_environment}"]
    }
  }
}

resource "aws_iam_role" "apply" {
  name               = "github-actions-terraform-apply"
  assume_role_policy = data.aws_iam_policy_document.apply_assume.json
}

data "aws_iam_policy_document" "apply_permissions" {
  statement {
    sid     = "TerraformStateBucket"
    effect  = "Allow"
    actions = ["s3:ListBucket", "s3:GetObject", "s3:PutObject", "s3:DeleteObject"]
    resources = [
      aws_s3_bucket.terraform_state.arn,
      "${aws_s3_bucket.terraform_state.arn}/*",
    ]
  }

  statement {
    sid       = "Route53List"
    effect    = "Allow"
    actions   = local.route53_list_actions
    resources = ["*"]
  }

  statement {
    sid       = "Route53ZoneRead"
    effect    = "Allow"
    actions   = local.route53_zone_read_actions
    resources = [data.aws_route53_zone.main.arn]
  }

  # Applies may only change records under lab.<domain>, plus the mail names:
  # mail.<domain> (parakarry), mx.<domain> and out.<domain> (lakitu).
  statement {
    sid       = "Route53LabRecords"
    effect    = "Allow"
    actions   = ["route53:ChangeResourceRecordSets"]
    resources = [data.aws_route53_zone.main.arn]

    condition {
      test     = "ForAllValues:StringLike"
      variable = "route53:ChangeResourceRecordSetsNormalizedRecordNames"
      values = [
        "lab.${var.domain_name}",
        "*.lab.${var.domain_name}",
        "mail.${var.domain_name}",
        "mx.${var.domain_name}",
        "out.${var.domain_name}",
      ]
    }
  }
}

resource "aws_iam_role_policy" "apply" {
  name   = "terraform-apply"
  role   = aws_iam_role.apply.id
  policy = sensitive(data.aws_iam_policy_document.apply_permissions.json)
}

# ==========
# Outputs
# ==========

output "plan_role_arn" {
  description = "role-to-assume for the plan job (read-only)."
  value       = aws_iam_role.plan.arn
}

output "apply_role_arn" {
  description = "role-to-assume for the apply job (read-write, env-gated)."
  value       = aws_iam_role.apply.arn
}
