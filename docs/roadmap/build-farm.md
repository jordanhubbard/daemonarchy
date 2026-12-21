# Build farm (1.7)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal CACHE-001 and BUILD-002
- **Completion / archival evidence:** pending; the cold `//:world` builds on amd64 and aarch64 are still to run
- **Method:** `scripts/fleet/farm.py` over the workers in an untracked local config
- **Skill:** `.claude/skills/fleet-workers/SKILL.md`; profile `fleet/config.json`
- **Driver:** `scripts/fleet/farm.py`, example config `fleet/farm.example.json`
- **Successor design:** [the farm service (farmd)](farm-service.md), a per-node task service that generalizes this driver

The farm builds and tests the monorepo on several workers at once. It is static partitioning over a shared Bazel
cache. It is not remote execution: each worker runs its own Bazel server on its own share of the targets and uploads
unsigned results to the shared, unauthenticated, dev-only cache. No signing key is involved anywhere.

## Local config

Hosts, jump hosts, users, key paths and the cache address are never committed. Copy `fleet/farm.example.json` to an
untracked file and fill it in. Each worker has a `name`, an `abi` (`amd64` or `aarch64`), `cpus` (the partition weight),
an optional `jobs` (lower it on small-memory workers), an optional `cache_url` (VMs behind a relay use the relay), and
an `ssh` command list that ends at the worker (jump hosts and keys are options in that list).

## Use

    farm.py LOCAL.json sync COMMIT                       # git archive of COMMIT to every worker
    farm.py LOCAL.json plan COMMIT                       # each worker's share
    farm.py LOCAL.json run COMMIT --mode fill --report fill.json
    farm.py LOCAL.json run COMMIT --mode proof --worker NAME --report proof.json
    farm.py LOCAL.json stop COMMIT                       # shut down the Bazel servers it started

The target list is `labels(members, //:world)` plus `kind(test, //tests:all)` from `bazel query` on a worker of each ABI,
minus `bazel.excluded_tests`. Targets are sorted and dealt out by cost, costliest first, onto the worker with the least load
per CPU (`fleet/farm.costs.json` gives a relative cost by label substring; the default is 1, which is a weighted round
robin by CPU count), so the same input gives the same shares, and a target goes only to workers of its own ABI. Each run uses a fresh `--output_user_root`
under `~/bz/farm-out/RUN/`, runs under `nohup`, and writes a log there. The JSON report has, per worker, seconds, action
counts, remote cache hits and hit rate, tests executed and passed, failed targets and the exit code.

`fill` uploads results and ignores cached ones, so every action runs. `topup` also reads the cache, so it builds and uploads only what is missing. `proof` runs the whole list for one ABI on one
worker with a fresh output root and no uploads: every action must then be a `remote cache hit`.

## First run (2026-12-21, main at the INSTALL-001 dataset commit)

Three amd64 workers (24, 16 and 8 CPUs) and two aarch64 VMs (8 and 10 CPUs), 1615 targets per ABI, all five at once, shared
cache, cache ignored on read (`fill`). Wall time 4118 s; the slowest worker (16 CPUs) set it because the static shares are
equal in target count, not in cost: one worker drew `libllvm` and `libclang`, which take about an hour on 16 CPUs. Split
by measured cost (the report's per-worker seconds) rather than by count when that matters.

| Worker | Targets | Seconds | Actions | Tests passed |
|---|---|---|---|---|
| amd64, 24 CPU | 807 | 1671 | 20868 | 49 of 51 |
| amd64, 16 CPU | 538 | 4085 | 16382 | 33 of 33 |
| amd64, 8 CPU | 269 | 1166 | 9270 | 16 of 16 |
| aarch64, 8 CPU | 717 | 1271 | 18330 | 41 of 43 |
| aarch64, 10 CPU | 897 | 1501 | 21788 | 54 of 57 |

Proof run (`proof`, one amd64 worker, whole list, fresh output root, no uploads): 27546 actions, 18887 remote cache hits
(68.6%), 6780 internal (no cache applies), 1980 run locally; 98 of 101 tests came from the cache. Compile and link actions
of sampled programs and libraries were hits except one local action per package set, so the proof is not yet "every
action is a hit": the remaining local actions are not identified.

Failures seen on main, not caused by the farm: `//tests:installer_apply_py` inputs name `//:tests/installer-apply.py`, which
the root package does not export (loading errors); `docs_lifecycle_py` fails on a roadmap document without a
"Completion / archival evidence" field, and `docs_release_sync_py` also fails; `//pkgs/core/libc/tests:gen/timespec_getres_test` fails to link on one amd64 worker.

## Not covered

Cold `//:world` builds with the cache off are separate and are started by the operator once the import is complete.
