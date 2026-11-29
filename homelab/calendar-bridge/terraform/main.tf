resource "proxmox_virtual_environment_container" "calendar_bridge" {
  description = "iCloud Calendar MCP bridge for Claude"

  pool_id   = local.pool
  node_name = "rainbow-road"

  unprivileged = true

  initialization {
    hostname = "calendar-bridge"
    ip_config {
      ipv4 {
        # Next to luigi (.67). Check it's free before applying.
        address = "10.11.0.68/22"
        gateway = "10.11.0.1"
      }
    }
    user_account {
      keys     = [local.services_ssh_key]
      password = resource.onepassword_item.root_password.password
    }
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
    # Same template as luigi.
    template_file_id = "local:vztmpl/alpine-3.22-default_20250617_amd64.tar.xz"
    type             = "alpine"
  }
}
