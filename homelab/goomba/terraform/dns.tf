# Public DNS for lab names is now the *.lab.rwhq.net wildcard, which lab-ddns
# (homelab/ddns) keeps on the home IP. Terraform forgets it without deleting it.
removed {
  from = aws_route53_record.lab_wildcard
  lifecycle {
    destroy = false
  }
}

# goomba.lab.rwhq.net had its own record; with it gone the wildcard answers
# for goomba too, so the next apply deletes it.
