# Personal infrastructure

This is a monorepo for my personal infrastructure.

I've been getting into IaC as a way to learn about cloud infrastructure, and make it easier to manage my personal infrastructure with life's chaos. Otherwise, I tend to leave resources running and accruing costs.

It is a catch-all for a lot of my projects as well.

## Homelab

I realized recently that it is much more sustainable to manage my Homelab via Infrastructure-as-Code (IaC). Everything here gets directly deployed via GitHub Actions. 

This comes with a few benefits:

- Even though I am the sole developer, I still often come back to projects and forgetting how things were set up. It's much easier to reorient myself when everything is in one place.
- AI tools and other tools can also use this repo to orient to how my personal resources are setup.
- If I need to re-install an OS, upgrade hardware, etc., I can easily do so with a few modifications.
- I can share my projects with others :) 

### How it works

There are a handful of components translating this repo into my Homelab. Here is how a new project typically gets deployed.

```mermaid
flowchart LR
  dev([Me]) -->|PR / merge| gh[GitHub: pacorain/mono]
  ai([Claude]) -->|PR| gh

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
    r53[Route53<br/>*.lab.rwhq.net]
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
    service[Service LXC]
    luigi[luigi<br/>dnsmasq]
    npm[NPM on cheep-cheep]
  end

  apply --> ts
  deploy --> ts
  ts -->|Proxmox API| pve
  ts -->|SSH| service
  pve -->|creates| service

  internet([Internet]) -->|HTTPS 443| r53
  r53 --> npm
  luigi -. LAN DNS .-> npm
  npm -->|http| service
```


