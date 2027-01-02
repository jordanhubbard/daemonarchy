# Using the build farm (farmd, farmctl, farmctl fanout)

The farm runs builds and other jobs on a set of worker hosts instead of on your own machine. Every host runs `farmd`, a small job service; `farmctl` is its client. Every 1.7 host is a farm of one until its operator joins it to a larger farm. `make` and `pkg` on such a host are thin shims that submit farmd jobs (see [`make` and `pkg` shims](make-pkg-shims.md)).

This guide is for someone who submits a build or a test run. The design is in [farm-service](roadmap/farm-service.md), [farm-submission-collection](roadmap/farm-submission-collection.md) and [farm-mesh](roadmap/farm-mesh.md). To run the workers, see [Managing the build farm and its workers](handbook/farm.md).

## Prerequisites

- `farmctl` on your PATH (built from `system/farmd-cpp`; packaged as `//pkgs/core/farmd:farmd_nix`).
- A reachable `farmd`. On a host set up with `system/farmd-cpp/etc/farmd-local-setup.sh` it listens on the unix socket `/var/run/farmd/farmd.sock` (group `wheel`), and `farmctl` uses that socket by default. For a remote worker, open an ssh tunnel to its `127.0.0.1:7391` and set `FARMD_ENDPOINT=http://127.0.0.1:LOCALPORT` (or pass `--endpoint`).
- For several workers: a registry or farm config listing them. Keep your own untracked copy of `fleet/farm.example.json` (for `farmctl farm` and `farmctl fanout`) and `fleet/farmd-fleet.example.lua` (for `farmctl fleet`). Host names, jump hosts and key paths stay out of the repository.
- Run `farmctl farm`, `fanout` and `scrape` from a checkout of the repository (they read `fleet/config.json`, `fleet/farm.costs.json` and use `git`), or pass `--repo DIR`. They need `ssh` and `git` and nothing else on the controller; a worker needs `sh`, `tar` and Bazel. The C++ `farmctl srcsync` supplies the [source-shard path](source-shards.md).

## Submit and watch one job

```sh
farmctl status                                   # utilization, running/max, backlog, accepting or draining (JSON: now, mean_1m, mean_5m)
farmctl task run bazel /path/to/tree --output_user_root=/path/out test //pkgs/archivers/gzip/...   # streams the output like a local command
farmctl task submit --label owner=me bazel /path/to/tree --output_user_root=/path/out build //:world   # prints a task id
farmctl task logs ID -f                          # follow the log
farmctl task get ID
farmctl task list --state running
farmctl task cancel ID
```

- `task run` and `task attach ID` replay and follow the log. Ctrl-C cancels the job and waits for farmd to settle it (exit 130). The detach key (default Ctrl-]) leaves it running (exit 7), and `task attach ID` reconnects later, even from another terminal.
- Give your own `--output_user_root` so you do not share a Bazel server with another user.
- Use `--json` in scripts.
- Exit codes: 0 ok, 1 error, 2 usage, 3 back-pressure, 4 unreachable, 5 not found, 6 task did not succeed, 7 detached, 130 cancelled.

## Let the farm choose the worker

```sh
farmctl --registry ~/.config/farmctl/fleet.json fleet submit --arch amd64 bazel /path/to/tree --output_user_root=/path/out build //pkgs/core/ls
farmctl fleet status --registry FILE             # one line per worker; exit 4 if any is unreachable
farmctl fleet discover                           # nodes announcing themselves over mDNS
farmctl fleet join NAME ENDPOINT --registry FILE # add a node; `fleet leave NAME` removes it
```

`fleet submit` ranks eligible workers by free slots, then CPU, then memory. It skips draining, full, wrong-architecture and low-disk workers (default: under 20 GiB free; `--min-disk-gib`), and prints the worker and the task id. `--worker NAME` overrides the choice and `--exclude WORKER` skips one. With `--retries N` the client supervises the job and submits it again elsewhere if its worker is lost; `farmctl fleet job JOB` shows the attempts. The job's workspace must exist on the chosen worker, so the tree is synced first (see [source shards](source-shards.md)).

## Build many targets in parallel: farmctl fanout

`farmctl fanout` (`system/farmd-cpp/fanout.cpp`) is the 1:n submit-and-collect driver behind `make buildworld` and "build all ports":

```sh
farmctl fanout --config fleet/farm.local.json --commit REF --targets targets.txt \
    --abis amd64,aarch64 --chunk 100 --retries 2 --report report.json
```

- [Release builds](release-builds.md) (`farmctl build world|ports|release`) run this driver with the targets taken from the distribution manifests. `targets.txt` holds one Bazel label per line. `farmctl farm targets --config CONFIG COMMIT` prints the sorted target list per ABI; its JSON (`{"amd64": [labels]}`) is accepted by `--targets` as it is, limited to the ABIs given by `--abis`. A plain file of one label per line is accepted too. A worker's `bazel_flags` (its farm-config entry) are added to every chunk's Bazel command, after `farm.chunk_flags`.
- The commit's tree is put on every reachable worker first, as shards (see [source shards](source-shards.md)). A worker that cannot get the tree is not used.
- Each chunk is placed on the worker with the most room. A worker that answers "reject" (its own CPU, memory, disk I/O or queue pressure) is not asked again until it has room. A worker that stops answering is treated as away, and its chunks are queued for the others. Infrastructure failures are retried elsewhere up to `--retries`. A build error is reported as failed and is not retried.
- The exit status is 0 only if every chunk built on every ABI. `--report FILE` writes the JSON summary (workers used and excluded, per-ABI counts). A target incompatible with an ABI is skipped by Bazel: it is logged, counted in `targets_skipped` and left out of `targets_built`. `--no-sync` skips the tree distribution.

The static partitioner is `farmctl farm CONFIG sync|targets|plan|run|stop COMMIT` (`run --mode fill|topup|proof`); `farmctl farm --help` lists the modes. `farmctl scrape` records the farm over time (see [the fleet page and metrics](fleet-ui-and-metrics.md)). The drivers talk to each worker's `farmd` endpoint in-process. Config files are `farm.json` with `workers`, `cache_url`, `workdir` and `out_root`, and a targets file of one label per line. The `farmctl` key of the config is not read.

## Host requirements

A build job states what its worker must have installed, and the worker's farmd makes it so before the job starts.

- **What a job requires:** the baseline, `packages` in `fleet/config.json`, plus the `host_packages` of every recipe in the job's build-time closure (`upstream_build`, `port_build`/`port()`; `deps` and `tools` are the closure). `farmctl build` and `farmctl fanout` read the declarations from the graph with `bazel query` on one worker (cached per commit and label set). If the query fails, nothing is built.
- **Declare it in the recipe** when it takes a program or library from the worker: `host_packages = ["rust"]`, with pkg names. Prefer a monorepo component in `tools` or `deps` where one exists.
- **The worker:** farmd checks each package (`pkg info -e`) and installs the missing ones with `pkg install -y`, which brings their transitive run-time dependencies (as root, else `sudo -n` or `doas -n`). It never installs if the dry run says something would be removed. The task stays queued meanwhile.
- **Refusal:** if that cannot be done the task ends `cancelled` with an error starting `refused:` and never runs. The dispatcher places the job on another worker; it is reported as not built only when every worker of the ABI has refused it. farmd remembers a failure for 10 minutes.
- **farmd config:** `"host_packages": {"install": []}` turns installing off (missing packages are then refused); `check`, `plan`, `install` replace the commands. There is no default package manager outside FreeBSD.
- **Not covered:** `make` shim and `farmctl task submit` jobs, and `farmctl farm run`'s ssh path, carry no requirements. A farmd from before this change ignores them.

## Release builds: farmctl build world, ports and release

`farmctl build world` (the base manifest), `farmctl build ports` (the `everything` manifest: every buildable package) and `farmctl build release` (base and desktop as release blockers, everything advisory behind them) run the fan-out above. They find your farm (a farm of one, without a fleet), enumerate the targets from the distribution manifests, build with back-pressure, retries and failover, keep going past failures, and report per manifest and ABI. They take `--resume` and `--detach`. See [release builds](release-builds.md). `make buildworld` and `make -C /usr/ports build-all` run them.

A worker that is slow or over-committed does not hold its backlog while others idle: `--pool` makes the chunks items of a shared pool with claims, stealing and verify-before-work. See [the shared task pool](farm-pool.md).

## Disk space on the workers: farmctl farm gc

`farmctl farm gc [--worker NAME]... [--dry-run] [--max-age S] [--keep-recent N] [--keep-trees N] [--max-used PCT] [--keep GLOB]` removes stale Bazel output bases, old trees and shards on every worker at once. It never removes what a running or queued task names. `farmctl farm gc --local --yes` does the same for the host you run on. `farmctl farm gc` also stops orphaned Bazel servers (`--orphan-minutes`, `--no-reap`). `farmctl build` runs it before and after (see [release builds](release-builds.md#disk-space)). The farm config keys `farm.gc_keep` (names never removed) and `farm.base_budget_mib` bound what it keeps.

## Caches and the fleet page

Builds read a shared Bazel remote cache with `--config=fleet --remote_cache=URL`; farm runs upload with `farmctl farm ... run --mode fill|topup`. See [the shared build cache](shared-build-cache.md). The `farmd-fleet` service shows load, running and queued jobs, builds and each worker's health, live. See [the fleet page and metrics](fleet-ui-and-metrics.md).

## Troubleshooting

- **Exit 3**: the worker refused on purpose (429 queue full, 503 overloaded or draining). Overload is judged on the worker's rolling mean over `reject_window` (default 60 s) for CPU and disk I/O, so a short spike does not refuse work. Memory and disk space refuse at once. Nothing was queued. Check `farmctl status` for `mean_1m` and `mean_5m`. Submit to another worker or wait the `Retry-After` seconds. Do not loop on the same worker.
- **Exit 4 or "unreachable"**: farmd is not running, the tunnel is down, or your user is not in the socket's group (`wheel`).
- **`422 exceeds_capacity`**: the job asked for more memory or time than the worker allows. Lower the request. The limits are the worker's own `limits` (shipped defaults: 1 GiB and 4 hours per task, maximum 4 GiB and 8 hours; a worker may set other values per kind).
- **A chunk fails with "Disc quota exceeded" or a missing tree**: the worker's disk is full. Run `farmctl farm gc`, or remove old trees under the worker's `~/bz/farm`. Every sync runs `farmctl srcsync gc`, which keeps the two newest trees and any that a running task builds in.
- **Do not put secrets in task arguments**: they appear in the job list. The web page redacts by heuristic only.

## Stuck tasks

Each worker watches its own tasks. A task that has written nothing and used next to no CPU for `stall_seconds` (farmd config; default 1800, 0 turns it off) is stuck: farmd kills it, including a build server that left the task's process group. Silence alone is not enough, since a long compile or link prints nothing. "Next to no CPU" is less than `stall_cpu_seconds` (default 10) over that time, counted over the task's process group, every process whose command line names the task's directory or Bazel output root, and their children.

What happens next depends on how it failed:

| Failure | Worker's action |
|---|---|
| Stuck, or killed by something other than farmd (out of memory) | Runs it again, up to `stall_retries` times (default 1), if it was submitted with `"on_stall": "retry"` (farm chunks are); otherwise fails it |
| Wall, CPU, memory, disk or output limit | Fails it with the reason: it would fail again |
| The command exits with an error | Fails it |

A task that is still stuck after its retries fails with `stalled: ...`; the farm driver then tries it on another worker.

