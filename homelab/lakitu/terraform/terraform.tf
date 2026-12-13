terraform {
  required_providers {
    digitalocean = {
      source  = "digitalocean/digitalocean"
      version = "~> 2.0"
    }

    onepassword = {
      source  = "1password/onepassword"
      version = "~> 3.3.1"
    }

    aws = {
      source  = "hashicorp/aws"
      version = "~> 5.92"
    }
  }

  required_version = ">= 1.15"

  backend "s3" {
    key    = "lab/lakitu/terraform.tfstate"
    region = "us-east-1"

    # S3-native state locking, as in the other stacks.
    use_lockfile = true
  }
}

provider "digitalocean" {} # DIGITALOCEAN_TOKEN from .env.tpl

provider "onepassword" {} # Use environment variable

# Same credentials as the state backend (the CI plan/apply roles).
provider "aws" {
  region = "us-east-1"
}
