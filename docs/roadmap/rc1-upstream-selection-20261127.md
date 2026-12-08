# RC1 upstream selection, recorded 2026-11-27

- **Status:** active
- **Owning queue item:** [SYNC-001](active-work.md#sync-001-synchronize-final-omarchy-v460-and-freebsd-current-source-and-ports-for-16)
- **Completion / archival evidence:** [Exact branch observation](../../verification/active-release-branches-20261127-development.json) and the native port observation linked below; matched-world, desktop, hardware and canonical release acceptance remain pending.

This record updates the selected inputs of the [1.6 plan](release-1.6.0.md).
The operator selected the specific Omarchy release candidate rather than a
moving development branch. The prior stable 4.5.0 planning records remain
historical evidence. All outstanding 1.6 acceptance requirements remain open
unless their exact artifacts have separate qualifying evidence.

## Exact inputs and merged history

| Repository | Selected upstream | Owned integration |
| --- | --- | --- |
| Omarchy | [v4.6.0-rc1](https://github.com/omacom/omarchy/releases/tag/v4.6.0-rc1), peeled commit `745271ccd293fc2e7a233b269004a9926a5c6cb4` | Import `1fae8ac7713369857246d13515e1ee3467b37301`; [PR #7](https://github.com/jordanhubbard/omarchy/pull/7); owned `main` and `quattro` at `19abafa0b12560a7946b1e37444d3e6b2fc9f755` |
| FreeBSD src | Main snapshot `a972d2692bb789f9c79da4ee27dd3c32d3e3f349` | [PR #143](https://github.com/jordanhubbard/daemonarchy-src/pull/143); owned `main` and `daemonarchy` at `5fad2676be7d0c1bc75f3f673165daa697c41b91` |
| FreeBSD ports | Main snapshot `1ba4ddd7286037a7598b7a8da7c8b79bda192c76` | RC1 [PR #128](https://github.com/jordanhubbard/daemonarchy-ports/pull/128), final import [PR #129](https://github.com/jordanhubbard/daemonarchy-ports/pull/129); owned `main` at `b6a7ad4c532be23758bd9348ff510ac6bbb73ac6` |

The annotated Omarchy tag object is
`309b74a28363fca9328ebd050fcca9dee6a71849`; the peeled commit above is the
source revision. The FreeBSD compatibility source remains separately pinned at
`1923ffefc9fb5328e7d2054a01433e7cb77551eb`.

These are bounded observed snapshots, not a promise that moving upstream main
references remain unchanged. Complete Git-tree audits preserve upstream bytes,
modes and deletions outside owned changes, and preserve fork changes outside
the upstream delta. The shared Pi framebuffer path retains both the upstream
pixel-order update and the owned VideoCore support guard. Each fork retains
`verification/freebsd-main-sync-20261127-snapshot-development.json`.

## Active release branches

At the recorded observation, all six owned `main` / `release/1.6` pairs select
the same commit in each repository. The src, ports and Omarchy release refs
were plain fast-forwards from their prior ancestor commits; product,
compatibility and desktop pairs already agreed. No branch history, published
tag or artifact was rewritten. The
[exact branch observation](../../verification/active-release-branches-20261127-development.json)
retains before/after identities and the ancestry checks. Pending feature and
review heads still need their own integration and qualification.

Later on November 27, the qualified GDBM close-on-exec repair
([ports PR #126](https://github.com/jordanhubbard/daemonarchy-ports/pull/126))
and Nose Python 3.12 repair
([ports PR #123](https://github.com/jordanhubbard/daemonarchy-ports/pull/123))
landed with their original source and scoped native observations preserved.
Ports `main` and `release/1.6` then advanced together to
`7db3a135d48590e9cf8a5c327c3d7766194701af`; the selected upstream snapshot
above remains an ancestor. All ten Nose port inputs and the GDBM implementation
and control inputs match their qualified native source. These integrations
retain the original optional-profile, canonical receipt and release acceptance
gaps. The ARM worker's storage recovery is still in progress; historical
package results do not establish that the recovered SDK or source tree is
currently intact. Independent content readback is required before more native
package qualification.

## November 28 refresh and pkg upgrade regression

The November 28 imports select FreeBSD src main
`2496a1c6b14e7d2dc01b8e55412f54aca73a31a4`, integrated at owned
`9720a99c26cbe281d84b86e9a88a82e8c34d091d`, and ports main
`104508db6c34399e8e25685ca866c765fb564a8d`, imported at
`4ec2ca87e198b3e5f08b785be8612ebf5845ce3d`. The source recipe also retains
the accepted upstream Pi5 DTB/D0 overlay inclusion. Exact input preparation
and a source build plan do not establish a completed build of this selection.

[Ports PR116](https://github.com/jordanhubbard/daemonarchy-ports/pull/116)
then landed the local-archive upgrade repair at
`131cd72239551711cef66391fabe26ff1cf54b97`; its tree is identical to the
tested candidate. The [development comparison](../../verification/pkg294-local-archive-upgrade-development-20261128.json)
records fresh native builds of pkg 2.9.4_1 and pkg 2.9.4_2 on the existing
amd64 tester. Both pass the eight original port construction targets and
independent verification of 77 payloads and the declared directory. Using
identical original 34-case upgrade-file tests, the baseline has 33 passes
and one retained failure: an archive replacement is reported as a new install.
The candidate passes all 34 with no skips using the packaged static binary.
Normal registry, accounts, loader hints, mounts and source are preserved.

These observations use the older cb38 kernel and existing userland, with ELF FreeBSD version
1600029. They do not qualify the selected CURRENT world, the entire upstream
pkg suite, another architecture at this version, canonical SDK/TCB/lifecycle,
or final installation, update, rollback, signing or publication. The November 27
branch observations and earlier native results below retain their original pins.

## Complete pkg frontend comparison recovered after interruption

The [complete frontend comparison](../../verification/pkg294-complete-frontend-development-20261128.json)
ran the unchanged 461-case upstream inventory on the normal packaged pkg
2.9.4_2 binary: 459 passed, none failed, and two root-only extraction cases
skipped. Kyua returned 0. Independent readback verifies every case identity,
all 178 frontend resources and the sealed runtime binary. The prior static
comparison retains 447 passes, one default-plugin configuration mismatch and
13 skips; its actual suite exit remains 1.

The normal-binary wrapper returned **1** because its normal package database
snapshot comparison failed. The before-snapshot lived only in process memory,
so the historical per-path difference and cause cannot be reconstructed from
the saved result. Accounts, loader and mount checks following that assertion
were not reached. Test success does not establish host preservation. The queued
ATF bootstrap stopped before launch, preserving that prerequisite failure.
These are older-world development observations; canonical and release gates
remain open.

The separate instrumented follow-on saved durable before/after snapshots and
passed all 461 cases with 459 passes and the same two skips. Both Kyua and
wrapper returned 0; database, accounts, loader, mounts, complete ports source,
dynamic libraries, runtime and frontend resources were preserved. This new
observation retains the original run's unexplained preservation discrepancy.

A separate private-prefix ATF 0.26 provider completed its original configure,
build, check, install and installcheck sequence without modifying the normal
installation. Installcheck reports 373 passes and ten skips across 383 cases;
all host and source guards passed. A fresh original port build with tests enabled then passed all eight
construction targets and the complete 611-case inventory: all 150 C cases
passed, 459 frontend cases passed and two root-only frontend cases skipped.
Kyua and wrapper both returned 0; all host and source guards passed. Independent
readback verifies every case identity and the newly produced package hash. These
older-world development results do not admit a source-built SDK or release.

A later standalone ATF provider run kept the same effective C23/C++20 language
and optimization settings in explicit `CFLAGS`/`CXXFLAGS`. That prevents compiler
options from becoming bogus required-program names in test metadata. The two
previously skipped compiler checks now pass: 375 of 383 cases pass, with eight
remaining skips covering four disabled sanity checks, the core-dump limit and
three intentional negative fixtures. All original assertions, deadlines,
source and host guards are preserved. This independent provider observation
does not retroactively replace the provider used by the completed pkg run.

## Recovered ARM aggregate source-build result

[Readback of the interrupted controller's ARM build](../../verification/native-arm-world-recovery-development-20261128.json)
shows that the frozen `5fad2676be7d0c1bc75f3f673165daa697c41b91` source
attempt failed its original 21,600-second `buildworld` timeout. Its retained
log was independently copied and hash-verified. No build or compiler process remained and the result contained no artifacts.
The idle VM was subsequently shut down cleanly; its original disks remain
preserved, and verified cold copies back a separate KVM worker.
The guest used 16 vCPUs and 48 GiB under TCG on an amd64 host. This attempt
does not qualify the newer November 28 selection or supply matched-world
inputs for full Pi4/Pi5 images. The failed attempt and its deadline are retained.

## Current matched-build execution on KVM

[The current KVM build record](../../verification/native-current-kvm-build-development-20261128.json)
binds source `9720a99c26cbe281d84b86e9a88a82e8c34d091d`, its complete
115,685-blob tree and the November 28 upstream base. All archive blobs and the
27 restored export-ignored files were checked against Git; the native complete
snapshot check passed. The native FreeBSD ARM worker passed 168 controller
tests and entered `buildworld` with eight jobs and 32 GiB RAM. The specifically
amd64-only metadata smoke used its documented hosted-report interface with an
actual Intel BSD-make observation for the same source. That report admits no
ARM metadata profile, cache or release context.

A separate eight-CPU, 32-GiB native FreeBSD amd64 KVM worker passed all
168 controller tests. All five original phases now return zero: world
(3,097.833 seconds), kernel (265.958), packages (221.105), release objects
(9.978) and sets (418.469). Its 539 artifacts total 1,850,334,156 bytes.
Independent custody verifies every artifact, log and control member, its mode
and complete gzip integrity. Repository metadata covers all 524 packages,
1,082 dependency edges and 157,622 indexed file paths with no unprovided
shared-library dependencies. All eight installer sets fully decompress and
match their original MANIFEST member counts.

The first source review incorrectly interpreted Git's canonical file-mode
spelling as complete Unix permission metadata. Its failed assertion and exit
remain retained. The frozen exports reproduce Git archive's default `0002`
umask. A follow-on independently verifies all 115,685 original Git blobs,
types and executable bits together with every full permission mode from those
exact hash-pinned exports, both in the native source and in the source packages
and installer set. Original source and authored tests retain their inputs.
An isolated native kernel-package consumer verifies all 891 installed nodes
against the release set, including effective ownership, with its recorded
host file-hash and mount guards unchanged. This kernel-only control does not
qualify installation of the complete package closure. The aggregate build's
own original host-preservation baseline was not instrumented and is not claimed.

The ARM worker completed `buildworld` in 7,610.24 seconds. Its kernel build
stopped when the original worker reservation renewal was refused. Read-only
recovery independently verifies the complete 118,037,318-byte world log against
the controller hash. The interrupted kernel log, including its unflushed zero
tail, remains preserved. Live project observation has been restored through
the authenticated coordination interface. A fresh reservation now guards disk
preflight: the original scratch image reports 38 leaked qcow2 clusters and no
reported corruption. Recovery prepares a separate normalized copy, requiring a
clean metadata check and identical guest-visible bytes before booting new
copy-on-write disks. Both checks and final whole-file hashes pass. The recovery
boot then stops at an actual UFS directory inconsistency. Its file-only UART
explicitly refuses a backend switch, so that VM is stopped and its reservation
released. A subsequent FIFO request receives a fresh reservation before a new
child-overlay VM boots with an interactive serial console. Read-only native
checks identify root directory damage and build-filesystem block-count
inconsistencies; diagnostics are retained before repair. Both filesystems are
repaired only in the new overlays and pass full read-only rechecks, including
a follow-up correction of 20 directory link counts. The repaired kernel log
matches the original exactly through its allocated bytes; only the previously
identified unallocated zero tail is removed. The complete original remains
independently preserved. The exact plan and completed world log still match
their original hashes. Its first resume passes input validation, but the native
kernel target uses incremental objects by default. Because fsck changed some
objects, this attempt is explicitly stopped; its log and entire kernel object
tree remain retained, and its host preservation guards pass. The next original
unprivileged resume starts with a fresh kernel object directory and fresh host
guards. The completed world remains retained and skipped. The fresh kernel
build now completes with exit zero in 344.18 seconds; its complete log is
independently copied and hash-verified. Package construction is later interrupted:
the private supervisor incorrectly treats a 12-second coordination transport
timeout as fatal while its last confirmed lease is still valid. That VM is
stopped and its grant released. The corrected supervisor passes 12 isolated
fault-injection cases; it retries the same recorded request within the unchanged
confirmed deadline and still stops on authoritative refusal or expiry. A fresh
recovery grant and initial renewal succeed, but the existing 48-GiB memory
preflight refuses before any new VM boots. That grant is also released. The
stopped disks and completed world/kernel logs remain preserved, and no unrelated
workload is preempted. Kernel3 host postguards were not completed through the
forced stop. Completed sets and final artifact acceptance remain pending.
The original six-hour phase timeout and
the stricter original VM deadline remain in force; released reservations
authorize no work.

The original ARM VM deadline subsequently expires with packages and sets
incomplete. A later disk-only repair of a new scratch copy passes its strict
qcow2 metadata check, but its unchanged 600-second full guest comparison times
out; full equality is not accepted. Its reservation is released. All original
images and completed logs remain retained.

The operator allocates another ARM build host. A separate M5 Pro/HVF attempt
uses 8 virtual CPUs, 16 GiB RAM, four build jobs and a new 300-GiB build disk.
A newly exported standalone bootstrap root passes a complete guest-visible
comparison with its original chain; all five source image hashes remain
unchanged, and the export reservation is released. Only the new root child is
repaired with native UFS tools and passes a full read-only recheck. Blank-disk
identity and GPT regions are verified before initializing the new build disk;
a real named-user ACL grant, read and removal pass. The new guest boots and
passes pinned SSH authentication. All 115,685 selected source blobs, types and
original export modes pass before fresh host/source baselines and the original
168 controller cases. All five cold phases now return zero: world, kernel,
base packages, release objects and distribution sets. They produce 531 artifact
records totaling 1,698,304,676 bytes. Fresh complete host and source after-guards
match the before snapshots exactly. One
specifically amd64 metadata smoke retains its documented authentic hosted
amd64 report; it does not admit the ARM metadata profile. The new absolute VM
deadline is November 29 at 05:17:52 UTC, with the original six-hour phase
limit. This separately recorded profile is not a same-profile performance
comparison with the expired 32-GiB/eight-job attempt. All 558 product-custody members independently verify on two physical hosts.
Native review verifies all 531 artifact records, 516 packages, 1,063 dependency
edges and 157,069 file-index paths. All eight installer archives pass full reads
and manifest counts; all 115,685 source blobs and original export modes match
the materialized tree and packaged source sets. The isolated kernel package
installs 751 exact root/wheel payload nodes matching the release set. Fresh
complete host/source review guards match, and all 28 raw review evidence files
independently verify on both hosts.

A private image assembled from those current ARM base/kernel sets now boots
under HVF and authenticates with its image-bound SSH key. Kernel, userland and
source header agree on API 1600032; all five bound file hashes and both loaded
kernel/module hashes match the verified sets. Native mtree verifies 7,268 core
metadata entries against the exact image specification. Initial stdin/ancestor
record adapter refusals remain retained; no selected core assertion is removed.
Full raw-image and gzip readbacks pass on two physical hosts. The source VM
shuts down cleanly before the new matched VM acquires the same exclusive
host-local lock; its original 05:17:52 UTC deadline remains unchanged. This
private key-bearing disk is not publishable media. Source-qualified ARM changed-port
closures, desktop, final installer, physical and canonical acceptance remain open.

A [separate ARM dependency-context follow-up](../../verification/native-arm-bootstrap-pkg-development-20261129.json)
verifies all 15,735 payloads from 32 official binary bootstrap packages. These
inputs remain outside source-qualified SDK/TCB and advisory admission. Git's
original package hook adds its declared account; the initial strict account
wrapper failure and a private bootstrap umask directory error remain retained.
The latter is corrected by changing only `/usr/local/sbin` from 0700 to the
frozen ports template's 0755. The original Python meta-port then builds its eight
payloads, including seven canonical aliases and the unchanged SBOM output, in
a private clone. All 32 existing provider rows remain unchanged. A first
privileged consistency check and unprivileged JSON/SQL/configuration, C embedding
and HTTP loopback consumers pass; the earlier unprivileged consistency refusal
is retained without replaying the build or install.

ARM pkg's nine original port targets pass. Its first full 611-case run returns
557 passes, 52 failures and the same two root-only skips. Every added failure
stderr line is the same diagnostic: the wrapper exported a cache setting that
the original tests redefine. Paired controls reproduce the warning and show
empty stderr when that extra export is omitted. In a fresh context, the same
exact binary, producer and package then pass the unchanged full suite: 609 pass,
the same two root-only cases skip, and all 150 C cases pass. No test assertion
or deadline changes, and the original build is not replayed. Both producer trees,
source SDK, full installed worker/core and frozen ports remain unchanged.

All 77 ARM package payloads, manifests, stage bodies, scripts and original
packing-list mode overrides verify independently. An unforced upgrade in a new
private clone preserves all 15,668 unrelated payloads and 32 non-pkg SQL rows.
The exact installed package passes 459 of 461 frontend cases with the same two
root skips; both original skipped bodies then pass on their first supplemental
privileged execution. Flag cleanup, securelevel and complete source/worker
guards pass. All 5,641 derivation/source/report files and 352 sealed-runtime
files, all bootstrap archives and payloads, raw database transitions and both
failed/passing reports independently verify on two physical hosts. This scoped
result does not promote the official bootstrap dependencies into a canonical
or source-qualified release closure.

The [original ARM zstd security candidate](../../verification/native-arm-zstd-security-development-20261129.json)
now passes its unchanged checksum, patch, configure, build, `check`, stage and
package targets using four jobs. The exact 1.5.7_4 package has 29 payloads; all
original checksums, stage/sealed bodies, types, modes, links and effective
root/wheel ownership match. Its numeric archive owner remains the unprivileged
builder, and the original manifest scripts remain present. The unmodified
official advisory gate passes for this candidate. The old static library fails
three of six streaming-history boundary cases; the exact packaged candidate
passes all six as the unprivileged user. These controls do not claim a complete
malicious-stream exploit or literal-padding runtime test. Full installed
worker/core guards match and the frozen ports tree is unchanged; no normal
installation occurs. All 353 evidence members, inner package checksums, raw
boundary outputs and guard snapshots independently verify on two physical
hosts. The ports review stays separate from frozen release-pin selection, and
the remaining ARM dependency closure and canonical admission remain open.

The [original ARM Python312 follow-up](../../verification/native-arm-python312-development-20261129.json)
now passes its unchanged construction and full 492-module buildbottest once:
462 modules pass, 29 skip and one is resource-denied. Upstream reports 42,848
tests and the XML contains 42,848 testcase nodes, including 1,416 explicit
skips. Another 252 aggregate skips lack individual XML entries, and 56 duplicate
case identity occurrences remain. These counts do not establish a one-to-one
identity mapping. Those reporting limits
remain explicit. Four jobs, original resources/assertions and the built-in
1,200-second timeout remain unchanged. The private advisory control retains
the genuine global refusal and scopes only two exact source-owned backport
ranges; the vulnerable revision remains refused.

All 8,031 sealed ARM Python payloads, stage bodies, original checksums,
packing-list modes and effective root/wheel ownership verify. All 75 native
extensions, grammar conversions, weekly logging, 164 owned extension/stable-ABI
assertions and 36 embedding assertions pass. Eight original private package
transactions exercise local-archive replacement, reinstall, official rollback,
two deletions and two fresh installs with real hooks and dependency checks.
These use `pkg add` without a CLI force option except the explicit reinstall;
they do not establish upgrades through the repository solver or removal of
every path belonging only to the old version. A later Automake control retains
120 such old paths after local `add`, so that acceptance boundary remains
explicit. The wrapper stops after the first deletion because pkg fills a previously empty meta-package digest
cache. An independent, explicit-private no-action solver reproduces the exact
value. Only the remaining three transactions run in a fresh disjoint child;
the first five and the upstream suite are not replayed. All 31 other provider
rows, other meta fields and unrelated payloads remain unchanged.

An earlier diagnostic dry-run mistakenly reads the normal private VM registry.
Its strict postguard failure remains retained: only that registry directory's
timestamp changes. All 23,957 other guarded nodes, database/core/package bytes
and other metadata remain exact. The timestamp is not restored; an independent
complete baseline review precedes the continuation. Failed private checksum
API/catalogue oracles also remain retained. All 21,078 evidence members,
4,581 configured source files, typed payload checksums, raw reports, copied SQL
transitions and both exceptional effects independently verify on two physical
hosts. This result leaves the combined ARM dependency closure and canonical
release admission open.

The [separate ARM LLVM19/ATF follow-up](../../verification/native-arm-llvm19-atf-development-20261129.json)
verifies all 11,182 official LLVM payloads and 24 Lua payloads with native
C/C++20 consumers. The official LLVM 19.1.7_5 binary does not qualify the
selected source port's revision 6. Automake 1.20 construction and 133 payloads
support a private dependency fixture, but its original serial and parallel
full suites each hit the unchanged 1,200-second bound; six completed failures
remain open. A failed local `pkg add` replacement retains 120 old paths. A
separate solver installation removes them, and an independent no-action
control reproduces only four exact digest-cache fills. Original info hooks
and two native autoreconf C/C++20 consumers pass; the earlier hard-link,
added-sample and timeout-cleanup failures remain retained.

ATF then passes the original configure, build, check, stage and package targets
without replaying its four successful preparation targets. All 112 exact ARM
package payloads verify. Its original full installed runtime completes 383
cases: 374 pass, two expected failures, seven skips and zero failed/broken;
both C compiler probes execute, and all five bootstrap tests pass. Fourteen
raw skip display lines map to the same seven unique XML identities, each
printed twice; the first readback counter failure remains retained. All 7,975
custody members, inner checksums, captured stage/installed bodies, native LLVM
snapshot bindings, raw reports, owned database copies and exceptional evidence
independently verify on both physical hosts. Full normal/core/source guards
match. GNU upstream failures, selected-source compiler qualification, combined
ARM closure and canonical release admission remain open.

The [combined ARM SDK consumer](../../verification/native-arm-combined-sdk-development-20261129.json)
then uses actual local solver upgrades for source Python312 revision 5 and the
exact pkg artifact in the ATF revision 1/zstd revision 4 dependency context.
All 8,031 Python payloads and the original authored API consumers pass. The
same built pkg artifact completes its unchanged full 611-case suite as 609
passes and the same two root-only skips; its original constructor is not
repeated. The exact installed package separately passes all 77 payloads,
459 frontend cases with two root-only skips, and both privileged bodies.

An added protection assertion stops after the pkg solver upgrade because its
original sample hooks recreate pristine `pkg.conf` with the sample timestamp.
All 2,597 configuration bytes, ownership, permissions and other attributes
remain exact. Independent review accepts only that declared timestamp
transition; the failed fixture stays unchanged, and only unstarted runtime
steps execute in a new disjoint child. An added readback assertion initially
expects the child registry directory timestamp to remain fixed. Only that
private directory timestamp differs: all stored database bytes, every other
node attribute and all 35 provider rows remain exact. All 8,998 evidence
members, inner checksums, captured installed/stage bodies, raw reports,
original case identities and owned database copies independently verify on
both physical hosts. These controls preserve the original source, worker and
frozen ports guards. GNU profile/source-compiler qualification and canonical
release admission remain open.

The [separate complete-tool GNU make profile](../../verification/native-arm-GNU-complete-tools-development-20261129.json)
passes Automake's unchanged full check in 540.85 seconds against its original
1,200-second bound: 2,782 passes, 172 skips, 37 expected failures and no failures,
unexpected passes or errors. All 1,378 selected test files have terminal logs.
A fresh private 37-provider SDK adds actual GNU binutils and Objective-C++ runtime
packages; all 6,473 typed payloads and real ARM tool/runtime probes pass. All 35
previous provider rows and unrelated payloads remain exact except the independently
rebuilt info index, and all 37 rows remain stable through the full check.

Both physical hosts independently reopen all 11,851 custody members, original
results, typed tool payloads and owned SQL copies. All 1,375 static test sources
match the original GNU tarball; the one generated helper exactly matches its
original template with recorded configure substitutions. Initial verifier
assumptions about that generated file and diagnostic label parsing remain
retained; the native suite is not repeated. Full normal/core/source/producer
and frozen ports guards pass. This explicit GNU tool profile leaves the earlier
BSD make failures/timeouts and selected-source compiler, canonical and release
acceptance open.

The completed amd64 QA VM subsequently shuts down cleanly before its original
deadline. Its source/raw-base hashes are unchanged, disks are preserved and its
actual host reservation is released. Its recorded qualification remains valid;
no currently running amd64 worker is claimed.

The independently assembled private amd64 worker has booted the selected
kernel and world at API `1600032`. Five kernel, shell, libc, EFI and header
bindings and all four loaded kernel/module files match the accepted build
products. On that world, the original ATF lifecycle passes 376 of 383 cases
with seven explicit skips. The selected pkg port passes all eight original
construction targets and its full 611-case suite: 609 passes and two root-only
skips. All 77 sealed payloads match their manifest and stage. The exact stripped
packaged executable separately passes 459 of 461 frontend cases with the same
two skips. An intentional forced local-archive upgrade of this private
worker's pkg verifies all 77 installed payloads and preserves other package
rows and protected files. This does not qualify a product upgrade or rollback.

The selected ATF port additionally requires LLVM 19. A private 34-provider
SDK now installs the original LLVM 19.1.7_5 package with its hooks and verifies
all 11,201 LLVM payloads. Its missing 32-bit runtime refusal remains retained;
the successful continuation uses only the 697 `usr/lib32` members from the
same matched native `lib32.txz`, after verifying all 733 archive members.
C and C++20 compilation and execution pass for both 64-bit and 32-bit outputs.
The SDK includes the source-built zstd security fix recorded in
[ports PR #133](https://github.com/jordanhubbard/daemonarchy-ports/pull/133).
Source compiler provenance and complete canonical SDK/TCB admission remain
open. Fresh advisory handling preserves the official refusal and confines the
previous source-qualified Python exceptions to their two exact owned ranges.

Original selected ATF runtime testing exposes two C compiler probes skipped
because `-std=gnu23` is embedded in `CC` and interpreted as a required program.
[Ports PR #134](https://github.com/jordanhubbard/daemonarchy-ports/pull/134)
keeps that language mode in `CFLAGS` and leaves `CC` as the compiler path.
Its original full `installcheck` completes: 383 cases comprise 374 passes,
two expected failures and seven original skips, with no failed or broken
cases; both C probes now execute. All five original bootstrap tests also pass.
The ordinary `make check` only compiles bootstrap helpers and is not the
383-case runtime result. All 112 sealed and installed payloads, 26,866 unrelated
private SDK payloads, 33 other provider rows, producer source/objects and normal
host guards pass. A 697-file custody archive and the raw old/new JUnit comparison
are independently verified on two hosts. The earlier read-only bootstrap
fixture failure and nine-skip result remain retained. The dated amd64
[SDK/ATF record](../../verification/native-llvm19-atf-development-20261128.json)
retains those boundaries; the later ARM results above remain separate.

Both fixes have now [landed in the owned ports integration branch](../../verification/ports-atf-zstd-integration-development-20261129.json):
ATF PR #134 merges as `e7f27e8c`, followed by zstd PR #133 as `a3f5479c`.
The live remote contains both exact tested heads. Its complete Git tree equals
the original frozen tree plus only the five reviewed changed/added paths:
three original recipe/distinfo files and two development records. All other
184,532 original bodies, types and modes remain exact. This integration does
not advance release pins, publish packages or admit canonical receipts; the
ongoing selected LLVM19 source build still uses its original frozen inputs.

The subsequent [matched-current AMD64 Pathspec qualification](../../verification/native-amd64-pathspec-development-20261129.json)
passes all ten original targets, full source tests and full tests against a
freshly installed exact sealed package. Each full run reports 200 methods and
148 subtests passed, retaining 294 original optional-backend subtest skips.
JUnit retains 200 parent methods and 294 nested skip records; it does not report
the passed subtests individually. All 105 target payloads, 1,625 official
bootstrap payloads, inherited registry rows and normal/source guards pass.
The unchanged old library disagrees with real Git on the excluded-ancestor
counterexample; the default installed package agrees on all five cases.
Both hosts independently reopen all 2,524 evidence members and four symlinks.
The first stale-snapshot refusal and added readback oracle corrections remain
retained without native test or transaction replay. The separate AMD64 worker
shuts down gracefully before its fixed deadline; all four original parent
images remain exact and its own host lease is released.

Ports PR #103 lands the exact tested head as `6d9196f7` on owned `daemonarchy`.
The complete resulting tree preserves both histories and the prior ATF/zstd
integration, adding only the five reviewed Pathspec paths. Its existing
historical authority-marker edit grants no new operator attestation. Earlier
ARM observations remain bound to their original world and artifact; matched
current ARM, optional backend execution, canonical receipts and final release
acceptance remain open. No release selection or public package changes.

A later pkg consumer check identifies a missing base mtree file in its fresh
root and an SDK preservation failure caused by the inspector itself: read-only
SQLite opens create or touch WAL coordination files. Native reproduction on a
new database copy confirms the effect. All package payloads and main database
bytes remain identical; the original failed records and source postquery states
are retained. Subsequent queries use independent database copies. A new,
disjoint SDK child reconstructs only the recorded coordination metadata and
passes complete equality with the saved qualified snapshot.

The frozen `lang/python3` meta-port supplies the canonical commands required by
pkg's original JSON and HTTP tests. Its unchanged build produces eight payloads:
seven aliases and the original framework SBOM file. All manifest/stage/installed
payload checks pass, with an unforced private installation. The owned Python
3.12.16_5 interpreter, all existing 34 provider rows and all existing SDK payloads
remain unchanged. JSON, SQL, configuration, embedding and real HTTP loopback
consumers pass. The initial seven-only metadata oracle failure remains retained;
the default SBOM output is preserved.

With that 35-provider SDK, pkg's nine original port targets pass and the full,
unchanged 611-case suite returns zero: 609 pass and the same two root-only cases
skip; all 150 native C cases pass. Its wrapper then fails its own comparison of
dotted JUnit IDs with slash-separated discovery IDs. A separate native review
reopens both raw reports, verifies every identity and skip, and rechecks source,
SDK and normal worker guards. The failed wrapper is unchanged and no test is
rerun. All 816 custody files and the raw report/database transitions independently
verify on two physical hosts. A separate artifact-specific run now verifies all
77 new sealed payloads, original manifests and hooks, stage bodies and packing-list
mode overrides. In a fresh private SDK clone, the exact installed package passes
459 of the original 461 frontend cases with the same two root-only skips. Those
two original flag cases then pass on their first privileged execution. This is
separate supplemental coverage, not a full root 611-case rerun. All 26,912
unrelated SDK payloads and 34 non-pkg SQL rows remain unchanged; full normal
worker, source SDK, producer and input guards pass. All 358 new custody files,
raw reports, 77 payload checksums and copied-database comparisons independently
verify on both physical hosts. Full canonical and release admission remain open.

The original Python312 port construction and full four-job `buildbottest`
also finish with exit zero on the current amd64 world. All 492 original module
identities and terminal outcomes match: 462 pass, 29 skip and one is denied its
requested resource. Upstream reports 42,848 tests and 1,665 skips; its XML
contains 42,848 testcase nodes, 1,413 explicit skips and seven expected-failure
outputs, with no failures or errors. The 252 aggregate skips absent from XML
remain an explicit reporting limit, and 56 duplicate case identities are
retained. All 4,581 original source bodies and modes, complete ports inputs,
normal registry, protected files and mount guards pass. Package bytes and all
63 evidence files are independently copied and verified, including full gzip
integrity. The later intentional private-worker upgrade has a separate record
below.

Independent sealing verifies all 8,031 Python payloads against manifests,
checksums and native staged files. The exact private package passes all 75
native-extension imports, 16 grammar checks, 36 embedding checks, 164 extension
and stable-ABI checks, and the authored weekly logging probe as an
unprivileged user. All payload and private-prefix, normal database, protected
file, source and mount guards pass. The first verifier's disabled-option
assumption and a first consumer run's database-directory guard failure remain
retained: the registry query created a SQLite shared-memory file while database
bytes stayed unchanged. The corrected observation queries a private registry
copy and keeps the strict preservation guard. All 78 consumer evidence files
are independently copied and verified. The subsequent real-hook fixture uses
the default namespace in an independently copied environment.

A subsequent broader base readback finds the private QA assembler used numeric
archive IDs instead of effective named owners. Native extraction confirms the
expected ownership. Forty-four entries are corrected in the running QA copy,
preserving their bodies, modes, timestamps and flags. All 6,513 selected core
members then match the accepted base set in bytes, types, modes, resolved
owners, link targets and hardlink identities. The original raw image's hash is
unchanged; failed checks remain retained, and the future assembler correction
is prepared but has not built an image. Earlier package suites precede this
metadata correction and do not retroactively qualify complete base ownership.
This scoped readback also leaves full-root, timestamp/fileflag and canonical
TCB acceptance open.

The native real-hook fixture independently copies 16,700 nodes from the current
32-provider bootstrap environment. It verifies eight package transactions:
the completed unforced upgrade is retained, then seven transactions continue
from an exact copy without replaying that upgrade. Reinstall, explicit rollback
and both reverse-dependency removals use recorded force flags; installs use the
normal local dependency checks and original `ldconfig` hooks. All 8,031 Python payloads
match after installation, and the archive defines exact rollback bytes and
metadata. The official amd64 baseline already has readable grammar files, so
both its baseline and rollback pass the 16 grammar assertions; the older ARM
negative control is not transplanted to this package.

Across five default-namespace API observations, all 75 Python-owned native
extensions, 164 extension/stable-ABI assertions, 16 grammar assertions, 36
embedding assertions and the weekly logging probe pass as the unprivileged
user without loader overrides. An additional registered SQLite provider is
separately bound to its original cached package, symlink and ELF checksums,
then passes actual native SQL operations. All 7,715 other bootstrap payloads,
normal prefix and raw registry, protected base files, ports source, packages
and mounts remain unchanged. All fixture mounts are removed. Independent
custody verifies 512 evidence files, including the original rollback and SQLite
package bytes, all member metadata and complete gzip integrity. Earlier fixture
assumptions, representation errors and verifier failures remain retained.
These are isolated native payload and hook controls; canonical SDK/TCB and
product update/rollback admission remain open. The isolated fixture preserves
its normal guest baseline; the later intentional worker upgrade is separate.

After that isolated acceptance, an intentional unforced local-archive upgrade
installs the exact Python package in the private amd64 worker. All 8,031
payloads and their metadata match; all other 31 complete package rows,
unrelated prefix files, 6,513 core nodes, account files, source, repository
metadata and mounts remain unchanged. Loader search directories and all
library mappings match across the declared hint-cache rebuild. The normal
unprivileged default-namespace APIs pass the same grammar, embedding,
extension/stable-ABI, weekly and SQLite controls. Three unchanged old-version
license files remain retained; their presence is explicit and no canonical
prefix admission is claimed. The successful installer is not replayed after
an initial inventory assertion and a continuation setup failure. Independent
custody verifies all 81 worker evidence files and all 31 cached bootstrap
archives against the original independently copied receipt. The worker now
uses `python312-3.12.16_5`; future build admission and host guards must capture
this new baseline rather than reuse the earlier official-Python registry.

The coordination prerequisite repair has merged in
[WebMux PR 808](https://github.com/jordanhubbard/webmux/pull/808). All current
non-skipped feature-head checks pass after an externally initiated second CI
attempt; the first Windows upload deadline failure is retained. Resulting-main
CI, packaging and Windows ARM64 qualification now pass. The newer runtime bundle
is healthy and preserved the ARM reservation across its earlier restart.
Its executable hash is recorded; its
revision-bearing directory name supplies no artifact provenance.

Python's official advisory check initially refuses two vulnerabilities whose
owned fixes are already backported. That failure is retained. A private,
source-bound overlay changes only those two exact owned advisory ranges;
the vulnerable revision is still refused and the selected fixed revision
passes. The global feed and database remain unchanged. This scoped development
control does not provide final release security admission.

Canonical per-unit SDK/TCB and lifecycle admission, final media, desktop,
installer, update/rollback and physical release gates remain open. Private
bootstrap images and raw worker evidence remain outside publication.

The [selected ARM LLVM19 source revision 6](../../verification/native-arm-llvm19-source6-development-20261129.json)
now builds with the actual default/DOCS options and produces an independently
checked 11,182-payload package. Exact installed C, C++20, LLD and optimized IR
consumers pass, as do provider-row and normal/source preservation guards.
Both hosts reopen all 39,371 evidence members and 156 symlinks. The original
upstream test target fails before executing cases because it selects a missing
source directory; existing ports PR #93 and the full suites remain open.
Staging occurred as an original test prerequisite, and the packaging continuation
preserves that unchanged cookie. This does not establish clean changed-input
staging or final compiler admission. The finite qualification VM closes cleanly;
the next native work prioritizes a test installer image using the completed
kernel/world and eligible existing package archives. Image preparation must
repair the source-export kernel's missing embedded revision while retaining the
original installer identity guard. Full release and physical gates stay open.

## Native package and test evidence

The port selects `DISTVERSION=4.6.0-rc1` and the exact owned Omarchy import.
Its native package name is `omarchy-4.6.0.r1.pkg`, 13,212,716 bytes, SHA256
`017d1e792e8fff8f709732799d83bd5d1ac6f0b30be03f55f16b98048ece652a`.
This is a retained development package; this record does not select it for a
signed feed or claim installed desktop acceptance.

Original native checksum, extract, patch, configure, build, stage, check-plist
and package targets passed on the existing FreeBSD 16 amd64 tester running
kernel/world revision `cb38d6498a24`. Twelve independent native BSD zero-fuzz
patch controls passed. The static plist's 138 additions and 101 removals each
map to an actual RC1 source addition or removal. Native package identity and
3,924 archive members were checked; installed patch backups are absent and an
independent second copy matches the package hash. The final ports import
preserves all 17 port inputs and the tested Mk framework unchanged.

Original compatibility tests total 40 passes and two explicit root-only skips
across preserved runs. Incorrect already-adapted inputs were replaced with the
pristine pinned sources; the final power fixture used the native GNU-userland
PATH entry needed to preserve interception by its original fake command. Only
affected tests were rerun, with their original assertions and deadlines.
Twelve JavaScript VM controls exercise the actual patched backend-dispatch
functions; they do not constitute running Qt/QML or network acceptance.

The prepared portable CLI suite passes and 246 of 260 non-compositor shell test
files pass. All 14 remaining failures reproduce on the unchanged owned base
with the same complete tracked inputs and source-specific private font setup.
All initial failures and input corrections remain retained. No compositor or
visual acceptance is inferred.

The ports fork's
[`verification/omarchy-460rc1-native-development-20261126.json`](https://github.com/jordanhubbard/daemonarchy-ports/blob/b6a7ad4c532be23758bd9348ff510ac6bbb73ac6/verification/omarchy-460rc1-native-development-20261126.json)
records the scoped observations. The reviews reported no hosted checks; absence
of checks is not a passing hosted CI run. Authority and locks passed in the
source/ports synchronization worktrees, while canonical receipts were missing.

## Remaining acceptance

- Synchronize remaining feature and review work with the newly selected main
  histories, preserving work in progress and prior evidence. The six active
  main/release pairs are synchronized at the observation above.
- Rebuild and qualify changed dependency closures and matched latest-source
  kernel, world, modules, seeds, packages and installer images on both amd64 and
  aarch64. The older tester world above does not meet this gate.
- Complete installed login/desktop, applications, service, native network,
  visual, install, update and rollback acceptance for exact release artifacts.
- Retain the full ARM register and physical qualification obligations, including
  Pi 4 before Pi 5 and Ethernet plus native SD operation. A simulated boot or
  source import cannot satisfy those requirements.
- Complete canonical per-unit ownership, provenance, Component lifecycle,
  SDK/TCB, release freeze, signing and publication gates. No authority marker,
  lifecycle receipt or native admission is manufactured by this record.
