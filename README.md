# Personal infrastructure

This is a monorepo for my personal infrastructure.

I've been getting into IaC as a way to learn about cloud infrastructure, and make it easier to manage my personal infrastructure with life's chaos. Otherwise, I tend to leave resources running and accruing costs.

## Homelab

I realized recently that it is much more sustainable to manage my Homelab via Infrastructure-as-Code (IaC). Even though I am pretty much the sole developer, life still gets crazy, and I often find I come back to projects with no idea what I was doing. Different aspects are scattered across different folders, configs, and even platforms. It's much easier and cleaner to have a centralized location per project, including files that not only *describe* what infrastructure, configurations, etc. I've set up for a project, but also can actually *control* these things. 

### Stack

```mermaid
flowchart LR
  dev([You]) -->|PR / merge| gh[GitHub: pacorain/mono]

  subgraph GHA[GitHub Actions runner]
    plan[terraform plan<br/>on PR]
    apply[terraform apply<br/>on main]
    deploy[deploy job<br/>SSH + systemd]
  end

  gh --> plan
  gh --> apply
  apply --> deploy

  subgraph AWS
    oidc[IAM OIDC roles<br/>plan: read · apply: write]
    s3[(S3 bucket<br/>Terraform state)]
    r53[Route53<br/>goomba.lab.rwhq.net]
  end

  op[(1Password<br/>secrets + home IP)]

  plan -->|assume role| oidc
  apply -->|assume role| oidc
  oidc --> s3
  oidc --> r53
  plan -. read .-> op
  apply -. read/write .-> op
  deploy -. read .-> op

  subgraph Home[Homelab]
    ts{{Tailscale tunnel}}
    pve[Proxmox: rainbow-road<br/>API token]
    goomba[goomba LXC<br/>calendar-bridge]
    luigi[luigi<br/>dnsmasq]
    npm[NPM on cheep-cheep<br/>IP allowlist]
  end

  apply --> ts
  deploy --> ts
  ts -->|Proxmox API| pve
  ts -->|SSH, pinned host key| goomba
  pve -->|creates| goomba

  claude([Claude]) -->|HTTPS 443| r53
  r53 --> npm
  luigi -. LAN DNS .-> npm
  npm -->|/mcp| goomba
  goomba -->|CalDAV| icloud[(iCloud)]
```
