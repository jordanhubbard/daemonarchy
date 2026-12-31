# Using the build farm (farmd, farmctl, farmctl fanout)

The farm runs builds and other jobs on a set of worker hosts instead of on your own machine. Every host runs `farmd`, a small job service; `farmctl` is its client. In the unreleased 1.7 series every host is a farm of one, and a host joins a larger farm only when its operator opts in. `make` and `pkg` on such a host are thin shims that submit farmd jobs (see [`make` and `pkg` shims](make-pkg-shims.md)).

This guide is for someone who wants to submit a build or a test run. The design is in [farm-service](roadmap/farm-service.md), [farm-submission-collection](roadmap/farm-submission-collection.md) and [farm-mesh](roadmap/farm-mesh.md).

## Prerequisites

- `farmctl` on your PATH (built from `system/farmd-cpp`; packaged as `//pkgs/core/farmd:farmd_nix`).
- A reachable `farmd`. On a host set up with `system/farmd-cpp/etc/farmd-local-setup.sh` it listens only on the unix socket `/var/run/farmd/farmd.sock` (group `wheel`), and `farmctl` uses that socket by default. For a remote worker, open an ssh tunnel to its `127.0.0.1:7391` and set `FARMD_ENDPOINT=http://127.0.0.1:LOCALPORT` (or pass `--endpoint`).
- For several workers: a registry or farm config listing them. Use your own untracked copy of `fleet/farm.example.json` (for `farmctl farm` and `farmctl fanout`) and `fleet/farmd-fleet.example.lua` (for `farmctl fleet`). Host names, jump hosts and key paths never belong in the repository.
- Run `farmctl farm`, `fanout` and `scrape` from a checkout of the repository (they read `fleet/config.json`, `fleet/farm.costs.json` and use `git`), or pass `--repo DIR`. They need `ssh` and `git` and nothing else on the controller; a worker needs `sh`, `tar` and Bazel. The C++ `farmctl srcsync` supplies the optional [source-shard path](source-shards.md); no Python adapter is required.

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

Notes from `farmctl --help`:

- `task run` and `task attach ID` replay and follow the log. Ctrl-C cancels the job and waits for farmd to settle it (exit 130); the detach key (default Ctrl-]) leaves it running (exit 7), and `task attach ID` reconnects later, even from another terminal.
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

`fleet submit` ranks eligible workers by free slots, then CPU, then memory, skips draining, full, wrong-architecture or low-disk workers (default under 20 GiB free; `--min-disk-gib`), and prints the worker and the task id. `--worker NAME` overrides, `--exclude WORKER` skips one. With `--retries N` it supervises the job and submits it again elsewhere if its worker is lost; `farmctl fleet job JOB` shows the attempts. The job's workspace must exist on the chosen worker, so sync the tree first (see [source shards](source-shards.md)) or exclude workers that lack it.

## Build many targets in parallel: farmctl fanout

`farmctl fanout` (`system/farmd-cpp/fanout.cpp`) is the 1:n submit-and-collect driver that `make buildworld` and "build all ports" map onto:

```sh
farmctl fanout --config fleet/farm.local.json --commit REF --targets targets.txt \
    --abis amd64,aarch64 --chunk 100 --retries 2 --report report.json
```

- This is the building block of [release builds](release-builds.md) (`farmctl build world|ports|release`), which enumerate the targets from the manifests. `targets.txt` holds one Bazel label per line. `farmctl farm targets --config CONFIG COMMIT` prints the sorted target list per ABI; its JSON (`{"amd64": [labels]}`) is accepted by `--targets` as it is (the labels of the ABIs given by `--abis`), as is a plain file of one label per line. A worker's own `bazel_flags` (its farm-config entry) are added to every chunk's Bazel command, after `farm.chunk_flags`.
- The commit's tree is put on every reachable worker first (as shards, see [source shards](source-shards.md)); a worker that cannot get it is not used.
- Each chunk is placed on the worker with the most room. A worker that answers "reject" (its own CPU, memory, disk I/O or queue pressure) is not asked again until it has room. A worker that stops answering is treated as away and its chunks are queued for the others. Infrastructure failures are retried elsewhere up to `--retries`; a real build error is reported as failed and not retried.
- The exit status is 0 only if every chunk built on every ABI. `--report FILE` writes the JSON summary (workers used and excluded, per-ABI counts). `--no-sync` skips the tree distribution.

The older static partitioner is `farmctl farm sync|targets|plan|run|stop --config CONFIG COMMIT` (`run --mode fill|topup|proof`; the old order `farmctl farm CONFIG run COMMIT` also works); `farmctl farm --help` lists the modes. `farmctl scrape` records the farm over time (see below). These replaced `scripts/fleet/farm.py`, `fanout.py` and `o13y-scrape.py`; every flag and the config file formats (`farm.json` with `workers`, `cache_url`, `workdir`, `out_root`; the targets file, one label per line) are unchanged. The `farmctl` key of the config is no longer read: the drivers talk to each worker's `farmd` endpoint in-process.

## Release builds: farmctl build world, ports and release

`farmctl build world` (the base manifest), `farmctl build ports` (the `everything` manifest: every buildable package) and `farmctl build release` (base and desktop as release blockers, everything advisory behind them) run the fan-out above for you: they find your farm (a farm of one without a fleet), enumerate the targets from the distribution manifests, build with back-pressure, retries and failover, keep going past failures and report per manifest and ABI, with `--resume` and `--detach`. See [release builds](release-builds.md). `make buildworld` and `make -C /usr/ports build-all` run them.

A worker that is slow or over-committed must not hold its backlog hostage while others idle: `--pool` makes the chunks items of a shared pool with claims, stealing and verify-before-work, see [the shared task pool](farm-pool.md).

## Disk space on the workers: farmctl farm gc

`farmctl farm gc [--worker NAME]... [--dry-run] [--max-age S] [--keep-recent N] [--keep-trees N] [--max-used PCT] [--keep GLOB]` removes stale Bazel output bases, old trees and shards on every worker at once, never what a running or queued task names; `farmctl farm gc --local --yes` does it for the host you run on. `farmctl farm gc` also stops orphaned Bazel servers (`--orphan-minutes`, `--no-reap`). `farmctl build` runs it before and after (see [release builds](release-builds.md#disk-space)). Farm config keys: `farm.gc_keep` (names never removed) and `farm.base_budget_mib`.

## Operating the farm

For the person who runs the workers. Flags below are from `farmctl --help` and `farmctl fleet tune`.

**Roll a farmd update.** Build a bundle with `farmd bundle OUT --version V --farmd BIN [--farmctl BIN]` (optionally sign it, then pass `--sig FILE`), then push it to every worker in the registry:

```sh
farmctl --registry ~/.config/farmctl/fleet.json fleet update --bundle OUT --version 1.7.16 [--sig FILE] --now
farmctl --endpoint URL update status             # one node: state of its self-update
```

`fleet update` goes through the registry one worker at a time and waits for each to come back as the new version before it starts the next; a worker that already runs that version or newer is skipped, and it stops at the first worker that is unreachable or refuses. Without `--now` a worker installs when it is idle; with `--now` it restarts at once and re-adopts its running tasks (`shutdown_tasks=keep`), and each worker must be running as many tasks as before. The restart is done by farmd itself, so the update cannot start a farmd that is stopped: start it first (`farmctl fleet deploy` or the rc.d service), then update. Watch `farmctl fleet status` between workers if you push by hand.

**Turn on shard serving.** On each worker that should be a peer for source shards: `farmctl fleet tune --mesh-src-dir ~/bz/shards NODE -- SSH-COMMAND...` sets `mesh.src_dir` in its farmd config and restarts it (a running task survives the restart; `--no-restart` only edits the file). See [source shards](source-shards.md). The same command sets limits (`--per-cpu K` or `--max-running N`, `--metrics cpu,mem,disk,io`).

**Failover.** Jobs submitted with `farmctl mesh submit` (and `fleet submit --retries N`) are owned, replicated and, when the owner is dead, taken over by another member at a higher epoch, so the job runs once; a partitioned owner that is still alive keeps its job. `farmctl mesh members`, `mesh jobs` and `mesh job KEY` show who is alive, who owns what and why a job moved. `farmctl fanout` does its own placement: a worker that stops answering is treated as away and its chunks go to the others; an infrastructure failure (killed Bazel server, missing tree, registry or DNS failure) is retried up to `--retries`, a build error is not.

**Caches.** Builds read a shared Bazel remote cache with `--config=fleet --remote_cache=URL`; farm runs upload with `farmctl farm ... run --mode fill|topup`. See [the shared build cache](shared-build-cache.md). A full disk on a worker shows as "Disc quota exceeded": clean with `farmctl srcsync gc`.

**The fleet page.** The `farmd-fleet` service subscribes to every worker's event stream and shows load, running and queued jobs, builds and each worker's health, live; `/v1/metrics` on each farmd feeds `farmctl scrape`: see [the fleet page and metrics](fleet-ui-and-metrics.md). Check it before and after a rolling update.

## Troubleshooting

- **Exit 3**: the worker refused on purpose (429 queue full, 503 overloaded or draining). Overload is judged on the worker's rolling mean over `reject_window` (default 60 s) for CPU and disk I/O, so a short spike does not refuse work, while memory and disk space refuse at once; see `status.utilization.mean_1m` and `mean_5m`. Nothing was queued. Submit to another worker or wait the `Retry-After` seconds; do not loop on the same worker.
- **Exit 4 / "unreachable"**: farmd is not running, the tunnel is down, or (for the unix socket) your user is not in the socket's group (`wheel`).
- **`422 exceeds_capacity`**: the job asked for more memory or time than the worker allows. Lower the request; the maximum is 4 GiB and 8 hours, defaults 1 GiB (shipped host configs) and 4 hours, per [farm-service](roadmap/farm-service.md) (limits may differ per kind and per worker config).
- **A chunk fails with "Disc quota exceeded" or a missing tree**: a worker's disk is full. `farmctl srcsync gc` (run by every sync) keeps the two newest trees and any a running task builds in; remove old trees under the worker's `~/bz/farm`.
- **Do not put secrets in task arguments**: they appear in the job list (the web page redacts by heuristic only).
- See also [the fleet web page and metrics](fleet-ui-and-metrics.md).
