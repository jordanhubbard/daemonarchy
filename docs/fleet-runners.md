# Fleet runners: create, list, update, repair, delete

`farmctl fleet runner` manages the farm's runners from a declarative inventory, so an agent never has to ask again for access details the operator
already declared. It is C++ in `system/farmd-cpp/fleet_runner.cpp`; the inventory and provider specs are data (JSON, or Lua for specs); no vendor is
named in code. The agent procedure is the skill `.claude/skills/fleet-runners/SKILL.md`. The existing [farm usage](farm-usage.md) and
[fleet UI](fleet-ui-and-metrics.md) pages describe what a registered runner then does.

## Three kinds of runner

| Kind | Declared by | Made by | Deleted by |
|---|---|---|---|
| static (physical host or an existing VM) | `runner add` with ssh access | the operator | `runner remove` (drops the record; the host is never touched) |
| on-demand VM or jail (libvirt/KVM, QEMU on a Mac, bhyve, FreeBSD jails) | a host runner plus a provider spec | `runner create --on HOST` | `runner delete` |
| cloud VM | a provider spec the user gives (the cloud CLI's own commands) | `runner create` | `runner delete` |

## Files

- Inventory: `~/.config/farmd-fleet/runners.json` (`--inventory FILE`, `$FARMD_RUNNERS`), schema `daemonarchy-runners@1`, mode 0600. A key is a path; no
  password, token or key content is ever written. A Lua inventory can be read but is not rewritten.
- Farm config the runners are registered in: `fleet/farm.local.json` when present, else `~/.config/farmd-fleet/farm.json` (`--farm-config FILE`); the
  same file `farmctl farm` and `fanout` read. A fleet registry (`~/.config/farmctl/fleet.json`, `--registry`) gets the endpoint too
  when it exists. Registration writes `name, abi, cpus, jobs, mem_gib, farmd` (the runner's `farmd_url`, set with `--farmd-url`; only a runner without one,
  an unbridged VM, gets a loopback tunnel end `127.0.0.1:PORT` from 17391), `ssh` argv, `cache_url` and `store_url`; the fleet page shows the runner.
  See [adding a worker](roadmap/farm-service.md#adding-a-worker-direct-lan-access) for making the URL reachable.
- Provider specs: `~/.config/farmd-fleet/providers/NAME.json|lua`, or `fleet/runner-providers/` in a checkout (`--providers DIR`, or a file path to `--provider`).

## Commands

```
farmctl fleet runner plan --abi amd64|aarch64 [--workload world|chromium|ports|test|general] [--cpus N] [--history DIR] [--json]
farmctl fleet runner add NAME --host H --abi A [--user U --port P --key PATH --jump J | --ssh-arg ARG...] [--farmd-url URL --cpus --mem-gib --disk-gb --cache-url --store-url --label K=V]
farmctl fleet runner list | show NAME | update NAME [options of add] | remove NAME
farmctl fleet runner verify [NAME]            ssh, abi, cpus, memory, disk, farmd answering; fills in sizes left unset
farmctl fleet runner repair NAME [--bindir DIR]
farmctl fleet runner bootstrap NAME --bindir DIR [--rc] [--maxrun N]
farmctl fleet runner register|unregister|drain|undrain NAME
farmctl fleet runner create NAME --provider SPEC --abi A [--cpus --mem-gib --disk-gb --workload W --on RUNNER --image I --var K=V --bindir DIR --rc --no-bootstrap]
farmctl fleet runner delete NAME
farmctl fleet runner provider list | check SPEC
```

`--dry-run` on any command prints every command it would run and changes nothing. `--bindir` must hold `farmd` and `farmctl` built for the runner's ABI
(never the controller's own binaries). `farmctl drain|undrain` (new) is what the worker runs for `runner drain`.

## Static runners

`add` records the access the user gave (host or ssh alias, user, port, key path, jump host, or a full `--ssh-arg` invocation). `verify` reaches the host,
checks the ABI against the record, that it has at least the recorded CPUs and 90% of the memory, that the home filesystem is as large as recorded, and
that farmd answers on `127.0.0.1:7391`; sizes left unset are filled in from the host. `bootstrap` lays farmd down (`farmctl fleet deploy`; `--rc` also
installs the boot service), `register` writes the farm config entry, and `repair` redeploys a dead farmd, refreshes the address when the host is a
created runner, rewrites the registration and verifies again. `update` changes any recorded field and refreshes the registration.

## A cloud VM you were handed (stock FreeBSD on EC2), tested 2026-12-29

Three stock FreeBSD 15.2 EC2 instances (m7i-flex.large, 2 vCPU, 8 GiB, us-east-2) were added as `amd64-aws-1..3` with the static-runner flow below. They are
**not** on the LAN and only ssh (22) is open to the controller, so farmd is reached through a supervised ssh port forward, never a public port. What a stock image needs that the other
workers did not:

1. **Root.** The image has no `sudo` and no `doas`. `ec2-user` is in `wheel` and `su root` accepts an empty password on a pty, so the first time, by hand (the empty password is accepted when Enter is sent after the prompt; this form runs unattended from a script or an agent):
   `(sleep 3; printf '\n') | ssh -tt EC2 'su root -c "pkg install -y doas && echo \"permit nopass :wheel\" > /usr/local/etc/doas.conf"'`, then `ssh EC2 doas -n id -u` prints 0. `farmctl fleet rc-install`/`bootstrap --rc` and the refresh path
   use `sudo -n` if it works, else `doas -n`. (No script does the `su` step: it needs a pty and a password prompt, so it is the one manual step.)
2. **Disk.** The root volume is 10 GB; resize it in the EC2 console first (40 GiB used here). Then check `gpart show nda0` and `zpool status -P`: when the ZFS partition is the last one
   and there is no swap on `nda0`, `doas /etc/rc.d/growfs onestart` is enough (it also adds a 4 GB swap partition `nda0p4` at the end of the disk; `swapon` it or leave it). If the kernel does not see
   the new size, `gpart recover nda0` first; the fallback is `gpart resize -i 3 nda0 && zpool online -e zroot nda0p3`. Never remove active swap. Verified: `zpool list` 9.5G -> 35.5G on all three.
3. **Tunnel.** One supervised forward per node: `system/farmd-cpp/etc/farmd-tunnel-direct@.service` (systemd user unit, `systemctl --user enable --now farmd-tunnel-direct@NAME`) with
   `~/.config/farmd-fleet/tunnels/NAME.env` (copy another node's file and change `PORT` and `TARGET`; mode 600) holding `PORT=27501`, `SSHPORT=22`, `KEY=PATH`, `TARGET=ec2-user@ADDR`. Add the runner with `--farmd-url http://127.0.0.1:27501`.
   (`farmd-tunnel@.service` is the jump-host variant for NAT VMs.) The unit uses `StrictHostKeyChecking=yes` with `BatchMode`: the node's host key must already be in `known_hosts`, so connect once by hand and compare the fingerprint with the instance's console output before enabling it (a new, unknown host makes the unit fail loudly instead of trusting it). `register` also adds the loopback endpoint to the fleet registry, so `farmctl fleet status` shows the node.
4. **Binaries.** A farmd/farmctl built on 16-CURRENT ran unchanged on 15.2 (libc, libc++, libthr only; `farmd selftest --state-dir DIR` passes). `bootstrap --bindir DIR` needs the FreeBSD amd64 pair, not the controller's Linux `farmctl`.
5. **Packages.** `fleet/config.json` `packages` (now with `git`) installed by one `doas pkg install -y ...` in about 85 s per node, then `~/bz/bin` links and `doas ln -s /usr/local/bin/bash /bin/bash`
   as `fleet-workers` says. The pkg `bazel9` is 9.2.0 while `.bazelversion` says 9.3.3; it ran the tree without trying to download another.
6. **No mesh, no cache, no credentials.** The worker config has no mesh section, so the nodes do not gossip with the LAN farm; they hold no signing, S3 or cache keys, and the controller must give them
   no `cache_url` (use a separate untracked farm config, e.g. `~/.config/farmd-fleet/farm-aws.json`, whose workers carry `"farmd": "http://127.0.0.1:2750N"`, no `cache_url`, and `"fanout_slots": 1` for a 2 vCPU node).
7. **Source tree.** `farmctl fanout`/`farm sync` hand each worker presigned URLs of the LAN object store (`10.11.100.4:9100`); the cloud node cannot reach it, waits out the connect timeouts and the
   fallback is `git archive | ssh`, which ran at about 0.5 MB/s to EC2 (the tree is 6.7 GB: hours). The repository is public, so put the tree on the node from GitHub and skip the sync:
   `git clone --depth 1 --branch BRANCH https://github.com/jordanhubbard/daemonarchy.git ~/bz/farm/COMMIT12 && touch ~/bz/farm/COMMIT12/.synced` (2.5 minutes, 9.9 GB on disk; the branch may have moved since you chose the commit, so then `cd` into it and `git fetch --depth 1 origin FULLSHA && git checkout -f FETCH_HEAD`: GitHub serves a commit by its full hash), then
   `farmctl fanout --no-sync ...` with that commit. The commit must be pushed.
   The driver can do this itself: give the worker `"git_url": "https://github.com/jordanhubbard/daemonarchy.git"` in the farm config. When the shard and incremental paths do not apply (a node with no base tree, no route to the object store), the whole-tree step then runs `git fetch --depth 1 URL COMMIT` on the worker, checks it out and deletes the pack, instead of piping `git archive` over ssh; a failed fetch falls back to the archive. A hand-picked sparse tree does not work: the Bazel closure of one package reaches `pkgs/core`, `pkgs/devel`, `build/sysroot` and more.
8. **Result of the first fan-out (honest).** The worker flow above is verified end to end: verify, bootstrap `--rc` (survives `shutdown -r`; the tunnel came back by itself), register, `fleet status`, and
   `fleet submit` placed three jobs on the three nodes at once (`--min-disk-gib 8`: the default 20 GiB refuses a 40 GiB node holding a 10 GB tree). The nine `//tests` shell and Lua tests ran in 16 s on one node
   and in 14-15 s when split 3+3+3 over three nodes: Bazel start-up dominates, so that shard shows placement, not speed-up. A real compile shard did not finish: **every C or C++ target of the monorepo first
   builds the LLVM toolchain from source** (`pkgs/toolchain/clang-dev`, `clang-tblgen`), so a cold `//build/toolchain/...` or `//pkgs/archivers/bzip2/...` on 2 vCPU runs for hours. Three nodes compiled it in
   parallel for 7 minutes (load about 2.4 each) before it was cancelled. Fan-out of builds on cloud nodes needs a shared cache (a `bazel-remote` on a cloud host, plan option B in
   `docs/roadmap/cloud-fanout-test-plan-20261228.md`), not a cold run. Measured link: sparky to EC2 about 0.5 MB/s, EC2 to GitHub about 9 MB/s.
9. **Tests that fail on a fresh tree (found here).** `fleet/config.json` `verify_tests` did not analyse: `tests/inputs.bzl` named files below other packages as `//:release/...`, `//:secureboot/...`,
   `//:tools/boottrace/...`; fixed by exporting them from their packages. After that `docs_release_sync_py` passes. `docs_lifecycle_py` failed one of five tests on `main` for two other reasons, both fixed here: `cloud-fanout-test-plan-20261228.md` had no lifecycle header, and the generated `ports-nix-validation-status.md` had a free-text `Status` (`active (standing background pipeline)`; the generator `build/nix/ports/validation_status.lua` now writes `active`). `farmctl fanout` used to ignore a worker's `bazel_flags` (only `farm run` passed them): it now adds them, after `farm.chunk_flags`.

### Adding a fourth node, and what the docs had missed (2026-12-29)

`amd64-aws-4` was added from this page alone, in about 12 minutes: `doas` by the `su` line above; `pkg install` of `fleet/config.json` `packages` (85 s) plus the `~/bz/bin` links and `/bin/bash`;
the tunnel env file and `systemctl --user enable --now farmd-tunnel-direct@amd64-aws-4` (the host key was accepted once by hand first); `farmctl fleet runner add NAME --host H --abi amd64 --user ec2-user --key KEY --farmd-url http://127.0.0.1:27504`,
`verify` (reports `farmd down` before the bootstrap, which is right), `bootstrap NAME --bindir DIR --rc` (the FreeBSD `farmd`, `farmctl` and `farmd-run` copied from another node), `register`, `verify`. Missing or wrong in the earlier text, now fixed above:
the unattended `su` form, the tunnel env file being a copy to edit, and the branch having moved on before the clone (the tree must be exactly the commit the fan-out names). Also: the node has no `curl` until `git` pulls it in (it did, with the profile packages);
the instance profile that gives the nodes the cloud-cache bucket is seen from the node as `iam/security-credentials/` on IMDSv2 (token first). Tailscale: `doas pkg install -y tailscale`, `doas sysrc tailscaled_enable=YES`, `doas service tailscaled start`,
`doas tailscale up --hostname=NAME --accept-dns=false --accept-routes=false` prints a login URL for the tailnet owner (an auth key avoids the step); nothing else needs to be on the node.

## Provider specs (on-demand and cloud)

A spec (`daemonarchy-runner-provider@1`) is argument-vector templates, never a shell string:

```json
{ "schema": "daemonarchy-runner-provider@1", "name": "mycloud", "kind": "cloud", "default_user": "builder", "ssh_wait": 900,
  "id_from": "json:id",
  "create": ["CLI", "create", "--name", "{name}", "--cpus", "{cpus}", "--memory-gib", "{mem_gib}", "--disk-gb", "{disk_gb}"],
  "ssh_info": ["CLI", "show", "{id}", "--output", "json"], "ssh_info_map": {"host": "network.ip"},
  "list": ["CLI", "list", "--output", "names"], "delete": ["CLI", "delete", "{id}"] }
```

- A command is one argv array, or a list of them run in order; a step may be `{"argv": [...], "ignore_failure": true}` (a delete step that fails when
  the thing is already gone).
- Placeholders: `{name} {id} {abi} {cpus} {mem_gib} {mem_mib} {disk_gb} {image} {host} {workload} {farmd_port} {ssh_port}`, the spec's `vars` and
  `--var K=V` values (`requires` lists the ones that must be given). `{{` and `}}` are literal braces. Every template is rendered before anything runs, so
  a typo fails at once; `provider check` prints them.
- `id_from`: `trim` (create's output), `json:PATH`, `regex:RE` (first group) or none (the id is the name).
- ssh address: `ssh_info` output parsed as JSON or `key=value` lines, mapped by `ssh_info_map` (dotted paths; default keys host, user, port), plus
  `ssh_info_regex` ({key: regex with one group}) and `ssh_static` ({key: template}). `jump_via_host` reaches the instance through its host runner.
- On-demand specs set `needs_host`; the commands then run on the `--on` runner, as one quoted ssh argument.
- `install` (optional) runs after create and before the address is read, for a spec that installs the FreeBSD image or base image in a separate step.
- Never put a secret in a spec or `--var`; the provider's own CLI holds its login. Output of a failing command is shown trimmed, so keep the CLI quiet about credentials.

Examples in `fleet/runner-providers/`: `libvirt-freebsd`, `qemu-mac-freebsd`, `bhyve-freebsd`, `jail-freebsd` and a `cloud.example` template. The first four have
not been run on real hosts yet; check them against the host's tooling before relying on them.

## Lifecycle

`create` records the runner as `creating` (owned by this inventory's id) before it runs anything, then: provider create -> install -> ssh address ->
wait for ssh -> `farmd` bootstrap -> register in the farm config and fleet registry -> verify -> `ready`. Each finished step is recorded, so running the
same `create` again resumes after the last good step and never runs a finished step twice; a failure leaves the record (state `failed`) so that
`delete` can clean up what was made.

`delete` refuses unless the record says this inventory created it (`created_by_inventory` and its `owner` match the inventory id), so static hosts and
anything made elsewhere cannot be destroyed. It drains the runner (waiting up to ten minutes for running tasks), unregisters it, runs the provider's delete
steps, then runs `list` and requires the instance to be gone: storage is reclaimed when the provider no longer lists it. If it is still listed the record
stays as `delete_failed` and the command fails; delete again after fixing it. A failed delete step that left nothing behind counts as success.

## Sizing: `runner plan`

Baselines from measurement: amd64 world and chromium builds work on 24 vCPU, 48 GiB, 400 GB; aarch64 VMs of about 6 CPU and 11 GiB were too small and
fragile on disk, so aarch64 world starts at 16 vCPU, 32 GiB, 300 GB. Ports builds need about 2 GiB per job (`mem = 2 x cpus + 4`). `plan` then reads
the newest twelve runs of `~/.local/share/farm-o13y/RUN/metrics/ABI-*.prom`: peak memory utilization of 85% or more adds 50% memory, observed disk use
plus 20% raises the disk, and lost tasks advise fewer jobs per runner (`--maxrun`). `create` uses the same plan for any size not given.

## What was verified

Unit tests (`//system/farmd-cpp:fleet_runner_test`) run the lifecycle against echo-style fake provider commands and a fake ssh, with no real VM: CRUD and
registration, verify, resume without re-running create, delete refusals, storage-not-reclaimed handling, the on-host quoting and the dry run. The libvirt,
QEMU, bhyve and jail specs and any cloud spec have only been rendered by `provider check`.
