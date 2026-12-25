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
  same file `farmctl farm`, `fanout` and `fleet monitor` read. A fleet registry (`~/.config/farmctl/fleet.json`, `--registry`) gets the tunnel endpoint too
  when it exists. Registration writes `name, abi, cpus, jobs, mem_gib, farmd` (tunnel end `127.0.0.1:PORT`, ports from 17391), `ssh` argv,
  `cache_url` and `store_endpoint` (the inventory calls it `store_url`); `farmctl fleet monitor` opens the tunnels and the fleet page shows the runner.
- Provider specs: `~/.config/farmd-fleet/providers/NAME.json|lua`, or `fleet/runner-providers/` in a checkout (`--providers DIR`, or a file path to `--provider`).

## Commands

```
farmctl fleet runner plan --abi amd64|aarch64 [--workload world|chromium|ports|test|general] [--cpus N] [--history DIR] [--json]
farmctl fleet runner add NAME --host H --abi A [--user U --port P --key PATH --jump J | --ssh-arg ARG...] [--cpus --mem-gib --disk-gb --cache-url --store-url --label K=V]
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
- `ssh_options` (optional array): ssh `-o` options recorded with the runner and used by every later ssh to it. A new VM has fresh host keys, so the VM specs set
  `StrictHostKeyChecking=accept-new`. A recreated VM on a reused loopback port still conflicts with the old `known_hosts` line: run `ssh-keygen -R '[127.0.0.1]:PORT'` for it
  (only after checking the VM is the one you made).
- `install` (optional) runs after create and before the address is read, for a spec that installs the FreeBSD image or base image in a separate step.
- Never put a secret in a spec or `--var`; the provider's own CLI holds its login. Output of a failing command is shown trimmed, so keep the CLI quiet about credentials.

Tunnels: `fleet/systemd/farmd-tunnel@.service` is a user unit, one instance per runner (`systemctl --user enable --now farmd-tunnel@NAME`), reading
`~/.config/farmd-fleet/tunnels/NAME.env` (`PORT`, `JUMP`, `SSHPORT`, `TARGET`). It replaces ad-hoc `while true; ssh -L` loops. `fleet monitor --supervise` also opens its
own tunnels (ports from `--tunnel-base` by position in the farm config); both can run, the second to bind retries harmlessly.

Images and hosts (run on real hosts 2026-12-25): the VM specs boot a prepared copy of the Daemonarchy 1.6.x base image (`daemonarchy-base-1.6.2-ARCH.iso.xz`, installed with
the release's `test-qemu.sh`, then given user `jkh`, the worker key, passwordless sudo, the `fleet/config.json` packages and a first-boot script that grows the pool to the
resized disk). `libvirt-freebsd` gives the VM a fixed address by a DHCP reservation on the libvirt network (`--var mac= --var ip=`); a QEMU user-net VM on a Mac cannot
reach the LAN (macOS blocks it), so it uses the host loopback relays: `--cache-url http://10.0.2.2:9200 --store-url http://10.0.2.2:9100`. `qemu-mac-freebsd` refuses to start
when the host has less than disk + 60 GB free and passes `discard=unmap` so a guest that trims returns space to the Mac.

Examples in `fleet/runner-providers/`: `libvirt-freebsd`, `qemu-mac-freebsd`, `bhyve-freebsd`, `jail-freebsd` and a `cloud.example` template. `libvirt-freebsd` and `qemu-mac-freebsd` have been run on real hosts (see above); `bhyve-freebsd` and `jail-freebsd` have not.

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
registration, verify, resume without re-running create, delete refusals, storage-not-reclaimed handling, the on-host quoting and the dry run. The bhyve
and jail specs and any cloud spec have only been rendered by `provider check`; libvirt and QEMU-on-Mac created and deleted real VMs.
