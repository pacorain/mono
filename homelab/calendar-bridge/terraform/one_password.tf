data "onepassword_item" "services_ssh" {
  vault = "yu7fihprz6dmby76gpkpsh7rdy"
  uuid  = "32vl6nu353ofade3fr3d7cre5e"
}

locals {
  services_ssh_key = sensitive(data.onepassword_item.services_ssh.public_key)

  # Same vault as luigi-root-password. The app's other secrets (the iCloud
  # app-specific password and the GitHub OAuth app) are made by hand in this
  # vault; see ../README.md.
  secrets_vault = "adcbsm44sq5jkjf5hh7jmhdtg4"
}

resource "onepassword_item" "root_password" {
  vault    = local.secrets_vault
  title    = "calendar-bridge-root-password"
  category = "password"
  tags     = ["root", "terraform"]
  password_recipe {
    digits  = true
    symbols = true
    length  = 16
  }
}

# Signs the tokens the bridge hands to Claude, and (derived) encrypts its
# OAuth client store on disk. Keeping it fixed means Claude stays signed in
# across restarts. Rotate it to sign everyone out.
resource "onepassword_item" "jwt_signing_key" {
  vault    = local.secrets_vault
  title    = "calendar-bridge-jwt-signing-key"
  category = "password"
  tags     = ["terraform"]
  password_recipe {
    digits  = true
    symbols = false
    length  = 64
  }
}
