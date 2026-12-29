---
name: fleet-runners
description: Create, list, update, repair and delete farm runners (static hosts, on-demand FreeBSD VMs and jails, cloud VMs) with `farmctl fleet runner`, from a declarative inventory and provider specs, without asking the user again for access details. Use when a runner or worker must be added, sized, rebuilt or removed.
---

# Fleet runners

Procedure for an agent. Reference: `docs/fleet-runners.md`. The worker setup and verification steps of `fleet-workers` still apply to what runs on a runner.

## Rules

- Ask the user once, for a source: the host and how to ssh to it (static), the host that runs VMs or jails (on-demand), or the cloud CLI's commands (cloud). Write
  it into the inventory or a provider spec at once, and use that from then on. Do not ask again for what the inventory holds.
- Never print, copy or store a credential. A key is a path. Provider CLIs hold their own login. Never put a secret in a spec or `--var`.
- Never create or delete real machines unless the user (or the lead) asked for that; use `--dry-run` first and show the commands.
- `delete` only destroys what this inventory created. Never edit `created_by_inventory` or `owner` to get around a refusal.
- The release run's farmd, driver and `~/.local/farmd-fleet/bin/farmctl*` are not touched by any of this; `bootstrap` and `repair` act only on the named runner.

## Add a static runner

1. `farmctl fleet runner add NAME --host H --user U --key PATH --abi amd64|aarch64 --farmd-url http://HOST:7391 [--jump J --port P --cache-url URL --store-url URL]`
   The control endpoint is the runner's URL, reached directly on the LAN (physical hosts: `NAME.local`). No tunnel: omit `--farmd-url` only for a VM that is not bridged yet.
   A host off the LAN (cloud VM with only ssh open): keep a supervised `ssh -L` with `system/farmd-cpp/etc/farmd-tunnel-direct@.service` and give `--farmd-url http://127.0.0.1:PORT`; no LAN cache or store URL (`docs/fleet-runners.md`, EC2 section). Root on the host is `sudo -n` or `doas -n`.
2. `farmctl fleet runner verify NAME` (sizes left unset are filled in; fix every PROBLEM line).
3. `farmctl fleet runner bootstrap NAME --bindir DIR [--rc]` with farmd and farmctl built for that ABI, then `register NAME`, then `verify NAME`.
   `farmctl fleet monitor --farm-config FILE` shows it on the fleet page. Then check `farmctl --endpoint URL mesh members` from two other workers: the new node must be `alive` with its LAN address, not a NAT address.

## Make an on-demand or cloud runner

1. `farmctl fleet runner plan --abi A --workload world|ports|test` and use its numbers (state the reasoning from its notes).
2. A cloud: write the user's commands as a provider spec (copy `fleet/runner-providers/cloud.example.json`), then `farmctl fleet runner provider check SPEC`.
   An on-demand host: `add` it as a static runner first, then use `libvirt-freebsd`, `qemu-mac-freebsd`, `bhyve-freebsd` or `jail-freebsd` with `--on HOST` and the `--var` values the spec `requires`.
3. `farmctl fleet runner create NAME --provider SPEC --abi A --cpus N --mem-gib N --disk-gb N [--on HOST] --bindir DIR --dry-run`, read the commands, then run it without `--dry-run`.
   A VM must be reachable on the LAN: a QEMU guest on a Mac gets a vmnet-bridged second NIC with a fixed MAC (`--var mac=52:54:00:c4:00:NN`, run as root under nohup, never `-daemonize`); a libvirt guest gets a second NIC on the host's LAN bridge (`br0` on ubumeh). After it has a DHCP lease: `farmctl fleet runner update NAME --farmd-url http://ADDR:7391`. Details and the lessons: `docs/roadmap/farm-service.md#adding-a-worker-direct-lan-access`.
4. If it stops part way, run the same command again: it resumes after the last good step. A failed record is cleaned by `delete`.

## Off-LAN source tree

`fanout` and `farm sync` cannot give a cloud node the tree (the LAN object store is unreachable and the ssh fallback moves 6.7 GB at about 0.5 MB/s). `git clone --depth 1 --branch BRANCH` the public repository into `~/bz/farm/COMMIT12` on the node, `touch .synced`, and run `farmctl fanout --no-sync` with a farm config that has only those workers and no `cache_url`.

## Repair, update, drain, delete

- `farmctl fleet runner repair NAME [--bindir DIR]`: refreshes the address (created runners), redeploys a dead farmd, rewrites the registration, verifies.
- `update NAME --cpus ... --cache-url ...` changes the record and the registration. `drain NAME` before maintenance; `undrain NAME` after.
- `farmctl fleet runner delete NAME`: drains, unregisters, runs the provider's delete, and checks the provider no longer lists it. If it reports storage not reclaimed, say so; do not remove the record by hand.
- `remove NAME` only drops the record of a host the user declared.

## Report

Say what ran, each runner's state from `farmctl fleet runner list`, and anything unverified (the shipped VM and jail specs have not been run on real hosts).
