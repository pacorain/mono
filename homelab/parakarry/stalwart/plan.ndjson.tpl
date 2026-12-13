{"@type":"upsert","object":"Domain","matchOn":["name"],"value":{"dom":{"name":"rwhq.net","catchAllAddress":"austin@rwhq.net"}}}
{"@type":"update","object":"SystemSettings","value":{"defaultHostname":"mail.rwhq.net","defaultDomainId":"#dom"}}
{"@type":"upsert","object":"Account","matchOn":["name"],"value":{"austin":{"@type":"User","name":"austin","domainId":"#dom","description":"Austin Rainwater","roles":{"@type":"Admin"},"credentials":{"0":{"@type":"Password","secret":"{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/parakarry-austin-password/password }}"}}}}}
{"@type":"upsert","object":"AllowedIp","matchOn":["address"],"value":{"lan":{"address":"10.11.0.0/22","reason":"Home lab LAN: Nginx Proxy Manager, the Proxmox nodes and tailnet traffic through the subnet router"}}}
{"@type":"upsert","object":"AllowedIp","matchOn":["address"],"value":{"tailnet":{"address":"100.64.0.0/10","reason":"Tailnet devices that reach Stalwart from their own Tailscale address"}}}
