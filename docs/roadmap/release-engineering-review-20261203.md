# Release engineering turnaround review

- **Status:** completed
- **Owning queue item:** [RELEASE-REVIEW-001](active-work.md#x-release-review-001-review-release-engineering-turnaround-and-persist-incremental-results)
- **Completion / archival evidence:** [cross-host snapshots](../evidence/release-engineering-review-20261203/cross-host-observations.json), [capacity and orchestration](../evidence/release-engineering-review-20261203/capacity-and-orchestration.json), [resume counterexample](../evidence/release-engineering-review-20261203/resume-key-counterexample.json) and corrective priorities below; bounded controller repairs are completed in RELEASE-FLOW-002 with [scoped native controls](../../verification/mastering-controller-controls-20261203.json); performance work remains open in PERF-001/PERF-002

The operator requested this review on December 2, 2026 (Pacific time), after
the prolonged 1.6 cycle, and directed that verified results be committed earlier
and more often. This review covers native builds, package construction, image
generation, input/cache reuse, worker and storage allocation, integration,
qualification, evidence generation and publication. It does not change release
scope, waive tests or interpret development results as a shipped release.

The evidence shows several compounding problems: earlier releases reused
substantial qualified inputs; the current package path requires a broader fresh
closure; hot native storage is slow; worker guards have interrupted work;
and release control still depends on a large volume of conversational/manual
orchestration. The generation entrypoints also disagree about inputs and
resume state. These are concrete targets for correction. The retained data
does not support assigning an exact percentage of the 26-day interval to each
cause or claiming a uniform compiler slowdown.

This completes the assessment of the available evidence. It does not complete
the corrections, a normalized performance comparison, or the 1.6 release.

## Original-source lifecycle preflight findings

[The retained native controls](../../verification/native-source-worker-preflight-development-20261204.json)
identify more avoidable orchestration work. Two archive-based source copies
failed before execution: default archive permissions differed from Git modes,
and upstream `export-ignore` omitted tracked files. An exact Git checkout then
verified all 115,713 tracked bodies, modes and link targets. The predecessor
reference checkout stayed unchanged. Of the refreshed bootstrap files, 3,454
bodies match the current source-built SDK; the remaining bootstrap provenance
is explicitly unknown.

The next four command attempts stopped before source actions: private user
configuration was incomplete, the real allocation inspector was not configured,
and the caller's restricted `PATH` omitted the system administration directories
needed by the unchanged FreeBSD hardware probe. The original path reproduces
`sysctl: not found`; the corrected path passes. Creating empty configuration
would not satisfy the ownership requirement. A read-only bridge now checks the
actual existing supervisor, QEMU devices and backing chains, worker lease and
original deadline on fresh challenges. Replay, wrong-plan and control-field
requests refuse. It grants no VM control or lifetime extension.

The existing guest filesystem also lacks POSIX ACL support. A separate disposable
2 GiB vnode-backed UFS volume passes real named-user grant and revocation; the
existing mounted filesystems and physical media were not reconfigured. The source
plan retains all 24 original tests, eleven independent cases and 300-second action
limits. These prerequisite controls do not claim the original cases passed.

Both physical readers reopen every member of the retained 1,894,400-byte packet,
including the two rejected source preparations and four preexecution failures.
The lesson for worker admission is to check exact checkout materialization,
private paths, actual allocation inspection, ACL capability and the complete
probe environment together before source execution. These observations establish
specific sources of manual churn; they do not quantify their share of the
multi-week delay or complete the release's performance goals.

### Actual source execution exposed a directory-mode conflict

[The subsequent native lifecycle](../../verification/native-source-secondary-view-refusal-20261204.json)
passes the original build and documentation actions with unchanged 300-second
limits. Their command observations, two AArch64 ELF products, static archive and
eight product/documentation files are preserved. Secondary-account activation
then refuses; the 24 original tests and eleven independent cases do not run.
Two read-only, nosuid views were mounted and cleanup passed. Both physical readers
verify all 20 retained archive members. The failed attempt takes 358.984 seconds
in total; this does not measure compilation time alone.

A small native capture reproduces caller-umask-dependent directory modes.
Under umask 022, copied runtime descendants are 0755; under the launcher's
inherited umask 077 they are 0700. The restrictive caller also produced private
executable outputs. Original inputs remain unchanged. The initial diagnosis
mistakenly treated the raw capture's root mode as a framework defect: further
tracing confirms the existing lifecycle explicitly normalizes that backing root
to 0700 before creating views. No parent implementation change or upstream issue
is needed. The correction is to use the normal child umask 022 inside the private
lifecycle workspace, then rerun complete original acceptance with all access
checks and deadlines unchanged. The failed run and raw observations remain
preserved; the incorrect defect inference is withdrawn.

### Successful current-source run and runtime CPU cost

[The corrected installed ARM64 run](../../verification/native-arm64-original-source-acceptance-20261204.json)
finishes in 1,116.560 seconds. The original build, documentation, test and acceptance
stages all exit zero. The closed native Kyua database contains 24 passes without
failures or skips; eleven independent utility cases match declared exits, streams
and file effects. One case deliberately expects an error exit. Actual scoped
secondary access and cleanup pass. Both physical readers verify all 5,079 archive
members, including every input body and the original database. The local-runtime
retained receipt is admitted; canonical Standard/SDK, per-unit package and full
release qualification remain separate.

Four read-only samples of the main framework process at elapsed times 849–873
seconds show 662.31–685.99 seconds of its own CPU time. The process consumes nearly
one core throughout that 24-second observation. Those counts belong to the Python
runtime process; compiler work runs in children. This establishes substantial
runtime/orchestration CPU cost during this small selected-unit lifecycle. It does
not identify a hot function, measure compiler speed, or assign a share of the
multi-week delay. Profile this same input/worker configuration before changing
validation, rather than inferring a bottleneck solely from wall time. Original
assertions, filesystem access checks and action deadlines stay intact.

A separate profiled native verification of those same 5,022 inputs takes 5.312
seconds and leaves source HEAD unchanged. It records 12,896,946 Python calls and
475,990 stat calls. Two inventory passes account for 3.336 cumulative seconds;
27,160 lexical path-validation calls account for 2.717 cumulative seconds. These
cumulative values overlap. A host-only reconstruction/identity check of the same
manifest takes 0.911 seconds under profiling; it is a different OS/Python workload
and supplies no native speed comparison. Both readers verify the complete small
profile packet. These measurements identify costs within one verification; a
whole-run profile is still needed to establish its invocation frequency and the
remaining runtime cost before optimizing. No filesystem check is cached or
relaxed by this diagnostic.

## Post-review correction: Poudriere package bootstrap

[The bootstrap investigation and controls](../../verification/poudriere-bootstrap-controls-20261204.json)
identify a further concrete cache-loss defect. The full ARM case finishes with
155 successful packages and three failures. Its changed-input follow-up starts
with 1,384 staged packages, but installed Poudriere returns early from remote
fetch when no packages are eligible. That skips finalization of its fallback
standalone package tool. The caller then discards the cache because it cannot
inspect it. The fallback also installs pkg 2.9.0 into the jail database; the
original pkg 2.9.4_2 install test subsequently fails on that conflict. This is an
observed orchestration failure, not evidence of slower source compilation.

The repair captures the actual native standalone package tool and supplies it
through Poudriere's supported jail-mount plugin at an explicit private PKG_BIN.
A real ARM64 chroot fixture passes execution, idempotence and conflict/path
refusal without installing a package database. New-release plan and bulk refuse
if bootstrap preparation fails; historical release behavior is retained. The
helper and captured plugin inputs participate in mastering invalidation. Normal
source/options/dependency validation and original install QA stay enabled.

Both physical readers verify the complete failed-case packet and all 1,230
baseline package bodies recovered from the preserved read-only parent disk.
The 155 successful outputs remain separately preserved, including a same-name
body variant. Native cache restoration and the corrected full constructor are
still pending at this checkpoint. The recovery connection is closed; the source
disk was never mounted or modified. No deadline extension, complete feed,
Component admission, speedup or release acceptance is claimed.

### Restored cache survives the actual full-root plan

[The subsequent restoration and real Poudriere plan](../../verification/native-cache-restoration-plan-20261204.json)
finish successfully. The native importer rereads all 1,384 restored archives and
preserves each recorded mode, UID, GID and modification time. Both hosts reopen
the complete 20-member restoration/plan packet and check the native observation
against its exact recovery manifest. Initial importer refusals and partial files
remain retained; matching partial files are verified before reuse.

The normal 39-root plan reaches the same zero-eligible remote-fetch path without
losing its bootstrap. Normal dependency checks remove one CMake archive for a
missing pkg dependency, leaving 1,383 cached archives. Both CMake body variants
remain preserved. After pruning unneeded build dependencies, four origins remain:
CLIAMP, Aether, Daemonarchy and Pinta. The actual follow-up bulk is running under
the original deadline. A passing plan establishes neither completed packages
nor release acceptance. The supported hook runs in the reference and builder
jails; original source/options/dependency validation and package QA remain enabled.

The repair has landed in main and release/1.6 through PRs #421 and #422. Their
resulting trees match, main remains an ancestor of the release line, and the
six-repository audit passes. These are completed cache/controller corrections;
per-unit qualification, full feeds, exact media and final release gates remain.

### First repaired port packages complete

[Pinta, CLIAMP and Aether now complete original Poudriere package QA](../../verification/native-arm-port-repair-successes-20261204.json)
in the corrected full-root case. Pinta 1.7.1_5 takes 5:06 in its build slot;
CLIAMP 2.3.0_1 takes 8:20; Aether 4.30.0_2 subsequently takes 13:20. Both hosts
independently verify each closed package and complete log, including bytes and
recorded metadata. Daemonarchy remains in flight at this checkpoint. These are bounded port-package results;
application runtime, aggregate feed and release acceptance remain separate.
The changed source and workload prevent treating these durations as a normalized
speedup. Earlier failed versions and complete failed cases remain preserved.

## Post-review correction: effective Poudriere configuration

A [later native observation and controller repair](../../verification/poudriere-effective-configuration-controls-20261203.json)
at 10:37 UTC finds that the current four-builder ARM constructor's intended
`MAKE_JOBS_NUMBER=4` is in `$POUDRIERE_ETC/make.conf`, which Poudriere does not
load. The assignment is absent from the generated jail configuration. LLVM
actually runs `ninja -j16`; the outer .NET build also selects 16. The earlier
four-jobs-per-builder description is incorrect and is superseded by this
observation. The live constructor, inputs, deadline and original records are
preserved. This is a measured configuration defect, not a quantified explanation
of the entire multi-week delay.

Poudriere loads global and scoped ports make files under
`$POUDRIERE_ETC/poudriere.d/`, including `make.conf` and jail/tree/set-specific
`*-make.conf` files. Its installed filename-selection functions reproduce the
ignored file and then the canonical global, jail and plugin overrides in an
isolated native fixture. Merely putting a value in an environment record does
not prove an effective job limit or a universal nested-tool thread cap.

The checkpoint inventory also omitted those consumed make files and hooks.
Original regression controls reproduce stale package and image reuse; the
repair inventories the canonical configuration and hook paths, and rejects a
misplaced top-level make file before package planning or construction creates
outputs. It never moves operator configuration. Existing assertions are
retained, with the fixture moved to the location Poudriere actually reads.
Thirteen checkpoint/dispatch cases and the package shell controls pass locally
and as UID 65534 on native FreeBSD. All original failures and 37 native archive
members independently verify on a second physical host, alongside 17 packet
members. Complete package, image and release acceptance remain open.

### Qualification uncovered a screen shutdown defect

The first full local workflow evaluation of the configuration repair retains
31 passed commands, one failed installer-progress command and five commands not
run after that job failure. The original PTY consumer remains live beyond its
unchanged shutdown bound after SIGTERM. Its temporary bind also remains busy at
cleanup; a later normal unmount succeeds, without erasing that original failure.

[Direct signal controls](../../verification/installer-signal-handling-controls-20261203.json)
prove that the view's `InterruptedError` can be swallowed by ordinary optional
feature and I/O error handlers. Real SIGINT/SIGTERM/SIGHUP deliveries at both
boundaries incorrectly return the installer's result as a completed view. A
dedicated termination exception fixes those paths while preserving ordinary
recoverable errors. Four new regressions and the unchanged original PTY consumer
pass as UID 65534 on native FreeBSD. The precise original signal-delivery site
was not sampled; the direct controls establish the mechanism, rather than a
retrospective stack trace. The first incomplete native fixture and the failed
workflow/cleanup remain independently preserved. Full workflow results must bind
the combined frozen revision; these controls grant no media or release acceptance.
The physical console and active build are unchanged.

## Later capacity interruption and recovered cliamp check

[The closed-builder observations](../../verification/release-capacity-cliamp-development-20261203.json)
record another memory-floor interruption at 15:42 UTC. The durable package
lists contain 312 successes, two failures and two skips. The final numeric
statistics files are empty, and the native controller still says `running`;
neither is a terminal success receipt. The host guard observed 19.83 GB
available against 130.66 GB total, below its unchanged 20% floor. QEMU later
exited zero, but clean guest filesystem shutdown is not established.

A cron watchdog had restarted the inference server after its earlier stop.
The operator-authorized permanent stop now has an entrypoint disable flag and
a watchdog check. Training and the watchdog's checkpoint-retention suffix are
preserved. This identifies a service-capacity defect; it does not attribute
all of the cycle's delay to that server. Recovery must reserve actual memory
and verify effective nested-tool job limits, alongside the worker lease.

Cliamp's original raw `go.mod` request failed with HTTP 404. Its unchanged
source archive contains the exact 3,723-byte file required by the selected
`distinfo`. A private source cache supplies 166 modules, independently checked
on another host with 332 module ZIP/go.mod h1 checks and 175 matches to the
upstream `go.sum`. Native FreeBSD, UID 65534, then passes the original ports
fetch/checksum target in 80.214 seconds using that cache and the original
signed `sum.golang.org` service. No checksum, version or verification policy
was weakened. This is a fetch/checksum result; compilation remains unrun.
The Go tool archive's source-build provenance remains unknown.

The initial permission failure and an unnecessary offline SumDB mirror's
missing-tile failure are retained. That mirror added work without being a
release requirement; the passing case uses the original service. A separate
independent reader hit a 300-second timeout when `git show` triggered a
partial clone's implicit network fetch. The replacement verifies a closed
commit/tree/blob proof. Bounded readers must account for Git lazy fetches.

The stopped disk was read through a read-only NBD device without mounting or
repairing its filesystem. Both readers detached successfully and image size
and modification time stayed unchanged. An independent physical host verifies
all 33 retained packet members, the recovered package counts and the native
checksum logs. These observations preserve the original aggregate failures;
Mono's compiler crash, complete package construction and release acceptance
remain open.

## Package dependency phases in the current native build

The [18:05 UTC journal snapshot](../../verification/native-package-phase-timing-development-20261203.json)
separates dependency handling from compilation in 26 completed successful
packages. The running full39 case still uses eight vCPUs, 32 GiB RAM, two
builders and four make jobs per builder; its inputs and original deadlines
were not changed for this observation.

| Completed package | Journal interval | Dependency phases | Build phase |
| --- | ---: | ---: | ---: |
| slurp | 196 s | 186 s | 1 s |
| udiskie | 172 s | 163 s | 0 s |
| Qt6 SVG | 203 s | 174 s | 16 s |
| WebKitGTK 4.1 | 3,951 s | 545 s | 3,324 s |

Across all 26 successes, dependency phases occupy 4,714 of 9,954 summed
builder-seconds (47.4%); the build phase occupies 4,460 (44.8%). The median
package spends 90.1% of its journal interval in dependency phases. These are
integer-second phase labels, including dependency installation and checks;
they do not by themselves identify the cause of each wait. A zero-second
interval is below journal resolution, not evidence that no work ran.
Concurrent builders overlap, so these sums are not elapsed release time.

A separate short observation records the build disk at 99% busy in both
one-second intervals, and guest CPU idle at 97% and 95% in two subsequent
intervals. The first cumulative row of each command is excluded. The device
and CPU commands ran sequentially, and neither sample covers the earlier
completed package intervals. This supports measuring dependency handling and
hot storage separately from compiler throughput; it does not establish a
storage speedup or apportion the month-long delay. A second physical host
reopens all four sealed evidence members and independently reproduces every
closed package's phase totals. Complete package, media and hardware acceptance
remain open.

### Output-budget defect found during qualification

The complete local workflow on the timing-report candidate `e91d00d0` retains
31 passed blocks, one failed installer-progress block and five blocks unrun
after that failure; temporary-mount cleanup passes. The original drawing-cost
test records 33,368 B/s against its unchanged strict 30,000 B/s limit. A new
high-refresh truecolor consumer case also fails on the unchanged product at
31,250 B/s. These are additional retained failures, not evidence that the
report itself changes installer behavior.

The [scoped repair record](../../verification/installer-render-byte-budget-development-20261203.json)
tracks [issue #389](https://github.com/jordanhubbard/daemonarchy/issues/389).
Frame-rate and CPU pacing alone did not bound encoded terminal traffic. The
dashboard now counts actual UTF-8 bytes and includes their 24,000 B/s pacing
interval when scheduling animation. Keyboard polling, immediate requested
redraws, plain output, installer-result authority and original assertions stay
unchanged. This is animation pacing, not a strict rolling-window guarantee
for initial paints or user-driven redraws.

All six focused drawing/signal controls pass locally and on FreeBSD arm64 as
UID 65534. A second physical host verifies all 75 retained packet members,
including both original failures, native output and all 106 source-fixture
files. Complete workflow results bind the separately frozen repaired commit;
these scoped controls do not establish final-image or release acceptance.

## Public cache traversal and framework bootstrap follow-up

The [23:36 UTC cache observation and bootstrap record](../../verification/arm64-bootstrap-cache-development-20261203.json)
identifies a further orchestration defect. CLIAMP's module file is a regular
3,723-byte file with the exact selected checksum and mode 0644. Two parent
directories in the configured public distfile cache are root-owned mode 0700.
A read from the cache-root inode after dropping to extract UID 65534 fails
with EACCES. The jail's extract log describes a broken symbolic link, but the
underlying host file is regular. Cache visibility must be checked as the
consumer, rather than inferred from a privileged checksum pass.

The frozen seeders use a private umask, create cache parents without an
explicit public mode, and set only copied file permissions. They also leave
existing matching files and their parent permissions unchanged. This mechanism
explains the observed extraction denial. The running full-root case is left
unchanged. At 23:42 UTC it has 108 successes, three failures and one skip; that
is an interim observation, not its complete failure set. The older prepared
repair expects only Pinta and Aether and must refuse this third failure.

PERF-002 owns the next correction: wait for authoritative termination, preserve
all failed logs, bind the complete final failure set, validate the explicit
public cache namespace and its ancestors without following symbolic links,
and check the required CLIAMP/Aether inputs as the actual extract identity
before starting bulk. Private evidence, captured seeds and source fixtures
must retain their permissions. There is no live cache modification, passing
repair result or measured performance improvement in this record.

Separately, the existing project inventory/capture tools run natively as UID
65534 and produce a 5,180-entry installed-bootstrap inventory and copied seed.
Two physical readers verify all 5,205 retained archive members, every regular
body and recorded mode/owner, every symbolic link, and each captured entry
against the original inventory. This preserves a recoverable input; its source
provenance is explicitly unknown and it grants no source-built SDK admission.

The supported exact-distribution wheelhouse export for the native Python 3.12
target fails with `worker.wheelhouse_download_failed`. The resolver's stderr
is captured internally but discarded from the surfaced error. The generic
message does not identify a failing package or establish an index outage.
[Framework issue #531](https://github.com/jordanhubbard/literate-ai/issues/531)
owns bounded, redacted resolver diagnostics. The dependency closure and native
framework bootstrap remain open; substituting package versions, another CPU's
binary wheels or hand-installed dependencies would not qualify that closure.
These are concrete additional friction points, not a retrospective allocation
of the month-long release delay.

### December 4 input preparation and isolated cache controls

The same [development record](../../verification/arm64-bootstrap-cache-development-20261203.json)
now includes an isolated native cache repair prototype. It reproduces the UID
65534 permission denial, makes existing and newly created public source-cache
parents readable under a private umask, and refuses traversal, unselected
namespaces, symbolic-link parents, symbolic-link files and a symbolic-link cache
root. Private evidence and the outer private directory remain unchanged. Both
physical readers verify all 16 retained members. The live cache is unchanged;
the prototype is not integrated into a constructor or qualified by a full bulk.

A separate bounded resolver diagnostic confirms that the pinned cryptography
50.0.1 release exists but publishes no FreeBSD wheel. Metadata-only candidate
resolution retains all nine direct pins and selects 37 runtime packages for
CPython 3.12 on FreeBSD ARM64. Thirty-three compatible candidate wheels and
the exact sources for cffi, cryptography, PyYAML and rpds-py are retained.
Dependency-version and requested-extra checks cover 38 metadata edges; the
production wheelhouse verifier still owns final closure admission.

Both original Rust lockfiles remain unchanged. Fifty registry crate entries
and all 3,536 vendored files verify against their recorded checksums; all 515
unpacked original source files remain unchanged. Two physical readers verify
the complete 4,404-member input packet, including the exact framework wheel.
Every retained runtime wheel matches the declared target. No native compile
or worker installation starts during this preparation.

A second packet preserves 18 existing build-tool package bodies and their 23
declared dependency edges, rooted in Rust 1.99.1, maturin 1.16.0 and libffi 3.8.2.
Both readers reopen the compressed package metadata and verify every archive
body and recorded mode/owner. The initial reader's unavailable `/dev/fd`
interface fails before a complete export; the corrected reader supplies the
opened package through standard input. Both records remain retained. Package
source/build provenance is not established by this capture, and no package
hooks or guest installation run. Isolated SDK execution, native wheel builds,
the complete build dependency closure and supported offline bootstrap remain
the next qualification steps after the active aggregate is terminal.

### Bounded native CFFI work alongside the aggregate

The [subsequent CFFI pilot](../../verification/native-framework-cffi-wheel-development-20261204.json)
refines that scheduling rule for small dependency builds. The guest has 15.6
GiB free at launch and its interval sample is 95% idle. An isolated child runs
as UID 65534 on CPU 7 at nice 19, with a 1 GiB per-process address-space limit,
a 120-second per-process CPU limit and a 180-second outer bound. The original
aggregate remains live; its inputs, cache and deadline are unchanged.

The exact CFFI 2.1.1 source builds a
`cp312-cp312-freebsd_16_0_current_arm64` wheel and passes libc-call and callback
smoke checks in 8.36 seconds, including environment creation and offline build
tool setup. The backend is AArch64 and has no private build-path RPATH. The
installed compiler and existing guest libffi 3.8.0 are explicitly hashed before
and after; this does not use the prepared libffi 3.8.2 candidate. Their source
provenance is not upgraded by this bootstrap build.

Both physical readers verify all 24 packet members and every one of the 31
wheel RECORD entries. The production framework wheel inspector also passes.
The wheel is staged as a candidate input; three native runtime wheels remain.
No system package, project Standard binding or complete framework installation
changes. The original CFFI upstream suite was not run, and no canonical receipt
or release acceptance is claimed. The elapsed pilot time is not a measured
foreground-build slowdown or an end-to-end release speedup.

### Native PyYAML and portable private SDK consumption

The [PyYAML development result](../../verification/native-framework-pyyaml-wheel-development-20261204.json)
adds another bounded serial job alongside the aggregate. The guest has no GNU
make or libyaml installation. A private three-package GNU make closure is
materialized and recaptured through the production SDK custody API; both
physical readers verify its complete package bodies and dependency edges.
The ports-selected libyaml 0.2.7 source is built as a PIC static library, with
all three original `gmake check` cases passing and zero skips or failures.
PyYAML 6.0.3 requires its C extension and passes 2,609 executions through the
unchanged original legacy `test_all` runner. All 778 original source files
remain unchanged. This is the original legacy runner, not a claim about every
upstream test entrypoint.

The successful case takes 20.01 seconds with the existing one-CPU, nice-19,
UID-65534 and memory/CPU limits, inside its original 180-second outer bound.
The wheel embeds libyaml statically and requires no new shared library in the
guest. Both readers verify all 48 packet members and every one of the 24 wheel
RECORD entries, including the AArch64 extension. The production framework
wheel inspector passes. No system package, project binding, active constructor
input or original deadline changes; cryptography and rpds-py remain pending.

Three earlier attempts run no build commands and remain preserved: a busy CPU
sample refuses the capacity gate, the transfer verifier incorrectly assumes
Linux symbolic-link mode bits on FreeBSD, and private root-owned SDK
directories prevent execution as UID 65534. The corrected check follows the
production alias contract's type and target fields, retaining strict regular
file and directory mode checks. Mapping this SDK copy to its actual execution
UID preserves its private modes, aliases and bytes. Private per-account SDKs
must be consumed with the correct ownership; widening unrelated evidence or
cache permissions is not the remedy. These are measured caller/transfer
defects, not failures of the upstream library suites or canonical admission.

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

### Cross-host telemetry intake

The [cross-host observation delta](../evidence/release-engineering-review-20261203/cross-host-observations.json)
adds twelve distinct spans to the original snapshot, after checking all six
owned project repositories and known host/migration path aliases. It binds the
original snapshot's SHA-256 instead of duplicating its 1,424 records.

| Retained-log host | Core repository mapped log files | Distinct core spans on that host | Unmapped state files after related-root recovery |
| --- | ---: | ---: | ---: |
| Sparky | 1,444 | 1,435 | 23,721 |
| Madmax | 4 | 3 | 2,339 |
| Puck | 0 | 0 | 24,716 |

Copies shared by hosts count once: the combined intake has **1,436 distinct
spans**, including **1,176** in the 1.6 period, **359** failed, and
**1,574.871 seconds** of summed 1.6-period duration. Six-repository coverage adds
desktop, compatibility and emulator commands to the original three-repository
intake. Reproduce the expanded view with:

```sh
python3 docs/evidence/release-engineering-review-20261203/analyze.py --cross-host
```

The active native ARM guest has no operator-state performance directory. No
default `profile.ndjson` was found at the inventoried project log locations.
Puck's current product object directory is absent. The state namespace hashes
resolved object paths; most unmapped logs can belong to other projects or test
fixtures. Neither a command name nor a date proves project ownership. Seven
initially unmapped Sparky spans named project-related temporary/framework
locations. Matching their exact object-path hashes recovered **four more log
roots and 84 distinct related qualification spans**, including logs for removed
working directories. These stay separate from core repository execution.
Their 82 1.6-period spans total **4,397.303 seconds**; the largest two are
`cli.project.parent`, taking 38 minutes 31 seconds and 29 minutes 35 seconds.
They overlap in time, so their durations cannot be added as calendar delay.
These are actual framework binding hotspots even though the core CLI intake
is short. Custom object/log directories and closed worker filesystems
without recoverable mappings remain a coverage limit. Closed workers were not
restarted merely to generate a more complete-looking timing record.

### Native phases and earlier package reuse

The [current-source products record](../../verification/current-source-6cbe-arm64-native-products-20261202.json)
contains five successful native phases totaling **5,635.157 seconds**: world
2,383.268, kernel 850.302, pkgbase packaging 799.193, release-object preparation
9.236 and sets 1,593.158. This is the successful portion of a recovered
four-job workflow, not a clean full-release baseline. It nevertheless places
the recorded source work on the scale of hours, not weeks.

The [recovered 1.3.1 baseline](../../verification/release-1.3.1-stage-baseline-development.json)
also prevents a misleading comparison: its exact-selection five-port race
took **85,485 seconds** (23 hours 44 minutes), completed *after* the feed was
published, and did not produce that release's published feed. Publication reused
qualified 1.1.1 Chromium/CEF/OBS archives. Earlier fast publication therefore
included deliberate reuse and a different qualification scope; it did not prove
that a complete clean modern package closure had been built in a few hours.

Confirmed recent interruptions also include a controller-host reboot, a late
lease renewal, and a later host-memory-floor shutdown. The latter stopped a
normal package build after 197 package completions without package failures;
the completed packages were retained, so those hours cannot all be labeled
lost compilation. They still caused recovery, filesystem/parent verification
and scheduling work. Lease ownership alone did not reserve RAM against
co-resident non-worker workloads. The correction must preserve the guards and
reserve usable capacity, rather than bypassing the shutdown conditions.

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
native construction ran. The [bounded probe](../evidence/release-engineering-review-20261203/probe-mastering-resume.py)
reproduces it using two existing Git revisions. This defect can encourage fresh work directories to
avoid stale state, but its historical time cost is not measured. It must be
fixed before relying on this controller for current construction resumes.

The current native builder is controlled separately and was not restarted by
this probe. Its original assertions, normal bulk flags and deadlines remain.

The [root-producer comparison](../evidence/release-engineering-review-20261203/root-producer-comparison.json)
finds a second composition defect. The legacy package script still emits
38 roots, while the new complete consumer helper emits 45 for amd64 and 39 for
aarch64. The old path omits seven explicit amd64 consumer roots. Under an
aarch64 environment it also emits five amd64/NVIDIA roots and omits six required
ARM consumer roots. This is a generation-only comparison; a missing explicit
root may happen to arrive transitively, which is insufficient as a declared
consumer contract. The legacy script documents amd64, but the current mastering
entrypoint must either select an architecture-safe producer or refuse unsupported
use. Its `feed` step also hard-codes `ARCH=amd64`.

The old mastering `all` sequence invokes `secureboot` and `feed` signing before
QA, and its header assumes a signing key is on the builder. That historical
entrypoint is not the approved 1.6 signing topology: production keys stay off
workers and the operator signing session follows the required QA. No production
signing occurred during this review. Do not adapt the old path by copying keys
onto workers or by running its signing phases experimentally.

## Scope, integration and execution-policy review

The [goal manifest](release-goals.json) has eighteen current 1.6 goals: the
original seventeen plus the already-required rescue-console item. It still
assigns COMP-001, PERF-001, PERF-002, BUILD-001 and the framework execution
backlog to the historical 1.5.1 list. The [1.6 plan](release-1.6.0.md) explicitly
says the older non-ARM backlog is not automatically added in full. This is not
permission to discard that work: each long suite, conversion experiment or
framework repair needs an explicit current-goal dependency before it is treated
as the release critical path. Preserve separately requested work and test
assertions; distinguish its execution order from current media prerequisites.

The current `literate.release.json` has **no `qualification` block**. The current
release skill's local/aligned-worker qualification fast path is therefore not
configured merely by reading that skill. The policy's retained
[`release-check-1.4.py`](../../scripts/release-check-1.4.py) runs authority, locks,
documentation and staged-asset checks and explicitly excludes the separate
native, physical and test-receipt gates. This leaves substantial release
orchestration and correlation in hand-written controllers. It does not make
those separate acceptance obligations optional.

The review used the current skills in `~/Src/literate-ai` (observed source
`68e2a1755898fed91254713d3eaf3b94827c7cf1`). The installed CLI reports 1.4.0,
source `b9fc617706bcb63a5ee81b34b1ce8e48d859cdf2`, publication unverified.
Skills, installed runtime and the project's content-identity binding are
different inputs. This review did not rebind or upgrade the project to make a
gate pass.

Nine product reviews remain open in the provider snapshot, with the oldest
created November 22. The latest 200 hosted workflow records end November 20;
they cannot establish CI for the current December candidate. This is
integration and automation debt alongside the native failures. Local checks and
development commits remain useful deliverables while full release acceptance
is pending; a draft or a pushed commit is still not a landed or shipped result.

## Corrective priorities

| Priority | Correction | Evidence required before claiming improvement |
| --- | --- | --- |
| P0 | Replace phase-name-only mastering completion with input-bound state plus output revalidation. | Changed commit, architecture, jail, source, ports, options and missing/corrupt outputs invalidate only affected phases; unchanged valid work resumes. No old stamp can qualify new work. |
| P0 | Route every package/image consumer through one architecture-safe root manifest; retire or explicitly constrain old signing/feed entrypoints. | Complete installer/live/desktop/driver roots are checked before a long build; unsupported architecture fails early; the 1.6 signing sequence never needs production keys on workers. |
| P0 | Put worker ownership, lease renewal, resource guards, deadlines and recoverable stage state in a durable release controller. | A controller conversation ends or compacts without losing a valid worker lease; actual expiry still stops owned work; no duplicate native action launches. |
| P0 | Qualify hot build storage separately from cold artifact storage. | Same frozen native workload, CPU/RAM and output assertions on each storage arrangement; collect interval CPU/device latency, elapsed time and exact outputs. |
| P1 | Complete content-based build reuse separately from fresh runtime/ABI qualification. | Changed runtime policy or documentation does not recompile unchanged units; changed headers/toolchains/build dependencies do; native consumers and retained artifacts remain verified. |
| P1 | Give telemetry durable project/revision/worker/stage/attempt context and recovery/wait events. | Cleaned or relocated object roots remain attributable; native jobs and controller spans correlate without double counting nested or concurrent durations. |
| P1 | Commit bounded implementation/evidence results promptly and track integration separately from final release acceptance. | Reviewable checkpoints, explicit open blockers and merge latency; a pending final release does not hide completed source work. |

The immediate sequence is to finish the active frozen work under its original
limits, consolidate these controller defects, qualify the corrections on
bounded fixtures, and measure an equivalent workload on suitable hot storage
before allocating another large native attempt. Connect retained make/Poudriere
execution and real acceptance to a durable pipeline. The evidence does not
justify making an unqualified build-system replacement a new prerequisite.
Map every remaining required suite to the frozen release graph and run
independent qualification in parallel when capacity permits. This changes
execution discipline, not release scope or the assertions that must pass.

These priorities are findings and proposed remedies. They do not mark their
implementation complete or approve dropping any current release goal.

## Coverage and unresolved attribution

| System boundary reviewed | Evidence or code inspected | Remaining measurement limit |
| --- | --- | --- |
| Input selection and generation | Published selections, goal manifest, current source/ports bindings, both root producers and complete image collector inputs | Not every historical input-refresh decision has a timed reason or invalidation record. |
| Source compilation and packaging | Retained native world/kernel/pkgbase/set phases and failed/recovered attempts | Hosts, cache warmth, jobs and acceptance scopes differ; no uniform compiler slowdown ratio follows. |
| Ports and artifact reuse | Legacy seeded `-S` path, current normal closure records, graph/cache adapters and package custody | A retained archive is not an admitted compiler/action-cache hit; complete equivalent cache-hit/miss accounting is absent. |
| Image generation | `build-iso.sh`, RAM-root assembly path, set/package caches and xz/hash/readback stages | No equivalent current full-image phase trace isolates staging, repeated compression, hashing and transport costs. |
| Worker lifecycle and storage | Live KVM configuration, interval CPU/disk observations, bounded cleanup pause, lease/memory interruption records and capacity inventories | Short samples do not quantify a storage speedup or retrospectively apportion the month. |
| Native/VM/physical acceptance | Retained development records and current release blockers | Development package tests or a manually started desktop do not close the required final-media physical matrix. |
| Framework generation, validation and telemetry | Current skills, installed CLI identity, policy, graph/workspace adapters, legacy/state logs and controller session metrics | Unmapped namespaces, explicit custom log locations and native jobs outside CLI instrumentation prevent a complete minute-by-minute account. |
| Mastering, integration and publication | Resume-key counterexample, architecture/feed selection, signing order, release gate, open reviews and hosted workflow inventory | Pending reviews and absent current CI cannot be called landed, qualified or published results. |

The absent measurements are themselves actionable findings. Future runs need
correlated stage/attempt/input identities, resource and wait observations,
cache decisions and terminal records from the actual executor. Record those
once and reuse their immutable evidence where valid. Preserve full tests and
independent acceptance; replace repeated manual reconstruction with a reliable
workflow. Do not manufacture a retrospective percentage breakdown or promise
a release date from this incomplete timing history.

## Assessment method and follow-through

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
   validation and remaining unknowns. This assessment and plan are now recorded;
   [RELEASE-FLOW-002](active-work.md#x-release-flow-002-repair-mastering-input-selection-and-resumable-construction-state)
   owns the bounded mastering repairs. PERF-001/PERF-002 retain the separately
   qualified storage, caching and durable worker-execution work.

The current native construction continues against its existing frozen inputs
and original deadline. Review-only commits do not require rebuilding its source
or restarting it. Existing final-media and release acceptance still apply to
the artifacts they actually consume.

The initial snapshot reproduces its published counts and its review links
resolve. Full project validation still reports
`project.documentation_authority_review_stale`; no authority-review attestation
or release pass is asserted by this audit.

## December 3 follow-up: current construction and source-policy checks

The [interim full-root timing record](../../verification/full39-interim-timing-development-20261203.json)
adds four native builder journals to the review. At its fixed observation,
Poudriere reports 206 of 470 queued jobs built, 264 remaining and zero failures,
ignored packages or skips. The journals contain 206 completed-port events; the
longest include .NET at 9,316 seconds, LLVM21 at 7,237, Node24 at 3,559 and Zig016
at 1,859. These compiler jobs are complete for this case. Their durations and
the current queue are observations, not a full-feed result or completion-time
forecast. Phase intervals overlap across builders and are not CPU time or an
exclusive attribution to storage. A second physical reader recomputes every
closed interval and completed-port event. The original inputs, configuration,
failed predecessor and absolute deadlines stay unchanged.

Two source investigations narrow further work without changing that build:

- The [DGX policy comparison](../../verification/dgx-boot-policy-development-20261203.json)
  binds nine authenticated Linux source files and three selected FreeBSD blobs.
  The live Linux command line overrides its configured passthrough default;
  20 IOMMU groups report DMA-FQ and one reports DMA. Blacklisted power/CBB
  registration and the PCIe payload policy are separate mechanisms. All three
  matching IORT SMMU nodes declare the generic model accepted by the selected
  FreeBSD probe and coherent table access. Those metadata do not prove native
  attach, interrupt delivery or DMA. No FreeBSD workaround follows solely from
  the Linux command line. Firmware provenance and original physical acceptance
  requirements remain open.
- The [atomic-load capability check](../../verification/llvm19-ro128-capability-development-20261203.json)
  confirms HWCAP_USCAT/LSE2 on the current FreeBSD worker as UID 65534. Its first
  su/PAM wrapper times out before any probe compilation; direct UID/GID process
  selection then completes the unchanged probe under the same command bounds.
  A separate Clang23 host compile-only example distinguishes the exclusive
  load/store baseline from an Armv8.4 LDP/barrier implementation. This is not
  native LLVM19 code-generation acceptance or a repaired package. A newer-CPU
  path alone leaves pre-LSE2/Pi4 correctness unresolved, and a load-only mutex
  fallback does not establish interoperability with already compiled lock-free
  writers. The original atomic failure and assertions remain unchanged.

The source bindings, raw captures and bounded recomputations independently reopen
on a second physical host. No original failed suite was retried, no speculative
port or boot-policy patch was landed, and none of the eighteen release goals or
49 platform feature states changes. Finish the active normal construction and
qualify its actual feed and media before treating any of these prerequisites as
release acceptance.

## Install-resolution consumer follow-up

The mastering `resolve` step did not forward ARCH/ABI. Its consumer independently
assumed amd64, Chromium and MSI/MacBook drivers, accepted an unknown profile as
a successful no-op, and ignored catalogue-update failure. It also reconstructed
the ISO repository separately from the current collector and omitted explicit
desktop-pair requests. This would reject the intended ARM selection or record
a misleading control result after otherwise successful native construction.

The repair uses the existing image architecture policy and collector, selects
Epiphany for aarch64 and retains both amd64 hardware selections. It requests the
actual bundled desktop and GPU aliases through the installer's existing helpers,
and refuses invalid profiles/ABI or failed catalogue updates. Eight new
invocation controls fail on the original source and pass locally after this
repair, with their assertions unchanged. The same eight failures and eight
repaired passes are observed on FreeBSD as UID 65534; the first inaccessible
source extraction is retained as unrun. The [scoped native record](../../verification/install-resolution-development-20261203.json)
binds both versions and independent custody. These fixtures use a pkg spy:
consolidated workflow checks, complete real-feed resolution and final media
retain their distinct evidence requirements. The running constructor
and its original inputs, configuration and deadline remain unchanged.


## Product-cache publication follow-up

A real local reproduction accepts an empty `product-<revision>` directory as
ready because `fetch_product` checks only whether the directory exists. An
interrupted archive therefore survives as a reusable incomplete product; a
foreign full revision or symlink can also bypass the export. The repair refuses
those cache states, exports the selected full Git revision into private staging,
and publishes the directory only after archive success and a completion marker.
Failed staging data and the source clone remain available; retry exports the
selected commit without changing a retained clone's working tree. These are
cache-completion safeguards, not full payload-authentication or release receipts.
The active constructor's frozen product and deadlines remain unchanged.

All nine cache controls pass locally and on native FreeBSD as UID 65534. The
original source has six local and seven native failures; the additional native
failure exposes its root-directory mode under umask077. The first wrapper
incorrectly expected six native failures and stopped before candidate execution;
its raw result is preserved and the baseline was not retried. An initial
followup precondition also stopped before execution. A separate followup runs the
unchanged candidate once and passes all nine controls. The [scoped record](../../verification/master-product-cache-development-20261203.json)
binds independent custody, the unmodified assertions and both retained wrapper
failures; none constitutes complete product or release acceptance.


A further native mode probe finds that a restrictive producer umask changes a
normal Git file to0600. Preserving extraction permissions alone would retain Git
archive's default0664; the final repair explicitly selects archive mask0022 and
preserves extraction permissions, producing0644 files and0755 executables. The
expanded ten-control suite fails once against the partial repair and passes on
the final code, both locally and natively. The first full local workflow has
36 passing blocks and one failed block: split-media cache fixtures lacked the
new completion marker. Both initial and changed-revision fixture markers are
updated; all17 tests pass with every original assertion preserved. Independent
custody retains that failed workflow, both native phases and their exact inputs.
A final consolidated workflow evaluation remains separate from these controls.


## December 4 cold build reclamation and next repair preparation

The [cold-image record](../../verification/stale-build-image-reclamation-20261204.json)
confirms 6.42 GiB reclaimed after independently verified preservation. The
6,894,845,952-byte image required a resumable copy: the initial 600-second budget
was insufficient for the observed transfer throughput, and inherited destination
ACLs required a metadata correction. Both failures remain recorded. The completed
copy matches the complete SHA-256, mode, owner, mtime and extended attributes;
Madmax independently reads it before original blocks are reclaimed. A symlink
preserves the old pathname and backing relationship. This measures reclaimed
capacity, not faster active build storage or a release engineering speedup.

The [fourth incremental package snapshot](../../verification/native-full39-closed-successes-fourth-delta-20261204.json)
extends protected fixed-case successes from 134 to 152. The
[prepared follow-up](../../verification/native-full39-followup-preparation-20261204.json)
incorporates the public-cache traversal repair and actual unprivileged reads into
the existing Pinta/Aether repair plan. Its live native readiness check refuses
execution while the original process or jails remain active and until final state
and failure hashes are supplied. The frozen aggregate, original assertions and
original deadline are unchanged. Further terminal failures must be added to the
consolidated repair scope before launch; preparation does not prove any package
passes or complete a release goal.


## Completed ARM image and late verifier prerequisite failures

[The complete original ARM image constructor](../../verification/native-arm-full39-image-assembly-20261204.json)
exits zero at 08:02:34 UTC on December 4. The raw ISO is 1,706,050,048 bytes;
the compressed asset is 1,136,482,128 bytes. Native root filesystem checks,
compression integrity and the decompressed raw identity pass. Sparky and Madmax
independently reread both image forms; both also verify the 121-member terminal
evidence packet and its recorded constructor and verification outcomes.

The original public master verification fails twice on missing worker tools:
`mtype` after 8.596 seconds, then `ifind` after 74.052 seconds. The second case
uses a privately extracted, signed-catalogued mtools package, without modifying
the worker package database. Both failures and original deadlines remain intact;
no native Python/SQLite import, complete verification or release acceptance is
inferred. The original selected product and image bytes are unchanged.

This exposes another concrete preflight gap. Mastering currently checks Git,
XZ, jq, Python and checksum commands, but the packed ARM inspection also needs
bsdtar, mtype and the Sleuth Kit ifind/icat/istat readers. Check the complete
selected-path prerequisites before expensive construction and before creating
a verification success record. Adding tools one at a time after construction
causes avoidable repeated work. This finding does not quantify its share of the
multi-week release delay. The next verification needs a fresh bounded QA phase;
the completed worker's original lifetime is not extended.


### Exact version failure and builder startup recovery

The original controller packed-image checker subsequently runs against the
completed ISO and exits one after 30.470 seconds: the packed installer version
differs from the selected release. A separate read-only extraction observes
exactly `1.6.0 (Unsigned 1.6 QA)\n`, bound to the previously retained packed
root hash. The operator launcher selected that preview label; the constructor
appends it as implemented. This is a launch-selection error. The verifier's
exact-version assertion remains unchanged. Rebuild without PREVIEW_LABEL and
keep unsigned status in filenames and evidence rather than relabeling this
failed candidate as verified.

The fresh QA child also reaches single-user mode after an unexpected soft-update
inconsistency on its build filesystem. Read-only QMP observations show ongoing
work-disk reads during startup; the final console provides the filesystem
failure. The owner requests orderly power-down, all buffers sync and QEMU exits
zero with parent image size/mtime unchanged. Native tools and image verification
never start on this child. The preceding shutdown's synced buffers did not prove
a clean build-filesystem check. Preserve both observations and repair only a new
child before building or qualifying another image. Neither this startup failure
nor the profile samples establish a normalized compiler slowdown.


### Madmax capacity failure and preserved cold-archive relocation

The image-reader repair passes all 37 local workflow blocks at `f67728a8`,
including normal temporary-mount cleanup. Its first independent reader fails
because Madmax's 3.6 TiB project filesystem has zero available space for a Git
fetch. A closed commit/tree/blob proof lets both readers verify all 83 retained
packet files and four selected workflows without writing that filesystem.
This separates a custody transport failure from the passing test outcome.

[The cold-archive relocation](../../verification/madmax-cold-archive-relocation-20261204.json)
preserves a 1,906,001,920-byte inactive source-products archive on shared storage.
An inherited destination group first fails metadata equality; correcting the
group retains the original byte, mode, owner, timestamp and xattr assertions.
Sparky independently rereads and accepts the full archive before reclamation.
The full filesystem then refuses a temporary symlink. A shared-storage reclaim
intent records the accepted destination before replacement of the inactive
original and immediate restoration of its pathname as a symlink. Available
space rises from zero to 1,818,951,680 bytes. No source or active build is changed.
Larger cold build images are inventoried but remain unreclaimed pending their
own preservation and independent acceptance.


### Exclusive reservation wait with available host capacity

[A live December 4 queue/capacity observation](../../verification/release-worker-queue-capacity-observation-20261204.json)
records an occupied, capacity-one worker resource. The release's first ticket
expires at 09:32:41 UTC without admission; its replacement remains first in
line at the 09:54:02 UTC observation. Both the bounded queue watcher and the
post-repair continuation processes are confirmed live. No recovery VM has
started, so this interval is scheduling wait rather than image construction.

At that observation the host reports 20 logical CPUs, a one-minute load average
of 2.05 and 115,036,704,768 available RAM bytes. The prepared 32 GiB/eight-vCPU
guest's existing memory admission expression is approximately 69.1 billion
available bytes, including the unchanged host reserve. The exclusive resource
is still required; available memory alone grants no execution authority.

This identifies a concrete additional source of release wall time without
attributing it to the compiler or shared-storage throughput. The holder and
its workload requirements are not visible, so the sample does not establish
that concurrent execution would be safe or that the holder is wasting time.
Measure time holding a lease versus time doing native work, alongside actual
CPU/RAM/I/O demand, before reviewing admission granularity and fairness. No
lease is preempted, capacity changed, deadline extended or release gate waived.


### Reconstructible inspection scratch reclaimed

[The inspection-workfile record](../../verification/inactive-inspection-workfile-reclamation-20261204.json)
reclaims 3,737,628,672 allocated bytes (3.48 GiB) from the closed failed-image
diagnostic. The removed files are the extracted packed root and its expanded
UFS copy; their complete bytes are reconstructible from the retained original
ISO. Before removal, Sparky verifies both workfile identities and confirms no
active file users or loop-device backing references. Madmax independently reads
the full preserved ISO and streams its embedded packed root, matching both
recorded hashes. The original failed image, original parser source and all
diagnostic/failure records remain preserved. This is reclaimed scratch capacity,
not a compilation or release-performance speedup.

## December 4 performance-log refresh

[The refreshed intake](../../verification/release-performance-refresh-20261204.json)
extends the same mapped-root survey through December 4 at 10:28 UTC on Sparky,
Madmax and Puck. It retains all 1,436 previously observed span identities and
adds 374 distinct completed CLI spans, all ending after the previous cutoff.
The combined mapped total is 1,810. Madmax independently reopens the captured
intakes and reproduces the identities, stage counts, error counts and duration
sum. None of the three intakes reports malformed mapped lines or read errors.

The additional interval contains 24 failed spans, including fourteen stale
documentation-authority findings and two peer-work Git timeouts. Its most
frequent stages are project validation (100), contribution sweeps (57), guidance
(55), documentation review (53) and peer-work survey (47). These counts show
continued orchestration and gate activity; they do not establish how many checks
were redundant or caused release delay. The recorded CLI durations sum to
860,002 milliseconds. Nested or parallel spans, omitted agent reasoning, queue
waits, uninstrumented native commands and interrupted spans prevent treating
that sum as elapsed release time or avoidable overhead.

Unmapped state namespaces remain unattributed. No profile log was discovered
by the collector's standard path checks; alternate paths and removed custom
build roots are not inferred. This update does not establish an end-to-end
speedup, alter any release goal, renew human authority review or qualify an image.


## Recovery consumed the corrected-image construction window

[The terminal recovery record](../../verification/arm-workspace-recovery-terminal-20261204.json)
retains the next two worker outcomes. The first submits filesystem repair at
11:16:45 UTC. Its existing constructor guard requires 1,200 seconds plus a
180-second reserve, so the latest admissible constructor start is 12:13:32 UTC.
Repair has not yielded a successful terminal result by then. The original VM
shutdown guard closes the worker at 12:43:27 UTC; QEMU exits zero. Phase four is
observed, but no actual filesystem-check exit marker or clean admission is
observed. No image or source construction starts. The original deadlines and
constructor minimum remain unchanged.

A separate child attempts normal boot. At 12:47:03 UTC its automatic filesystem
check reports an unallocated `/lost+found` inode and enters single-user mode.
Both workers' retained container checks report zero errors: QCOW2 container
integrity and an orderly VM exit do not establish UFS filesystem health. Both
workers are terminal before their exclusive reservations are released. Sparky
and Madmax independently reopen all thirteen retained evidence members, totaling
17,620,759 bytes, and reproduce these outcomes without repeating native jobs.
The first readback expected textual container-check output; the corrected reader
checks the actual JSON field. Its original failed source remains retained.

This is measured recovery and startup work, separate from compiler execution.
The next approach preserves the damaged disk read-only and restores selected
build inputs onto a fresh filesystem. That workspace must pass complete input
verification and a clean-unmount/read-only check before construction. Preparation
alone proves no speedup or release acceptance. PERF-001/PERF-002 and every current
release goal retain their existing acceptance requirements.


## Inode exhaustion interrupted local workflow qualification

[The CI failure and scoped reclamation record](../../verification/inactive-CI-inode-reclamation-20261204.json)
adds a distinct storage failure. The mounted workspace image still has about
129 GiB free at investigation, but only 211 free inodes out of 16,777,216.
Temporary-directory creation fails with `ENOSPC` in parallel-fetch and image
controls. The worker transition tests also report `ENOSPC`, then reach their
unchanged 600-second limit. All three failed blocks and normal temporary-bind
cleanup remain retained. Byte capacity alone did not admit a usable CI workspace.

Twenty inactive Daemonarchy CI roots are copied to shared storage before any
original is reclaimed. Both hosts verify all bodies, modes, owners, timestamps,
extended attributes and hard-link relationships. The source has 3,250 directory
entries but only 3,016 distinct inodes. Twenty replacement symlinks preserve its
paths; exactly 2,996 inodes are reclaimed, taking observed availability from
204 to 3,200. Entry count alone would overstate inode reclamation by 234.

The operation retains its own failures: unsupported inactive socket fixtures,
inherited destination ACLs, a full-filesystem symlink refusal and read-only
staged directories. The original is restored after the first link refusal.
After independent preservation approval, releasing ten accepted log-file inodes
permits the replacement link; only quarantined accepted originals receive the
write permission needed for removal. Other project roots and source worktrees
are unchanged. Both readers verify the complete 53-member failed-CI packet.
A subsequent full evaluation is required; reclamation does not turn the retained
failed run into a pass or establish an end-to-end release speedup.


## Fresh workspace admission exposed further launcher churn

[The fresh-workspace record](../../verification/arm-clean-workspace-admission-20261204.json)
retains the next recovery and its own launcher errors. A blank 128 GiB virtual
disk receives the complete selected inputs while the original 512 GiB work disk
remains hardware read-only. The copy command's default tar format drops
fractional-second timestamps. The first verifier correctly refuses it. After
checking both bodies and all other selected metadata, the correction restores
233,392 timestamps; the unchanged verifier passes 331,414 regular files,
60,472 directories and 1,540 symlinks in a new namespace under the same limit.
Selected regular files total 14,978,073,436 bytes. The original failure remains.

Further avoidable controller work follows: early or disconnected serial input,
a transient SSH banner timeout, and an observer that expects the login prompt
at EOF after asynchronous logging. The same guest remains in place. An actual
clean unmount and read-only filesystem check pass. Real getty, authenticated
SSH, selected kernel and expected mounts establish normal boot. The resumed
boot reports fast boot, so no separate automatic-preen success is claimed.
The bootstrap/normal-boot handoff leaves an empty resolver file; registering
the actual current DHCP lease restores name resolution. Missing GNU make and
all four image readers then pass declared private worker alignment, using fresh
signed official catalogues without changing the global package database.

The complete repository reread verifies all 1,387 package bodies and 1,393
regular files against its closed manifest in 91.066 seconds. The original
39-root unsigned image constructor starts at 14:02 UTC with an empty preview
label, under the existing worker deadlines. Both hosts independently verify the
27-member recovery packet and its complete native manifest archive. These are
launcher/environment corrections and successful admission to construction;
original image verification, physical acceptance and release completion remain
open. Preserve these cases when replacing the manual controller sequence with
worker-role admission; compiler speed and full-cycle improvement remain unmeasured.


## Corrected image verification and compression parallelism

[The corrected frozen ARM image](../../verification/arm-corrected-full-image-20261204.json)
passes its original native verification, including exact version, packed content
and SQLite import. The raw ISO is 1,706,050,048 bytes; its XZ asset is
1,136,486,396 bytes. Both hosts reopen both complete bodies and decompress the
asset back to the trusted raw identity. The previous preview-label failure is
retained. This is unsigned QA media from the pinned product, source and ports;
final source selection, signed feeds, AMD64 media, physical acceptance and full
release admission remain separate.

[The compression controls](../../verification/image-compression-budget-20261204.json)
identify another concrete packaging constraint. The builder requests `xz -T0`
on an eight-CPU, 32 GiB guest. Native XZ 5.8.4 reports a 960 MiB default limit for
that mode; a process sample shows one busy encoder after more than eight minutes.
An explicit eight-thread control with a 40% encoder-memory cap finishes in
125.783 seconds and produces byte-identical output.

The implemented helper conservatively budgets one thread per 4 GiB of physical
RAM, clamps the count to actual CPUs and caps encoder memory at 40%. Its actual
seven-thread execution finishes in 125.331 seconds on the complete retained ISO.
The compressed SHA-256, byte size, integrity and decompressed raw identity all
match the original asset. Eight invocation controls pass locally and as native
UID 65534; the two resource-selection controls fail against the exact original
invocation. Small or unknown hosts keep the original automatic mode. The
original preset 9, dictionary, image budgets, decompression and checksum checks
are retained. Both hosts verify all 31 control-packet members and eighteen Git
objects, alongside the nineteen-member image terminal packet.

These later controls use already-read input and do not constitute a normalized
whole-constructor or full-release comparison. They establish a bounded,
content-preserving compression improvement. New helper integration does not
retroactively qualify a new full ISO; final assembly and both architectures
retain their own checks. PERF-001/PERF-002 and all current release goals remain
open.


## December 4 follow-up: independent source acceptance and repeated custody

The [retained native failure and source review](../../verification/retained-acceptance-cost-review-20261204.json)
separates the source-unit timeout from the completed ARM image build. The unit
lifecycle was stopped at 1,501.049 seconds under its original 1,500-second outer
bound. Its minimum observed available memory was 28,853,792,768 bytes, above the
four-GiB abort threshold; this stop was not the memory guard. All 24 original
tests report passes, but the 171 independent cases and per-unit packaging remain
unqualified. No failed native action was retried for this review.

The exported tree has 5,064 members and 297,402,876 bytes in unique ordinary
files. Of the 5,051 captured input members copied into the per-unit source
exports, 4,880 belong to the bootstrap unit. The isolated native profile records
16.308 instrumented seconds and 42,542,518 calls to discover the complete output
manifest, and 8.306 seconds and 21,713,280 calls for one complete verification.
These are profiled operations, not uninstrumented lifecycle or release timings.

Source inspection finds two mandatory exported-dependency observations around
each independent case, plus two more for each of the eleven filesystem cases.
Each observation verifies the complete exported tree before and after native
dependency discovery. Completing all 171 cases therefore implies at least
728 complete export verifications and 216,509,293,728 bytes of ordinary payload
checks, excluding duplicate hardlink bodies, symlink text and the separate
source/input/currentness checks. This is a structural lower bound for a completed
run, not a measured I/O total or an explanation of the exact phase at timeout.
The retained run has no completed per-action report establishing that phase.

The installed release runtime and current parent are distinct revisions. The
current parent has later lexical-cache optimizations; the installed CLI refuses
to parse that parent's current manifest, while its current source CLI completes
read-only tracker inspection. Neither an unreviewed runtime replacement nor a
claim that current upstream reproduces the same native timing follows. Existing
upstream [#117](https://github.com/jordanhubbard/literate-ai/issues/117) and
[#432](https://github.com/jordanhubbard/literate-ai/issues/432) own repeated
observation cost; [#86](https://github.com/jordanhubbard/literate-ai/issues/86) is
a completed earlier ancestor-traversal fix and is not reopened.

The next corrective step is operation-level instrumentation bound to the exact
framework candidate, followed by a measured implementation in that existing
upstream program and unchanged native acceptance. Preserve fresh content and
namespace checks around every subprocess, all original cases and timeouts,
source/package provenance, and the reviewed Standard binding. Do not turn this
finding into successful receipt caching, fewer cases or a larger timeout. No
end-to-end speedup or release-goal completion is claimed.


## December 4 follow-up: shared worker admission

The [admission snapshot](../../verification/shared-worker-admission-review-20261204.json)
records a second, distinct delay after the ARM image had already been built.
The paced graphical diagnostic used its entire 900-second admission window
without receiving a grant. No VM or native test started. Its owner terminated
and retained the explicit expired receipt; the subsequent request has its own
FIFO position and six-hour waiting limit. The VM's original 1,800-second limit
and diagnostic's 180-second limit remain unchanged.

A separate framework qualification plan started at 16:01 UTC and holds the
shared heavy-worker reservation with a current renewal receipt and live
supervisor/child. Its child has a configured four-hour timeout. At the 16:34
observation it averaged approximately one logical CPU and used 164 MB resident
memory; the host exposed 20 logical CPUs and about 80 GB available memory.
The separate training job remains untouched. These facts establish neither a
completion forecast nor permission to interrupt the holder.

The queue's documented capacity is one across projects and CPU/GPU work, so
spare host resources do not admit a second job. This is measured admission wait,
not compilation time, an image failure or a claim about the entire month-long
delay. Immediate remedies are owner-coordinated sequencing or another
legitimately provisioned executor. Any change to resource capacity or CPU/GPU
admission needs its own reviewed policy and implementation; this release does
not bypass the current reservation. Interruption of the active holder requires
separate operator direction.


The holder subsequently completed normally at 16:39:56 UTC: exit zero after
2,314.339 seconds. No pause or interruption was made. The preceding snapshot
retains the earlier admission delay; it does not describe a current blocker.

## December 4 follow-up: native image storage and packing

The [read-only image observation](../../verification/arm-image-storage-review-20261204.json)
separates two current construction phases. In a 7.317-second interval, QEMU
consumed about 0.36 CPU cores while the work disk accepted 171 MiB of logical
writes in 8,771 operations. Two one-second native iostat rows report 13 and
21 ms per write, with 86% and 97% device busy time. The QEMU request counter
independently averages 7.274 ms completion time; these are timings at different
layers. The preceding package log showed LLVM extraction. The sample does not
timestamp each package boundary or measure the entire constructor.

The active work disk and its read-only parent are on shared NFS, with direct I/O
and flushes enabled. Its backing depth is one. The root disk has six backing
layers and issued no writes in this interval; that topology is separate from the
measured work-disk writes. These observations support a storage-latency
contribution during this interval, without assigning it a percentage of the
multi-week release delay. No live storage or cache setting changed.

A later RAM-root packing snapshot shows the existing `mkuzip -j 2` consuming
234.56 CPU seconds over 118 elapsed seconds. That phase is using its two
configured workers. Do not generalize the earlier low-CPU sample to the whole
image pipeline. A controlled comparison of equivalent unchanged work with a
fresh writable COW on local scratch is the next storage experiment, after clean
shutdown and preservation of the shared parents. It has not run and implies no
speedup or acceptance waiver.

Both physical readers verify the three-member raw observation packet. They also
verify all 89 members of the corrected candidate's passing 37-block workflow
packet and its complete 1,211-file Git tree. The original wrong-provider image
failure remains retained; real selected-package/kernel staging passes after its
correction. Actual image boot, desktop, installation, canonical receipts and the
full release goals remain separate gates.
