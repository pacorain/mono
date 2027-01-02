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

    # luigi's own lookups (apk, etc.) go straight to Quad9, not to itself.
    # dnsmasq's upstream is separate: server= lines in dnsmasq.d/base.conf.
    dns {
      servers = ["9.9.9.9", "149.112.112.112"]
    }

    ip_config {
      ipv4 {
        address = "10.11.0.67/22"
        gateway = "10.11.0.1"
      }
    }
    user_account {
      keys     = [local.services_ssh_key]
      password = resource.onepassword_item.luigi_root_password.password
    }
  }

  # Matches what Proxmox reports, so a plan never drops luigi's only NIC.
  network_interface {
    name     = "eth0"
    bridge   = "vmbr0"
    firewall = true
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