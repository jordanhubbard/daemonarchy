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

1. `farmctl fleet runner add NAME --host H --user U --key PATH --abi amd64|aarch64 [--jump J --port P --cache-url URL --store-url URL]`
2. `farmctl fleet runner verify NAME` (sizes left unset are filled in; fix every PROBLEM line).
3. `farmctl fleet runner bootstrap NAME --bindir DIR [--rc]` with farmd and farmctl built for that ABI, then `register NAME`, then `verify NAME`.
   `farmctl fleet monitor --farm-config FILE` opens the tunnels and shows it on the fleet page.

## Make an on-demand or cloud runner

1. `farmctl fleet runner plan --abi A --workload world|ports|test` and use its numbers (state the reasoning from its notes).
2. A cloud: write the user's commands as a provider spec (copy `fleet/runner-providers/cloud.example.json`), then `farmctl fleet runner provider check SPEC`.
   An on-demand host: `add` it as a static runner first, then use `libvirt-freebsd`, `qemu-mac-freebsd`, `bhyve-freebsd` or `jail-freebsd` with `--on HOST` and the `--var` values the spec `requires`.
3. `farmctl fleet runner create NAME --provider SPEC --abi A --cpus N --mem-gib N --disk-gb N [--on HOST] --bindir DIR --dry-run`, read the commands, then run it without `--dry-run`.
4. If it stops part way, run the same command again: it resumes after the last good step. A failed record is cleaned by `delete`.

## Repair, update, drain, delete

- `farmctl fleet runner repair NAME [--bindir DIR]`: refreshes the address (created runners), redeploys a dead farmd, rewrites the registration, verifies.
- `update NAME --cpus ... --cache-url ...` changes the record and the registration. `drain NAME` before maintenance; `undrain NAME` after.
- `farmctl fleet runner delete NAME`: drains, unregisters, runs the provider's delete, and checks the provider no longer lists it. If it reports storage not reclaimed, say so; do not remove the record by hand.
- `remove NAME` only drops the record of a host the user declared.

## Report

Say what ran, each runner's state from `farmctl fleet runner list`, and anything unverified (the shipped VM and jail specs have not been run on real hosts).
