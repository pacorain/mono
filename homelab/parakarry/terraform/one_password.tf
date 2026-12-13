data "onepassword_item" "services_ssh" {
  vault = "yu7fihprz6dmby76gpkpsh7rdy"
  uuid  = "32vl6nu353ofade3fr3d7cre5e"
}

locals {
  services_ssh_key = sensitive(data.onepassword_item.services_ssh.public_key)

  # Same vault as luigi-root-password and goomba-root-password.
  secrets_vault = "adcbsm44sq5jkjf5hh7jmhdtg4"
}

resource "onepassword_item" "root_password" {
  vault    = local.secrets_vault
  title    = "parakarry-root-password"
  category = "password"
  tags     = ["root", "terraform"]
  password_recipe {
    digits  = true
    symbols = true
    length  = 16
  }
}

# Password for Stalwart's admin account (admin@<domain>, see
# ../stalwart/plan.ndjson.tpl). The deploy job writes it into the plan, so
# this item is the source of truth: change it here (or regenerate it in
# 1Password) and redeploy to rotate it.
resource "onepassword_item" "admin_password" {
  vault    = local.secrets_vault
  title    = "parakarry-admin-password"
  category = "password"
  tags     = ["terraform"]
  password_recipe {
    digits  = true
    symbols = false
    length  = 32
  }
}

# Password for Austin's mailbox (austin@<domain>, see
# ../stalwart/plan.ndjson.tpl). Same arrangement as the admin password: the
# deploy writes it into the plan, so this item is the source of truth.
resource "onepassword_item" "austin_password" {
  vault    = local.secrets_vault
  title    = "parakarry-austin-password"
  category = "password"
  tags     = ["terraform"]
  password_recipe {
    digits  = true
    symbols = false
    length  = 32
  }
}
