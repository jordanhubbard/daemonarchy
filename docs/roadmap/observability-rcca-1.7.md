# RCCA: build and package observability in 1.7 (2026-12-31)

## Problem

In 1.6, `cd /usr/src && make world DESTDIR=/` and `cd /usr/ports/<cat>/<port> && make install` printed each step as it happened: fetch, patch, build, stage, package, install. It was not sophisticated, but a user or release engineer could always answer three questions without verbose flags: what is it doing, how far along is it, and where did it fail.

1.7 merges `/usr/src` and `/usr/ports` into one Bazel graph, built across a farm. It is more capable, and none of the three questions has a reliable answer today.

## Requirement

The native workflow is the product. A user or release engineer who never runs a shim, and works only with `bazel` and `farmctl`, must have clear output and progress for the same two goals: building one component, and building a full release. The shims stay supported as a way in; they inherit the native view and add nothing to it.

| Goal | Native command | Visible today |
|---|---|---|
| One component | `bazel build --config=freebsd-<arch> //pkgs/<category>/<name>` | Bazel's default terminal display (actions, not package steps); a recipe's private logs only on failure. `.bazelrc` sets no progress or build event options |
| Full release | `farmctl build release` (also `world`, `ports`) | Node totals that advance by chunk, and the gaps below |

**Decision (2026-12-31):** `farmctl` is the user interface. It must show the steps by default and, on request, the full output of the operations being done. Plain `bazel` output does not have to carry the steps.

## Scope and method

Evidence comes from the two 1.7 release gate runs of 2026-12-31 (amd64 and aarch64, about 4,100 nodes each), the farm and `make` shim sources, and one package recipe (`pkgs/devel/qt6-base`). No `make world` was run on an installed 1.7 system, so the single-host shim path is read from code, not observed. Recipes were not surveyed one by one.

## Findings

| # | What the operator sees | Evidence | Cause | Fix |
|---|---|---|---|---|
| F1 | No live build output | Farm tasks run Bazel with `--curses=no --color=no --noshow_progress` (`farm_driver.cpp`, `fanout.cpp`). An action's output appears only when the action ends, as `INFO: From Building upstream package ...` | Flags chosen to keep logs small; Bazel buffers action output | A1, A3 |
| F2 | Steps inside a package are invisible | `qt6-base` sends configure, build and install output to private log files and prints a tail only on failure. Fetch and patch happen in a repository rule with no progress | There is no step vocabulary: a package is one opaque action | A3 |
| F3 | Counts freeze, then jump | `built` stayed fixed for 30 to 60 minutes while hundreds of nodes were "running" | The driver records nodes when a chunk (100 nodes) finishes | A2 |
| F4 | Cannot tell what a worker is running | `farmctl task list` returns only the oldest 200 tasks unless filtered with `--state`; on a busy worker the running ones are not in it, and nothing says the list was cut. This led the audit itself to conclude, wrongly, that two drivers had lost their chunks | Default limit of 200, oldest first, no truncation notice | A4 |
| F5 | A log looks frozen while the build runs | `farmctl task logs` returns only the first 1 MiB; its last line is not the latest output. This led the audit to judge running builds hung and to cancel them. Nothing reports time since last output, so a real hang cannot be told apart either | Default page of 1 MiB from offset 0, no truncation notice | A4 |
| F6 | The failure is not named | Failures read `build failed: (see log)` or `build failed: qt6-base`. The real error, a zstd 1.5.7/1.6.0 mismatch, was near line 31,200 of a log and needed ssh and grep | No root-cause extraction into the ledger, report or UI | A5 |
| F7 | One log covers many packages | A task is a chunk of many targets, so its log mixes their output; the failing package has to be searched for | Logs are kept per invocation, not per package | A2, A3 |
| F8 | Cancellation reads as a build failure | Two tasks cancelled by an operator appeared in `failed_roots` | Cancel and failure share one outcome | A5 |
| F9 | Misleading health messages | `amd64-msibsd not answering` was repeated for a healthy worker; name resolution of `.local` took about 8 s | The message reports the symptom (timeout), not the stage (resolve, connect, reply) | A6 |
| F10 | Long silent start | Source sync and graph query took 15 to 25 minutes (one `cquery` alone 1,372 s) with no sub-progress | Phases are recorded, but nothing reports progress inside them | A6 |
| F11 | Totals do not add up | "running 462" (nodes) beside 5 worker tasks (chunks); ETA null or rate 0 | Mixed units, shown without labels | A6 |
| F12 | Idle and busy workers looked alike | Cards showed only `running 3/8`, `queue 0/32` | UI showed counts, not work | Fixed in #1338 |

## Status

A1, A2, A4 and A5 are implemented (see "Watching a run" in [release builds](../release-builds.md)). Open within them: A4 does not requeue a stalled task or show it on the worker cards, and A2 moves counts and the ledger but not the scheduler, which still releases dependents when a chunk ends. Workers report log age and the new listing only after their farmd is updated. A3 and A7 are implemented (see "Package steps" there), including fetch steps, native-rule steps, farm builds of a component, JSON output, component listing and the farm page. A6 and A8 are not started.

## Root causes

1. **Observability was never a requirement.** The release gate and the farm roadmap state what must build. None states what an operator must be able to see, so no test fails when it cannot be seen.
2. **The unit of execution is not the unit the operator cares about.** Operators think in package and step. The system executes chunks of Bazel actions on workers, and each layer (Bazel, task log, ledger, progress JSON, web UI) records its own unit.
3. **No shared event model.** 1.6 had one: a serial stream of `===>` lines on stdout. 1.7 has several partial views that are not joined by a package, step and attempt key.
4. **Liveness and completeness are assumed, not shown.** Silence means "still running", and a partial listing or log looks like a whole one.

## Corrective actions

In order. Each applies to the native tools first and has an acceptance test.

| ID | Priority | Action | Done when |
|---|---|---|---|
| A2 | P0 | Stream Bazel's build event protocol from each chunk and record every target completion as it happens, not at chunk end | `built` advances while a chunk is still running |
| A4 | P0 | `task list` shows running and queued tasks first and `task logs` shows the tail; both say when they cut anything. Each task reports seconds since last output; the driver marks `stalled` after a limit and reconciles its chunks against worker tasks | On a worker with more than 200 tasks and a log over 1 MiB, the default output shows the running tasks and the newest line; a silent task is shown as stalled within 5 minutes |
| A5 | P0 | Put the first error block of the failing package into the ledger, the report and the UI; give cancel its own outcome | A forced compile error shows its compiler line in `release.json`; a cancel is not in `failed_roots` |
| A1 | P0 | Stop passing `--noshow_progress` on farm builds and rate-limit progress instead | A task log shows the running action and its elapsed time |
| A3 | P1 | The build rules themselves (`upstream_build` and the fetch rule) emit `package step begin/end` for fetch, patch, configure, build, stage, package and install, into a side file, so it works with or without a farm; recipes keep their private logs | For any running package, `farmctl` and the UI show the current step and its age, whether the build was started natively or through a shim |
| A6 | P1 | Progress inside sync and graph phases; errors that name the stage; every count labelled nodes or tasks | No phase is silent for more than 30 s |
| A7 | P1 | `farmctl` is the UI, for a single component (`farmctl build //label`, a new form) and for a release. Default output is a line per package step, `===> [n/N] package: step (worker, elapsed)`, plus a running summary. Verbose (`-v`) adds the full output of every operation, live, including what recipes now keep in private logs, with each line marked by package and nothing cut. Reattach replays either view; the shims call it and keep no display of their own | A native user answers the three questions from the default output alone; `-v` shows every command and line of output a failing or running package produced; `make` shows the same |
| A8 | P1 | Add observability to the 1.7 release gate, with the walk-through below as an automated test | The gate fails if the test fails |

**Walk-through test (A8).** Run it natively, for one component and for a small release, then repeat it through the shims. Each build contains one slow package and one broken package. Within 60 seconds, from default output and without ssh, a release engineer can name the packages in progress, their step, worker and age, the number done and left, and, after the failure, the failing line.

## Open questions

- Verbose output needs recipes to stop hiding their build logs: they can keep the files, but the same lines must reach the stream the step events use.
- A3 needs a spike: action output is buffered, so the step file has to be written outside the sandbox without changing action cache keys (`--sandbox_writable_path` is the candidate, unproven here).
- A2 needs a check that build events arrive per target on the FreeBSD Bazel used by the workers.
- A cached package runs no steps. The view should say `cached` rather than show nothing.
