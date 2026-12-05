{"@type":"upsert","object":"Domain","matchOn":["name"],"value":{"dom":{"name":"rainwater.family"}}}
{"@type":"update","object":"SystemSettings","value":{"defaultHostname":"parakarry.lab.rwhq.net","defaultDomainId":"#dom"}}
{"@type":"upsert","object":"Account","matchOn":["name"],"value":{"admin":{"@type":"User","name":"admin","domainId":"#dom","description":"Administrator (password in 1Password: parakarry-admin-password)","roles":{"@type":"Admin"},"credentials":{"0":{"@type":"Password","secret":"{{ op://adcbsm44sq5jkjf5hh7jmhdtg4/parakarry-admin-password/password }}"}}}}}
