# Release engineering turnaround review

- **Status:** active
- **Owning queue item:** [RELEASE-REVIEW-001](active-work.md#release-review-001-review-release-engineering-turnaround-and-persist-incremental-results)
- **Completion / archival evidence:** pending cross-host telemetry, native critical-path reconstruction and complete corrective-action review

The operator requested a full review on December 2, 2026 (Pacific time), after
the prolonged 1.6 cycle, and directed that verified results be committed earlier
and more often. This review covers native builds, package construction, image
generation, input/cache reuse, worker and storage allocation, integration,
qualification, evidence generation and publication. It does not change release
scope, waive tests or interpret development results as a shipped release.

## First measured findings

The [observation snapshot](../evidence/release-engineering-review-20261203/observations.json)
binds provider publication dates, the retained build baseline and sanitized
performance spans. Its cutoff is December 3, 2026, 02:49 UTC; later audit
commands are excluded. These are observations, not qualification receipts.
The [read-only analysis script](../evidence/release-engineering-review-20261203/analyze.py)
reproduces the span counts, duration sums, errors and publication intervals:

```sh
python3 docs/evidence/release-engineering-review-20261203/analyze.py
```

| Observation | Recorded result | Interpretation and limit |
| --- | --- | --- |
| Published 1.4.1 → 1.5.0 | October 31, 06:08:14 → November 4, 03:08:20 UTC; 3 days 21 hours | Actual publication interval, not compilation time. |
| Published 1.5.0 → 1.5.1 | November 4, 03:08:20 → November 7, 02:19:44 UTC; 2 days 23 hours | Actual publication interval, not equivalent release scope. |
| Last publication → review cutoff | Nearly 26 days, with 1.6 still unpublished | An unfinished interval; an eventual completion time cannot yet be measured. |
| Historical 1.4.1 pipeline | 3,518 seconds; incremental, 8 jobs | Source, world, kernel, sets, jail, signing and checkout phases. Its separate ISO runs took 1,583 and 1,601 seconds; do not add both as one release's required time. |
| Source reuse in earlier releases | 1.4.1 and 1.5.0 select exactly `303b3646270ffa4bf7cec65c5c1d28bd8000cbce` | Comparing an incremental/reused source tree with a new full native source/package closure is not a normalized compiler benchmark. |
| Local Literate AI intake | 245 registered worktrees, 153 existing log directories, 1,424 deduplicated completed spans | Product, source and ports repositories on Sparky; legacy and current state locations. Other hosts and unregistered/overridden object roots remain to be inventoried. |
| 1.6-period CLI observations | 1,164 spans; 359 failed; summed duration 1,574.561 seconds | This is summed observed command duration, not release wall time. It omits external native jobs and time between commands and may overlap nested work. |
| Repeated validation | 655 `cli.project.validate` spans, 366 failed, across the intake | 320 spans report `project.documentation_authority_review_stale`. Their repair/wait cost is not measured by the refusal's short duration. |

Provider records distinguish prereleases: 1.4.0 was published as a prerelease.
This review does not silently count that as an earlier stable release. Source
reuse is read from the published input records in `verification/release-1.4.1.json`
and `verification/release-1.5.0.json`, rather than inferred from commit titles.

The present evidence does **not** support a claim that Literate AI command
execution itself consumed the missing weeks. It does establish an observability
gap: the CLI spans alone do not cover the release's native work, interruptions,
waiting and integration. Policy-driven rework can still be expensive outside
those spans; that requires correlation with actual run records.

## Native storage and orchestration findings

The [capacity and orchestration observations](../evidence/release-engineering-review-20261203/capacity-and-orchestration.json)
add the following evidence. These are descriptive observations, not speedup
acceptance or a percentage attribution of the unfinished release interval.

- Ten retained controller sessions overlapping the 1.6 period contain **38,789
  top-level tool calls and 214 context compactions**. This is a lower-level
  orchestration scale measurement: a tool call can contain several commands,
  and a call or compaction is not automatically wasted work. It does show why
  short CLI timings alone are a poor account of a release supervised through
  a long sequence of coding conversations and private helper scripts.
- The live ARM worker uses KVM, 16 virtual CPUs, 32 GiB RAM, and NFS-backed
  root/work QCOW2 files with `cache=writethrough`. During one three-sample
  observation, interval CPU idle was 81–84%; the work device's interval write
  latency reached 190 ms, with queued writes. This is evidence of a presently
  underutilized worker with expensive storage operations, not proof that its
  compiler became proportionally slower.
- Cleanup was paused for a bounded observation without stopping the VM. The
  subsequent intervals still showed 82–93% CPU idle and a busy work device.
  Cleanup was then resumed. The symptom persisted during that pause, but
  residual storage activity, different package actions and short windows
  prevent causal attribution or a controlled performance comparison.

The storage implication is to qualify a fast local writable build layer with
verified cold artifact archival, rather than treating a large shared archive
volume as interchangeable with a hot native build filesystem. Do not move a
live backing disk or weaken durability to obtain a better benchmark. A separate
quiesced worker and equivalent input/worker budgets are needed for that test.

## Build and release code findings

The older fast package path is explicit in
[`build-release-packages.sh`](../../scripts/build-release-packages.sh): it seeds
from the previous set, removes selected kernel/product packages and runs bulk
with `-S`. Its header explains that retaining older Chromium/CEF dependencies
was deliberate. It is amd64-oriented and is not an equivalent baseline for the
current normal recursive CURRENT builds on both architectures. Restoring `-S`
unconditionally would not establish safe ABI or dependency reuse. The required
correction is proven reuse with proper input and qualification identities.

[`release-input-graph.py`](../../scripts/release-input-graph.py) already
separates build and qualification inputs, but describes itself as a read-only
adapter that neither schedules actions nor authorizes cache reuse.
[`native-workspace.py`](../../scripts/native-workspace.py) likewise deploys
checkouts without building or awarding acceptance. Their presence must not be
counted as a delivered incremental release executor. The retained make,
Poudriere and image scripts remain the actual execution path.

A concrete correctness problem exists in
[`master-release.sh`](../../scripts/master-release.sh): `state_key` returns only
the phase name for `packages` and several other construction phases. A previous
`packages` success line therefore survives a different selected commit and
architecture, even when the new work directory and outputs do not exist.
The [bounded controller counterexample](../evidence/release-engineering-review-20261203/resume-key-counterexample.json)
records both invocations exiting zero with “done before”; all external build,
fetch, privilege and transport commands were replaced by refusal stubs. No
native construction ran. This defect can encourage fresh work directories to
avoid stale state, but its historical time cost is not measured. It must be
fixed before relying on this controller for current construction resumes.

The current native builder is controlled separately and was not restarted by
this probe. Its original assertions, normal bulk flags and deadlines remain.

## Corrective priorities under review

| Priority | Correction | Evidence required before claiming improvement |
| --- | --- | --- |
| P0 | Replace phase-name-only mastering completion with input-bound state plus output revalidation. | Changed commit, architecture, jail, source, ports, options and missing/corrupt outputs invalidate only affected phases; unchanged valid work resumes. No old stamp can qualify new work. |
| P0 | Put worker ownership, lease renewal, resource guards, deadlines and recoverable stage state in a durable release controller. | A controller conversation ends or compacts without losing a valid worker lease; actual expiry still stops owned work; no duplicate native action launches. |
| P0 | Qualify hot build storage separately from cold artifact storage. | Same frozen native workload, CPU/RAM and output assertions on each storage arrangement; collect interval CPU/device latency, elapsed time and exact outputs. |
| P1 | Complete content-based build reuse separately from fresh runtime/ABI qualification. | Changed runtime policy or documentation does not recompile unchanged units; changed headers/toolchains/build dependencies do; native consumers and retained artifacts remain verified. |
| P1 | Give telemetry durable project/revision/worker/stage/attempt context and recovery/wait events. | Cleaned or relocated object roots remain attributable; native jobs and controller spans correlate without double counting nested or concurrent durations. |
| P1 | Commit bounded implementation/evidence results promptly and track integration separately from final release acceptance. | Reviewable checkpoints, explicit open blockers and merge latency; a pending final release does not hide completed source work. |

These priorities are findings and proposed remedies. They do not mark their
implementation complete or approve dropping any current release goal.

## Investigation and delivery order

1. Preserve and inventory performance/profile logs on all relevant hosts and
   archived locations. Resolve path-hashed namespaces using known worktree and
   migration mappings; report unmapped data explicitly. Deduplicate copies and
   separate audit-generated commands from the measured cycle.
2. Reconstruct comparable historical and current source, ports, package, image,
   install and publication phases. Distinguish successful output production,
   interrupted work, recovery, input changes and actual reuse. Keep CPU/work
   sums, concurrent activity and calendar critical paths separate.
3. Review the generation and release code, dependency/invalidation rules,
   checkpoints, worker leases, storage, qualification identity boundaries and
   integration/commit latency. Attribute each claimed cause to measured evidence;
   do not substitute a count of commits or failures for time lost.
4. Commit each supported finding and its reproducible data as it is ready.
   Produce a prioritized correction plan with ownership, expected mechanism,
   validation and remaining unknowns. Keep the review open until that complete
   account and plan are reviewable.

The current native construction continues against its existing frozen inputs
and original deadline. Review-only commits do not require rebuilding its source
or restarting it. Existing final-media and release acceptance still apply to
the artifacts they actually consume.

The initial snapshot reproduces its published counts and its review links
resolve. Full project validation still reports
`project.documentation_authority_review_stale`; no authority-review attestation
or release pass is asserted by this audit.
