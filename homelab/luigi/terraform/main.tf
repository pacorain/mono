resource "proxmox_virtual_environment_container" "luigi" {
  description = "DNS Server for Homelab"

  pool_id   = local.pool
  node_name = "rainbow-road"

  unprivileged = true

  # Both are the provider's defaults; set here so it's plain that luigi
  # is meant to come back on its own when rainbow-road boots.
  started       = true
  start_on_boot = true

  initialization {
    hostname = "luigi"
    ip_config {
      ipv4 {
        address = "10.11.0.67/22"
        gateway = "10.11.0.1"
      }
    }
    # eth1: home network, so home devices can query luigi directly.
    # No gateway here; the default route stays on the lab side.
    ip_config {
      ipv4 {
        address = "${local.home_dns_ip}/22"
      }
    }
    user_account {
      keys     = [local.services_ssh_key]
      password = resource.onepassword_item.luigi_root_password.password
    }
  }

  # ip_config blocks above map to these NICs in order.
  network_interface {
    name   = "eth0"
    bridge = "vmbr0"
  }

  network_interface {
    name   = "eth1"
    bridge = local.home_bridge
  }

  disk {
    datastore_id = "local-lvm"
    size         = 8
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
    # TODO: Make this an imported resource
    template_file_id = "local:vztmpl/alpine-3.22-default_20250617_amd64.tar.xz"
    type             = "alpine"
  }

}

resource "onepassword_item" "luigi_root_password" {
  vault    = "adcbsm44sq5jkjf5hh7jmhdtg4"
  title    = "luigi-root-password"
  category = "password"
  tags     = ["root", "terraform"]
  password_recipe {
    digits  = true
    symbols = true
    length  = 16
  }
}