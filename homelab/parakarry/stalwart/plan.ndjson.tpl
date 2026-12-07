{"@type":"upsert","object":"Domain","matchOn":["name"],"value":{"dom":{"name":"rwhq.net"}}}
{"@type":"update","object":"SystemSettings","value":{"defaultHostname":"mail.rwhq.net","defaultDomainId":"#dom"}}
{"@type":"upsert","object":"Account","matchOn":["name"],"value":{"admin":{"@type":"User","name":"admin","domainId":"#dom","description":"Administrator (password in 1Password: parakarry-admin-password)","roles":{"@type":"Admin"},"credentials":{"0":{"@type":"Password","secret":"{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/parakarry-admin-password/password }}"}}}}}
{"@type":"upsert","object":"AllowedIp","matchOn":["address"],"value":{"lan":{"address":"10.11.0.0/22","reason":"Home lab LAN: Nginx Proxy Manager, the Proxmox nodes and tailnet traffic through the subnet router"}}}
