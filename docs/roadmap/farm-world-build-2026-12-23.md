# World builds on the farm workers, with the shared cache and farm observability (2026-12-23)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals BUILD-002 and CACHE-001
- **Completion / archival evidence:** run 1 (`topup`, all seven workers, commit `c5e912580882`): the per-worker bazel logs and the scraped metrics, kept on the operator's host under `~/.local/share/farm-o13y/`; run 2 (`fill`), run 3, run 5 and the clean run 6 are recorded below. The runs are on a merge of the open pull requests, not on `main`.
- **Method:** `farm.py run --farmd-only` submits each worker's share as a farmd task, with the shared Bazel cache on; `scripts/fleet/o13y-scrape.py` records every worker's `/v1/metrics` and the cache's `/status` every 30 seconds; farmd is updated one worker at a time while the builds run.
- **Related:** [farm mesh](farm-mesh.md), [build farm](build-farm.md), [remote execution](remote-execution.md), [farm service](farm-service.md)

## Directive (operator, 2026-12-23)

Address the farm agents' P2P gaps. Once the rename is done, start world builds using the farm workers exclusively with the global object store
and Bazel caches on, and start performance monitoring through the farm's observability. Where it lacks something, add it and restart the farm
agents one at a time, so the build keeps running while the roll-out and failover features are tested.

## Setup

Seven FreeBSD workers: amd64 `msibsd` (24 CPUs), `macdaemon` (16), `freebsd` (8), and four aarch64 VMs (`cxw`, `lyf`, `yowza`, `cxw2`). The Bazel
cache is a bazel-remote on the file server (local disk, about 9 GB and one million objects at the start, no object-store backend and no endpoint
metrics). The VMs reach it through their host: `10.0.2.2:9200` is the host's loopback, which a relay forwards to the cache.
The target list is `labels(members, //:world)` plus the tests: 2,592 targets per ABI, dealt out by cost.

## Run 1: `topup`, cache read and written (commit `c5e912580882`, before the fixes below)

All seven workers ran a share as a farmd task; wall time 4,455 s, set by the slowest worker.

| Worker | Targets | Seconds | Actions | Remote cache hits | Local actions |
|---|---|---|---|---|---|
| amd64 `msibsd` (24 CPUs) | 1,297 | 120 | 34,299 | 76.1% | 8,222 |
| amd64 `macdaemon` (16) | 853 | 229 | 32,615 | 90.0% | 3,258 |
| amd64 `freebsd` (8) | 442 | 4,451 | 30,741 | 45.7% | 16,694 |
| arm64 `cxw` | 653 | 182 | 28,806 | 89.9% | 2,914 |
| arm64 `cxw2` | 542 | 190 | 29,171 | 93.4% | 1,935 |
| arm64 `lyf` | 854 | 329 | 32,257 | 90.4% | 3,105 |
| arm64 `yowza` | 543 | 215 | 30,367 | 93.7% | 1,920 |

Six of seven exited non-zero: the failures were the kernel module overlay and the test input of findings 4 and 5, both fixed afterwards.
The 8-CPU `freebsd` worker built 16,694 actions itself because its share held actions the amd64 cache did not yet have, and so set the wall time.

## What the run found

1. **The driver fell back to ssh without saying so.** `farm.py` runs a share through farmd and, when `farmd` is unreachable, over ssh. A registry
   whose endpoints had no tunnel made every worker take the ssh path, which bypasses farmd's admission control, leases and re-adoption. The
   driver has `--farmd-only` now: a worker whose farmd cannot take the share fails the run.
2. **Tunnel numbering.** The fleet monitor numbers its ssh tunnels by registry order, not by the registry's port plus 10000. Mapping by arithmetic
   crossed two workers' submissions once. The run config is built by asking each tunnel for its node name (`/v1/capabilities`).
3. **The arm64 VMs had no cache** (`Connection refused 10.0.2.2:9200`): no relay was running on their hosts. `farmctl cache relay` (then the Python `scripts/fleet/cache-relay.py`) is a
   relay; on two hosts macOS's local-network privacy refused it (`No route to host` from the interpreter while `curl` worked), so those hosts use a
   supervised `ssh -R` instead, which depends on the host that started it.
4. **A regression of the driver regrouping ([the taxonomy](monorepo-taxonomy.md)):** `pkgs/drivers/systree.bzl` overlaid `pkgs/drivers` onto the
   kernel source forest as `sys/modules`, so after the modules moved to `pkgs/drivers-*` and the existing categories, every module that names its
   sources as `../../dev/x.c` from `modules/<name>` failed to link (twelve of them in one run). The overlay is now built from
   `build/fetch/driver-classes.tsv`.
5. **A regression of the retirement:** `tests/inputs.bzl` still named a retired test by a package-relative label, so `//tests:docs_lifecycle_py` did
   not build.
6. **`service farmd restart` holds the invoking session open.** The rc.d script starts `daemon(8)` without detaching its own standard streams; over
   ssh the call never returns (a wrapper from the previous night's deploy was still waiting after 14 hours). The restart itself works.
7. **Restart under load works.** Restarting farmd on `amd64-msibsd` in the middle of its build: the build's processes were untouched, the new farmd
   logged `task.adopted` for the task, which went on running, and its uptime restarted from zero.
8. **The idle-install update path does what it says and no more.** A pushed release waits for the node to be idle and drains it meanwhile (the node
   rejects new work until the build ends). That is a safe roll-out and not a restart under load, so `--now` was added ([farm mesh](farm-mesh.md)); an
   older farmd ignores it, so the first hop to 1.7.4 used the idle path.
9. **Utilization.** The 24-CPU worker averaged 16% CPU over run 1 against about 40% on the others; its share is the largest and had the shortest
   run, so most of that is idle time after it finished.

## Rolling updates while the builds ran

1. **Idle-install path (1.7.3 to 1.7.4, all seven workers).** `update push` queued 1.7.4 on every node; each drained, kept running its build task,
   and, when that task ended, installed the release (`current -> releases/1.7.4`), restarted into it and accepted work again, unattended. The new
   metrics were live on the first node that did (`msibsd`, `cxw`).
2. **`--now` path (1.7.5 to 1.7.6, one amd64 and one aarch64 worker, each mid-build).** `farmctl fleet update --now` installed the release at
   once. The build task kept its id and its Bazel process, the new farmd logged `task.adopted`, `farmd_tasks_adopted_total` read 1, and the command
   checked that the number of running tasks was the same after the node came back (`running tasks before 1, after 1`). The first hop onto a
   farmd that has the feature cannot use it: 1.7.4 predates `--now` and drains instead, so a farm adopts it with one idle-install hop.
   The driver reported both runs as failed ("farmd did not take the run") because its blocking `farmctl task submit --wait` connection dropped
   when farmd restarted; the tasks themselves went on. `farm.py` now submits without `--wait` and polls the run's `done` file, so a restart
   is invisible to it.
3. **Restart under load with the old farmd (1.7.3).** `service farmd restart` in the middle of a build re-adopted the task as well; only the
   rc.d script's hung ssh session was wrong (finding 6).

## Run 3: the whole amd64 world on one worker, after the fixes

`amd64-msibsd` alone, `fill` (cache ignored on read), the full amd64 target list on the fixed tree: **2,314 s, exit 0, 45,499 actions, 20 of 20
tests passed, no kernel module link failure.** farmd on that node was restarted twice during the run (the `--now` update and the mesh
configuration); the task was re-adopted each time and the build never stopped.

## The mesh on real hosts

`amd64-msibsd` and `amd64-freebsd` run the mesh (farmd on the LAN address, peers by seed, checkpoints to the object store). A job submitted on
`freebsd` and then abandoned (its farmd stopped and the job killed, as a lost host): `freebsd` went suspect after 5 s and dead after about 15 s;
`msibsd` claimed the job at epoch 2 and ran it once to completion (`start`/`end` lines in the host logs: one `start` on `freebsd`, `start` and
`end` on `msibsd`); the checkpoint bucket holds the epoch 1 and epoch 2 records. When `freebsd` came back it did not take the job back. Found
there: its copy of the job stayed `running` at the same epoch, because gossip compared epochs only; digests now carry the update time (fixed,
rolled out as 1.7.7, convergence checked). The mDNS announcer could not start where another service already holds port 5353, so the real
configuration uses seeds; the launcher rolled the unhealthy release back by itself, which is the rollback feature working.

4. **The whole farm, under load (1.7.9 to 1.7.10, six workers).** With a world run building on all six, `farmctl fleet update --now` went through
   the amd64 mesh nodes and then the four aarch64 VMs one at a time. Every node: running tasks before 1, after 1; `farmd_tasks_adopted_total 1` and
   `farmd_tasks_lost_total 0` on each; the mesh stayed up (`msibsd` and `freebsd` alive to each other throughout). `macdaemon` stayed on 1.7.3 with
   the update queued, because its share (the kernel and the large builds) was still running and its farmd predates `--now`.
5. **The safety check earned its place.** The 1.7.8 roll stopped itself at `arm64-cxw` when its running count dropped (the clock-step bug below),
   before touching the remaining nodes.

## A clock step made farmd lose a live task

During the 1.7.8 roll the safety check of `fleet update --now` stopped on `arm64-cxw`: running tasks before 1, after 0 (`lost: process gone and
exit status unknown after restart`), while the task's Bazel and wrapper processes were still running. farmd identifies a process across a restart
by its start time, and on FreeBSD that was the wall-clock start. The VM's clock had been stepped forward about eight minutes after the task started
(the recorded start was 12:34:35, the same live process then reported 12:42:43, after the host had been off the network), so a healthy process
looked like a different one. The identity is now the start relative to boot, which a clock step does not move, and the older recorded form is still
accepted so tasks started by an earlier farmd are adopted across the update. Only a task already recorded in the old form when a step happens can
still be lost, which is what happened here.

## A worker host lost during the run

At 12:45 the Mac that hosts two of the aarch64 VMs (`cxw` and `cxw2`) fell off the network (ssh timed out; ping 50% loss at 370 ms), taking both
workers and their tunnels. Nothing in the static-partition driver reacts: `farm.py` waits on the lost worker's `done` file over ssh and keeps
waiting, so one lost worker stalls the whole run, and the share it held is not built elsewhere. This is the gap the mesh and `fleet submit --retries`
close (the lost task is resubmitted on another worker of the same ABI); `farm.py` is not on that path yet, and moving the world build onto supervised
jobs is the next step.

## Run 2: `fill`, cache ignored on read, on the fixed tree (`08b0360ffa`)

Six workers, 2,592 targets per ABI, every action executed locally (cache hit rate 0 by design); wall time 8,697 s, set by `macdaemon`'s share, which
holds the LLVM and kernel builds (8,693 s; `msibsd` and `lyf` did their shares in 1,931 s and 5,006 s).

| Worker | Targets | Seconds | Actions | Exit |
|---|---|---|---|---|
| amd64 `macdaemon` | 1,025 | 8,693 | 35,446 | 0 |
| amd64 `msibsd` | 1,567 | 1,931 | 36,991 | 3 |
| arm64 `cxw` | 653 | 2,112 | 28,806 | 0 |
| arm64 `cxw2` | 542 | 2,778 | 29,171 | 0 |
| arm64 `lyf` | 854 | 5,006 | 32,259 | 3 |
| arm64 `yowza` | 543 | 3,681 | 30,367 | 0 |

No build failure and no kernel module failure anywhere. The two exit-3 shares each failed one test, `//tests:remote_worker_sh`, which stops at its own
line 311 (`null: unbound variable`) under the FreeBSD shell and timed out on the slower VM: a defect in that test, unrelated to the farm or the tree.
Through the run, farmd on the workers was updated several times (the idle path and `--now`) and the builds were never interrupted.

## The three-node mesh

`macdaemon` joined once its build ended, making `msibsd`, `freebsd` and `macdaemon` a mesh across three physical hosts. A job owned by `macdaemon`
(replicas `freebsd` and `msibsd`), with that host's farmd and the job killed: the first replica, `freebsd`, claimed it at epoch 2 within about 18 s
and `msibsd` agreed with no competing claim; the job ran once to completion on `freebsd`; when `macdaemon` returned all three nodes showed the job
as succeeded under `freebsd` at epoch 2 (the same-epoch catch-up fix, across hosts).

## Run 5: `topup`, the shared cache read on the fixed tree (`1f5d00f6f6`)

Five workers (`freebsd` was still on run 4 and `lyf` was off the network), after the `fill` runs had put the fixed tree's results in the shared
Bazel cache. Wall time 761 s.

| Worker | Targets | Seconds | Actions | Remote cache hits | Local actions | Exit |
|---|---|---|---|---|---|---|
| amd64 `msibsd` | 1,567 | 124 | 36,991 | 84.7% | 5,662 | 0 |
| amd64 `macdaemon` | 1,025 | 744 | 35,446 | 83.3% | 5,945 | 0 |
| arm64 `cxw` | 1,054 | 406 | 35,985 | 83.9% | 5,808 | 0 |
| arm64 `cxw2` | 753 | 405 | 30,955 | 91.5% | 2,632 | 3 |
| arm64 `yowza` | 785 | 435 | 30,848 | 91.4% | 2,648 | 0 |

The cache works as intended: `msibsd` rebuilt its 36,991 actions in 124 s against 1,931 s with the cache ignored. The local actions are the
ones Bazel does not cache (tests, and actions marked local). The one failure, `//tests:remote_worker_sh` on `cxw2`, is that test, not the tree: it
passes on `msibsd`, `cxw` and `yowza`, timed out on `lyf` and `cxw2` in earlier runs, and on `cxw2` fails 81 of its 130 checks (49 pass) even with a
larger timeout (783 s). Its tools are the same as on `yowza`; the cause is not found. The test is marked `large` (it ran 783 s there).

## Run 6: the clean run, all seven workers, shared cache read and written (`c1d572df2f`)

Every fix above is in this commit (the kernel module source forest, the test inputs, the `remote_worker_sh` size and its `setsid` fallback, the farmd
work). `farm.py run --mode topup --farmd-only` on all seven workers, each share a farmd task, the shared Bazel cache on, farmd 1.7.10 (1.7.9 on
`macdaemon`) with the mesh on `msibsd`, `freebsd` and `macdaemon`. **All seven exited 0 (`all_passed: true`); wall time 1,185 s; 2,592 targets per
ABI; 218,260 actions of which 201,349 (92.3%) were remote cache hits.**

| Worker | Targets | Seconds | Actions | Remote cache hits | Local actions | Exit |
|---|---|---|---|---|---|---|
| amd64 `msibsd` | 1,297 | 40 | 34,299 | 89.8% | 3,507 | 0 |
| amd64 `macdaemon` | 853 | 129 | 32,617 | 92.8% | 2,367 | 0 |
| amd64 `freebsd` | 442 | 1,162 | 30,741 | 88.4% | 3,579 | 0 |
| arm64 `cxw` | 653 | 132 | 28,806 | 93.9% | 1,774 | 0 |
| arm64 `cxw2` | 542 | 137 | 29,171 | 94.8% | 1,532 | 0 |
| arm64 `lyf` | 854 | 82 | 32,259 | 92.1% | 2,559 | 0 |
| arm64 `yowza` | 543 | 143 | 30,367 | 94.6% | 1,633 | 0 |

The wall time is `freebsd`'s: the 8-CPU worker still executes about 3,600 actions itself (tests and uncacheable actions), where `msibsd` with 24 CPUs
does its 3,507 in 40 s.

### What the farm's own observability showed

Read from each worker's `/v1/metrics` after the run (farmd 1.7.10): `farmd_tasks_finished_total{kind,state}`, `farmd_task_run_seconds` (for example
`msibsd`: 3 tasks, 2,243 s of run time; `cxw`: 3 tasks, 4,318 s), `farmd_task_cpu_seconds_total`, `farmd_tasks_adopted_total 1` on each worker that
was restarted under load and `farmd_tasks_lost_total 0`; the one share cancelled by hand (the stuck run 4 share on `freebsd`) is there as
`state="cancelled"`. `scripts/fleet/o13y-scrape.py` recorded each worker and the cache every 30 seconds for the whole day (610 scrapes per worker)
in `~/.local/share/farm-o13y/`, and the fleet page (`http://10.11.100.116:8099/`) showed the workers, their load and the mesh column.

### What is still open

- Run 4's `fill` report was never written: its last share (`freebsd`) was ended by hand after 3 hours. Its other five shares exited 0, except `lyf`'s
  (the `setsid` test).
- `lyf` was off the network during run 7, so its share has no result; run 7 has no driver report (see above).
- The changes are on open pull requests (#1125 to #1132), merged into the integration branch the builds used; none is on `main`.
- A farmd-own BSD-licensed S3 store is designed ([resource provisioning](resource-provisioning.md)) and not built. Entries written before the S3 backend was
  enabled (about 1.2 million, on bazel-remote's disk) were not copied to S3; only new writes go through.

## The shared Bazel cache is S3-backed (2026-12-23, after run 6)

bazel-remote on `ubumeh` now proxies to an S3 bucket (`bazel-cache`, on the same MinIO the mesh checkpoints use, with its own user and a policy scoped to
that bucket; the scoped user is denied on `farmd-checkpoints`). The S3 endpoint, bucket and keys are bazel-remote flags and an env file on that host;
nothing in the repository names MinIO. Disk stays the first tier and S3 the second.

- Write-through: a 4 KiB blob PUT to `/cas/<sha256>` returned 200 and the server logged `S3 UPLOAD … OK`; a build on `msibsd` with a unique
  `--action_env` (6,105 actions, 94 remote hits) left **28,599 objects** in the bucket.
- Read-through: the blob's file was removed from the cache's disk, a GET returned 200 with the same sha256, the server logged `S3 DOWNLOAD … OK` and
  `bazel_remote_s3_cache_hits` went to 1 (misses 0).
- A first attempt without `--user 501:501` ran the container as another uid, and writes to the existing data directory failed with `permission denied`
  (HTTP 500); no build ran in that window. The container was recreated with the data directory's owner; the old command is in
  `bazel-remote.rollback.txt` on the host.
- `/metrics` is enabled on the cache (`--enable_endpoint_metrics`) for the o13y scraper.

## Run 7: topup on the S3-backed cache, macdaemon rolled to 1.7.10 mid-run (`8de52be9b5`)

`farm.py run --mode topup --farmd-only` over seven workers, each share a farmd task, the shared cache with its S3 backend on, scraper on every worker and the
cache. Six workers finished; `lyf`'s host (a laptop) dropped off the network ("No route to host") with its share running, so the driver had no report to
write and was stopped after 25 minutes. The six results are read from each worker's run directory:

| worker | wall (s) | actions | remote cache hits | tests |
|---|---|---|---|---|
| amd64-msibsd | 50 | 34,299 | 30,803 | 11 pass |
| amd64-macdaemon | 129 | 32,617 | 30,258 | 6 pass |
| amd64-freebsd | 470 | 30,741 | 29,374 | 3 pass |
| arm64-cxw | 143 | 28,806 | 27,037 | 5 pass |
| arm64-yowza | 191 | 30,367 | 28,738 | 4 pass |
| arm64-cxw2 | 167 | 29,171 | 27,643 | 4 pass |

Every build and test exit was 0. The rest of each count are Bazel's internal actions; no action was run locally, so this run exercised the cache read
path (disk tier, S3 behind it) and not S3 writes, which the 28,599-object probe build above did. A `fill` run is the one that writes.

Rolling update during the run: macdaemon went from 1.7.9 to 1.7.10 with `farmctl fleet update --now` (registry of that one node; running tasks before 1,
after 1) while its share was building, finishing the 1.7.9 roll that had left it behind. The first launches of the run failed at once on two operator
mistakes, not farm faults: `farmctl` not on the driver's PATH, and the plain `farm.json` given instead of `farm-tunnels.json` (which carries each
worker's farmd endpoint); `--farmd-only` refused the ssh path both times, as designed.

What the lyf outage showed: the static partition had no failover. The mesh fails over a *job*, but `farm.py` pinned a share to a worker, and a vanished
worker's share waited for it. That gap is closed in the driver (next section).

## Share failover in the driver (run 8)

`farm.py` now (a) leaves a worker out of the run when it cannot be synced, and (b) declares a worker lost when its ssh path has been dead for
`lost_after` seconds (default 300) and, at once, hands its share to a healthy worker of the same ABI (round robin) as a new farmd task under a distinct
run id. The share is a target list and results go to the shared cache, so any worker of the ABI can take it. The report gains `reassigned`. Unit tests in
`tests/farm.py` cover the hand-over and the lost detection. A first version reassigned only after every worker had finished (hours later); the live test
showed it and it was rewritten to act when the worker is declared lost.

Live test, run 8 (`fill`: every action rebuilt and uploaded, so S3 writes at scale): the ssh path to `arm64-cxw2` was cut 60 s into the run with a
wrapper that fails like a dead link (farmd and its task kept running); with `lost_after` 60 the driver logged `lost: arm64-cxw2 unreachable for 60 s; its
share goes to arm64-cxw now`, and the share ran on `arm64-cxw` while the other workers carried on. The cut is simulated at the ssh layer, not a pulled
cable; the real lyf outage exercised the left-out-at-sync path.

## Run 8 and what the day after it found (2026-12-23 evening)

Run 8 was a `fill` (every action rebuilt and uploaded, so S3 writes at scale: the bucket went from 28,599 to over 325,000 objects within 30 minutes). Results of its shares: `msibsd` 0 (2,715 s), `macdaemon` 0 (6,605 s), `yowza` 0 (3,617 s), `lyf` 3 (3,118 s, a test failure), `cxw` (took `cxw2`'s share when its ssh path was cut, which is the failover test), and `freebsd` **killed by farmd's default four-hour wall limit** while building LLVM and the kernel. The driver then waited for a `done` file that a killed script cannot write. So run 8 did not complete on all seven workers; what it showed:

- **The wall limit.** A share is a whole build. `farmctl task submit --wall` now exists and `farm.py` asks for the node maximum; the driver asks farmd about the task when `done` is missing and reports a killed share.
- **The shared cache mixed the CPU architectures.** Rules that run host tools have no CPU in their action key, so an arm64 and an amd64 build of the same package shared one remote cache entry, and a build linked the other architecture's library (`libjson-c.so is incompatible with /usr/lib/crti.o`). `build/platforms` defines an execution platform per CPU with an `exec_properties` marker, and `--config=freebsd-amd64` / `freebsd-aarch64` select it (the farm driver does it from the worker's ABI). Verified on `msibsd` (x86-64) and `yowza` (ARM aarch64): each built its own `libjson-c.so`, and the second did not receive the first's cache entry.
- **Workers had drifted from the worker profile.** `macdaemon` and `yowza` had no autotools, `makeinfo` was on two workers, `ctangle` and `a2x` on none. Packages that built on `msibsd` failed elsewhere. `fleet/config.json` gains texinfo, cweb, asciidoc and gmp and was installed on every reachable worker.
- **Converting `devel/gmake` broke every make-based wrapper port**: `build/ports/toolchain.bzl` names `//pkgs/devel/gmake:pkg` as their build tool. It is a wrapper again, the generator refuses it, and `check_labels.lua` now checks `.bzl` references too.
- **`lyf`**: its VM stayed up; the path through its host (a laptop) came and went. The host is reachable by ssh, which is how a VM there can be inspected and restarted.
- **Nix packages**: every generated port carries a `nix_pkg` target. With per-architecture configs the rerun was in progress when this was written; the earlier mixed-cache run built 115 of 131 on amd64 and 117 of 131 on aarch64, the rest failing on the cache mix and on six port-specific issues (aws-c-cal, aws-checksums, liba52, libshout, libyubikey, tpm2-tss on amd64; tiff, tpm2-tss on aarch64).

## Nix packages of the generated ports, per architecture (2026-12-24)

Every generated port has a `nix_pkg` target. With the per-CPU execution platform, the worker profile installed everywhere, the source tree distributed as shards, and one
slot per CPU (the Nix build queued in 130 chunks of four across five workers), the result is **130 of 130 Nix packages built on aarch64 and 129 of 130 on amd64**
(`libshout` fails on amd64 with `strcasestr` undeclared; it builds on aarch64).

What the Nix step found that the plain build did not:

- **Build-tree RUNPATH.** Libraries and programs linked against a dependency's stage directory carry `bazel-out/.../<dep>.stage/usr/lib` in their RUNPATH, which the Nix packager
  (`nixtool stage` (`build/tools/stage.cc`)) rejects. The generated recipes now strip build-tree entries after install (`patchelf`, in the worker profile).
- **Memory is a capacity too.** Six concurrent Bazel servers on a 12 GB VM were killed ("Server terminated abruptly"); at three slots they ran. A node's admission has to account for
  the memory a task will use, not only CPUs and the pressure it measures after the fact.
- **A submission must depend on its sync.** Chunks sent to workers that did not yet have the commit failed with "no such directory"; the product's submit has to place the tree first.
- The arm64 VMs had no route to the LAN, so my chunk submitter's hard-coded cache address meant they built without the shared cache; the farm driver uses each worker's own `cache_url`
  (through the host), and the prototype now does too.

## Run 9: a world build from main on the shard-distributed tree (2026-12-24) and what it showed

`farm.py run --mode topup --farmd-only` from `main` (`51dd6461af1d`) on four workers, the shared cache with its S3 tier on (the bucket grew past 700,000 objects), the o13y scraper recording
every worker and the cache. Result: **not a pass**. `macdaemon` exit 0 (4,697 s, 32,617 actions, 65% remote hits); `freebsd` exit 1 after 4.3 h (30,741 actions, 3.8% hits: the cache was
cold for the new per-CPU platform), one error: the kernel-module link `crypto.ko` ("`/bin/bash`: bad interpreter", the worker has bash only in `/usr/local/bin`); `msibsd` and `yowza`
exit 37 after 5 and 21 minutes: the kernel killed their Bazel servers ("out of swap space", "was killed: failed to reclaim memory"), 20 and 6 parallel compile jobs on 31 GiB and 11 GiB.

Fixes: `/bin/bash -> /usr/local/bin/bash` on the worker that lacked it (`--shell_executable` alone does not help: Bazel writes `#!/bin/bash` into the script of a long command; it is now in the worker profile as `system_links`); the farm driver caps `--jobs` by the worker's memory (`mem_gib`, two GiB per job) and passes
`--local_resources=memory=HOST_RAM*.7`. Both are unit-tested.

## Run 10: the world build from main, three of four shares passing (2026-12-24)

Commit `ccb148619ac3`, `topup`, the S3-backed cache, four workers, 0.85 h of wall time, 142,810 actions of which 123,008 were remote cache hits (86%). `msibsd` 0 (100 s, 89% hits),
`macdaemon` 0 (163 s, 93%), `yowza` 0 (3,047 s, 72%, the arm64 share on one VM), `freebsd` 1 (448 s, 96%): the same `crypto.ko` link that run 9 hit, now explained: that worker alone had no
`/bin/bash`. Two driver mistakes on the way, both caught by the first minutes of the run and both fixed by tests: `--local_ram_resources` does not exist in Bazel 9.

## The world build passes on the farm (2026-12-24)

After the `/bin/bash` link, `farm.py run --mode topup --farmd-only` from `main` on the farm workers with the shared Bazel cache and its S3 tier in the loop:

| run | commit | worker | targets / actions | wall | remote hits | exit |
|---|---|---|---|---|---|---|
| 10 | `ccb148619ac3` | `msibsd` (amd64) | 34,298 actions | 100 s | 89% | 0 |
| 10 | `ccb148619ac3` | `macdaemon` (amd64) | 32,617 actions | 163 s | 93% | 0 |
| 10 | `ccb148619ac3` | `yowza` (aarch64, the whole aarch64 list on one VM) | 45,154 actions | 3,047 s | 72% | 0 |
| 10b | `23517bdd5d68` | `freebsd` (amd64, the whole amd64 list: 2,592 targets) | 45,498 actions | 2,260 s | 71% | 0 |

Every share exits 0, including the kernel and its modules (`crypto.ko` linked on the worker that had no `/bin/bash`). The cache evidence: bazel-remote's disk tier holds 16.6 GiB in 1.59 million files and
its S3 tier (bucket `bazel-cache` on the object store) held over 705,000 objects when counted mid-way (a later full listing timed out); every upload went through both. The o13y scraper recorded 890
scrapes of the four workers and the cache over run 10 (`~/.local/share/farm-o13y/world10-*`), and the fleet page showed per-worker storage, disk I/O and the fleet totals throughout.

Not in these runs: `cxw`, `cxw2` and `lyf` (their host paths were down or flapping all day), and a pass on the arm64 workers beyond `yowza`. The `farm.py` failover and the rolling restarts are in the sections above.

## Runs 11 and 12: a world build with rolling restarts and a failover during it (2026-12-24)

Commit `a7b50c61f0cc` (a `main` commit), `topup`, `--farmd-only`, the Bazel cache with its S3 tier on, the o13y scraper recording the five workers and the cache every 15 to 20 seconds
(`~/.local/share/farm-o13y/world11-*`, `world12-*`). Workers: `msibsd`, `macdaemon`, `freebsd` (amd64), `yowza`, `lyf` (aarch64). `cxw` and `cxw2` are not in these runs: their host
(`CXWWHGGJX0`, load average 40 to 57) dropped off the network again and I cannot restart it from here. The `lyf` VM had wedged (its kernel killed Java under memory pressure and the Mac's disk
is 100% full); it was restarted on its host with the same QEMU command line and rejoined.

**Run 11** (restarts during the build): all five shares exit 0, 460 s of wall time.

**Run 12** (restarts and a failover during the build): all five shares exit 0, 719 s. One minute in, the ssh path to `freebsd` (the long share) was cut; the driver logged
`lost: amd64-freebsd unreachable for 60 s; its share goes to amd64-macdaemon now`, and `macdaemon` ran that share as a second farmd task (607 s, exit 0, 85% remote hits), reported as
`reassigned: {amd64-freebsd: amd64-macdaemon}`. Meanwhile every other farmd was restarted one at a time with a config edit (`farmd-tune.py`, now `farmctl fleet tune`):

| worker | running before | running after | restart (s) | adopted | lost |
|---|---|---|---|---|---|
| `macdaemon` | 1 | 1 | 4 | 1 | 0 |
| `yowza` | 1 | 1 | 4 | 1 | 0 |
| `lyf` | 1 | 1 | 3 | 1 | 0 |
| `msibsd` | 0 | 0 | 10 | 0 | 0 |

Every task that was running when its farmd restarted was adopted by the new process, none was lost. In run 11 `macdaemon` and `freebsd` were restarted with a task each under the same rule.

Note on the test: a first cut of `lyf` in run 11 found nothing to fail over (its share had already finished); the victim has to hold a long share, which here is `freebsd`'s.

## Run 13: the world build through `fanout.py`, with restarts and a failover during it (2026-12-24)

The first world build driven by the 1:n fan-out tool (`scripts/fleet/fanout.py`) rather than the static partition: the 2,592 targets of each architecture cut into chunks, each placed on the worker with room that is
accepting, with the Bazel cache and its S3 tier on, the o13y scraper recording. Commit `2128d6ec1c12`.

- **amd64** (`msibsd`, `macdaemon`, `freebsd`): 36 of 36 chunks built, all 2,592 targets, 546 s, nothing failed, nothing away.
- **aarch64** (`yowza`, one VM): 36 of 36 chunks, all 2,592 targets, 2,618 s, nothing failed.

During the amd64 build every farmd was restarted one at a time and one was stopped and started again:

| worker | step | running before | running after | adopted | lost |
|---|---|---|---|---|---|
| `msibsd` | restart | 5 | 5 | 5 | 0 |
| `freebsd` | restart | 1 | 1 | 1 | 0 |
| `yowza` | restart | 1 | 1 | 1 | 0 |
| `macdaemon` | stopped farmd | 2 |  |  |  |
| `macdaemon` | started farmd |  | 0 | 0 | 0 |

Every task a restarted farmd had was adopted (none lost). `macdaemon` was stopped with two tasks running and answered nothing for about 2.5 minutes; its tasks finished while it was down and the new farmd reconciled them from their exit files.
farmd 1.7.14 (memory-aware admission) was rolled to the five reachable workers earlier in the same run, one at a time, with `fleet update --now`.

What getting there taught the tool (each is now a test in `fanout_test.py`):

- **Leaked Bazel servers.** Each chunk had its own output root and never shut its server down, so every finished chunk left a few GiB of JVM resident; 14 to 26 per worker exhausted the swap and the kernel killed the servers that were working.
  Chunks now shut their server down when they end.
- **A farmd argument over about 4 KB is refused** (`400 bad_request: args must be a list of strings`); chunks are cut by size as well as count, and a `bad_request` fails the chunk loudly (the first version re-queued it for ever).
- **A long log is truncated and megabytes through a tunnel.** Success is the task's exit status (the task is `exec bazel`), and a log is read only to explain a failure.
- `--skip_incompatible_explicit_targets` is needed with `--keep_going`; concurrency per worker is capped by its memory (about 6 GiB per Bazel server) with the jobs and the memory split among them.
- `fleet update` cannot start a stopped farmd (it needs a reachable node to push to); a stopped node is started with its service (`service farmd start`).
- farmd's memory estimate cannot see Bazel's real use: the server and its actions live outside the task's process group, so the driver's per-worker cap from RAM is what protects a worker.


## Run 14: six workers, both ABIs, restarts and two failovers (2026-12-24)

Commit `ef3f7a5e30bf` (main), `fanout.py` for amd64 and aarch64 at the same time, shared Bazel cache (S3 tier) and the o13y scraper running. Workers: msibsd, macdaemon, freebsd (amd64); cxw, cxw2, yowza (aarch64 VMs). The seventh (lyf) stayed out: its Mac's disk is full and the VM is wedged. A worker's tree is checked before it is given work.

| ABI | chunks | targets | failed | time |
|---|---|---|---|---|
| amd64 | 36/36 | 2,592 | 0 | 524 s |
| aarch64 | 36/36 | 2,592 | 0 | 1,096 s (3 workers; run 13 took 2,618 s on one) |

During the build, one at a time: every farmd was restarted (msibsd adopted 5 running tasks, yowza/cxw/cxw2 1 each, lost 0). Then farmd on macdaemon (amd64) and on cxw2 (aarch64) was stopped for two minutes and started again. The driver reported each as "not answering", put the chunk back in the queue, and another worker built it. No chunk failed.

Finding: `service farmd stop` does not leave tasks to be adopted (running_after 0, adopted 0); only the restart path adopts. The work was rebuilt elsewhere, so the build was unaffected.

## Runs 15 and 16: all seven workers, restarts, failovers and a farmd rollout (2026-12-24)

Run 15 (commit `9fc65ccde7a6`): msibsd, macdaemon, freebsd, cxw, cxw2, yowza and lyf took part (lyf's VM was restarted once and its Mac's disk was freed by the operator). amd64 36/36 chunks in 518 s. aarch64 35/36 in 742 s: one chunk failed on the yowza VM with `Unknown host: bcr.bazel.build` after the VM's link dropped; `fanout.py` now treats registry and DNS failures as infrastructure and retries them (#1155). The aarch64 rerun passed 36/36 (776 s) with the same commit. During run 15 every farmd was restarted one at a time (tasks adopted, none lost), then farmd on macdaemon (amd64) and cxw2 (aarch64) was stopped for two minutes and started again; their chunks went back to the queue and other workers built them.

Run 16 (commit `6bbbf8a48a8b`): both ABIs 36/36, amd64 547 s, aarch64 734 s, on all seven workers while farmd 1.7.14 was rolled to **1.7.15** (the build that adds shard announcement to the mesh) one worker at a time, then macdaemon's farmd was stopped for 150 s, and the three LAN workers were restarted once more to turn on `mesh.src_dir`. Worth knowing:

- `farmctl fleet update` cannot start a stopped farmd (it reports "unreachable"); a restart by other means (here `farmd-tune.py`, now `farmctl fleet tune`, which restarts it) brings it back on the old binary, so macdaemon needed a second update.
- After the rollout `GET /v1/src/index` on the three LAN workers reports their shard sets (msibsd and macdaemon 2,151, freebsd 146) and `POST /v1/mesh/src` returns the other members as holders for 50 of 50 shards asked about.
- The arm64 VMs are not mesh members: they ask a LAN farmd (`srcsync.mesh` in the farm config) who holds a shard.
