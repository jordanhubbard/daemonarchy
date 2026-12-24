# Build farm (1.7)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal CACHE-001 and BUILD-002
- **Completion / archival evidence:** pending; cold `//:world` builds with the cache off are still to run. Warm world builds on the farm pass on both ABIs (runs 10 to 14 in [the run record](farm-world-build-2026-12-23.md))
- **Method:** `farmctl farm` over the workers in an untracked local config
- **Skill:** `.claude/skills/fleet-workers/SKILL.md`; profile `fleet/config.json`
- **Driver:** `farmctl farm`, example config `fleet/farm.example.json`
- **Remote execution:** [design](remote-execution.md): one build spread over every worker, with membership and failure handling
- **Successor design:** [the farm service (farmd)](farm-service.md), a per-node task service that generalizes this driver; `farmctl farm` now also runs its shares as farmd tasks (`--farmd-only`), and `farmctl fanout` is the placing driver ([submission and collection](farm-submission-collection.md)); the source tree reaches workers by shards ([source distribution](farm-source-distribution.md))

The farm builds and tests the monorepo on several workers at once. It is static partitioning over a shared Bazel
cache. It is not remote execution: each worker runs its own Bazel server on its own share of the targets and uploads
unsigned results to the shared, unauthenticated, dev-only cache. No signing key is involved anywhere.

## Local config

Hosts, jump hosts, users, key paths and the cache address are never committed. Copy `fleet/farm.example.json` to an
untracked file and fill it in. Each worker has a `name`, an `abi` (`amd64` or `aarch64`), `cpus` (the partition weight),
an optional `jobs` (lower it on small-memory workers), an optional `cache_url` (VMs behind a relay use the relay), and
an `ssh` command list that ends at the worker (jump hosts and keys are options in that list).

## Use

    farmctl farm LOCAL.json sync COMMIT                       # git archive of COMMIT to every worker
    farmctl farm LOCAL.json plan COMMIT                       # each worker's share
    farmctl farm LOCAL.json run COMMIT --mode fill --report fill.json
    farmctl farm LOCAL.json run COMMIT --mode proof --worker NAME --report proof.json
    farmctl farm LOCAL.json stop COMMIT                       # shut down the Bazel servers it started

The target list is `labels(members, //:world)` plus `kind(test, //tests:all)` from `bazel query` on a worker of each ABI,
minus `bazel.excluded_tests`. Targets are sorted and dealt out by cost, costliest first, onto the worker with the least load
per CPU (`fleet/farm.costs.json` gives a relative cost by label substring; the default is 1, which is a weighted round
robin by CPU count), so the same input gives the same shares, and a target goes only to workers of its own ABI. Each run uses a fresh `--output_user_root`
under `~/bz/farm-out/RUN/`, runs under `nohup`, and writes a log there. The JSON report has, per worker, seconds, action
counts, remote cache hits and hit rate, tests executed and passed, failed targets and the exit code.

`fill` uploads results and ignores cached ones, so every action runs. `topup` also reads the cache, so it builds and uploads only what is missing. `proof` runs the whole list for one ABI on one
worker with a fresh output root and no uploads: every action must then be a `remote cache hit`.

## Runs (2026-12-21)

Three amd64 workers (24, 16 and 8 CPUs) and two aarch64 VMs (8 and 10 CPUs), 1615 targets per ABI, all at once, cache
ignored on read (`fill`).

| Worker | Layout before rename | | Final layout | |
|---|---|---|---|---|
| | seconds | tests passed | seconds | tests passed |
| amd64, 24 CPU | 1671 | 49 of 51 | 1055 | 51 of 52 |
| amd64, 16 CPU | 4085 | 33 of 33 | 2762 | 35 of 35 |
| amd64, 8 CPU (4 jobs) | 1166 | 16 of 16 | stopped at 11106 | 17 of 17 |
| aarch64, 8 CPU | 1271 | 41 of 43 | 1341 | 46 of 47 |
| aarch64, 10 CPU | 1501 | 54 of 57 | 1804 | 55 of 57 |

The slowest worker sets the wall time. Every worker rebuilds the dependencies of its own share when the cache is
ignored, so `libllvm` and `libclang` were compiled on several workers at once, and the 8-CPU worker at 4 jobs needed
over three hours and was stopped. Costs in `fleet/farm.costs.json` steer the top-level LLVM targets to the largest
worker but do not remove that duplication. Better: let `fill` read the cache (`topup`) once the first worker has
uploaded the shared libraries, or give small workers only leaf targets.

Proof (one worker, whole list, fresh output root, no uploads, after a `topup`):

| ABI | Actions | Remote cache hits | Internal | Run locally | Tests | Seconds |
|---|---|---|---|---|---|---|
| amd64 | 27564 | 20873 | 6795 | 0 | 104 pass, 0 executed (all cached) | 97 |
| aarch64 | 27614 | 20955 | 6759 | 4 (the failing `rescue_console_sh`, run twice) | 102 pass, 2 fail | 334 |

Every cacheable action is a `remote cache hit`; "internal" actions are Bazel-only (manifests, symlink trees) and have
no cache. After a plain `fill` the earlier proof still ran 1980 actions locally; `topup`, which reads the cache and
uploads what is missing, brought that to zero.

Failures that remain on main: `rescue_console_sh` on aarch64 (timing-dependent, `$!` is unset under `set -u` and the
resume check then races), `gui_package_manager_py` on one amd64 worker, and
`//pkgs/core/libc/tests:gen/timespec_getres_test` on a worker whose host libc is older than the tree (hermetic linking
is off until libc is imported). `installed_boot_network_sh` needs `flock`, now in the worker package list.

## Not covered

Cold `//:world` builds with the cache off are separate and are started by the operator once the import is complete.
