terraform {
  required_providers {
    aws = {
      source  = "hashicorp/aws"
      version = "~> 5.92"
    }
    porkbun = {
      source  = "jianyuan/porkbun"
      version = "~> 0.4.0"
    }
  }

  required_version = ">= 1.15"

  backend "s3" {
    key          = "domains/terraform.tfstate"
    region       = "us-east-1"
    use_lockfile = true
  }
}

provider "aws" {
  region = "us-east-1"
}

# Key and secret come from PORKBUN_API_KEY and PORKBUN_SECRET_KEY,
# loaded from the 1Password Environment in the Domains workflow.
provider "porkbun" {}
