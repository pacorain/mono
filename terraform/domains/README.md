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
4. Save it in the 1Password Environment the Domains workflow names
   (`PORKBUN_OP_ENVIRONMENT`), as `PORKBUN_API_KEY` and `PORKBUN_SECRET_KEY`.

## 1Password

This stack doesn't use the Homelab vault or `OP_SERVICE_ACCOUNT_TOKEN`. CI
reads the Porkbun keys from a 1Password Environment with
`op run --environment` (CLI 2.43.0 or later), using its own service account:

1. On 1Password.com, make a service account with read access to that one
   Environment and no vaults. Its access can't be changed later.
2. Save its token as the repository secret `OP_DOMAINS_TOKEN`.

A leaked token reaches only the two Porkbun keys, and the key itself is
limited to `kc0vfe.net` with no purchase permission.

## Records

Mail records (MX, SPF, DMARC, TLS-RPT) are in `homelab/lakitu/terraform`,
next to rwhq.net's. Stalwart publishes the DKIM records itself.
