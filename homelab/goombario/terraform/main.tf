resource "proxmox_virtual_environment_container" "goombario" {
  description = "Mail MCP bridge for Claude (reads Stalwart on parakarry over JMAP)"

  pool_id   = local.pool
  node_name = "rainbow-road" # Same node as goomba, which has the template.

  unprivileged = true

  # systemd in Debian 13 needs nesting for its sandboxing, as on goomba.
  features {
    nesting = true
  }

  initialization {
    hostname = "goombario"
    ip_config {
      ipv4 {
        # Check it's free before applying.
        address = "10.11.0.74/22"
        gateway = "10.11.0.1"
      }
    }
    # luigi, which answers parakarry.lab.rwhq.net (the JMAP address).
    dns {
      servers = ["10.11.0.67"]
    }
    user_account {
      keys     = [local.services_ssh_key]
      password = resource.onepassword_item.root_password.password
    }
  }

  network_interface {
    name   = "eth0"
    bridge = "vmbr0"
  }

  disk {
    datastore_id = "local-lvm"
    size         = 4
  }

  console {
    type = "shell"
  }

  cpu {
    cores = 1
  }

  memory {
    dedicated = 512
    swap      = 256
  }

  operating_system {
    template_file_id = "local:vztmpl/${local.debian_template}"
    type             = "debian"
  }
}

locals {
  # Same template as goomba (see homelab/goomba/README.md).
  debian_template = "debian-13-standard_13.1-2_amd64.tar.zst"
}
