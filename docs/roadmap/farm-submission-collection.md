# Farm submission and collection: 1:n parallelisation and per-node back-pressure (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; the node side (self-measured back-pressure) is built and tested (`scheduler_test`, `api_test`, `farm_test`); the submitter and collector exist as prototypes only (`scripts/fleet/prototypes/`)
- **Related:** [farm service](farm-service.md), [farm mesh](farm-mesh.md), [world build run record](farm-world-build-2026-12-23.md)

## Principle (operator, 2026-12-23)

Job submission and collection are core Daemonarchy features: `make buildworld`, `make installworld` and the build of all ports (the poudriere operation) map onto them,
with 1:n automatic parallelisation as a first-class feature. Workers may over-commit and then generate negative pressure once their CPUs, memory and disk I/O
saturate. The load of a package build cannot be known in advance, so each worker runs its own sense loop and denies more work once the ratio of queued to running
tasks reaches its own capacity. Workers differ; each decides from its own measurements.

## Built

- Utilisation is `max(cpu, memory, disk space, disk I/O)`: `io` is the fraction of the last second the busiest disk had I/O in flight (FreeBSD devstat `busy_time`, Linux `io_ticks`). Starting a queued task and admitting a new one both look at it.
- A node refuses new work (429 `backlog_full`) once queued tasks reach `backlog_ratio` per running task; the default is the number of CPUs the node measures, so a bigger node accepts a deeper queue. `max_backlog` stays as the hard cap.
- `farmctl task submit --wall SECONDS`: a share asks for the longest run the node allows (a kernel and LLVM build exceeded the four-hour default and was killed).
- `farm.py` (a static partition over workers) reassigns the share of a worker that goes away, reports a share farmd killed, and builds with `--config=freebsd-<abi>`.
- The fleet page shows each node's storage and disk I/O rates and the fleet total.

## Prototype, not the product

`scripts/fleet/prototypes/` cuts a target list into chunks of about eight, queues them across the workers of each ABI, skips a worker that is away, and collects and tallies
results. Hand-resubmitting what a lost worker held is what the product must do itself.

## To build

- `farmctl` 1:n submit and collect: split, queue, retry elsewhere on 429/503 or a lost worker, collect results and logs, one exit status.
- The mapping of `make buildworld`, `make installworld` and all-ports onto it, with per-target cost learned from earlier runs.
- Over-commit tuning: `max_running` high, starts gated by the measured pressure; per-node settle times.
- The cache keeps the ABIs apart: see `build/platforms/BUILD.bazel` (an execution platform per CPU).
