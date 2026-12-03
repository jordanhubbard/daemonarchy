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
