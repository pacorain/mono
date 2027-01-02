# boo: Uptime Kuma, outside the house, so it can still tell Austin when the
# lab or the home internet is down. Reaches the lab over the tailnet.

locals {
  # Not nyc3, where lakitu is, so one region going down can't hide the other.
  region = "tor1"

  # Key type and body only, so a different comment doesn't count as a mismatch.
  do_ssh_key = join(" ", slice(split(" ", trimspace(data.digitalocean_ssh_key.services.public_key)), 0, 2))
  op_ssh_key = join(" ", slice(split(" ", trimspace(data.onepassword_item.services_ssh.public_key)), 0, 2))
}

# Shared with other droplets, so read it rather than own it here.
data "digitalocean_ssh_key" "services" {
  name = "Services SSH"
}

resource "digitalocean_droplet" "boo" {
  name       = "boo"
  image      = "debian-13-x64"
  region     = local.region
  size       = "s-1vcpu-1gb" # 512 MB is tight for Docker plus Uptime Kuma 2.
  ipv6       = false
  monitoring = true
  ssh_keys   = [data.digitalocean_ssh_key.services.id]
  tags       = ["boo", "terraform"]

  user_data = templatefile("${path.module}/cloud-init.yaml", {
    tailscale_authkey = local.tailscale_authkey
  })

  # The auth key is single use; changing it shouldn't rebuild the droplet.
  lifecycle {
    ignore_changes = [user_data, ssh_keys]

    precondition {
      condition     = local.do_ssh_key == local.op_ssh_key
      error_message = "DigitalOcean's Services SSH key doesn't match the services key in 1Password."
    }

    precondition {
      condition     = local.tailscale_authkey != ""
      error_message = "boo-tailscale-authkey has no password or credential field with the key in it."
    }
  }
}

# Web on 80/443 for https://boo.rwhq.net (Caddy, once the admin exists).
# SSH stays tailnet only.
resource "digitalocean_firewall" "boo" {
  name        = "boo"
  droplet_ids = [digitalocean_droplet.boo.id]

  dynamic "inbound_rule" {
    for_each = ["80", "443"]
    content {
      protocol         = "tcp"
      port_range       = inbound_rule.value
      source_addresses = ["0.0.0.0/0", "::/0"]
    }
  }

  # Lets Tailscale connect directly instead of through a relay.
  inbound_rule {
    protocol         = "udp"
    port_range       = "41641"
    source_addresses = ["0.0.0.0/0", "::/0"]
  }

  outbound_rule {
    protocol              = "tcp"
    port_range            = "1-65535"
    destination_addresses = ["0.0.0.0/0", "::/0"]
  }

  outbound_rule {
    protocol              = "udp"
    port_range            = "1-65535"
    destination_addresses = ["0.0.0.0/0", "::/0"]
  }

  outbound_rule {
    protocol              = "icmp"
    destination_addresses = ["0.0.0.0/0", "::/0"]
  }
}
