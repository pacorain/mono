terraform {
  required_providers {
    tailscale = {
      source  = "tailscale/tailscale"
      version = "~> 0.29"
    }
  }

  required_version = ">= 1.15"

  backend "s3" {
    key    = "lab/tailnet/terraform.tfstate"
    region = "us-east-1"

    # S3-native state locking (writes a .tflock object next to the state).
    # CI plan jobs run with -lock=false because the plan role is read-only;
    # apply takes the lock.
    use_lockfile = true
  }
}

# Federated identity from TAILSCALE_OAUTH_CLIENT_ID and TAILSCALE_AUDIENCE;
# the provider fetches the GitHub Actions OIDC token itself.
provider "tailscale" {}
