# Off-site copies of parakarry's mail. Stalwart writes an encrypted backup
# here every night (homelab/parakarry/BACKUPS.md).
resource "aws_s3_bucket" "mail_backups" {
  bucket_prefix = "parakarry-mail-backups-"

  lifecycle {
    prevent_destroy = true
  }
}

resource "aws_s3_bucket_public_access_block" "mail_backups" {
  bucket                  = aws_s3_bucket.mail_backups.id
  block_public_acls       = true
  block_public_policy     = true
  ignore_public_acls      = true
  restrict_public_buckets = true
}

resource "aws_s3_bucket_server_side_encryption_configuration" "mail_backups" {
  bucket = aws_s3_bucket.mail_backups.id
  rule {
    apply_server_side_encryption_by_default {
      sse_algorithm = "AES256"
    }
  }
}

# Stalwart can only add objects, but adding can overwrite, so keep old versions.
resource "aws_s3_bucket_versioning" "mail_backups" {
  bucket = aws_s3_bucket.mail_backups.id
  versioning_configuration {
    status = "Enabled"
  }
}

# Every backup is complete on its own, so dropping old ones by age is safe.
resource "aws_s3_bucket_lifecycle_configuration" "mail_backups" {
  bucket = aws_s3_bucket.mail_backups.id

  rule {
    id     = "keep-30-days"
    status = "Enabled"

    filter {}

    expiration {
      days = 30
    }

    noncurrent_version_expiration {
      noncurrent_days = 14
    }

    abort_incomplete_multipart_upload {
      days_after_initiation = 7
    }
  }

  # Removes the delete markers the rule above leaves behind.
  rule {
    id     = "clean-up-delete-markers"
    status = "Enabled"

    filter {}

    expiration {
      expired_object_delete_marker = true
    }
  }

  depends_on = [aws_s3_bucket_versioning.mail_backups]
}

# Stalwart only ever uploads; it never reads, lists or deletes backups.
# Its access key is made by hand and kept in 1Password (homelab/parakarry/BACKUPS.md).
resource "aws_iam_user" "mail_backups" {
  name = "parakarry-mail-backup"
}

data "aws_iam_policy_document" "mail_backups" {
  statement {
    sid       = "UploadBackups"
    actions   = ["s3:PutObject", "s3:AbortMultipartUpload"]
    resources = ["${aws_s3_bucket.mail_backups.arn}/parakarry/*"]
  }
}

resource "aws_iam_user_policy" "mail_backups" {
  name   = "upload-mail-backups"
  user   = aws_iam_user.mail_backups.name
  policy = data.aws_iam_policy_document.mail_backups.json
}

output "mail_backups_bucket" {
  description = "Bucket for parakarry's mail backups; goes in the parakarry-backup-s3 1Password item."
  value       = aws_s3_bucket.mail_backups.id
}
