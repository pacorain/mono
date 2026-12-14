data "onepassword_item" "services_ssh" {
  vault = "yu7fihprz6dmby76gpkpsh7rdy"
  uuid  = "32vl6nu353ofade3fr3d7cre5e"
}

# Made by hand: a one-time, pre-approved Tailscale auth key tagged tag:lakitu.
# Only read when the droplet is first created.
data "onepassword_item" "tailscale_authkey" {
  vault = local.secrets_vault
  title = "lakitu-tailscale-authkey"
}

locals {
  secrets_vault = "adcbsm44sq5jkjf5hh7jmhdtg4"
  # An API Credential item. Empty becomes "" so the droplet's precondition catches it.
  tailscale_authkey = try(coalesce(data.onepassword_item.tailscale_authkey.credential), "")
}
