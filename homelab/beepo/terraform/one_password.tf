data "onepassword_item" "services_ssh" {
  vault = "yu7fihprz6dmby76gpkpsh7rdy"
  uuid  = "32vl6nu353ofade3fr3d7cre5e"
}

locals {
  services_ssh_key = sensitive(data.onepassword_item.services_ssh.public_key)

  # Same vault as goomba-root-password and parakarry-root-password.
  secrets_vault = "adcbsm44sq5jkjf5hh7jmhdtg4"
}

resource "onepassword_item" "root_password" {
  vault    = local.secrets_vault
  title    = "beepo-root-password"
  category = "password"
  tags     = ["root", "terraform"]
  password_recipe {
    digits  = true
    symbols = true
    length  = 16
  }
}
