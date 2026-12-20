# The zone is made in terraform/bootstrap.
data "aws_route53_zone" "kc0vfe" {
  name = "kc0vfe.net"
}

# Read only. The porkbun_domain resource registers (buys) a domain, so the
# purchase, renewal and lock stay on porkbun.com.
data "porkbun_domain" "kc0vfe" {
  domain = "kc0vfe.net"
}

resource "porkbun_domain_nameservers" "kc0vfe" {
  domain      = data.porkbun_domain.kc0vfe.domain
  nameservers = data.aws_route53_zone.kc0vfe.name_servers
}

# Warns in the plan if a setting made on the website gets turned off.
check "kc0vfe_registration" {
  assert {
    condition     = data.porkbun_domain.kc0vfe.auto_renew
    error_message = "kc0vfe.net won't renew by itself. Turn auto-renew on at porkbun.com."
  }

  assert {
    condition     = data.porkbun_domain.kc0vfe.security_lock
    error_message = "kc0vfe.net has no registrar lock. Turn it on at porkbun.com."
  }

  assert {
    condition     = data.porkbun_domain.kc0vfe.whois_privacy
    error_message = "kc0vfe.net has no WHOIS privacy. Turn it on at porkbun.com."
  }
}

output "kc0vfe_expires" {
  value = data.porkbun_domain.kc0vfe.expire_date
}
