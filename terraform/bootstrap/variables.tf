variable "bucket_name" {
  type      = string
  sensitive = true
}

variable "github_repo" {
  type        = string
  description = "owner/repo allowed to assume the GitHub Actions role, e.g. pacorain/mono"
  default     = "pacorain/mono"
}

variable "github_environment" {
  type        = string
  description = "GitHub Environment that gates terraform apply (add required reviewers to it in repo settings)"
  default     = "production"
}

variable "domain_name" {
  type        = string
  description = "Route53 zone (from the infra/ Pulumi stack) whose lab.* records CI may manage"
  default     = "rwhq.net"
}
