# Fleet runners: create, list, update, repair, delete

`farmctl fleet runner` manages the farm's runners from a declarative inventory, so an agent never asks again for access details the operator has already declared. It is C++ in `system/farmd-cpp/fleet_runner.cpp`. The inventory and provider specs are data (JSON, or Lua for specs), and no vendor is named in code. The agent procedure is the skill `.claude/skills/fleet-runners/SKILL.md`. The [farm usage](farm-usage.md) and [fleet page](fleet-ui-and-metrics.md) guides describe what a registered runner then does. The operator's view of workers is in [Managing the build farm and its workers](handbook/farm.md).

## Three kinds of runner

| Kind | Declared by | Made by | Deleted by |
|---|---|---|---|
| static (physical host or an existing VM) | `runner add` with ssh access | the operator | `runner remove` (drops the record; the host is not touched) |
| on-demand VM or jail (libvirt/KVM, QEMU on a Mac, bhyve, FreeBSD jails) | a host runner plus a provider spec | `runner create --on HOST` | `runner delete` |
| cloud VM | a provider spec (the cloud CLI's own commands) | `runner create` | `runner delete` |

## Files

- Inventory: `~/.config/farmd-fleet/runners.json` (`--inventory FILE`, `$FARMD_RUNNERS`), schema `daemonarchy-runners@1`, mode 0600. A key is a path. No password, token or key content is ever written. A Lua inventory can be read but is not rewritten.
- Farm config the runners are registered in: `fleet/farm.local.json` when present, else `~/.config/farmd-fleet/farm.json` (`--farm-config FILE`). This is the same file `farmctl farm` and `fanout` read. A fleet registry (`~/.config/farmctl/fleet.json`, `--registry`) gets the endpoint too, when it exists. Registration writes `name, abi, cpus, jobs, mem_gib, farmd` (the runner's `farmd_url`, set with `--farmd-url`; a runner without one, such as an unbridged VM, gets a loopback tunnel end `127.0.0.1:PORT` from 17391), `ssh` argv, `cache_url` and `store_url`. See [adding a worker](roadmap/farm-service.md#adding-a-worker-direct-lan-access) for making the URL reachable.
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

`--dry-run` on any command prints every command it would run and changes nothing. `--bindir` must hold `farmd` and `farmctl` built for the runner's ABI, never the controller's own binaries. `farmctl drain|undrain` is what the worker runs for `runner drain`.

## Static runners

`add` records the access given (host or ssh alias, user, port, key path, jump host, or a full `--ssh-arg` invocation). `verify` reaches the host and checks the ABI against the record. It checks that the host has at least the recorded CPUs and 90% of the recorded memory, that the home filesystem is as large as recorded, and that farmd answers on `127.0.0.1:7391`. Sizes left unset are filled in from the host. `bootstrap` lays farmd down (`farmctl fleet deploy`; `--rc` also installs the boot service). `register` writes the farm config entry. `repair` redeploys a dead farmd, refreshes the address when the host is a created runner, rewrites the registration and verifies again. `update` changes any recorded field and refreshes the registration.

## Cloud VMs with a stock image

A stock cloud image of FreeBSD is added as a static runner, with the same flow. Such an image needs the following before it is usable. Host names, addresses and keys stay in the operator's untracked configuration.

1. **Root.** A stock image may have neither `sudo` nor `doas`. Farmd's tooling uses `sudo -n` when it works, else `doas -n`. Install `doas` once with a root login, then permit the build user:

   ```sh
   (sleep 3; printf '\n') | ssh -tt RUNNER 'su root -c "pkg install -y doas && echo \"permit nopass :wheel\" > /usr/local/etc/doas.conf"'
   ssh RUNNER doas -n id -u        # prints 0
   ```

   This is the one step that needs a pty and a password prompt, so it is done by hand or from a script that supplies the empty password.
2. **Disk.** Resize the root volume in the provider's console first. Then check `gpart show` and `zpool status -P`. When the ZFS partition is the last one and there is no swap on the disk, `doas /etc/rc.d/growfs onestart` is enough. It also adds a swap partition at the end of the disk. If the kernel does not see the new size, run `gpart recover` first. Never remove active swap.
3. **Tunnel.** One supervised forward per node: `system/farmd-cpp/etc/farmd-tunnel-direct@.service` as a systemd user unit (`systemctl --user enable --now farmd-tunnel-direct@NAME`), with `~/.config/farmd-fleet/tunnels/NAME.env` (mode 0600; copy another node's file and change `PORT`, `SSHPORT`, `KEY` and `TARGET`). Add the runner with `--farmd-url http://127.0.0.1:PORT`. `farmd-tunnel@.service` is the jump-host variant for NAT VMs. The unit uses `StrictHostKeyChecking=yes` with `BatchMode`, so the node's host key must already be in `known_hosts`. Connect once by hand and compare the fingerprint with the provider's console output before enabling the unit. `register` also adds the loopback endpoint to the fleet registry.
4. **Binaries.** Use the FreeBSD farmd and farmctl pair for the node's ABI. Do not use the controller's own binaries. `farmd selftest --state-dir DIR` checks a binary on the node.
5. **Packages.** Install the packages listed in `fleet/config.json` (`packages`) with one `doas pkg install -y ...`. Then link `~/bz/bin` and `/bin/bash` as [fleet-workers](../.claude/skills/fleet-workers/SKILL.md) describes.6. **No mesh, no cache, no credentials.** A cloud worker joins no mesh, and it holds no signing, S3 or cache-write keys. Its farm config has no `cache_url`, and it runs `fanout_slots` of 1 on a 2-vCPU node. Reach its farmd through its tunnel only.
7. **Source tree.** A worker with no route to the LAN object store does not take shards from it. The whole-tree step then fetches the commit from a public remote, `git fetch --depth 1 URL COMMIT`, checks it out and removes the pack. Give the worker `"git_url"` in its farm config. The tree must be exactly the commit that the fan-out names, and the commit must be pushed. A hand-picked sparse tree does not work, because the Bazel closure of one package reaches other packages.
8. **Builds.** A cold C or C++ build of the monorepo first builds the LLVM toolchain from source, which takes hours on a 2-vCPU node. Cloud workers therefore run builds against a shared cache (see [the shared build cache](shared-build-cache.md)). Without one they take test and small-package work.
9. **Tailscale** (optional) gives a node a private address on the tailnet: `doas pkg install -y tailscale`, `doas sysrc tailscaled_enable=YES`, `doas service tailscaled start`, then `doas tailscale up --hostname=NAME --accept-dns=false --accept-routes=false`, which prints a login URL for the tailnet owner. An auth key avoids the login step.

Add the runner, then check it in this order: `fleet runner add NAME --host H --abi amd64 --user U --key KEY --farmd-url http://127.0.0.1:PORT`, `fleet runner verify NAME` (it reports `farmd down` until the bootstrap, which is expected), `fleet runner bootstrap NAME --bindir DIR --rc`, `fleet runner register NAME`, `fleet runner verify NAME`.

## Provider specs (on-demand and cloud)

A spec (`daemonarchy-runner-provider@1`) is argument-vector templates, never a shell string:

```json
{ "schema": "daemonarchy-runner-provider@1", "name": "mycloud", "kind": "cloud", "default_user": "builder", "ssh_wait": 900,
  "id_from": "json:id",
  "create": ["CLI", "create", "--name", "{name}", "--cpus", "{cpus}", "--memory-gib", "{mem_gib}", "--disk-gb", "{disk_gb}"],
  "ssh_info": ["CLI", "show", "{id}", "--output", "json"], "ssh_info_map": {"host": "network.ip"},
  "list": ["CLI", "list", "--output", "names"], "delete": ["CLI", "delete", "{id}"] }
```

- A command is one argv array, or a list of them run in order. A step may be `{"argv": [...], "ignore_failure": true}`, for a delete step that fails when the thing is already gone.
- Placeholders: `{name} {id} {abi} {cpus} {mem_gib} {mem_mib} {disk_gb} {image} {host} {workload} {farmd_port} {ssh_port}`, the spec's `vars`, and `--var K=V` values (`requires` lists the ones that must be given). `{{` and `}}` are literal braces. Every template is rendered before anything runs, so a typo fails at once. `provider check` prints them.
- `id_from`: `trim` (create's output), `json:PATH`, `regex:RE` (first group), or none (the id is the name).
- ssh address: `ssh_info` output is parsed as JSON or `key=value` lines and mapped by `ssh_info_map` (dotted paths; default keys host, user, port). `ssh_info_regex` ({key: regex with one group}) and `ssh_static` ({key: template}) add to it. `jump_via_host` reaches the instance through its host runner.
- On-demand specs set `needs_host`. Their commands then run on the `--on` runner, as one quoted ssh argument.
- `install` (optional) runs after create and before the address is read. It suits a spec that installs the base image as a separate step.
- Never put a secret in a spec or a `--var`. The provider's own CLI holds its login. Output of a failing command is shown trimmed, so keep the CLI quiet about credentials.

The examples in `fleet/runner-providers/` are `libvirt-freebsd`, `qemu-mac-freebsd`, `bhyve-freebsd`, `jail-freebsd` and a `cloud.example` template. Check a provider's commands against the host's tooling (`provider check`) before relying on it.

## Lifecycle

`create` records the runner as `creating`, owned by this inventory's id, before it runs anything. It then runs the steps in order: provider create, install, ssh address, wait for ssh, farmd bootstrap, register in the farm config and fleet registry, verify, and `ready`. Each finished step is recorded. Running `create` again resumes after the last good step and never runs a finished step twice. A failure leaves the record in state `failed`, so that `delete` can clean up what was made.

`delete` refuses unless the record says this inventory created it (`created_by_inventory`, and its `owner` matches the inventory id). Static hosts and anything made elsewhere therefore cannot be destroyed. `delete` drains the runner (waiting up to ten minutes for running tasks), unregisters it and runs the provider's delete steps. It then runs `list` and requires the instance to be gone, because storage is reclaimed only when the provider no longer lists it. If it is still listed, the record stays as `delete_failed` and the command fails. Delete again after fixing the cause. A failed delete step that left nothing behind counts as success.

## Sizing: `runner plan`

Measured baselines: amd64 world and chromium builds run on 24 vCPU, 48 GiB and 400 GB. aarch64 world builds start at 16 vCPU, 32 GiB and 300 GB, since smaller aarch64 VMs are too fragile on disk. Ports builds need about 2 GiB per job (`mem = 2 x cpus + 4`). `plan` reads the newest twelve runs of `~/.local/share/farm-o13y/RUN/metrics/ABI-*.prom`. Peak memory utilization of 85% or more adds 50% to memory. Observed disk use plus 20% sets the disk. Lost tasks advise fewer jobs per runner (`--maxrun`). `create` uses the same plan for any size not given.

## Tests

`//system/farmd-cpp:fleet_runner_test` runs the lifecycle against fake provider commands and a fake ssh, with no real VM. It covers create, update and registration, verify, resume without re-running create, delete refusals, the handling of storage that is not reclaimed, on-host quoting and the dry run.
