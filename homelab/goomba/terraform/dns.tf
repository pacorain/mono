# Public DNS for lab names (goomba.lab.rwhq.net and *.lab.rwhq.net) now
# belongs to lab-ddns (homelab/ddns), which keeps them on the home IP from the
# gateway nodes. Terraform forgets the records here without deleting them.
removed {
  from = aws_route53_record.goomba
  lifecycle {
    destroy = false
  }
}

removed {
  from = aws_route53_record.lab_wildcard
  lifecycle {
    destroy = false
  }
}
