resource "proxmox_virtual_environment_container" "beepo" {
  description = "Beepo, the always-on agent (Go service plus Pi runs)"

  pool_id = local.pool
  # Off the gateway nodes (rainbow-road, peach-beach).
  node_name = "sherbert-land"

  unprivileged = true

  # systemd in Debian 13 needs nesting for its sandboxing, as on goomba.
  features {
    nesting = true
  }

  initialization {
    hostname = "beepo"
    ip_config {
      ipv4 {
        # Next free after goombario's .74. Check it's free before applying.
        address = "10.11.0.75/22"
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

  # Room for Node and Pi, the SQLite inbox and scratch checkouts.
  # The disk can be grown later; it can't be shrunk.
  disk {
    datastore_id = "local-lvm"
    size         = 16
  }

  console {
    type = "shell"
  }

  # sherbert-land is an ARM node; must match the template below.
  cpu {
    architecture = "arm64"
    cores        = 2
  }

  # Each Pi run is a Node process; this leaves room for a couple at once.
  memory {
    dedicated = 2048
    swap      = 512
  }

  operating_system {
    # The arm64 build, already on sherbert-land. `local` storage is per
    # node, so a move to another node needs its own download.
    template_file_id = "local:vztmpl/${local.debian_template}"
    type             = "debian"
  }
}

locals {
  debian_template = "debian-13-standard_13.6-1_arm64.tar.zst"
}
