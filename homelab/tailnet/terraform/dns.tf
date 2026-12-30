# With Tailscale on, devices ask luigi for mail.rwhq.net and reach parakarry
# directly, so Stalwart sees a lab address. See the README's Split DNS.
resource "tailscale_dns_split_nameservers" "mail" {
  domain      = "mail.rwhq.net"
  nameservers = ["10.11.0.67"]
}
