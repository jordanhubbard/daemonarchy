# World builds on the farm workers, with the shared cache and farm observability (2026-12-23)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals BUILD-002 and CACHE-001
- **Completion / archival evidence:** run 1 (`topup`, all seven workers, commit `c5e912580882`): the per-worker bazel logs and the scraped metrics, kept on the operator's host under `~/.local/share/farm-o13y/`; run 2 (`fill`) is recorded below when it ends. The runs are on a merge of the open pull requests, not on `main`.
- **Method:** `farm.py run --farmd-only` submits each worker's share as a farmd task, with the shared Bazel cache on; `scripts/fleet/o13y-scrape.sh` records every worker's `/v1/metrics` and the cache's `/status` every 30 seconds; farmd is updated one worker at a time while the builds run.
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

## Run 1: `topup`, cache read and written

All seven workers finished a share as a farmd task (the first six within about seven minutes, the last, `amd64-freebsd`, after more than an hour because its
share contained actions that were not yet in the cache). Remote cache hits were 76% of actions on the 24-CPU worker and 90 to 94% on the others.

## What the run found

1. **The driver fell back to ssh without saying so.** `farm.py` runs a share through farmd and, when `farmd` is unreachable, over ssh. A registry
   whose endpoints had no tunnel made every worker take the ssh path, which bypasses farmd's admission control, leases and re-adoption. The
   driver has `--farmd-only` now: a worker whose farmd cannot take the share fails the run.
2. **Tunnel numbering.** The fleet monitor numbers its ssh tunnels by registry order, not by the registry's port plus 10000. Mapping by arithmetic
   crossed two workers' submissions once. The run config is built by asking each tunnel for its node name (`/v1/capabilities`).
3. **The arm64 VMs had no cache** (`Connection refused 10.0.2.2:9200`): no relay was running on their hosts. `scripts/fleet/cache-relay.py` is a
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

## Run 2: `fill`, cache ignored on read

Six workers (the seventh was draining for its update), 2,592 targets per ABI, started at 11:51 on the merge of the fixes above (`08b0360ffa`).
Results are added here when it ends.
