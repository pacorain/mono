resource "proxmox_virtual_environment_container" "parakarry" {
  description = "Stalwart mail server (LAN and tailnet only for now)"

  pool_id   = local.pool
  node_name = "rainbow-road"

  unprivileged = true

  # systemd in Debian 13 needs nesting for its sandboxing, as on goomba.
  features {
    nesting = true
  }

  initialization {
    hostname = "parakarry"
    ip_config {
      ipv4 {
        # Next to goomba (.69). Check it's free before applying.
        address = "10.11.0.70/22"
        gateway = "10.11.0.1"
      }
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

  # Mail lives here (RocksDB under /var/lib/stalwart), so give it room.
  # The disk can be grown later; it can't be shrunk.
  disk {
    datastore_id = "local-lvm"
    size         = 20
  }

  console {
    type = "shell"
  }

  cpu {
    cores = 2
  }

  memory {
    dedicated = 2048
    swap      = 512
  }

  operating_system {
    # Same template as goomba (see homelab/goomba/README.md, "Create the
    # container"), already downloaded on rainbow-road.
    template_file_id = "local:vztmpl/${local.debian_template}"
    type             = "debian"
  }
}

locals {
  debian_template = "debian-13-standard_13.1-2_amd64.tar.zst"
}
