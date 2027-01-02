# Release builds on your farm: `farmctl build world|ports|release`

Release engineering on Daemonarchy is manifest driven, and any user is a potential release engineer. Three manifests define what a release is. This guide shows how to ask your farm to build them: the world, the whole collection of packages, or the release gate. The handbook chapter [Building software, components and releases](handbook/building.md) describes the build model, and [Managing the build farm and its workers](handbook/farm.md) describes the farm.

| Manifest | Is | Gate |
|---|---|---|
| `base` (`profiles/base.manifest.json`) | the console system: every member of `//:world`, the kernel, Nix, the installer, farmd, the shims and the developer tools | **blocking** |
| `desktop` (`profiles/desktop.manifest.json`) | `base` plus the Hyprland desktop | **blocking** |
| `everything` (`profiles/everything.manifest.json`) | the superset of `base` and `desktop` plus every buildable package of `pkgs/` that `.bazelignore` does not prune (every `upstream_build`, `daemonarchy_pkg` and `nix_pkg` target, so each port and its `_nix` pair) | advisory |

`base` and `desktop` are release blockers: a release does not ship until both build. `everything` runs in the background as validation that the whole collection works; its failures are reported and never block. The manifest format is in [distribution manifests](roadmap/distribution-manifests.md).

## What it does

```sh
farmctl build world        # the base manifest              (also: make buildworld, farmctl world)
farmctl build ports        # the everything manifest        (also: make -C /usr/ports build-all, farmctl ports)
farmctl build release      # base and desktop, plus everything behind them (advisory, lower priority)
```

1. **Finds your farm**: `--config FILE`, else `$FARMCTL_FARM`, else `~/.config/farmd/farm.json`, else `fleet/farm.local.json` of the checkout (the format is `fleet/farm.example.json`). With none of these the **local farmd is the farm**: a farm of one worker of this host's ABI, reached on `$FARMD_ENDPOINT`, else `/var/run/farmd/farmd.sock`, else `127.0.0.1:7391`. A user with no fleet can run all of this on one host.
2. **Picks the commit**: `HEAD` of the checkout, or `--commit REF`. A tree with uncommitted changes is refused when the commit is `HEAD` (the farm builds a commit, not your files); `--allow-dirty` builds the commit anyway and says that your changes are not in it. Nothing is committed for you. The commit's tree is put on every worker through the [source shards](source-shards.md) and each worker is checked for it before it gets work; a worker that cannot get the tree is left out and named.
3. **Enumerates the targets from the manifests**, in C++, without Python and without Bazel on your machine. A manifest names roots; `build/closure` rules resolve them per ABI: includes first, the default roots and the roots of default components, filtered by `arch`, minus `exclude`. Each root becomes labels: `bazel:LABEL` is that label; `world:members` is `WORLD_MEMBERS` plus the ABI's own list of `build/world_members.bzl` (so arch-specific members only go to their ABI); `port:CATEGORY/NAME` is the package of `build/ports/ports_index.json` (name target plus its `_nix` pair). A port with no package in the tree is listed under `unbuilt_refs` in the report and is not a failure. `--list` prints the result and exits. `--targets FILE` (one label per line) replaces the manifests, for a build of your own.
4. **Fans out** over all workers of each ABI with the [fanout](farm-usage.md#build-many-targets-in-parallel-farmctl-fanout) driver: chunks (`--chunk`, default 100 labels) placed on the worker with the most room, back-pressure honoured (a refusing worker is not asked again until it has room), a lost worker's chunks given to the others, infrastructure failures retried (`--retries`, default 2), a real build error not retried. Bazel runs with `--keep_going`, so **one failing package never stops the rest**; every failure is reported at the end. `--fail-fast` stops at the first failed chunk instead.
5. **Reports**: progress on stderr while it runs (chunks done and total per ABI, failures so far, workers up and excluded), then a table on stdout and, with `--report FILE`, the JSON.

`release` runs `base` and `desktop` (one deduplicated target set per ABI) at normal priority and starts `everything` on the same farm at farmd task priority -10. The two runs share one slot count per worker (a Bazel server needs about 6 GiB, so a worker with `mem_gib` 11 has one slot), so they never overcommit a worker, and `everything` takes a slot for an ABI only while the blockers have nothing queued for it: it follows them and never delays them. Every worker is asked for its room once per round, all at once, so one slow worker does not hold up the others. Progress is one line per manifest and ABI every `--progress-interval` seconds (default 15). `--no-background-everything` turns the background run off.

The workers are not given the whole tree up front (unless the farm config says `"srcsync": {"lazy": false}`): each chunk brings the shards of what it reads, placement prefers the worker that holds most of them, and the next queued chunks are fetched ahead ([on-demand trees](source-shards.md#on-demand-trees-the-default-of-farmctl-build)).

## Prerequisites

- `farmctl` on your PATH, run from a checkout of the repository (or `--repo DIR`), with `git` and, for a remote farm, `ssh`.
- A farm: workers running `farmd` with the Bazel version in `.bazelversion` (see [farm usage](farm-usage.md)), or one host running `farmd`. The shared Bazel cache is what makes a world build fast: without `cache_url` in the farm config every worker builds everything itself ([shared cache](shared-build-cache.md)).
- Workers need `sh`, `tar`, Bazel and the disk for the trees and outputs under `workdir` and `out_root`.

## Options

| Option | Meaning |
|---|---|
| `--manifest NAME\|FILE` | build these manifests instead of the command's default (repeatable); a FILE is a manifest of your own, which may `include` the shipped ones |
| `--gate NAME=blocking\|advisory` | change the gate of a manifest |
| `--only PATTERN` | only labels matching the glob (repeatable): `--only '//pkgs/core/*'` |
| `--abis amd64,aarch64` | default: the ABIs of your workers that the manifest supports |
| `--report FILE\|DIR` | where the report goes; the [ledger](#restarting-a-release) goes beside it (default `~/.local/state/farmctl/build-<command>-<commit>.json`). A DIR keeps `release.json`, `release.ledger.jsonl`, `release.out` and `release.err` together |
| `--resume REPORT\|LEDGER\|DIR` | continue a previous run: what its ledger says is built is not built again, and the run appends to the same ledger and logs; a report with no ledger beside it rebuilds only what failed or was left unfinished |
| `--detach` | run the whole command as a farmd job on the local farmd and print the task id |
| `--supervise` | restart the driver with `--resume` when it dies without a result (see [Restarting by itself](#restarting-by-itself---supervise)) |
| `--verify-graph [--sample N]` | check the graph against `bazel cquery` under each ABI's platform on a sample of the labels, the schedule against the graph, the query errors and the pkg-config requirements of the dependencies; builds nothing |
| `--abi-graph` | read the graph of each ABI from `cquery` instead of the union `query`: no other CPU's nodes, the toolchain's and implicit edges; slower, cached per ABI |
| `--no-graph` | build the flat label list in chunks, without the graph scheduler (see [How the build is scheduled](#how-the-build-is-scheduled)) |
| `--pool` | use the shared task pool instead of the default placement ([the shared task pool](farm-pool.md)) |
| `--no-sync`, `--poll S`, `--label L`, `--json`, `--list` | see `farmctl build --help` |

### Closing the terminal

`--detach` submits `farmctl build ...` itself as a job on your **local** farmd (the unix socket or `$FARMD_ENDPOINT`), with the commit already resolved, so the build outlives your terminal. Follow it with `farmctl task attach ID` (Ctrl-C cancels, the detach key leaves it running, as for any [farm job](farm-usage.md#submit-and-watch-one-job)). The job runs as the user of that farmd, so the checkout, the farm config and any ssh keys of a remote farm must be readable by it; the report is written to `~/.local/state/farmctl/build-<command>-<commit>.json` on that host (or `--report`). Without `--detach` the client must stay up, and **Ctrl-C cancels every submitted task** cleanly: running chunks are cancelled on their workers, the partial report is printed and written, and the exit status is 130.

### Restarting a release

When a release is restarted, the logs, the release ledger and the components already built are kept, not started over. Every run of `farmctl build` keeps three things together:

- **The ledger**, `FILE.ledger.jsonl` beside the report (`release.ledger.jsonl` in a `--report DIR`): an append-only file with one JSON object per line, written as each event happens with one `write(2)` on an append descriptor, so a run killed with SIGKILL, a crash or a reboot of the driver host loses nothing already recorded. Events (`ev`, with a UTC time `t`): `run_start` (commit, command, farm, workers, manifests with gate and target counts, whether it resumes and how many nodes were already built), `node_built`, `node_failed` and `node_blocked` (commit, ABI, label, the manifests it belongs to, the worker and farmd task that built or failed it, the failed root a blocked node waits on), `worker_excluded` (worker and reason), `gc` (what was freed on a worker) and `run_end` (exit status, interrupted, counts). A last line torn by a kill is skipped when the ledger is read.
- **The report snapshot**: `release.json` is rewritten every `--progress-interval` and as soon as SIGINT or SIGTERM is seen, not only at the end, so a killed run leaves a report that says `"complete": false` and what had been built when it was written (after SIGKILL it can be one interval behind the ledger, which is the record to trust).
- **The logs**, with `--report DIR`: `release.out` (the table and report) and `release.err` (progress lines) in that directory. A restart into the same directory opens them for appending.

`--resume DIR` (or the ledger, or the report beside it) continues the release: the commit is the ledger's unless `--commit` says otherwise; the manifests are the ones of its last `run_start` (give `--targets FILE` again if the run used one); the nodes the ledger records as built on that commit are marked built in the scheduler, so they are not scheduled again and their dependents are released at once; progress counts (`built N/M`) and the report include them; and new events and log lines are appended to the same files. If the commit differs, the run says so and takes nothing on trust: every node is scheduled again, and the remote cache answers for what did not change. A node recorded as failed or blocked is built again, as is anything with no `node_built` line.

```
farmctl build release --report ~/rel/1.7.0-rc1 --detach          # first run
farmctl build release --resume ~/rel/1.7.0-rc1 --detach          # after a kill or a reboot: same ledger, same logs
```

### Restarting by itself (`--supervise`)

`--supervise` runs the driver as a child of a small supervisor and starts it again with `--resume DIR` when it dies without a result: killed by a signal (`kill -9`, the OOM killer, a crash) or any status the driver never returns. A result is never retried: built (0), release blockers failed (1), usage (2), advisory failures (3) and interrupted (130) end the supervisor with the same status, and Ctrl-C or SIGTERM are passed to the driver and end the run. The restarts back off (5 s, doubling to 5 minutes) and stop after `--max-restarts N` crashes (default 10) inside an hour; the supervisor then exits 125. What the farm was doing carries over: the ledger says what is built, chunks already running are picked up by their keys, and the shared Bazel cache makes anything else cheap. The run directory is `--report DIR` or `--resume DIR` (an existing directory, or one ending in `/`), else a new one under `~/.local/state/farmctl/runs`; `supervisor.log` there records each crash and restart.

```
farmctl build release --supervise --report ~/rel/1.7.0-rc1/ --manifest base
```

To survive a reboot of the control host, run that command from a user service (`Restart=on-failure`, `WantedBy=default.target`) with the same `--report` directory: the service starts the supervisor again after the reboot, and it resumes from the ledger.

## Reading the result

```
MANIFEST     GATE      ABI      STATUS       TARGETS    BUILT  FAILED  PENDING
base         blocking  amd64    ok              2363     2363       0        0
desktop      blocking  amd64    ok              2383     2383       0        0
everything   advisory  amd64    FAILED          3126     3120       1        5
  FAILED everything/amd64 //pkgs/x/y:y  (worker WORKER, task TASK_ID)
```

- **FAILED** lists each failing label with its worker and farmd task id; the log is `farmctl --endpoint <that worker's farmd> task logs ID`. When a failed chunk's log does not name the failing label, the whole chunk is listed with a note.
- **PENDING** are labels not built and not named as failing: the rest of a failed chunk (Bazel skipped them behind the failure, or their result was not read), or chunks left when you cancelled or `--fail-fast` stopped. `--resume` builds them again; with the cache they are hits.
- The **exit status**: `0` every selected manifest built; `1` a blocking manifest failed, or the build could not run (no workers, no tree, unknown manifest); `2` usage, or a dirty tree; `3` only advisory manifests failed (the release blockers passed: `release_blockers_passed` is true in the JSON); `130` cancelled. A failing `everything` never masks a failing blocker: if both fail the status is 1 and both are in the report.
- The JSON (`--report`, schema `daemonarchy-release-build/1`) has the commit, the farm (workers used, excluded and away), `cache.hit_rate` when the cache serves bazel-remote metrics, and per manifest: `name`, `gate`, `status`, `unbuilt_refs` and per ABI `targets`, `built`, `failed` (label, worker, task, log) and `pending`. Rebuild what failed: `farmctl build world --resume report.json`.

Gates are per manifest. A manifest you name yourself is advisory unless you pass `--gate NAME=blocking`; a `--targets` list is blocking for `world` and `release` and advisory for `ports`; `farmctl build ports --gate everything=blocking` makes the all-ports build fail the command.

## Manifests are nodes of the graph

Each manifest is also a Bazel target, one per ABI: `//profiles/graph:<name>-<abi>` (`//profiles/graph:desktop-amd64`). Its deps are the manifest's resolved roots and the manifests it includes, generated from `profiles/<name>.manifest.json` by `//build/manifest:graph.bzl`, so the JSON stays the only list. It is a meta-package: building it builds its whole closure, dependencies first, with the host requirements of everything in it, and its output is the release index `<name>-<abi>.release-index.json` (`daemonarchy-release-index/1`: the members, the files of each, and the refs that have no target yet).

```sh
farmctl build --farm //profiles/graph:desktop-amd64   # like any node: the graph, leaves first, over the farm
bazel build //profiles/graph:desktop-amd64            # the same target on one FreeBSD host
```

A run that names a manifest (`--manifest NAME`, `world`, `ports`, `release`) adds its node to the targets, so the index is built last and is blocked if any member failed. A manifest FILE of your own has no node, nor does a run without the graph (`--no-graph`, or a failed query).

What is not a property of the graph, and stays with the driver: whether a manifest is blocking or advisory, that `everything` runs in the background at a lower priority, `--only`, `--resume` and the ledger, and the per-manifest report. The index lists outputs; it is not signed or published. Bazel skips a target whose dependency is incompatible with the platform, so a manifest that names, for an ABI, a package which cannot build on it produces no index for that ABI. A worker that builds the node itself fetches the outputs of its closure unless `chunk_flags` says otherwise. The rules that resolve refs exist twice, in `graph.bzl` and in `release_build.cpp` (which still resolves them for `--list` and the report before there is a tree to query): change them together.

## The everything manifest

`profiles/everything.manifest.json` is generated, not edited: `farmctl build everything-manifest [--tree DIR] --write` scans `pkgs/**/BUILD.bazel` for `upstream_build`, `daemonarchy_pkg` and `nix_pkg` rules, skips what `.bazelignore` prunes, and writes `base` and `desktop` as `includes` plus one root per package, sorted. Regenerate it in the change that adds or removes packages. `release_build_test` validates the shipped manifests against the schema and the generator's rules.

## `make`

| Command | Runs |
|---|---|
| `cd /usr/src && make buildworld` (or `make world`, `make -C /usr/src buildworld`) | `farmctl build world` |
| `cd /usr/ports && make build-all` (or `make all` at the top of `/usr/ports`) | `farmctl build ports` |

`build-all` is the closest equivalent of `poudriere bulk -a`. See [make and pkg shims](make-pkg-shims.md). `make installworld` copies the staged world; it does not build.

## Disk space

Builds leave things behind, and rebuilding the same components must not make it worse. Release engineering manages the disks of every worker, bare metal and VM guests alike.

- **Stable output bases.** The chunks of a `build` command do not get a fresh Bazel output base each. Chunk N of a worker builds in `~/bz/farm-out/rel-<abi>-<slot>`, the lowest slot free on that worker (one Bazel server per base, so one base per concurrent chunk), and later runs reuse the same bases: the Bazel action cache stays warm when you rerun the same commit or `--resume`, and the disk use is bounded by the number of slots. A base is trimmed (its `execroot` and `install` removed) at the end of a chunk when it is larger than `farm.base_budget_mib` of the farm config (default 6144). A different commit lives in its own tree and so in its own output base inside the same slot; those whose tree has been removed are cleaned by the gc. (The older `farmctl fanout` keeps one output base per chunk, `<label><idx>`, and its script removes it when the chunk ends: the remote cache holds the results. For warm local reuse, use the build commands.)
- **`farmctl build`** runs the gc on every worker before the run (output bases unused for two hours; the trees are handled by the shard sync) and after it ends, also on Ctrl-C (a base that a task still stopping names is busy and stays), unless `--no-gc`. The summary and the report (`gc`, `freed_kb`) say what was freed per worker.
- **Low disk.** A worker whose farmd reports disk utilization of 0.92 or more is given no chunk (farmd's own admission refuses at about that level). The progress line says `low disk: NAME`, the worker is cleaned in the background (oldest bases first, down to 80% full) and used again when it has room.
- **`farmctl farm gc`** does it by hand, on all workers at once:

```sh
farmctl farm gc --dry-run                 # what would go, per worker
farmctl farm gc --max-age 7200 --keep-recent 2 --keep-trees 2 --max-used 85
farmctl farm gc --worker WORKER --keep 'mybase*'
```

  It removes, under `~/bz/farm-out`, output bases that no running or queued task names (read from the worker's farmd: with no answer nothing is removed) and that were not used for `--max-age` seconds (default 3600), except the `--keep-recent N` (default 2) most recent of each family (the part of the name before its first digit: `rb`, `rel-amd`), names starting `chromium` or `farmd-build`, `cache`, `install`, and names matching `--keep` or the farm config's `farm.gc_keep` list; and the output bases inside `rel-*` whose tree no longer exists. Old trees under `~/bz/farm` and the shard cache `~/bz/shards` go through the worker's farmd (`POST /v1/srcsync/gc`, which keeps `--keep-trees` trees and the busy ones). With `--max-used PCT`, a disk above it is cleaned further, oldest first (recent ones too, but nothing younger than five minutes) until it is below. Names come from `ls` on the worker, are checked against `[A-Za-z0-9._-]+` and quoted; anything else is ignored.
- **`farmctl farm gc --local`** is for the host you run farmctl on (the dispatcher). It lists Bazel output bases whose worktree is gone (`--output-user-root DIR`, default `~/.cache/bazel/_bazel_$USER`) and entries of `~/bz/farm` and `~/bz/shards` (`--scratch DIR`), only those older than 24 hours and not named in a running process's command line, and removes them only with `--yes`. Listing a large output root takes a while.

## How the build is scheduled

A manifest is a list of labels, but what they need is a graph. Cutting the list into chunks and running one `bazel build --keep_going` per chunk lets every chunk build the shared dependencies (curl, boost, glib, ...) it reaches first, on whichever worker, while other workers build them again at the same time (the remote cache only helps after the upload), and lets one failed leaf fail every dependent in every chunk, so one root cause shows up as hundreds of failures. `farmctl build` therefore schedules the dependency graph (`--no-graph` gives the flat list back):

1. **The graph.** Once for all ABIs (the graph does not depend on the ABI: a query sees every branch of a `select()`, and the build skips an incompatible explicit target), on the worker with the most `mem_gib` (then CPUs), in the tree of the commit, `bazel query` (loading phase only: no toolchain, nothing is built; the labels are quoted in the query file, a `+` as in `libc++` is an operator otherwise) gives the rule targets of the `//` repository that the manifests' labels depend on, and the dependency edges between them (`--noimplicit_deps`; a dependency that goes through an external repository or a file counts as an edge between the nodes at its ends). The answer is cached in `$FARMCTL_CACHE_DIR` (default `~/.cache/farmctl`) per commit, ABI and label set, so only the first run of a commit pays for the query; a graph with a cycle is refused before anything is built. The run prints the node and edge counts and how long the query took (minutes for the whole closure on a busy worker). If the query cannot be had, the run says why, with the tail of Bazel's own stderr, and builds the flat list. `--graph-from FILE` uses a graph file instead (the cache format: one node per line, then its dependencies, tab separated); `--list-graph` reads the graph and prints the nodes, edges, level histogram, the ready set and the roots for each ABI, and builds nothing.
2. **Leaves first, each node once.** A node is READY when every dependency is BUILT. Chunks are made only from READY nodes: blocking nodes (the closure of `base` and `desktop`) before advisory ones, then by the longest path up to a manifest root and the number of dependents, with nodes that share a dependent kept together. A chunk names only its READY labels, so what it needs below is found in the shared remote cache and each shared dependency is built exactly once, by one worker, whichever manifest needs it. When a chunk ends, the nodes it made READY are queued at once (a wavefront, not level by level), so every worker stays busy up the tree. Chunks are made only for as many slots as are free, and are made smaller when fewer nodes are READY than there are free slots, so the whole farm is used as soon as there is anything to do. Advisory nodes (only `everything` needs them) go to farmd at a lower priority.
3. **Failures.** When a node fails, everything above it is BLOCKED: it is not started, and the report names the root cause. A chunk that fails without saying which node did is tried again node by node before any node is called failed; infrastructure failures are retried as before. The final report lists the root failures with what each blocks, for example `FAILED //pkgs/ftp/curl:curl (aarch64) blocks 143 labels (//pkgs/sysutils/nix:nix, ...)`, and per manifest and ABI the `blocked` labels with `by` (the root). `--resume` builds the failed roots and everything they blocked, assuming what it does not name is built.
4. **Progress.** One line per manifest and ABI, `ready N, running M, built X/Y, failed F, blocked B, waiting W` (waiting: not ready, a dependency is not built yet), and one line per ABI of how much of the possible parallelism is in use: `parallelism [amd64]: 12 chunks running (480 nodes), 9 ready nodes for 3 free slots (the ready set is the most that could start now), 7410 waiting on dependencies; cores busy 31 of 48`. The ready set is the width of the graph at that moment: when it is smaller than the free slots the build is limited by the graph (a long chain), when it is larger the limit is the farm.

`--pool` replaces the placement above with a shared task pool: workers claim up to their slots plus an over-commit, an idle worker steals what a busy one has not started, and each farmd verifies a claim before it starts the task ([the shared task pool](farm-pool.md)). Pool events go to the ledger and the pool's depth, claims and steals to the progress snapshot.

## Stopped runs leave nothing running

farmd kills a cancelled task's process group, but the Bazel server and the sandboxed compilers it started are outside it, and the chunk script's closing `bazel shutdown` never runs. So, when a run stops (Ctrl-C, `--fail-fast`), every cancelled chunk is followed by a cleanup over the worker's ssh (not its farmd, which answers slowly on a loaded worker): `bazel --output_user_root=BASE shutdown`, then TERM and, after three seconds, KILL for what is left, which means the processes whose command line names `--output_user_root=BASE` or a path under it, and their descendants. A chunk that somebody cancels with `farmctl task cancel` gets the same cleanup. The cleanup leaves a base alone when another running or queued task names it (farmd's list; if farmd does not answer, a live task's shell on the worker's process list stands in) and always leaves `chromium*`, `farmd-build*`, `cache`, `install` and `farm.gc_keep` names.

`farmctl farm gc` also finds orphans left by anything else (a `kill -9` of the driver): a Bazel server (`A-server.jar`) whose output base no running or queued task names, whose newest `command.log` is older than `--orphan-minutes` (default 30), is stopped with its processes; `--no-reap` skips it and `--dry-run` lists them. If a worker's farmd does not answer, gc still works over ssh and takes the busy bases from the task shells on the process list.

## How many chunks a worker takes

Each chunk runs a Bazel server, about 6 GiB at its start. A worker takes at most `fanout_slots` chunks of the run at once (worker config); without it, with `mem_gib` set, the limit is one per 4 GiB of `mem_gib` when farmd reports memory utilization (`status.utilization.mem`), else one per 6 GiB. On top of that no chunk is placed unless `mem_gib` x free memory fits another 6 GiB server now, so a worker already busy with other work takes fewer and an idle one takes more: a 16 GiB worker that is idle takes up to 4 chunks (2 per round, as its memory is used up the next round sees less), one that is 80% used takes none. The chunk's own memory cap (`0.7 x mem_gib / slots`, what its Bazel is given with `--local_resources=memory`) is the unit of "does another fit"; the 6 GiB above is that unit for the default of one server per 6 GiB. A worker that is accepting and has none of this run's chunks on it always takes one, whatever its utilization says (a file cache such as ZFS ARC counts as used, so an idle 8 GiB worker can read 40% busy). Workers left out of a run are named with the reason in the progress line (`excluded: NAME (reason)`) and in the report; only a worker that cannot be given the tree is left out, never because the gc or a slow status call failed. Set `mem_gib` for every worker; use `fanout_slots` to fix the number by hand (for example 3 for a 16 GiB machine and 2 for an 8 GiB one). `fleet/farm.example.json` shows both.

## Progress on the fleet page

A release, world or ports run is a build on the fleet page ([the farmd-fleet service](fleet-ui-and-metrics.md#builds)). Two things make it one, and neither is a file the page reads: every chunk task the driver submits carries the label `build=RUN_ID`, so the service groups them live from the workers' event streams; and the driver publishes its progress to the service, `POST FLEET/v1/builds/RUN_ID` (`--fleet-url URL`, default `$FARM_FLEET_URL`; `--fleet-token-file FILE`, default `$FARM_FLEET_TOKEN_FILE`, when the service wants a publish token). The body carries the state (`running`, `done`, `failed`, `cancelled`), the targets, built, running and failed counts per ABI summed over the manifest rows, and the failed roots; it is sent best effort, off the run's thread, at every stage change and at most every 5 s, so an unreachable service never slows the run. The page then shows a bar per ABI and the failed roots.

The driver also writes its own small snapshot (`daemonarchy-progress/1`, see `system/farmd-cpp/release_progress.hpp`) at every stage change and every `--progress-interval`, as the run's record: to `$FARM_PROGRESS_DIR` (default `~/.local/state/farmd/progress`) as `RUN_ID.json` and, with `--report DIR`, to `DIR/release.progress.json`. It is for the operator and scripts (`jq`); the fleet page does not read it. `--no-progress` turns the snapshot (and the publishing) off.

## Cost

A warm world build (shared cache populated) finishes in minutes on a farm of several workers. A cold build, with nothing in the cache, takes hours. The `everything` build is larger than the world (about 3,100 targets against 2,400 per ABI) and mostly third-party code, so expect it to take longer than the world when cold.

## Troubleshooting

- **"the working tree has uncommitted changes"**: commit, pass `--commit`, or `--allow-dirty`.
- **"no worker answers and has the tree"**: farmd is not running or reachable (`farmctl status`; for a remote worker the tunnel), or the tree could not be put on the worker (disk full: "Disc quota exceeded" or "No space left"). Workers that are left out are named on stderr and in the report.
- **A manifest or a ref is unknown**: `no manifest named X` means `profiles/X.manifest.json` is not in the commit; pass a FILE.
- **Everything is PENDING after Ctrl-C**: expected; `--resume` the report, the ledger or the directory ([Restarting a release](#restarting-a-release)).
- **Nothing builds on a worker with no `cache_url`**: set it in the farm config.
- The tasks are ordinary farmd tasks labelled `fanout=1`: `farmctl task list` on a worker shows them, and `farmctl task cancel ID` stops one.

## Watching a run

- **Built counts move per target.** Each chunk writes Bazel's build event file, and the driver reads it every 30 seconds, so a target is recorded as built (ledger and counts) while its chunk is still running.
- **Failures name the error.** A failed root carries the failing action's `ERROR:` line and the first compiler, CMake or script error after it (`failed_roots[].note` in the progress snapshot and the report).
- **A cancelled task is not a failure.** Cancelling a chunk from outside the run queues it again, up to `--retries` times.
- **Stalled tasks are named.** A task that has written nothing for `stall_after` seconds (farm file; default 600, 0 turns it off) is logged once and listed in the snapshot's `stalled`. It is not killed. This needs workers running a farmd that reports `log_age_s`.
- **Listings and logs say what they cut.** `farmctl task list` keeps every unfinished task past its limit and says how many finished ones it left out. `farmctl task logs ID` prints the last 1 MiB and says how much precedes it; `--all` prints everything.

## Package steps

Every `upstream_build` package records the step its recipe is in (prepare, patch, configure, build, install, package, done) and everything it prints or writes to a `*.log` file (`build/rules/steps.sh`, into `steps.events` and `steps.out` of the Bazel output base). `farmctl` shows them:

- **One component, natively:** `farmctl build [-v] //pkgs/<category>/<name>:<name> [bazel flags]` builds on this host and prints `===> [n/N] package: step (elapsed)` with a running summary. `-v` adds Bazel's full output and every line of the recipes.
- **A release:** `farmctl build release|world|ports` always prints the same `===>` lines, with the worker, and a `----` line naming what is running, longest first. `-v` adds each recipe's output, prefixed with the worker and package.

Fetching a package's sources is a step too (`fetch`, `patch`, `fetched`). Targets built by native Bazel rules show a line per kind of action completed (`compile`, `archive`, `link`, `generate`, ...). Steps are read on a farm every 10 seconds; where an action may not write outside its sandbox (a strict Linux sandbox) recipe steps are not recorded.

- **On the farm:** `farmctl build --farm [-v] //label...` (or with `--config FILE`) builds the named components on the farm instead of this host; other options are those of `farmctl build release` (`--abis`, `--commit`, `--report`). With `--report DIR` the output goes to `DIR/release.out` and `release.err`.
- **For scripts:** `--json` prints one JSON object per line on stdout (`step`, `fetched`, `done`, `failed`, `running`, `output` with `-v`, then one `result`); Bazel's own messages go to stderr. `farmctl build release --json` prints only the final report; `--json-events` gives the records.

## Listing components

`farmctl list PATTERN...|--all [--kind KIND] [--long] [--every-target] [--json]` lists what can be built and packaged, from `bazel query` (so targets made by macros are there): package and kernel-module rules, and the programs under `//pkgs` and `//system`. A pattern starting with `//` is a glob on the label; any other on the name and the package. One label per line; exit status 5 when nothing matches.

## From the farm page

`farmd-fleet --repo CHECKOUT [--farmctl PATH] [--farm-config FILE]` adds a **Components** tab: search with the same globs or show all, and, when controls are on, tick components and architectures and build them on the farm, watching the same step records. Starting a build is a control: it needs `--controls --controls-token-file` and a loopback `--listen` (reach it from another machine with `ssh -L`). Browsing is read-only and works on the LAN listener. The service's checkout is what gets listed and built (its committed HEAD), and `BAZEL` in its environment is the Bazel it lists with.
