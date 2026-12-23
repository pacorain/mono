data "onepassword_item" "services_ssh" {
  vault = "yu7fihprz6dmby76gpkpsh7rdy"
  uuid  = "32vl6nu353ofade3fr3d7cre5e"
}

locals {
  services_ssh_key = sensitive(data.onepassword_item.services_ssh.public_key)

  # Same vault as the other lab secrets. The Stalwart app password and the
  # GitHub OAuth app are made by hand in this vault; see ../README.md.
  secrets_vault = "adcbsm44sq5jkjf5hh7jmhdtg4"
}

resource "onepassword_item" "root_password" {
  vault    = local.secrets_vault
  title    = "goombario-root-password"
  category = "password"
  tags     = ["root", "terraform"]
  password_recipe {
    digits  = true
    symbols = true
    length  = 16
  }
}

# Signs the tokens the bridge hands to Claude and encrypts its OAuth client
# store. Rotate it to sign Claude out.
resource "onepassword_item" "jwt_signing_key" {
  vault    = local.secrets_vault
  title    = "mail-bridge-jwt-signing-key"
  category = "password"
  tags     = ["terraform"]
  password_recipe {
    digits  = true
    symbols = false
    length  = 64
  }
}
