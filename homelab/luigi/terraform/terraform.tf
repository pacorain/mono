terraform {
  required_providers {
    proxmox = {
      source  = "bpg/proxmox"
      version = "~> 0.111.0"
    }

    onepassword = {
      source  = "1password/onepassword"
      version = "~> 3.3.1"
    }
  }

  required_version = ">= 1.15"

  backend "s3" {
    key    = "lab/luigi/terraform.tfstate"
    region = "us-east-1"

    # S3-native state locking (writes a .tflock object next to the state).
    # CI plan jobs run with -lock=false because the plan role is read-only;
    # apply takes the lock.
    use_lockfile = true
  }
}

provider "proxmox" {
  insecure = true
}

provider "onepassword" {} # Use environment variable

locals {
  pool = "terraform"

  # rainbow-road's bridge on the home network (192.168.4.0/22). luigi
  # gets its address there by DHCP, reserved on the router by this MAC.
  home_bridge = "vmbr1"
  home_mac    = "02:4C:55:49:47:49" # "LUIGI", locally administered
}
