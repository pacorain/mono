# The whole tailnet policy file. Marked sensitive so plans in this public
# repo's logs and PR comments never print the live policy; review the PR diff.
resource "tailscale_acl" "policy" {
  acl = sensitive(file("${path.module}/../policy.hujson"))
}
