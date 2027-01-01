# Managing the build farm and its workers

This chapter is for the operator of a Daemonarchy 1.7 or later farm. It covers what the farm is, how
workers are added and removed, how the farm is configured, how capacity and back-pressure work, how
jobs survive a lost worker, how the shared build cache is reached, how to watch the farm, and how to
drain, update and troubleshoot it. Command names and configuration keys are those of `farmctl` and
`farmd` as built from `system/farmd-cpp`. Host names and addresses below are placeholders:
`WORKER-A`, `CACHE-HOST`, `TAILNET-NAME`, `LAN-ADDRESS`.

## 1. What the farm is

Every host runs `farmd`, a job service. `farmd` accepts tasks (a kind, arguments, limits and labels),
runs them under the limits it was configured with, keeps their logs and reports its state on
`GET /v1/events`. `farmctl` is the client. Builds, test runs and package steps are all farmd tasks.

A **farm of one** is a single host running `farmd`, with no fleet registry, no mesh and no cache
beyond its own. It is the default on every 1.7 host. `make` and `pkg` on such a host are shims that
submit farmd jobs to it. Nothing else has to be configured for a farm of one to build.

A larger farm is the same `farmd` processes joined together:

- **Workers** are the hosts (physical, VM, jail or cloud) that run `farmd` and accept work.
- **Membership** is the mesh: workers gossip their member tables, so any worker can list the others
  and notice when one stops answering. One seed address is enough to join.
- **Admission** is local. Each worker decides for itself whether it can take a task and refuses the
  rest. No coordinator accepts or rejects on the workers' behalf.
- **Durable jobs** are owned by one worker, replicated to peers and taken over by a peer when the owner
  is lost.
- **Client-side drivers** (`farmctl fleet submit`, `farmctl fanout`, `farmctl build`) place and collect
  work. A driver can stop without losing the work, because the workers and the mesh hold it.

The farm has no mandatory orchestrator. Losing the host that ran a driver does not lose a job that was
submitted as a mesh job.

## 2. Workers

A worker is a host with `farmd` bound to a listener and, for a member of a larger farm, a mesh
section. The default listener is `127.0.0.1:7391` on TCP, or the unix socket
`/var/run/farmd/farmd.sock` (group `wheel`) on a host set up with
`system/farmd-cpp/etc/farmd-local-setup.sh`. `farmctl` uses the socket by default.

Each worker reports its ABI (`amd64` or `aarch64`), its CPUs, its memory and its disk. `farmctl
capabilities` shows what the node can run, and `farmctl status` shows its utilization, its running and
maximum task counts, its backlog and whether it is accepting or draining.

Workers of one ABI build the same targets; a task submitted with `--arch` or `fleet submit --arch` is
placed only on a worker of that ABI. Keep the ABI of each worker stated in the farm configuration, not
inferred.

## 3. Adding and removing workers

There are three ways a worker joins, depending on what it is.

**A host you already run.** Install `farmd` and `farmctl` built for the host's ABI, start `farmd`
(the rc.d service on FreeBSD, or a systemd user unit), then register it:

```sh
farmctl fleet join WORKER-A http://WORKER-A.LAN-ADDRESS:7391 --registry ~/.config/farmctl/fleet.json
farmctl fleet leave WORKER-A --registry ~/.config/farmctl/fleet.json
```

`fleet join` writes a JSON registry entry once the node answers a status request. A Lua registry is
edited by hand. To find nodes announcing themselves over mDNS, run `farmctl fleet discover`, or add
`--discover` to `farmctl fleet status`.

**A host that runs the runner inventory.** `farmctl fleet runner` keeps static hosts, on-demand VMs
and jails, and cloud VMs as data in `~/.config/farmd-fleet/runners.json`:

```sh
farmctl fleet runner add WORKER-A --host HOST-ADDRESS --abi amd64 --user BUILDER --key KEY-PATH --farmd-url http://127.0.0.1:27501
farmctl fleet runner verify WORKER-A        # ssh, ABI, CPUs, memory, disk and farmd answering
farmctl fleet runner bootstrap WORKER-A --bindir DIR --rc
farmctl fleet runner register WORKER-A
```

`create` and `delete` build and remove on-demand and cloud runners from provider specs. `delete` only
removes what the inventory created, and it drains the runner first. `register` writes the worker into
the farm configuration and the fleet registry. Key paths are recorded; key content and tokens are never
written to the inventory.

**A cloud worker.** Stock cloud images need the steps that `fleet-runners` records: a working `doas` or
`sudo -n`, disk resized before `farmd` is placed, and a supervised tunnel to the node's `farmd` unless the
node can reach its endpoint directly. Tailscale gives a node a private address on `TAILNET-NAME`;
`tailscale up --hostname=WORKER-A --accept-dns=false --accept-routes=false` joins it.

**Removing a worker.** Drain it, wait for its tasks to finish, then remove it:

```sh
farmctl --endpoint http://WORKER-A.LAN-ADDRESS:7391 drain
farmctl --endpoint http://WORKER-A.LAN-ADDRESS:7391 status     # running goes to 0
farmctl fleet leave WORKER-A --registry ~/.config/farmctl/fleet.json
farmctl fleet runner remove WORKER-A                           # static hosts: the host itself is not touched
farmctl fleet runner delete WORKER-A                           # on-demand or cloud runners this inventory created
```

A worker that leaves while holding mesh jobs does not lose them: the jobs are taken over (section 6).

## 4. The farm configuration file

Drivers read a farm configuration, copied from `fleet/farm.example.json` to an untracked file such as
`fleet/farm.local.json` or `~/.config/farmd-fleet/farm.json`. It holds placeholders only; real host names,
jump hosts and key paths stay out of the repository.

```json
{
  "cache_url": "http://CACHE-HOST:9200",
  "farmctl": "farmctl",
  "workdir": "~/bz/farm",
  "out_root": "~/bz/farm-out",
  "workers": [
    {"name": "amd64-a", "abi": "amd64", "cpus": 24, "jobs": 24, "mem_gib": 31,
     "farmd": "http://127.0.0.1:17391",
     "ssh": ["ssh", "-o", "BatchMode=yes", "WORKER-A"]},
    {"name": "amd64-small", "abi": "amd64", "cpus": 8, "jobs": 4, "mem_gib": 8, "fanout_slots": 2,
     "ssh": ["ssh", "-o", "BatchMode=yes", "WORKER-B"]}
  ]
}
```

Keys, as the drivers read them:

| Key | Meaning |
|---|---|
| `cache_url` | the shared Bazel remote cache (top level, or per worker for a worker that reaches a different one) |
| `workdir` | where trees and shards live on each worker (default `~/bz/farm`) |
| `out_root` | Bazel output roots on each worker |
| `workers[].name`, `.abi` | the name the worker is known by and its ABI (`amd64` or `aarch64`) |
| `workers[].cpus`, `.jobs`, `.mem_gib` | what the worker has, and how many Bazel jobs it may run |
| `workers[].fanout_slots` | how many Bazel servers a build runs at once there (overrides `mem_gib` and CPUs) |
| `workers[].farmd` | the worker's `farmd` endpoint (a loopback tunnel end for a remote worker) |
| `workers[].ssh` | the ssh argv used when `farmd` is not reachable |
| `workers[].bazel_flags` | added to every chunk's Bazel command on that worker, after `farm.chunk_flags` |
| `workers[].git_url` | where a worker fetches the commit itself when source shards do not apply |
| `farm.chunk_flags` | Bazel flags for every chunk |
| `farm.gc_keep` | names that `farmctl farm gc` never removes |
| `farm.base_budget_mib` | per-worker size budget for Bazel output bases (default 6144) |

Build options that are not in the file are given on the command line (`farmctl fanout --abis`,
`--chunk`, `--retries`, `--report`). Secrets never go in this file; the farm uses token files named by
`--token-file` or `FARMD_TOKEN_FILE`.

`farmd` itself takes its configuration as a JSON or Lua file, and it reads `FARMD_*` environment
variables for a fixed set of keys (for example `FARMD_LISTEN`, `FARMD_MAX_RUNNING`, `FARMD_STATE_DIR`).
Its main keys are:

| Key | Meaning |
|---|---|
| `node`, `listen`, `unix_socket`, `unix_socket_group`, `unix_socket_mode` | identity and listeners (`node` may be `@hostname`) |
| `state_dir` | where tasks, logs and the journal live |
| `tokens_file`, `shared_token_file`, `enforce_auth`, `require_tls`, `tls` | authentication and TLS |
| `max_running` | tasks that may run at once (default: the CPU count) |
| `thresholds.run`, `thresholds.reject` | utilization at which the worker queues and at which it refuses (`0 < run <= reject <= 1`) |
| `reject_window`, `mean_window_1m`, `mean_window_5m` | the rolling windows that admission and reporting use (seconds) |
| `max_backlog`, `backlog_ratio`, `retry_after`, `start_settle` | queue length and the retry hint sent with a refusal |
| `shutdown_tasks` | `keep` (tasks survive a restart and are re-adopted) or `stop` |
| `limits`, `default_limits` | maximum and default wall, cpu, memory, disk and log size per task |
| `kinds_dir`, `kinds` | the task kinds a worker runs; a kind names its program and argument pattern |
| `run_as` | the unprivileged user ordinary tasks run as |
| `update` | the self-update source: `url`, `allowed_signers`, `pinned_digests`, `interval`, `drain` |
| `gc` | stale output removal: `max_age_seconds`, `max_total_bytes`, `interval` |
| `mdns` | `announce`, `name`, `group`, `port`, `addresses` |
| `metrics` | which measurements feed admission: `cpu`, `mem`, `disk`, `io` |
| `mesh` | membership and jobs (section 6) |

A worker's limits are its own: a request above `limits` is refused with `422 exceeds_capacity`, not
clamped. Set `fleet tune` values rather than editing the file by hand:

```sh
farmctl fleet tune WORKER-A --per-cpu 1 --metrics cpu,mem,disk,io -- ssh WORKER-A
farmctl fleet tune WORKER-A --max-running 8 --start-settle 20 -- ssh WORKER-A
farmctl fleet tune WORKER-A --mesh-src-dir ~/bz/shards -- ssh WORKER-A
```

`fleet tune` edits the keys in place and restarts `farmd`; a running task survives the restart
(`--no-restart` only edits the file).

## 5. Capacity, queues and back-pressure

Each worker runs at most `max_running` tasks. Tasks beyond that wait in a queue bounded by `max_backlog`,
and `backlog_ratio` sets how far the queue may grow relative to the running count before the worker
refuses.

Admission compares the worker's load with its thresholds. Load is judged on rolling means: a
refusal for CPU or disk I/O needs the 1-minute mean (`reject_window`, default 60 s) to stay above
`thresholds.reject`, so a short spike does not refuse work. Memory and disk space refuse at once. The
worker's state is one of:

- `accepting`: takes work.
- `busy`: the 1-minute mean is above 80%; work still runs, and new work may be queued.
- `overloaded`: refusing, because the load has stayed above the reject threshold for the window.
- `full`: the queue or the running count is at its maximum.
- `draining`: refusing new work, finishing what it has.

A refused submission answers `429` (queue full) or `503` (overloaded or draining) with a `Retry-After`.
Nothing is queued. `farmctl` exits 3 for this. The client submits to another worker or waits; it does
not loop on the same one.

`farmctl fleet submit` ranks the eligible workers by free slots, then CPU, then memory. It skips
draining, unreachable, full, wrong-ABI and low-disk workers (default: under 20 GiB free;
`--min-disk-gib` changes it). `farmctl fanout` does the same for each chunk of a build: a worker that
refuses is not asked again until it has room, and a worker that stops answering is treated as away and
its chunks go to the others.

Over-commit is a worker setting, not a driver setting. With `--pool`, `farmctl build` puts the chunks in
a shared task pool: a worker may claim a bounded number of items beyond its slots, but an item it has
not started stays available to others. Each item is verified with its pool authority before it starts
(`begin`), so a stolen item is dropped rather than run twice. The pool's authority is one `farmd`
(`--pool-home NAME`); its claim and lease rules are `--pool-claim-ttl` and `--pool-lease-ttl`. The
pool's journal is copied to the checkpoint sink, and another `farmd` takes over the pool at a higher
epoch if its home is lost, so the pool outlives its home.

Each worker looks after its own stuck tasks. A task that exceeds its wall-clock, CPU, memory, disk or log
limit is stopped with `wall time limit exceeded` (or the matching message), and its process group is
killed after the kind's `kill_grace_seconds` (default `kill_grace`). A task that stops writing output
for `farm.stall_after` seconds (default 600) is detected by the worker, which classifies it by failure
mode: a stall in a build is cancelled and retried elsewhere, a task that breaks its own limits is failed
and not retried, and a lost lease returns the work to its owner or the pool. Build failures are reported
as failed and not retried. Infrastructure failures (a killed Bazel server, a missing tree, an unreachable
registry) are retried on another worker up to `--retries`, and the driver and the pool see the outcome
either way.

## 6. Durable jobs and the mesh

A worker with `mesh.enabled = true` joins the mesh. Members exchange their member tables and heartbeats
by gossip; each member is `alive`, `suspect` or `dead` by how long its heartbeat has been silent in the
local view (`suspect_after`, `dead_after`). A dead member is forgotten after `forget_after` (default 6 h).

```lua
mesh = { enabled = true,
  seeds = { "http://WORKER-A.LAN-ADDRESS:7391" },   -- one seed is enough; seeds are never forgotten
  mdns = true,                                       -- or find peers on the LAN by mDNS
  replicas = 2 }
```

A **mesh job** is submitted through any member. The member that receives it becomes the job's owner.
The owner runs the job with the worker's own supervisor (placement, retries, attempt leases), writes the
record after every attempt change and replicates it to `replicas` peers. If the owner dies, the
highest-priority live replica takes the job over at `epoch + 1`, re-attaches to the attempt that is
running, and does not start another. An owner that is only partitioned sees the higher epoch when the
partition heals and steps down, so the job runs once.

```sh
farmctl mesh members                              # every peer: alive, suspect or dead, and how long
farmctl mesh submit --retries 2 --arch amd64 --label owner=me bazel -- /path/to/tree --output_user_root=/path/out build //pkgs/core/ls
farmctl mesh jobs                                 # the merged ledger: job, state, owner, epoch, attempts
farmctl mesh job KEY                              # spec, owner, epoch, replicas and why each attempt moved
farmctl mesh cancel KEY
```

A job's limits (`--wall`, `--mem-mib`, `--cpus`, `--disk-mib`, `--cpu-seconds`) go into its spec; a request
above the node's maximum is refused. Jobs are not removed from the mesh when they finish.

**Checkpoints.** With `mesh.checkpoint` the owner also writes each job record to an S3-compatible
bucket, in the background, so a slow store never delays a job. Each epoch is its own object, so an old
owner cannot overwrite a record written at a higher epoch. A new node on the same checkpoint directory
(`mesh.checkpoint_dir`) or the same bucket recovers the jobs whose owner is gone. Credentials are read
from key files or from `FARMD_S3_ACCESS_KEY` and `FARMD_S3_SECRET_KEY`, never from the configuration.

**Source shards.** With `mesh.src_dir` set, a worker announces the source shards it holds and serves
them to peers by digest. A peer that needs a shard asks the mesh who holds it. Content is verified by the
reader, so a bad peer costs a retry, not a wrong tree. `farmctl srcsync` and `fanout` use this path first
and fall back to the object store and then to `git`.

**Fleet driver placement.** `farmctl fleet submit --retries N` is the supervised form without the mesh:
the client keeps the attempts and resubmits on an eligible worker when the first one is lost
(`farmctl fleet job JOB` shows them). Use `mesh submit` when the job must survive the client too.

## 7. The shared build cache

The cache is a Bazel remote cache (`bazel-remote`, HTTP) with an S3 tier behind it, run by your
operator on `CACHE-HOST`. Builds read it and, when asked, write to it. A worker still executes its own
actions on a miss; the cache is not remote execution.

```sh
bazel build --config=freebsd-amd64 --config=fleet --remote_cache=http://CACHE-HOST:9200 //:world                          # read only
bazel build --config=freebsd-amd64 --config=fleet --remote_cache=http://CACHE-HOST:9200 --remote_upload_local_results //:world  # also write
```

`--config=fleet` turns uploads off and sets a 30 s remote timeout. `farmctl farm ... run --mode fill`
builds and uploads, `topup` reads first and uploads only what is missing, and `proof` builds one worker with
no uploads, where every action should hit. Hits need the same inputs and ABI; keep the ABI configs
(`freebsd-amd64`, `freebsd-aarch64`) separate.

**Reaching the cache from another network.** A worker on the same LAN uses the LAN address. A QEMU
user-network VM sees its host as `10.0.2.2`; `farmctl cache relay CACHE-HOST:9200 LISTEN_PORT` gives it
a TCP path. A cloud worker reaches the cache over Tailscale: it joins `TAILNET-NAME`, and its
`cache_url` names the cache host's tailnet address (`http://CACHE-TAILNET-NAME:9200`). Where the cache
host cannot be reached even over the tailnet, `farmctl cache proxy UPSTREAM PORT` gives a read-only view
(writes answer 405), and `farmcache serve` runs a local-disk cache that reads through to the release
cache. Cloud workers hold no signing keys, no S3 keys and no cache write credentials.

Results in the cache are unsigned and are not release inputs.

## 8. Watching the farm

**The CLI.** These are the commands to start with:

```sh
farmctl status                               # this node: utilization, running/max, backlog, accepting or draining
farmctl status --json                        # the same, for scripts (now, mean_1m, mean_5m)
farmctl fleet status --registry FILE         # one line per worker; exit 4 if any is unreachable
farmctl task list --state running
farmctl task get ID
farmctl task logs ID -f                      # follow a task log (the last 1 MiB; --all for the whole log)
farmctl task cancel ID
farmctl fleet job JOB                        # supervised attempts of one job across the registry
farmctl scrape --interval 30 OUTDIR http://WORKER-A.LAN-ADDRESS:7391 -- http://CACHE-HOST:9200
```

Exit codes: 0 ok, 1 error, 2 usage, 3 back-pressure, 4 unreachable, 5 not found, 6 task did not succeed,
7 detached, 130 cancelled. `task run` and `task attach` stream output: Ctrl-C cancels and waits for the
worker to settle the task; the detach key (default Ctrl-]) leaves it running, and `task attach ID` reconnects
later.

**The web page.** `farmd-fleet` subscribes to every worker's event stream and serves a page at
`http://127.0.0.1:8099/` (bind it to one LAN interface to share it, with `--listen LAN-ADDRESS:8099`):

```sh
farmd-fleet --registry FILE --listen LAN-ADDRESS:8099 --mdns --name FLEET-NAME
farmctl fleet service install-events FARMD-FLEET [REGISTRY] --listen LAN-ADDRESS:8099
```

It has four views:

- **Workers**: one card per worker with its health (`connecting`, `live`, `polling`, `stale`,
  `unreachable`), its CPU, memory and disk I/O, running against the limit, backlog and admission state.
  A card opens the worker page: a chart of the last samples, stream counters and the worker's tasks.
- **Tasks**: running, queued and recently finished tasks with filters for state, worker, kind and text.
  Arguments are redacted by heuristic only.
- **Builds**: each build, with per-ABI progress and its failed roots.
- **Components**: it lists what can be built and packaged (the same list as `farmctl list`) under a query
  builder. Quick filters (search, category, kind, license, manifest, built, packaged) add conditions; the
  advanced filter shows them as blocks matching all (AND) or any (OR) of their conditions, each block or
  condition negatable with NOT, blocks inside blocks, and each with its own count. `= is`, `!= is not` and
  `~= matches` (a glob with `*` or `?`, otherwise any part of the value, whatever the case; never a regular
  expression). The same filter is shown as text, editable, and copied as a `farmctl list` command
  ([the language](building.md#select-with-an-expression)); the page address carries it, so it can be shared.
  Building or downloading first shows the count and the dependency graph and asks for confirmation.
- **Graph**: the dependencies of a selection, or what a release run still has to build, folded by directory.

The page's controls are per-worker **drain**, **undrain** and **cancel** of a task. Controls are refused
unless the listener is loopback and `--controls-token-file FILE` (mode 0600) is given. Posting to
`/api/action` goes to the worker named in the request. Publishing build progress from a driver needs
`--allow-publish` or `--publish-token-file`.

JSON for scripts: `/api/fleet`, `/api/worker/NAME`, `/api/tasks?state=...`, `/api/builds`,
`/api/components`, `/healthz`. `/metrics` on the page exposes its own counters. Each `farmd` exposes
Prometheus text on `/v1/metrics` (task run and wait histograms, finished counts by state, lease losses,
mesh members and jobs). `farmctl scrape` records them over time.

The page is unauthenticated and read-only on a LAN: anyone who can reach its port sees worker names, load
and task kinds. Do not put secrets in task arguments; the page redacts only by heuristic.

## 9. Draining, updating and safe reboots

**Drain** stops a worker accepting new work and lets its running tasks finish:

```sh
farmctl drain                                # this node
farmctl --endpoint http://WORKER-A.LAN-ADDRESS:7391 drain
farmctl --endpoint http://WORKER-A.LAN-ADDRESS:7391 undrain
```

A draining worker answers `503` to new work and reports `draining` in its status. `fleet submit` skips it.
Mesh jobs it owns move to a replica when it stops heartbeating, or when it leaves.

**Update** builds a bundle and pushes it. Sign it if the farm verifies signatures (`--sig FILE`):

```sh
farmd bundle OUT --version 1.7.16 --farmd BIN --farmctl BIN
farmctl update push OUT --version 1.7.16              # installs when the worker is idle
farmctl update push OUT --version 1.7.16 --now        # restarts at once; running tasks are re-adopted
farmctl --registry ~/.config/farmctl/fleet.json fleet update --bundle OUT --version 1.7.16 --now
farmctl --endpoint URL update status                  # state of one worker's self-update
```

`fleet update` goes one worker at a time, waits for each to return at the new version, checks that it
runs as many tasks as before, and stops at the first worker that does not come back. A worker already at
that version or newer is skipped.

**Safe reboot.** `farmctl safe-reboot --check` reports whether a host can reboot now without killing an
agent session or a farm job; the scheduled reboot runs only when the check passes, so every reboot
schedule on a farm host goes through `safe-reboot`.

**Garbage collection.** `farmctl farm gc --dry-run` lists stale Bazel output bases and old trees on every
worker; drop `--dry-run` to remove them. It never removes what a running or queued task names.
`farmctl farm gc --local --yes` does it for the current host only.

## 10. Troubleshooting

- **Exit 3**: the worker refused on purpose. Nothing was queued. Submit elsewhere or wait `Retry-After` seconds.
  Check `farmctl status` for `mean_1m` and `mean_5m` to see whether it is CPU, disk I/O, memory or disk space.
- **Exit 4, or a worker `unreachable`**: `farmd` is not running, the tunnel is down, or your user is not in the
  socket's group. Check the tunnel first, then the service on the worker.
- **`422 exceeds_capacity`**: the job asked for more memory or time than the worker allows. Lower the request.
  The maximum is set in the worker's `limits`.
- **A chunk fails with "Disc quota exceeded" or a missing tree**: the worker's disk is full. Run
  `farmctl farm gc` and remove old trees under the worker's `workdir`.
- **A worker shows `polling` on the page**: its `farmd` predates the event stream; update it.
- **A worker is missing from the page**: it is not in the registry and no reachable mesh member lists it.
  Check the registry and `farmctl fleet status --registry FILE`.
- **A mesh member shows `dead` to its peers**: it is probably advertising a NAT address. Set `mdns.addresses`
  or `mesh.endpoint` to a reachable address.
- **Cache hits are missing**: the inputs differ (another commit, ABI or `--action_env`), or the build read
  without `--config=fleet`. Compare the Bazel summary line.
- **Cache uploads fail with HTTP 500**: the cache process runs as a user that does not own its data directory.
  This is an operator-side fix.
- **A task stopped with "wall time limit exceeded"**: raise the request's `--wall` within the worker's limit, or
  split the work. Do not raise the worker's limit to hide a stuck task.
- **A stuck task**: `farmctl task logs ID -f` shows whether it is still writing. Cancel it with `farmctl task cancel ID`
  and let the driver retry it on another worker.
- **Secrets in a job**: they appear in the job list and the page. Rotate the secret and move it into a file the
  task reads.
