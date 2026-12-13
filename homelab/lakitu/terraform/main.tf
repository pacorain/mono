# lakitu: the public face of the mail server. Mail and web come in on the
# Reserved IP and go to parakarry over the tailnet; mail goes out from the
# droplet's own IP.

locals {
  region = "nyc3" # Closest to Fort Wayne with tor1.

  # Key type and body only, so a different comment doesn't count as a mismatch.
  do_ssh_key = join(" ", slice(split(" ", trimspace(data.digitalocean_ssh_key.services.public_key)), 0, 2))
  op_ssh_key = join(" ", slice(split(" ", trimspace(data.onepassword_item.services_ssh.public_key)), 0, 2))
}

# Shared with other droplets, so read it rather than own it here.
data "digitalocean_ssh_key" "services" {
  name = "Services SSH"
}

resource "digitalocean_droplet" "lakitu" {
  # The name sets the PTR of the droplet's own IP, which sends mail.
  name       = "out.rwhq.net"
  image      = "debian-13-x64"
  region     = local.region
  size       = "s-1vcpu-1gb"
  ipv6       = false # No IPv6 PTR or SPF, so keep sending on IPv4.
  monitoring = true
  ssh_keys   = [data.digitalocean_ssh_key.services.id]
  tags       = ["lakitu", "terraform"]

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
      error_message = "lakitu-tailscale-authkey has no password or credential field with the key in it."
    }
  }
}

# Takes mail and web in. Stays put if the droplet is ever replaced.
resource "digitalocean_reserved_ip" "lakitu" {
  region = local.region

  lifecycle {
    prevent_destroy = true
  }
}

resource "digitalocean_reserved_ip_assignment" "lakitu" {
  ip_address = digitalocean_reserved_ip.lakitu.ip_address
  droplet_id = digitalocean_droplet.lakitu.id
}

resource "digitalocean_firewall" "lakitu" {
  name        = "lakitu"
  droplet_ids = [digitalocean_droplet.lakitu.id]

  # SMTP, submissions, submission, IMAPS, HTTPS. No SSH: that's tailnet only.
  dynamic "inbound_rule" {
    for_each = ["25", "465", "587", "993", "443"]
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

output "reserved_ip" {
  value = digitalocean_reserved_ip.lakitu.ip_address
}

output "sending_ip" {
  value = digitalocean_droplet.lakitu.ipv4_address
}
