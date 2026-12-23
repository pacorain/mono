# Rendered by homelab/gateway/install.sh; edit the template in mono, not this file.
global_defs {
  enable_script_security
  script_user root
  # Re-announce the addresses every minute, in case the eero missed the first.
  vrrp_garp_master_refresh 60
  vrrp_garp_master_repeat 3
}

vrrp_script lab_gateway_check {
  script "/usr/local/sbin/lab-gateway-check"
  interval 5
  timeout 4
  fall 3
  rise 6
}

# One instance, heard over the lab switch, holds both addresses.
vrrp_instance LAB_GW {
  state BACKUP
  interface @LAB_BRIDGE@
  virtual_router_id 11
  priority @PRIORITY@
  advert_int 1
  # After a reboot, wait before taking the addresses back.
  preempt_delay 120
  track_script {
    lab_gateway_check
  }
  virtual_ipaddress {
    @LAB_VIP@/32 dev @LAB_BRIDGE@
    @HOME_VIP@/32 dev @HOME_IFACE@
  }
}
