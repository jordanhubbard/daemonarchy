# Build farm (1.7)

- **Status:** active
- **Skill:** `.claude/skills/fleet-workers/SKILL.md`; profile `fleet/config.json`
- **Driver:** `scripts/fleet/farm.py`, example config `fleet/farm.example.json`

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
minus `bazel.excluded_tests`. Targets are sorted and dealt out by weighted round robin (weight = CPU count), so the same
input gives the same shares, and a target goes only to workers of its own ABI. Each run uses a fresh `--output_user_root`
under `~/bz/farm-out/RUN/`, runs under `nohup`, and writes a log there. The JSON report has, per worker, seconds, action
counts, remote cache hits and hit rate, tests executed and passed, failed targets and the exit code.

`fill` uploads results and ignores cached ones, so every action runs. `proof` runs the whole list for one ABI on one
worker with a fresh output root and no uploads: every action must then be a `remote cache hit`.

## Not covered

Cold `//:world` builds with the cache off are separate and are started by the operator once the import is complete.
