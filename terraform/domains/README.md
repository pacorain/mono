# Domains

Registrar settings for domains bought on Porkbun. For now that's only
`kc0vfe.net`, Austin's mail domain. (`rwhq.net` is elsewhere and not managed
here.)

Terraform doesn't buy anything. The provider's `porkbun_domain` resource
would register a domain with the account's credit, so this stack only reads
the domain (`data "porkbun_domain"`) and sets its name servers to the Route53
zone from `terraform/bootstrap`.

## What's done by hand

On porkbun.com, once, when buying the domain:

1. Turn on WHOIS privacy, auto-renew and the registrar lock. The API can't
   set the lock, and turning auto-renew on needs a key that can spend money,
   so these stay on the website. The plan warns if one gets turned off.
2. Turn on API access for the domain.
3. Make an API key that can read and change domains, limited to
   `kc0vfe.net`, without the purchase permission.
4. Save it in 1Password as `porkbun-kc0vfe` in the Homelab vault, an API
   Credential with the API key as `username` and the secret as `credential`.

## Records

Mail records (MX, SPF, DMARC, TLS-RPT) are in `homelab/lakitu/terraform`,
next to rwhq.net's. Stalwart publishes the DKIM records itself.
