# Deploying forwards from CI

When a change to `../forwards` merges, the **Lab gateway forwards** workflow
sends the file to each gateway node listed in `targets`, and the node installs
it and restarts `lab-gateway-nat`. Nothing else is touched: keepalived keeps
running and the gateway addresses stay where they are.

```
targets                 Nodes CI deploys to: hostname and the node's own lab address
lab-gateway-deploy.sh   Checks the file and installs it (on the nodes, and on PRs in CI)
setup.sh                One-time setup on each node, by hand, as root
```

## What CI can do on a node

CI logs in as `labgw-deploy`, a user with no password and no shell of its own:

- Its SSH key is pinned in `authorized_keys` to one command
  (`restrict,command=…`) and to the tailnet subnet router's address
  (`from="10.11.1.11"`), whatever command CI asks for.
- That command is its only `sudo` rule: `/usr/local/sbin/lab-gateway-deploy`
  with no arguments. It reads the new forwards on stdin.
- The script rejects the file unless every line is `tcp` or `udp`, a port or
  range, an address inside 10.11.0.0/22, and at most a `#` comment, with no
  overlapping ports. A rejected file changes nothing.
- If `lab-gateway-nat` fails with the new file, the previous one goes back.
- Root owns the user's home and `authorized_keys`, so the user can't change
  its own key or rule.

The same check runs on every PR that touches `forwards`, so a bad line fails
the PR before it reaches a node.

## One-time setup

1. **Make the key.** In 1Password, in the vault that holds
   `parakarry-ssh-host-key`, create an SSH Key item named
   `lab-gateway-deploy-ssh-key` (Ed25519). Copy its public key.
2. **On each gateway node, as root,** after `install.sh` has run there:

   ```sh
   command -v sudo || apt install sudo
   curl -fsSL https://raw.githubusercontent.com/pacorain/mono/main/homelab/gateway/deploy/setup.sh \
     | sh -s -- 'ssh-ed25519 AAAA… lab-gateway-deploy'
   sudo -u labgw-deploy sudo -n /usr/local/sbin/lab-gateway-deploy < /etc/lab-gateway/forwards
   ```

   The last line should print "forwards unchanged". If Pyrogeddon isn't how CI
   reaches the lab, set `LABGW_DEPLOY_FROM=<address>` before `sh`.
3. **Let CI reach the node.** rainbow-road's own address (10.11.0.6, after step
   2 of the failover in `../README.md`) is in the tailnet policy. For Peach
   Beach, add its own lab address there and to the policy's `tag:ci` test.
4. **Turn it on.** Uncomment the node's line in `targets` in a PR. When it
   merges, the workflow deploys, saving the node's host key in 1Password on
   first sight (`lab-gateway-<host>-ssh-host-key`).

Use each node's own address, never 10.11.0.1: that one moves between nodes and
would deploy to whichever is active.

## When a node is down

The workflow deploys to the nodes it can reach and fails the run, naming the
ones it couldn't. That node keeps its old forwards until you re-run the
workflow (**Run workflow** on the Actions tab) once it's back.

## Updating the script on a node

CI can't change `lab-gateway-deploy` itself. If `lab-gateway-deploy.sh`
changes in mono, run `setup.sh` again on each node (same command as step 2).
