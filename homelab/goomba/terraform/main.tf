resource "proxmox_virtual_environment_container" "goomba" {
  description = "iCloud Calendar MCP bridge for Claude"

  pool_id   = local.pool
  node_name = "rainbow-road"

  unprivileged = true

  # systemd in Debian 13 needs nesting for its sandboxing (and to avoid
  # slow logins), as Proxmox recommends for newer systemd containers.
  features {
    nesting = true
  }

  initialization {
    hostname = "goomba"
    ip_config {
      ipv4 {
        # Next to luigi (.67). Check it's free before applying.
        address = "10.11.0.69/22"
        gateway = "10.11.0.1"
      }
    }
    user_account {
      keys     = [local.services_ssh_key]
      password = resource.onepassword_item.root_password.password
    }
  }

  # Without this block the container gets no NIC, and ip_config above has
  # nothing to attach to. vmbr0 is the bridge on 10.11.0.0/22, untagged.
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
    # Debian ships openssh-server, so CI can set the container up over SSH
    # right after it's created (see ../deploy/provision.sh). Download the
    # template first: see "Create the container" in ../README.md.
    template_file_id = "local:vztmpl/${local.debian_template}"
    type             = "debian"
  }
}

locals {
  # The exact name moves with Debian point releases. Check it with
  # `pveam available --section system | grep debian-13`.
  debian_template = "debian-13-standard_13.1-2_amd64.tar.zst"
}
