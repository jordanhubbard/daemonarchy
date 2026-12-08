# Active work

## Operator release priority — December 5

Ship 1.6 using the current native FreeBSD build and pkg-based packaging path.
The complete build and packaging reformation is assigned to
[1.7](release-1.7.0.md): BAZEL-001 selects a native Bazel build system and NIX-001
selects Nix package management. The new transformation does not block 1.6.
Existing source, artifact, native installation/desktop/recovery and signing
requirements remain in force. Earlier incomplete adoption and performance
evidence remains incomplete; this scheduling decision claims no implementation
or optimization success.

## RC1 integration checkpoint — December 5

RC1-ARM-MASTER-001 corrects the controller's amd64-only boot-artifact defaults
when mastering ARM media. [Focused controller and checkpoint controls](../../verification/master-arm-trust-development-20261206.json)
also preserve explicit detached signatures and exclude unselected paths from
the input inventory. Full workflow and native qualification remain separate;
the frozen earlier controls and running native package build are unchanged.

[Native root-live observation and catalogue diagnosis](../../verification/live-setup-catalogue-development-20261205.json) confirms the root RAM desktop, input, locale and network path on the unsigned image, while retaining untranslated setup prompts as a defect. The isolated native probe resolves those keys with the real packaged English catalogue. The correction stages the missing resources and binds their relocated path; corrected image construction and exact-image boot acceptance remain pending.

The RC1 preparation branch combines the reviewed topic histories for VirtIO
startup and narrow installer layouts, Pi4 EFI redraw, and root RAM live setup
with refreshable disk selection. This is an integrated source candidate, not
an RC1 image or permission to reuse historical acceptance for new bytes.
The previous checkpoints below retain their original scopes and next actions.

The combined GTK check exposed a new footer width regression: the live desktop
action and installation navigation together forced a 557-pixel minimum width.
Separate action and navigation rows now pass both original layout cases,
including the 480-by-300 tile and oversized-page scrolling. Root live setup,
disk refresh, VirtIO provider, graphics startup and worker controls also pass
on the Linux controller. Native image construction and target acceptance remain
required on both architectures. The physical Pi4 microSD is visible after a
controller reattach; cold-boot discovery remains open. Do not reset its current
working session or install onto its existing card as an unattended control.

A fresh WebMux execution process obtains its own coordination subject through
the configured terminal API. This resolves the missing executor provisioning
path; it does not grant a heavy-worker lease or establish native execution.
Documentation authority review and native receipt gates remain pending.

## Retained prior checkpoints

## Current release checkpoint — December 4

The [corrected complete ARM QA image](../../verification/arm-corrected-full-image-20261204.json)
passes construction and the original exact-version, packed-content and native
SQLite checks. All 39 selected roots and 1,387 package bodies are accounted for;
both physical evidence readers verify the raw and compressed image bodies.
The earlier preview-label and builder-filesystem failures remain retained below.
Do not repeat their superseded rebuild instructions for this verified image.

The [default boot profile](../../verification/arm-full-image-boot-20261204.json)
reaches the 1.6.0 welcome screen and accepts USB keyboard input into installer
options. Loader/pre-exit and init records persist after clean shutdown, with
explicit truncation and missing-stage limits. The separate live entry prepares
RAM overlays but reaches the text installer. The paced diagnostic captures the
[actual failure](../../verification/arm-live-virtio-failure-20261204.json): `virtio_gpu_drm` loads, but `vtgpu0` owns the display and no DRM
nodes appear. A diagnostic hot detach then panics in the VT buffer spin mutex;
the VM is terminal and its reservation released. The corrected image now passes
[native live desktop and separate default boot checks](../testing-arm-live-virtio-20261204.md).
**The next ARM action is graphical installation with a verified target and the
complete authenticated feed, followed by installed-desktop and recovery checks.** The failed captures and panic remain evidence;
they do not qualify graphics. Preserve the Pi4's existing working compositor and
live-installer session while investigating the disposable VM.

The [early VirtIO DRM fix](../../verification/live-virtio-preload-development-20261204.json)
is committed with all 37 local workflow blocks passing on its exact source.
Both physical evidence readers verify the complete candidate Git tree and test
packet. Native repository reread, ten staging controls and the bounded live-session
controls pass; the initial missing `python3` harness prerequisite and its private
Python3.12 alias correction are retained. The first native image constructor then
failed safely because two dependencies come from the selected kernel rather than
the DRM package. The [provider correction](../../verification/live-virtio-provider-correction-20261204.json)
passes 14 controls and real native staging against the exact package and kernel
modules with actual `kldxref`. All 37 workflow blocks pass on corrected source
`761d8645`, with its complete 1,211-file Git tree and 89-member test packet verified
by both physical readers. The [fresh image](../../verification/arm-live-virtio-image-20261204.json)
passes construction and the original native verifier, including read-only SQLite
import. Both hosts verify its raw/XZ bodies and complete decompression roundtrip;
the outer image contains the exact five expected module bodies and loader flag.
The builder exits normally with buffers synced and its reservation released. Its
work volume unmounts successfully and reports a clean superblock; an additional
full read-only scan reached its unchanged 120-second limit and is not claimed
passed or retried. Fresh live/default VM profiles both pass: the live desktop
attaches DRM, renders the installer and Foot, accepts keyboard input and advances
the form; the default keeps text mode and accepts Return into options. Rendering
is llvmpipe software. Both VMs exit normally and release their reservations; all
124 evidence members pass independent readback on both hosts. Installation,
physical acceleration and full release acceptance remain open. The
[storage observation](../../verification/arm-image-storage-review-20261204.json)
separates a write-heavy interval from later two-worker compression. The failed
attempt remains retained. Actual installation and full distribution acceptance
remain open.

The native compression fix is merged into main and release/1.6 through PRs
[#448](https://github.com/jordanhubbard/daemonarchy/pull/448) and
[#449](https://github.com/jordanhubbard/daemonarchy/pull/449). All 37 workflow
blocks pass on its exact candidate; the production helper compresses the full
ARM ISO in 125.331 seconds with byte-identical output. This measures compression,
not a normalized end-to-end release speedup. All six owned repository audits
pass after the integration.

AMD64's [exact constructor inputs](../../verification/amd64-constructor-inputs-20261203.json)
remain prepared; actual execution requires its own Madmax WebMux context.
The separate source-unit package execution retains its original 1,500-second
timeout: 24 original passing cases do not complete the 171 independent cases,
per-unit packaging or canonical receipt. Both architecture deliveries, physical
acceptance, signing, publication and all 18 current release goals remain open.

## Earlier December 4 observations

These paragraphs retain the original outcomes and intermediate next actions.
The current checkpoint above supersedes their operational instructions.

The [fresh native source case](../../verification/native-source-qualification-timeout-20261205.json)
has a matching report with all 24 original cases passed, then reaches its
unchanged 1,500-second bound. The 171 independent cases, native unit packages
and complete Standard receipt remain unverified. The original processes are
terminal and their failed context remains preserved. A separate bounded CPU
profiling diagnostic is running; it is not a qualification retry or receipt.

[Selected inactive-storage cleanup](../../verification/authorized-inactive-storage-reclamation-20261205.json)
is complete: 36 fixtures preserve all work and Git metadata while freeing
19,855,138,816 allocated RAM-backed bytes. Eleven clean merged duplicate
checkouts are retired with branches and Git metadata preserved. All ignored
build/performance logs from the six applicable checkouts are archived and
independently verified. Workspace free inodes rise from roughly 2,400 to
roughly 471,000; current runtime, image ancestors and unmerged work remain.

The [first qualified-framework source case](../../verification/native-source-prefix-owner-refusal-20261205.json)
completes original source compilation, package-input staging and original
documentation, then exits two during secondary-user view admission after
337.279 seconds. The staged SDK directory retained host UID 1000, while the
existing private-prefix guard requires root-owned children. Only that native
container inode's UID/GID is normalized; its mode, contents and original archive
remain unchanged. A distinct case uses fresh plans and cold build/object
directories with all original 24 / 171 cases and original limits. Original and
independent test completion, unit-package qualification and release acceptance
remain pending.

The [qualified framework wheel and native bootstrap](../../verification/qualified-framework-native-bootstrap-20261205.json)
now pass: 3,010 source tests, 114 declared skips, installed-wheel CI and
an actual FreeBSD ARM64 bootstrap with all 38 distributions. Native imports
include SQLite. The wheel records CI merge revision `1577cb61`; its source tree
matches reviewed head `1f97adf0`. Fresh source Standard binding, full original
24-case and independent 171-case execution, parent integration/security,
and release acceptance remain pending.

[Maintained ARMv7 source input](../../verification/ARMv7-maintained-source-input-20261205.json)
is preserved at FreeBSD 15.1-RELEASE-p8, commit `3eb35a58`. Both independent
readers verify the complete 108,050-file selected tree and self-contained Git
objects. This is source custody; no new ARMv7 build, VM or physical acceptance
has run. The earlier GA image remains unchanged and unadmitted.

The [normal full39 ARM image constructor](../../verification/native-arm-full39-image-assembly-20261204.json)
exits zero and produces a 1,706,050,048-byte raw EFI ISO plus a
1,136,482,128-byte compressed image. Both physical readers verify the image
forms and terminal records. Complete inspection then fails: the launcher's
`PREVIEW_LABEL` produces `1.6.0 (Unsigned 1.6 QA)` in the packed version file,
while the unchanged verifier requires `1.6.0`. Preserve this failed candidate
and rebuild with the label unset; record unsigned status in case metadata.
The earlier missing mtype/ifind failures remain retained. RELEASE-FLOW-003
now checks the complete reader set before planned mastering work.

A separate QA worker refuses automatic startup because its disposable `/build`
filesystem has an unexpected soft-update inconsistency. Its supervisor powers
down the guest with all buffers synced, QEMU exits zero, the retained backing
images remain unchanged and the reservation is released. Repair only a new
copy-on-write child before renewed construction and exact-image verification.
No boot, desktop, installation, physical, signing or release acceptance is
claimed. The separate source-unit candidate still has its complete retained
1,500-second timeout; its original 24-case passing report does not complete
171-case acceptance or source-unit qualification.

The [complete native ARM repository](../../verification/complete-native-arm-repository-20261204.json)
now passes the normal full39 constructor with exit zero. It reuses all 1,387
validated archives, generates and atomically commits the catalog, and leaves no
native jails running. An actual isolated native pkg solver resolves all 39
selected roots from that repository alone, including the explicitly verified
Python flavor. The catalog contains 1,058 AArch64 and 329 architecture-independent
packages. No package was installed by the solver. The 7.85 GB closed repository
now passes independent full-member readback on two physical hosts: all 1,597
archive members, including every package body and recorded object metadata. Signing, final assembly and release acceptance
remain open; this closes no complete release goal.

The [original ARM ISO package collector](../../verification/native-arm-ISO-package-collection-20261204.json)
now passes over that completed repository, including its original native
Hyprland/Aquamarine pair guard. All 249 materialized image-owned packages
(216,772,376 bytes) are reread natively against the preserved source repository.
The collector, origin list and GPU guard exactly match current product code.
No image has been assembled by this step.

The [latest normal ARM package run](../../verification/native-arm-catalog-reference-recovery-20261204.json)
passes original package QA for Pinta, CLIAMP, Aether and Daemonarchy: four built,
zero failed. Aggregate construction still exits nonzero during repository
creation because the All-only cache recovery omitted `Latest/pkg.pkg`. The
original cached pkg archive is valid; its derived relative reference is now
restored after all 1,387 archives match preserved bodies and metadata. Two
physical readers verify the terminal failure and all four package/log pairs.
A fresh normal full39 follow-up retains the original QA and deadline. No full
repository, final image or release-goal completion is claimed.

The [planned 1.6 release checkpoint](../../verification/release-1.6-blockers-20261202.json)
still has **zero verified fresh physical RC installations**. The Pi4 approved
debug channel is restored. A [passive live-console observation](../../verification/pi4-live-compositor-continuity-20261203.json)
finds the retained Hyprland session alive after eight hours, its 1920×1080
60 Hz display active and the live installer dialog mapped and visible. Its
current renderer is llvmpipe software rendering; latest temperature is 50.6 C.
The console and setup dialog were left untouched. This does not establish a
completed installation, ordinary application desktop or GPU acceleration.
The [read-only firmware check](../../verification/pi4-uefi-memory-limit-development-20261203.json)
confirms the Pi4 configuration has `RamLimitTo3GB=1` and ACPI mode selected.
The source pinned by its reported UEFI v1.53 adds memory above 3 GB only when
that limit is disabled. This identifies a configured limit consistent with
the observed map; full-memory/DMA qualification and firmware-byte provenance
remain open. No firmware setting or console session was changed.
The [physical built-in Ethernet control](../../verification/pi4-native-ethernet-development-20261203.json)
passes 4 MiB in each direction with complete matching SHA-256 digests as UID
65534, over active 1 Gbit/s GENET. Both native SD controllers attach in PIO mode,
but both buses report no compatible cards; card presence and the failure cause
are unproven. The network result binds the retained older engineering kernel,
with no final selected-kernel, native SD or release acceptance. Six closed raw
records verify independently on a second physical host. The console was untouched.
The Intel Mac remains unreachable at its last retained observation after
its first RAM-root boot attempt; SD and SSD writes have not begun. The Mac's
existing agent work is independently preserved and its full wipe is authorized.
VM success does not close physical boot, desktop, input, Ethernet, storage,
update, recovery or per-model acceptance. All original seventeen release goals remain open, as does RECOVERY-001,
which was already targeted to 1.6 but omitted from the goal manifest.

The [current native product preparation](../../verification/current-product-native-staging-20261203.json)
stages product `6db9e96` with all 1,146 Git files and five existing staging
controls passing. A second physical host reopens every actual native product
file and all 15 closed controls, including exact permissions. Initial host and
custody-preflight failures are retained. The large sealed sets remain references;
this refresh does not rehash them or grant package-feed, assembly or release
acceptance. Wait for complete feeds before final collection and assembly.

The [native recovery record](../../verification/native-release-recovery-20261202.json)
supersedes the earlier running-worker observations. Sparky rebooted during ARM
construction; Madmax's memory guard later shut down the amd64 replacement guest
cleanly. Both original interrupted attempts remain incomplete. Fresh ARM disk
overlays preserve the interrupted parents, and 156 completed normal package
builds plus their original logs now verify independently on two physical hosts.
A final closed snapshot containing 90 completed packages, their port logs and
the full controlled-stop record now also verifies independently on both physical
hosts. Combined custody covers 394 distinct package names and 396 name/body
identities, retaining all three differing CMake bodies separately.
The full closure remains incomplete.

The frozen current-source plan for `6cbe1e6a` matches exactly. Its unprivileged
four-job incremental ARM construction has resumed, preserving the original
interrupted log and unknown native exit without extending the original VM deadline.
The full 31-root package plan also passes again with 761 packages queued, no
ignored or failed ports, and normal source/options/dependency checks. Its two
builders, each using four make jobs, completed 90 packages before the controlled
handoff to fresh current-source runtime QA. The full bulk remains incomplete,
its owner has exited and its jails are empty; all closed outputs and stop metadata
are retained. The first source continuation failed on a malformed retained
LLDB object. Its failure and bytes independently verify on both physical hosts;
structural checks identify one invalid file among 756 actual LLDB objects. After
quarantining that output, normal native recompilation links and installs the
shared library. The [complete current ARM source construction](../../verification/current-source-6cbe-arm64-native-products-20261202.json)
now passes all five original phases and the actual native byte verifier. All 531
products, including 516 installable pkgbase packages and three repository catalogs,
and every closed phase log independently verify on both physical hosts. The
[current ARM64 compiler input inspection](../../verification/current-source-arm64-compiler-inputs-20261203.json)
corrects the earlier suffix-based package count. Its six compiler roots resolve to
18 packages and 73 dependency edges with no missing or ambiguous shared-library
providers. The native inspector rehashes all selected archives against the frozen
build result. Both physical hosts independently reopen all 564 metadata archive
members and reconstruct the complete candidate closure. The initial catalog
classification failure is retained. This is metadata inspection; materialization,
relocated compiler consumers and canonical SDK admission were still open at that
input checkpoint. The [subsequent native compiler consumers](../../verification/current-source-arm64-compiler-relocation-20261203.json)
now pass C and C++17 compile/link/run before and after SDK relocation as UID 65534.
Production custody materializes all 4,694 physical files, 2,088 aliases and 320
directories; its executable-status permission normalization and two explicit
platform-alias transformations are retained. A fresh final SDK inventory and
compiler/linker library audit pass. Both physical hosts independently reopen all
18 source package bodies, the complete 337,950,720-byte materialized SDK archive,
and all 69 native evidence members, then verify the ELF64 AArch64 consumers and
unchanged probe outputs. Initial capture, permission-oracle and C++ include-order
failures remain retained. Original compiler/source suites, per-unit provenance,
source/license closure and canonical SDK/lifecycle admission remain open.
The [fresh current-source KVM guest](../../verification/current-source-6cbe-arm64-native-runtime-20261202.json)
now boots the new kernel, compiles/runs C and passes all 81 unchanged original
UFS cases, with actual QEMU cleanup exit 0 and unchanged immutable inputs. Full
evidence and the post-test disk state independently verify on both hosts. The
original host observer fails on a QMP shutdown race; its failure and strict
wrapper gate remain retained. A future observer fix passes host lifecycle
controls; the native suite was not retried and full wrapper acceptance remains
false. The physical cause of the old zero-filled object bytes remains unknown.
Clean-build qualification, matched final feeds/media and the amd64 restart remain
open. Both current source seed ABIs
are independently retained, and the
[full checkout consumers](../../verification/current-source-6cbe-checkouts-native-20261202.json)
pass on both native architectures. The earlier amd64 root-expansion panic and
original source/CEF/bulk deadline failures remain retained. These are construction
results, with no final media or physical acceptance. The
[earlier construction checkpoint](../../verification/native-release-construction-followup-20261202.json)
also records the independently retained R12 cache reclamation.

The [ARM64 ptrace count fix](../../verification/arm64-ptrace-counts-booted-native-20261202.json)
now passes its unchanged targeted ATF regression and the original unprivileged
watchpoint observer on the booted corrected kernel. Both guest boots shut down
cleanly, independent evidence is verified and immutable inputs remain unchanged.
The exact retained original LLDB two-write consumer now also stops on both
watched writes, observes 0 to 1 and 1 to 2, and exits successfully as nobody.
Its unchanged client, server, target, commands and 31 runtime inputs are bound
to independently verified evidence; the old-kernel failure remains recorded.
The fix is merged through current source and release/1.6; final exact-source
kernels and media still need rebuilding. The earlier baseline and full-suite
failures remain recorded. The separately installed ARM LLVM19 package still
fails its original atomic test with SIGSEGV, although the two selected ASAN
consumers pass. Complete native package closures, source builds, final feeds and
media, authority/receipt gates and physical acceptance remain unfinished.

The [amd64 LLVM19 revision9 package](../../verification/llvm19-revision9-amd64-native-package-20261202.json)
now passes normal configure, build, stage, check-plist, stage-qa and package,
with exact artifact and evidence custody verified independently. A separate fresh
installation passes payload integrity and the unchanged atomic API, ASAN procctl
and ASAN signal/FileCheck consumers as UID 65534. Earlier overlay-input and stale
diagnostic-bytecode staging failures remain retained; no original assertion was
removed and no broad suite was restarted. ARM's installed atomic crash remains
open. Normal CEF construction has resumed from verified snapshot work and exact
dependencies at that checkpoint; the recovery record above tracks their later
interruptions and the separate ARM source continuation.

The [complete amd64 image package plan](../../verification/amd64-full-image-native-package-plan-20261202.json)
now selects all 36 actual image roots, including the five amd64-only driver
origins. The registered source matches every tracked file and regular mode in
the running predecessor kernel's 115,705-file tree. A separate ports copy binds
the reviewed LLVM19 revision9 sources and preserves the old revision7 tree and
all original cache bodies. Normal full source/options/dependency planning passes
with 62 packages queued, including the Mesa dependency chain invalidated by the
LLVM revision change. A separate eight-driver-root prerequisite stage builds seven
packages alongside CEF and both current-source world builds at that checkpoint.
The later memory-guard shutdown does not establish completion. The full 36-root
acceptance gate remains open, and CEF is not duplicated. ARM retains its full
31-root selection; its interrupted bulk is incomplete. No complete feed or physical
installation is claimed.

## Earlier native qualification checkpoints — December 1

These records retain their original input identities and failures. December 2
results above supersede their running-worker and pending-fix observations.

The [December 1 loader TLS controls](../verification/native-freebsd-loader-tls-and-fuzzer-20261201.json)
retain the original amd64 full-suite fuzzer hang and its actual allocator/loader
lock-cycle backtrace. A private ASAN object/archive correction uses FreeBSD's
documented current-thread TLS capability. Every unaffected archive member is
byte-identical. Native base and changed-ASAN TLS probes pass in main and worker
threads; the unchanged original fuzzer signal-exit script then passes with its
original delays and FileCheck assertion. The active full suite remains hung
under its original bound; complete changed-runtime qualification is pending.

The [December 1 procctl fixture controls](../verification/native-freebsd-procctl-reaper-fixture-20261201.json)
reproduce the original assertion failure without sanitizers under FreeBSD's
actual timeout reaper. Direct execution sees init; timeout descendants can
correctly report flags zero. The corrected fixture acquires and requeries its
own role only in that context, preserves every original assertion and adds
three ownership checks. Base, ASAN, MSAN, TSan and UBSan executions all return
zero with empty stderr using direct unprivileged exec. Complete native port
and package acceptance on both architectures remains pending.

The [December 1 ARM64 ptrace controls](../verification/native-arm64-ptrace-debug-counts-20261201.json)
identify a kernel debug-register overcount: hardware exposes four watchpoints,
while ptrace reports five. Native slots 0 and 3 trap; the nonexistent last slot
accepts writes but misses the target access. The original LLDB selects that
slot and misses both writes in a separate consumer. A new native regression
compiles and fails both count assertions on the original kernel. Source
[PR 150](https://github.com/jordanhubbard/daemonarchy-src/pull/150) removes the
redundant count increments. The native GENERIC kernel and private staged modules
build successfully; all 1,570 files and two symlinks pass independent byte
verification. The original worker shuts down cleanly. Booted
corrected-kernel and complete original test acceptance remain pending.

The [December 1 ELF binding controls](../verification/native-freebsd-weak-interposition-20261201.json)
prove the same strong-DSO versus weak-executable binding on native amd64 and
arm64. Compiler-rt intentionally uses strong FreeBSD wrappers for that ABI.
The candidate explicitly marks its weak-wrapper-specific MSAN test unsupported
on FreeBSD, preserving all original C++/FileCheck assertions and standard
signal API coverage. Both active source98 suites retain the original failure;
the newer metadata candidate has not yet received complete native execution.

The [December 1 complete LLVM suite results](../verification/native-llvm-full-suite-results-20261201.json)
retain the original AMD64 source4c and ARM64 source256 failures, every original
timeout/unsupported result and complete native work. All 644 unresolved AMD64
LLDB reports and 631 unresolved ARM64 LLDB reports explicitly fail launching
GNU make. Neither suite reports an ASAN unit failure after ARM's scoped
empty-append repair. Separate source98 candidates now install the real declared
test dependency and include the signal/Tsan corrections. The ARM64 source98 suite finishes with 110,273 expanded passes, 92 failures,
six unresolved cases and two timeouts. The amd64 suite continues; no complete
port or release goal is closed.

The [December 1 signal-range controls](../verification/native-freebsd-signal-range-and-tsan-20261201.json)
show that FreeBSD accepts signal 127, which the upstream test incorrectly
selects as invalid. A correction selects a number beyond the kernel range and
preserves all 38 original assertions. Native base, ASAN, MSAN and UBSAN controls
then complete. TSan separately rejects valid realtime signals because its
tables stop at 64; an isolated native static-runtime repair expands FreeBSD's
range and completes every original signal assertion. The active full suites
and their source bytes remain unchanged. Complete changed-port qualification
remains pending.

The [December 1 full ARM LLVM test run](../verification/native-llvm-full-tests-arm64-20261201.json)
finishes with exit 1 after discovering 87,029 original LIT cases. Complete
reports retain 115,094 entries after GoogleTest expansion, including all
failures and unsupported cases. Early ASAN empty-append overlap failures
precede LLDB output exhausting the 14 GiB work filesystem. The full failed
work archive and reports are retained, and native shutdown is clean. A
separate changed-runtime allocation uses persistent UFS work. Its original
complete ASAN unit suites pass 400 cases, and independent sealed native
consumers pass all 400 enabled cases across the six original GoogleTest
programs while preserving disabled cases. The first complete changed-source
LLVM suite has finished with other failures retained in the combined results
above; complete port and release acceptance remain pending.

The [December 1 CEF compiler diagnostic](../verification/native-cef-clang22-crash-diagnostic-20261201.json)
retains the original native AMD64 stack-canary abort in Clang's semantic
conversion path. Both original failing compiler commands complete successfully
in isolation with the exact compiler and all 208 observed SDK packages. A
private wrapper-directory traversal failure occurred before either compiler
launched and remains retained separately. These results do not reproduce or
repair the original full CEF failure and close no release goal.

The [December 1 corrected amd64 Qt/.NET producers](../verification/native-corrected-qt-dotnet-amd64-20261201.json)
complete all three fresh source constructions and their normal package,
installation and deletion gates. The original bulk still exits 1 because its
private repository omitted the `Latest/pkg.pkg` bootstrap link. A separate
native repository-only case supplies that link, passes the original Poudriere
catalog command and leaves every original package body unchanged. All three
new archives and complete logs have independent byte custody. The exact new
AMD archives also pass normal installation, complete installed payload and
dependency checks, real unprivileged keymap binary/header conversion and an
offline C# build/run that verifies native UID 65534. Normal deletion restores
the private world's empty package database. All outputs have independent
custody. An initial catalog preparation incorrectly equated an older bootstrap
binary with the genuine package binary; that failure remains retained.
Corrected ARM producers and complete upstream tests remain pending. These
observations close no release goal.

The [December 1 native base path controls](../verification/native-base-path-controls-20261201.json)
pass all 61 original libc FTS cases and six original `chmod` cases on each
architecture, with the original default actors and per-case bounds. Independent
full-byte report custody and case inventories agree. The ARM controls use the
preceding engineering kernel, not the newer source-identity rebuild. Separate
GCC source-tree controls and a bounded live observer do not reproduce the three
failed ARM compiler extractions; their failures and dependency skips remain
unchanged. The observer restores all diagnostic modules and leaves core binaries
unchanged. These scoped controls do not qualify complete compiler or desktop
closures, canonical lifecycle, final media or any of the 17 release goals.

The [Pi4 EFI desktop integration](../../verification/pi4-efi-desktop-selection-development-20261130.json)
selects the primary-only EFI driver for the exact ARM Pi4 UEFI identity while
preserving PCI GPU priority, recovery/SSH ordering and other drivers' render-node
checks. Original GPU, startup and live-desktop tests pass with additional
platform/readiness/environment controls. The physical board independently passes
selection and private readiness checks without changing installed files, modules,
mounts or its package database. Paired private compositor/library candidates
render a fullscreen native Wayland terminal at 1920×1080, confirmed from the real
framebuffer. This uses a temporary minimal configuration and software rendering;
new-image boot, default desktop, input and all 17 release goals remain open.

The [rebuilt R12 engineering image](../../verification/pi4-r12-native-image-development-20261130.json)
incorporates the installer-menu preservation fix. Fresh native ARM USB
installation, installed-target boot, current menu assertions and the original
login/input/browser/OctoPkg checks pass. The actual installed package-owned menu
also passes file integrity, alongside all 16 firmware files, four core hashes,
1,166 package rows and 29 zstd payloads. Independent trace readback checks all
1,190 events, 16 phases, complete logs and writes confined to reserved slots.
A separate normal interactive live boot verifies the RAM-backed package database
and seed plus all 29 zstd files, then shuts down cleanly with the factory image
unchanged. An earlier observer exhausted its original waiting limit during slow
package downloads, before any payload checks; its failure is retained. Those
unchanged payload checks ran for the first time once the installed phase was
available and passed within their original 90-second execution bound. R12 is
qualified for an engineering USB write; the physical media handoff, full write,
readback and safe eject are pending. No R12 physical write, physical desktop,
new-manager transaction campaign or release completion is
claimed. A separate fresh installed-target Wayland case now follows the normal
Install/Packages menu with pointer input into the new manager and uses the
keyboard to find the installed zstd version. No user menu override, package
transaction or privileged prompt is used; the parent image remains unchanged.
Failed compositor-control and JSONC-observer attempts remain retained. All 17
original release goals retain their scope.

The [R11 GUI follow-on and installer-menu fix](../../verification/pi4-r11-gui-followon-and-menu-fix-development-20261130.json)
records actual 4 KiB ENOSPC refusal and genuine GUI Retry, actual GUI removal,
and wrong-key refusal followed by a freshly downloaded signed catalogue.
Original inventory, repository configuration, cache setting, key and DNS are
restored; the native VM shuts down cleanly and its parent remains unchanged.
A separate package-integrity assertion fails: installation replaces the current
package's menu with the older ISO menu, reverting Packages to OctoPkg. That
failure remains recorded. The source fix preserves the packaged menu and changes
only the optional Cudalab entry; isolated regression checks pass on the physical
Pi4. Its first native test's BSD `wc` formatting failure is retained. The R12
checkpoint above supplies fresh exact-image installation, menu and package-file
acceptance; the R11 failure remains unchanged. These results do not qualify the
physical desktop or close any of the 17 release goals.

The preceding R11 engineering image passes [fresh native ARM USB installation,
boot, original desktop, target ESP and complete automatic-trace checks](../../verification/pi4-r11-native-image-development-20261130.json).
All 16 installed Pi firmware files, four core hashes and 1,166 package rows
match; `zstd 1.5.7_4` is the sole package-version change from R10. All 1,190
trace events and 16 phase boundaries are present, terminal status is zero,
and writes stay inside the reserved slots. The [independent interactive live
control](../../verification/pi4-r11-live-runtime-development-20261130.json)
also reaches the normal welcome/options/root-shell path, verifies the actual
`/var` tmpfs database and seed both match the new zstd database and checks all
29 live payloads before clean shutdown. Original auxiliary observer failures
remain recorded. R11 has not been written to physical media.

The [exact R11 new-manager control](../../verification/pi4-r11-new-manager-development-20261130.json)
passes 12 native GTK fixture cases, a real GUI version upgrade, and a terminal
corrupted-download checksum refusal followed by actual GUI Retry. Repair waits
for every original helper/download-pool process to exit. Package file/archive
checks pass and the original inventory, configuration, public key and DNS are
restored before clean shutdown under the original deadline. The independent
follow-on above covers GUI removal, ENOSPC refusal/Retry and wrong-key/fresh
signed-catalogue recovery; its installed-menu integrity failure remains recorded.
R12 supplies fresh menu and package-file acceptance above. Physical full RAM,
thermal, native SD, DRM-backed desktop,
reset/power and update/rollback acceptance remain open. All 17 original release
goals retain their scope. R10/R7 records below preserve earlier artifact-specific
results.

The [R11 native payload record](../../verification/pi4-r11-native-payload-development-20261129.json)
passes native image production, the original runtime audit and kernel-mounted
payload readback. It incorporates `zstd 1.5.7_4` into the live root, a new
boot-time `/var` seed and the local repository; the four original core binaries
remain unchanged. Independent full-image SHA256, GPT, ESP and trace-map checks
pass. The first R11 driver failure remains failed; its stale database expectation
is corrected in a separately retained second case. Fresh exact-image ARM USB
installation, boot and original desktop QA now pass in the record above. No physical
R11 write, new-manager GUI transaction or release acceptance is implied.

The [physical R10 trace investigation](../../verification/pi4-r10-physical-trace-recovery-development-20261129.json)
finds a host automount followed by removal while mounted left the primary FAT
state byte different from its backup. Native read-only fsck passes. A guarded
one-byte runtime repair restores unchanged strict full-region readback, but its
flush returns `EOPNOTSUPP`; the stick reports `NO_SYNC_CACHE`. The original
maintenance case remains failed, and automatic userspace capture and power-cycle
durability remain unqualified. Preserve safe unmount/eject after verification and
recheck any later host reattachment before handing media to the Pi. All 17
original release goals retain their full scope.

The [Pi4 UEFI boot-priority follow-up](../../verification/pi4-r10-uefi-usb-priority-development-20261129.json)
finds the saved `BootOrder` still prioritizing network boot even though the
running session booted from USB. The currently booted, identified USB entry is
now first through the native firmware runtime interface. The original value
is retained, all seven entries and their payloads are preserved, and a fresh
SSH readback confirms the change without interrupting the debug session.
Persistence across reboot and new-image behavior remain unqualified; no reboot
was performed. All 17 original release goals remain open.

The [physical Pi4 zstd compatibility check](../../verification/pi4-r10-zstd-security-compatibility-development-20261129.json)
reuses the already built ARM `zstd 1.5.7_4` package: all 29 payloads match,
the unchanged patched control passes all six boundary cases, the old control
retains its three expected failures, and the actual fixed shared library and
CLI each round-trip 1 MiB on the physical Cortex-A72. The 268-package live
inventory stays unchanged and the board ends at 51.6 C. This qualifies bounded
private-candidate compatibility, without normal package installation. R10's
live root and installed target still carry `zstd 1.5.7_2`. The next image must
incorporate the fixed live payload, refresh its boot-time `/var` seed, and add
the same archive to the local repository before fresh image acceptance. All
17 release goals remain open.

The [physical R10 Pi4 checkpoint](../../verification/pi4-r10-physical-bringup-20261129.json)
now reaches USB-backed userland on the actual 8 GiB Pi4B, with all four CPUs,
native ACPI GENET Gigabit Ethernet, independently hashed 32 MiB transfers in
each direction and 128 MiB of selected USB reads matching the retained image.
The operator identified PXE priority and booted USB; the follow-up above
corrects the saved order. An image/loader fault was not established. UEFI still
caps memory near 3 GiB. Both native SD controllers
attach in 3.3 V PIO mode, but no card is detected and card presence is awaiting
operator confirmation. A four-core 256 MiB memory check stopped at its preset
75 C thermal threshold and remains a failed check. Keyboard/mouse enumeration
passes; the firmware framebuffer has no DRM device for the actual desktop.
The GPU report launcher fix runs on the board using its selected Python3.12
runtime; its expected unknown verdict is not graphics acceptance. Full RAM,
SD I/O/installation, physical desktop, cold/warm boots and update/rollback remain
open. All 17 release goals retain their full scope.

The [R10 native engineering-image record](../../verification/pi4-r10-native-image-development-20261129.json)
passes fresh ARM USB installation, installed-system policy, generic UEFI target
boot and the unchanged original graphical login/input/browser/OctoPkg test.
A read-only check on that actual installed target verifies all 16 Pi firmware
files on its ESP, the preserved EFI loader, four core hashes and the complete
1,166-package inventory. Independent automatic-trace readback verifies all 1,190
contiguous events, terminal status 0, complete logs and no changes outside the
reserved slots. The native test took 20 minutes under its original deadlines.
R10 is now written to the confirmed 8GB stick without backup as directed. The
write and flush pass, followed by full 2,882,552,320-byte image-prefix readback
after invalidating the host block cache; SHA256 matches the native-built image.
The physical checkpoint above qualifies one USB boot and bounded Ethernet/USB
checks; native SD and the remaining physical acceptance stay open.

The [earlier R7 record](../../verification/pi4-r7-native-image-development-20261129.json)
retains its fresh installation, graphical test and verified USB delivery. Both
images select Daemonarchy `1.6.0,1`, Omarchy `4.6.0.r1_1` and
`daemonarchy-pkg 0.1.0_3`; kernel, world and pinned outer Pi firmware remain
unchanged. R7 predates the installed-target firmware handoff. R10's graphical
case still checks the original OctoPkg UI; completed new-manager transactions
on the exact image remain open.

The extra post-install checksum probe failed on the package-owned vendor menu,
which the installer deliberately transforms. A fresh native probe retained that
sole mismatch and failed an incomplete non-CUDA-only expected transformation.
Executing both actual retained policy functions on regular files, including the
ARM Steam/Wine exclusions, produces exactly the observed native target SHA256.
Both original failures remain recorded; neither is reclassified as a passing
native case. Core/module/version assertions completed before the retained model
failure, and complete automatic inventory and original VM results retain their
own scope. Canonical lifecycle admission is not implied.

The [native 0.1.0_3 package record](../../verification/frontend-0.1.0_3-native-package-development-20261129.json)
passes all 18 original port/source phases and nine independent installed-package
phases; ports PR138 is merged into owned main with an identical tested port tree.
The [sealed GUI transaction record](../../verification/sealed-frontend3-gui001-native-development-20261129.json)
adds 12 native GTK cases, a real GUI version upgrade with corrected net disk growth,
GUI removal, corrupted-payload and bounded ENOSPC refusal/Retry, and wrong-key
rejection followed by fresh signed-catalogue recovery. The original inventory,
configuration, DNS and public key were restored. These exact-package results do
not establish real new-manager transactions on R7; OctoPkg remains its default.
The [earlier sealed frontend record](../../verification/sealed-frontend-gui001-native-development-20261129.json)
retains cancellation and network Retry, plus the incomplete private file://
repository attempt. Later loopback HTTP success does not qualify that backend.

R7 has a Pi4 installed-boot integration gap: its target ESP receives EFI
loaders without Pi first-stage firmware/configuration. A blank native SD target
cannot gain independent-boot status from the generic UEFI VM test. The new
[source implementation](../arm-media.md#pi4-target-esp-firmware-handoff) stages a
hash-bound Pi payload before archive creation, requires its paired outer ESP at
assembly, and copies the non-EFI files to a fresh target ESP. Portable mtools and
regular-file controls pass; no native image/installation or physical acceptance
is implied, and shared-ESP Pi installation is refused before target layout writes.
The [scoped source record](../../verification/pi4-target-ESP-source-development-20261129.json)
retains those exact limits. The first R8 native attempt stopped before image
assembly because FreeBSD sh consumed the wrapper's `--` command-name placeholder.
That failure remains failed. A separate [native forwarding control](../../verification/pi4-target-ESP-FreeBSD-wrapper-development-20261129.json)
reproduces the old failure and passes an ordinary command-name marker, including
real mtools invocation. The corrected source passes 36 portable firmware cases.
The [native FAT control](../../verification/pi4-target-ESP-native-FAT-development-20261129.json)
adds native pinned-payload staging, 35 native suite passes with one Linux-only
skip, and actual mounted FAT32 copying of all 16 files followed by independent
unmounted mtools readback. Existing EFI content and all 14 parent hashes remain
unchanged. Original R9 stopped before image assembly because its 64MiB test
fixture omitted one-sector clusters; that fixture failure remains failed. The
separate corrected native control uses `newfs_msdos -F32 -c1`, matching the
existing EFI fixture.

The [R10 image payload record](../../verification/pi4-r10-native-payload-development-20261129.json)
adds native image production and the full original runtime audit, both exit zero.
The original driver remains failed: its added archive-reader lookup cannot resolve
a deep Rock Ridge firmware path. A separate native read-only mount of the exact
2,882,552,320-byte raw image verifies every canonical firmware path and all 16
file hashes, nine original helpers, four core binaries and three package archives.
Its VM shuts down with all 14 parents and the original authoring volume unchanged.
The native gzip transport independently decodes to the same raw-image SHA256.
A small native ISO fixture reproduces the archive-reader discrepancy; no producer
flag or firmware path is changed to accommodate it. The failed original driver
and three readback diagnostic attempts remain recorded. The separate fresh full installation
record now verifies the actual target ESP, original desktop test and complete
automatic trace. R7 does not contain this new handoff. Physical Pi4
boot, Ethernet and native SD, other enrolled platforms, full update/rollback,
parallel GUI acquisition, canonical review/receipts, a frozen signed 1.6 feed and
publication remain open. All 17 original release goals remain open.

The release-goal ledger for the Literate AI release policy is [release-goals.json](release-goals.json).

[PROJECT.md](https://github.com/jordanhubbard/daemonarchy/blob/main/PROJECT.md) owns product goals and completeness.
Checkboxes below are execution status, not substitutes for test receipts.

## ARM engineering installers, 2026-11-29

The new [R6 native image record](../../verification/pi4-r6-native-image-development-20261129.json)
adds the three selected native packages: Daemonarchy `1.6.0,1`, Omarchy
`4.6.0.r1_1` and `daemonarchy-pkg 0.1.0_1`. Original assembly and full installer
runtime audit pass with all 2,076 source hardlink groups, nine helper bodies,
11,852 retained paths and 2,425 dynamic ELF resolutions retained. The raw image
is 2,875,212,288 bytes; its gzip is 1,199,439,638 bytes. Independent Linux full
gzip/CRC/hash checks and both GPTs, complete pinned Pi firmware ESP, root payload,
FAT allocation, trace map and installation identity all pass. Full closed build
output bytes remain independently retained before reclaiming its generated copy.

The fresh native ARM USB installation completed in 14 minutes, with 1,166
unique installed packages. The original graphical case passes: reviewed greeter,
desktop, keyboard/pointer, native browser and OctoPkg catalogue views. The original
combined test exits 1 because its unsupported-command check invokes
`omarchy-voxtype-install`, absent from both selected RC1 source and package.
That failure is retained. The corrected full installed-policy script requires
that RC1 command to be absent and unadvertised, preserves every remaining refusal
and legacy assertion, and passes on a fresh COW of the exact installed target.
The actual full installation keeps OctoPkg as default and passes its original
menu assertion; the earlier meta-only fixture mismatch has separate scope.

Independent automatic trace readback verifies complete 7,416-byte kernel and
238,639-byte installer logs, 1,190 contiguous events, 1,166 package records and
terminal status 0. All 483,460 changed bytes lie inside reserved trace slots;
GPT, FAT allocation/map, installation identity and input image remain unchanged.
Installed kernel, EFI loader, shell and libc hashes match the selected payload.
The retained signed online feed/key still selects 1.5.1; this engineering payload
does not publish or select a signed 1.6 feed. GUI001 real transactions, physical
Pi 4 Ethernet/native SD and all 17 release goals remain open. No physical USB has
been written; the target remains ambiguous between two connected 8GB devices.
The following R5 results retain their original artifact scope.

The [native GUI001 candidate record](../../verification/native-gui001-candidate-development-20261129.json)
retains real transaction blockers found after R6: missing graphical authorization
and clean-WAL installed-inventory reads. Candidate source fixes now complete a
real signed GUI install, guest-DNS failure and Retry, native checksum checks and
correct inventory. A native helper CLI removal restores the exact package
inventory; GUI removal remains unqualified. All 87 toolkit-free and 11 native
GTK cases pass after fixing unchanged background refresh and stage labels,
with the preceding GTK failure retained. These patches are not in the R6 image. The subsequent
[native 0.1.0_2 package record](../../verification/frontend-0.1.0_2-native-package-development-20261129.json)
passes all 18 original port phases and all 87 pristine-source fixtures. A separate
fresh installed-target COW passes all 9 sealed-consumer phases, including native
pkg remove/add/checksums, the unchanged installed-desktop script, ordinary-user
inventory and authorization selection, exact module bytes and version diff.
[Ports PR #137](https://github.com/jordanhubbard/daemonarchy-ports/pull/137) is merged;
its resulting tree equals the qualified input branch and preserves owned history.
The 49,004-byte package SHA256 is recorded; every other 1,165 package version
stays unchanged. Both workers finish before their original deadlines, shut down
cleanly and preserve every backing parent. New image, real sealed-package GUI
operations, signed 1.6feed and full release acceptance remain open.

The [R5 image and default-init record](../../verification/pi4-r5-native-image-default-init-development-20261129.json)
supersedes the earlier Pi 4 delivery below. The full native ARM producer now
includes all nine owned helpers, preserves 2,076 source hardlink groups and
passes the original runtime audit for 11,852 retained paths and 2,425 dynamic
ELF paths. The image is 2,981,118,464 bytes; its gzip transport is 1,305,160,639
bytes, independently decoded and hashed on Linux. The native case retains an
XZ transport deadline failure; subsequent offline gzip completed in 22.5 seconds.

A fresh native ARM USB boot reached the actual installer welcome and shut down
cleanly with its input image unchanged. Automatic init capture persisted a
complete 5,910-byte kernel-console log without manual capture. Independent FAT
readback found all 10,434 changed bytes within reserved trace slots, with the
allocation map and installation identity unchanged. At this first checkpoint, installer-event capture and R5 installation/desktop
were untested because the welcome-only boot never started the installer engine.
The later full test below supplies those observations; reset/power-loss controls
and physical Pi 4 Ethernet/native SD acceptance remain open. No physical USB has been written;
the intended device remains ambiguous. All original seventeen release goals remain open, as does RECOVERY-001,
which was already targeted to 1.6 but omitted from the goal manifest.

The later [R5 full installation and trace record](../../verification/pi4-r5-native-installation-trace-development-20261129.json)
now passes the original native ARM installation and desktop checks using explicit
USB transport and unchanged assertions/timeouts. Installation took 22 minutes;
actual 1280x800 greeter, desktop, keyboard/pointer, native browser and package
manager views were reviewed. The package manager is fetching catalogues; no
package-operation or update/rollback result is established. Read-only observation
of the installed system verifies the full kernel, EFI loader, shell and libc
hashes against the selected payloads at API 1600032.

Automatic init and installer capture both persist through clean shutdown.
Independent Linux readback validates the complete 7,416-byte kernel log and
238,635-byte installer log, including 1,190 contiguous events, 1,166 unique
installed-package name/version records and terminal status 0. All 483,452 changed
bytes lie within reserved normal/userspace slots; FAT allocation, map and
installation identity are unchanged. All owned test/observer/export processes
are terminal, and source image/closed-child preservation checks pass. Reset,
interrupted-write, physical Pi 4 Ethernet/native SD, full 1.6/Omarchy 4.6 RC1,
canonical review/receipts, signing and publication remain open. No physical USB
has been written; all 17 release goals remain open.

The subsequent [virtual reset/power-loss record](../../verification/pi4-r5-virtual-reset-power-development-20261129.json)
qualifies committed startup-record survival across a host-requested warm reset,
abrupt termination of the owned QEMU process and recovery from the same child.
All three boots retain complete 5,910-byte kernel-console logs with distinct
firmware RNG identities. The first two normal records and full log files are
byte-identical after recovery. Independent readback confines the first 20,868
changed bytes to sessions one/two, and the later 10,434 changes to session three;
FAT allocation/map/installation identity and source image bytes stay unchanged.
A host reader API error after the reset/termination is retained. Correcting that
offline reader and running only the remaining recovery boot preserves the
original deadline, resource bounds and preceding VM phases. This establishes
virtual committed-record survival; an interruption placed inside an actual write
and physical cold-power/USB-controller survival remain unqualified. Physical
Pi 4 Ethernet/native SD and all 17 release goals remain open.

The [expanded USB geometry record](../../verification/pi4-r5-expanded-usb-development-20261129.json)
now boots the exact R5 payload on an 8,053,063,680-byte virtual USB device.
The guest confirms 15,728,640 sectors of 512 bytes. Automatic startup tracing
persists a complete 6,056-byte kernel-console payload through clean shutdown;
independent reconstruction finds all 10,578 changed bytes within reserved trace
slots. GPT copies, FAT allocation/map, installation identity and source image
remain unchanged. FreeBSD warns that the original backup GPT is inside the
larger device rather than at its final LBA; no repair is performed or required
by this observed path. This is native virtual boot/startup-trace evidence, with
installer/desktop behavior on that expanded geometry and physical Pi acceptance
still separate requirements. Both physical 8 GB candidates remain unselected;
no USB has been written and all 17 release goals remain open.

The [native RC1 port record](../../verification/omarchy-rc1-native-aarch64-development-20261129.json)
now builds and installs Omarchy `4.6.0.r1_1` on CURRENT ARM64 at API 1600032.
All 20 native driver phases pass. [Ports PR #135](https://github.com/jordanhubbard/daemonarchy-ports/pull/135)
keeps the new Linux boot hooks in the source work directory while omitting them
from the FreeBSD package, and extends the original driver with ARM checks while
retaining its x86 assertions. A separate consumer removes the installed product,
installs the exact sealed archive through native `pkg add`, and passes checksums,
ARM/x86 predicates, root/nobody platform and forged-environment checks. Its runtime
prerequisites are inherited and inventoried; this is not complete source closure.

The native SDK smoke test also compiles, links and runs against CURRENT headers
with FreeBSD Clang 21.1.8, including pthread creation/join and API 1600032 checks.
Original failures, source/work directories and sealed artifacts remain retained;
independent Linux readback verifies the archive and native ELF identities. These
are package/CLI observations. The delivered R5 image still contains the signed
1.5.1 desktop and Omarchy `4.0.4_28`; an RC1 image, GUI, physical Pi 4
Ethernet/native SD, canonical receipts and all 17 release goals remain open.

The [native 1.6 desktop metaport record](../../verification/desktop16-native-aarch64-development-20261129.json)
now passes all 11 original dependency, checksum, package, plist, test-target,
installation and checksum/version phases on CURRENT ARM. All eight default
options and the original architecture guards remain intact. The test target
prints only its testing banner; no upstream suite or case count is inferred.
The sealed `daemonarchy-1.6.0,1.pkg`, complete work directory and logs have
independent matching Linux custody. Fresh-home GUI checks and a new installer
image remain separate from this package result.

[Ports PR #136](https://github.com/jordanhubbard/daemonarchy-ports/pull/136)
reconciles the previously selected reviewed history with owned `main`, retaining
both ancestries. The merged tree matches the selected snapshot plus the exact
native-qualified RC1 patch. This content comparison does not claim a native
execution against the new merge hash. R5 and the published release remain
unchanged, no physical USB has been written, and all 17 release goals remain open.

The [fresh-home native 1.6 GUI record](../../verification/desktop16-native-gui-development-20261129.json)
passes the unchanged graphical driver: password login, panel, configuration,
keyboard terminal, absolute pointer, native browser page and OctoPkg window.
Actual screenshots were reviewed, including the package manager fetching its
catalogue. The separate unchanged installed-system check fails because the 1.6
vendor menu selects `daemonarchy-pkg gui` while its assertion still requires
OctoPkg. The fallback entry remains present. This failure is preserved; the new
manager's transaction/progress/failure/retry acceptance and menu selection remain
open. Both the complete old test home and the closed parent are preserved.
This is a desktop package fixture, not a new installer image or Pi 4 result.

The subsequent selected-manager follow-on in that GUI record builds
`daemonarchy-pkg 0.1.0_1` from its original pinned source and passes the port's
package/plist targets. All 83 original source tests pass on the pristine verified
archive; their fake-pkg fixtures do not establish real native transactions.
The first source-only shebang assertion failure after ports shebang rewriting is
retained. Native installation, absolute Python launcher and package checksum
checks pass separately. Actual menu launch and keyboard search now render the
`bash` query and 44 filtered results with the selected package. Install, update,
remove, signed-feed/progress/failure/retry and menu acceptance remain open.

The following paragraphs retain earlier R4 and implementation checkpoints.

The [development image record](../../verification/arm-engineering-images-development-20261129.json)
binds the current-kernel ARM installer and Pi 4 USB candidate to product
`aa94d2c3`, system source `9720a99c` and ports `6d9196f7`. Both retain the signed
1.5.1 desktop; neither completes the 1.6 package graph. Original native runtime
audits resolve all 2,425 dynamic ELF paths: the generic root has 11,852 retained
regular paths and the initial flat Pi root has 11,845. The generic image booted
its kernel and began unattended installation, then the shared profile's storage
growth guard interrupted the test. That interruption is not an installation or
graphical pass. The VM shut down cleanly and all three protected parent disks
passed their unchanged checks.

The Pi 4 candidate uses a USB-backed root and a 16 MiB ESP containing the
unchanged pinned Pi firmware, avoiding a RAM-root dependency under its default
3 GiB limit. Its initial flat layout passed the historical native audit but
omitted automatic trace helpers and the packaged writable-state seed, so it is
superseded for physical handoff. The stricter
`REQUIRE_DEFAULT_TRACE_HELPERS=yes` audit refuses that image and passes the
corrected trace payload, runtime imports and all 11,852 retained paths. The
final R4 packaging preserves all 2,076 source hardlink groups. Verified offline
compaction and compressed retention restored the original storage admission;
a fresh continuation retains the original deadline and cumulative growth limit.
The R4 image is 2,963,292,672 bytes (995,454,376 bytes compressed), with independent
Linux/macOS identities and all firmware/loader readbacks passing. A native ARM
VM with 3 GiB RAM booted its USB-backed root, displayed the installer welcome
and options, and powered off cleanly. The original full installation/desktop
test passes with unchanged assertions and timeouts: installation, exact current
kernel boot, account/ownership/services/repositories, graphical login, keyboard
input, native browser and package-manager window checks all pass. Actual
1280x800 screenshots were reviewed; the package-manager view shows catalogue
fetching, and does not establish a package-operation result. The test exits 0,
the guest powers off cleanly, and the input image is unchanged. Selected logs,
results and screenshots have matching independent Linux custody. The production
VM also shut down cleanly, and all six immutable parent disks passed full
byte and node-identity preservation checks; the owned VM processes are gone.

At the R4 checkpoint, runtime default userspace tracing remained incomplete: the loader-ready and
pre-exit records decode, and real firmware RNG supplies a fresh boot nonce,
but capture refuses the mounted whole-disk ISO root as busy. The existing
service log and live read-only GEOM observation establish that refusal; no
safety check was bypassed. Disjoint root/trace provider access needs design and
native qualification. These engineering checks remain separate from physical Ethernet,
native SD, installation and desktop acceptance. No physical USB has been
written. All 17 release goals, canonical admission, signing and publication
remain open; the published release is unchanged.

The [ISO/trace bounds checkpoint](../../verification/iso-root-trace-bounds-development-20261129.json)
adds a stricter preflight for future trace-image assembly. On the actual R4
artifact, the declared ISO volume ends 980,992 bytes before trace storage;
independent Linux/macOS read-only replay agrees. Sixty-three controller controls
pass, including malformed byte-order and overclaim refusals before native
commands. Existing busy-device and writable-session safety functions remain
source-identical. Declared bounds alone do not qualify filesystem allocations,
mounted-root ownership or writes. A real native FreeBSD/amd64 filesystem fixture now passes the assembler and
all 63 controls, with independent Linux GPT/FAT/map/payload readback. Its older
1600026 kernel and non-executable EFI placeholder do not qualify ARM execution
or the current full-image producer. An added overclaim probe initially used an
invalid truncation-only oracle; its failure is retained alongside a corrected
control that runs within the original deadline without replaying passed targets.

The [separate-root layout probe](../../verification/partitioned-root-trace-admission-development-20261129.json)
keeps root and trace in distinct GPT partitions. Its first boot fails because
of a nested El Torito descriptor. Replacing that obsolete descriptor with a
terminator preserves every other image byte and allows default USB boot into
the current kernel and installer. A native ARM three-snapshot control holds a
physical-disk reader and trace-partition writer together, closes both, and
observes unchanged canonical providers and a read-only root throughout. The
guest powers off cleanly and its input image is unchanged. Independent FAT
readback finds only 809 changed bytes, all in loader-ready/pre-exit banks; init
and installer capture remain absent. The earlier missing-snapshot and monitor
timeout controls are retained. No trace payload was manually written.
The [root-partition admission implementation](../../verification/partitioned-root-admission-source-development-20261129.json)
now binds the measured branch and access counts to the actual read-only root
mount, both raw GPT copies and bounded ISO metadata. All 82 controls pass on
Linux and native FreeBSD, including 12 new methods and unchanged original
assertions. The three retained ARM snapshots and image metadata also pass the
new policy on both hosts. These are source and read-only replay results: the
new helpers were not yet built into an ARM image, and actual bounded payload
writes and automatic capture remained unqualified at that checkpoint. The delivered R4 is unchanged.

The [native USB producer](../../verification/partitioned-root-native-producer-development-20261129.json)
now integrates that layout behind explicit `LIVE_ROOT_LAYOUT=partitioned` EFI
selection. Native conversion and a fresh archive through the complete shell
pipeline both pass; independent Linux readback verifies both full output hashes,
raw metadata, actual fixture files and preserved source bytes. Five new refusal
methods pass on both hosts; original trace assembler assertions remain unchanged.
The fixtures contain non-executable dummy EFI/kernel files. The later R5 record
above establishes a full native ARM image and default-init capture; R5 installer
events, installation, desktop and physical qualification remain required.

## 1.3.1 release execution, 2026-10-24

All previously open Daemonarchy product, source, and ports pull requests are
merged into their respective `main` branches. The [current GitHub branch audit](../../verification/branch-merge-audit-1.3.1-development.json)
finds all 76 non-main branch heads ancestral to `main` across those three
repositories and no open PRs in any of the five Daemonarchy repositories.
The [earlier landing inventory](../../verification/contribution-inventory-1.3.1-development.json)
retains review-head details; a formal release contribution sweep is still
required. Retained worktrees and development evidence remain available.

Source `main` at `d63d77f4` includes the MacBook and early-network work plus
FreeBSD CURRENT through `a3d1d4e8`. Its exact native world, kernel and release
set builds passed. Ports `main` at `b7857842` contains all fork branch
histories and adds a Broadcom SDPCM event BSSID fix verified by native
Poudriere testport to the earlier `7e417dae` tree. The selected official
package snapshot does not include the newest
upstream ports changes; [the refresh record](../../verification/freebsd-current-refresh-20261024-development.json)
explains the dependency and conflict review. The `1600029` jail bulk on madmax
is in progress, with failed earlier attempts retained for audit. Keep all
source, ports, checkout and package revisions pinned through the final image
run. Product `main` at `33ff0108`
contains merged release notes, policy and the hardware-record identity fix.
The ISO worker and public feed controllers use a separate clean product
checkout pinned to `cdeb3434`; the final tag can include the later release
documentation while the physical test record identifies the ISO source.

The [earlier checkout development record](../../verification/checkout-catalog-1.3.1-final-development.json)
binds signed source and ports seed packages to the then-selected `main` heads,
including ports `7e417dae`. An isolated native `pkg` client authenticated and
installed those three packages, rejected the old key, and materialized both
exact shallow Git trees. The
[initial versioned checkout feed](https://github.com/jordanhubbard/daemonarchy/releases/tag/checkouts-16-amd64-1.3.1)
is public with 11 verified assets for the earlier ports pin. The
[replacement feed](https://github.com/jordanhubbard/daemonarchy/releases/tag/checkouts-16-amd64-1.3.1-r2)
selects `b7857842` with 11 matching public asset digests, and a native FreeBSD
`pkg` client authenticated its public catalogue. The
desktop source is pinned to `ec2a0082` until qualification permits a stable
`v1.3.1` tag.

The operator confirmed on October 24 that all pre-production checks passed on
the Intel 16-inch MacBook Pro and waived only an additional physical acceptance
rerun against the final public 1.3.1 ISO. The earlier 1.1.1 S3 and debugger
observations remain historical results for that image, not current release
blockers. No final-ISO physical boot or hardware-rooted T2 attestation is
claimed. See the [scoped decision](../../verification/macbook-release-decision-1.3.1.json)
and [acceptance record](../testing-macbookpro16-1-1.3.1.md). At this October 24
checkpoint, the new image had not yet been assembled. `daemon.local` was
selected as the independent final-ISO bhyve installation and boot test target.
The new package signing key has a separately
held encrypted recovery copy with a verified restore. The production boot signing
key and certificate are staged on the native worker with root-only access;
the final signed bundle was pending at this checkpoint. The signed application
feed, public ISO, retained native build evidence, artifact integrity and
publication checks are release gates whose final outcome belongs to the public
release record. The MSI early kernel boot remains unqualified and is not
claimed by the MacBook release notes.

`litai verify` currently fails its declared receipt gate because
`verification/current.json` is absent. The 1.3.1 release gate separately checks
current LitAI authority and locks, then requires a hashed native build record,
signed artifacts, image identity and the scoped MacBook release decision. That native
record binds actual source, ports, signing and ISO results without asserting a
passing LitAI lifecycle receipt. Issues #11 and #39 have explicit 1.3.1
deferrals and 1.4.0 milestones; the complete LitAI release graph remains open.
No historical log is a substitute for a current native result or LitAI receipt.
The dated development entries below retain the status observed at their own
artifact revisions. The October 24 operator confirmation supersedes their
then-open MacBook physical checks as a 1.3.1 publication gate; it does not
rewrite those observations as tests of the final ISO.

### [x] ADOPT-001 — Establish product-wide Literate AI authority

- **Priority:** P1
- **Owner:** project requirements and Component contracts
- **Direction:** Adopt Literate AI across the whole Daemonarchy product in stages while retaining source, native tests and release history.
- **Conclusion:** Author in-place project goals, logical Component contracts and acceptance mapping; automatic quarantine conversion is blocked-no-driver and is not applied.
- **Depends on:** none
- **Implementation:**
  - [x] Declare seven goals and eight Component contracts with public integration boundaries.
  - [x] Map every retained test file, external repository selections and published 1.1.1 assets.
  - [x] Reconcile root guidance, documentation reachability and the feature overview.
- **Evidence:**
  - [x] `litai project validate .` passes; eight `host` contract locks are current.
  - [x] Root and retained-boundaries skills pass static schema/security/license/quality evaluation.
  - [x] All 119 original non-Markdown files except the deliberately updated ignore policy retain their original bytes and executable modes.
  - [x] `litai verify` reports authority/locks passing and the expected missing native receipt; no acceptance is fabricated.
  - [x] [Adoption PR #10](https://github.com/jordanhubbard/daemonarchy/pull/10) security check passed on c517c4c; the final closure commit must pass again before merge.

Evidence: `verification/adoption-checks.json`. Native execution and release enforcement belong to ADOPT-002, not this completed-authority scope.

### [ ] ADOPT-002 — Qualify retained native execution and release enforcement

- **Priority:** P1
- **Release target:** 1.5.0
- **Release:** 1.5.0 (moved from 1.4.1 by operator decision, 2026-10-30; not claimed done by 1.4.0 or 1.4.1; renamed from 1.4.2 on 2026-10-31; see [the 1.5.0 plan](release-1.5.0.md))
- **Owner:** native lifecycle integration and framework boundary
- **Direction:** Integrate existing FreeBSD build, test, signing and release procedures without transferring source authority.
- **Conclusion:** Do not enable framework execution or publication until exact mixed source/assets, worker/toolchain, privileged cleanup, artifact custody and current receipt paths are demonstrated; the installed candidate provides the retained handler, while the actual product profile and native acceptance remain unfinished.
- **Depends on:** ADOPT-001
- **1.5.0 scope (re-scoped 2026-11-03):** only the delivered, ticked work below: the retained-handler audit and the first-binding and Standard-rebind records. The native half moved to [ADOPT-003](#adopt-003-qualify-retained-native-execution-and-release-enforcement-deferred-half-of-adopt-002) (1.5.1) with its unticked boxes; nothing was ticked in the move. The long record that follows the checklist is the evidence state of that deferred half.
- **1.4.1 audit (2026-10-30):** partly (1 of 4), blocked on the Literate AI framework; not needed for the image; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#adopt-002).
- **Implementation:**
  - [x] Audit the retained execution handler on current framework main and reconcile [framework issue #22](https://github.com/jordanhubbard/literate-ai/issues/22): the issue was reopened because authorized execution still unconditionally refuses. Actual execution qualification remains open below.
  - [x] Record the first reviewed Standard binding and the combined native-first-binding checkpoint ([first binding](../../verification/standard-first-binding-development.json), [integration](../../verification/native-first-binding-integration-development.json)); these are preparation, not native execution or acceptance.
  - Moved to ADOPT-003 (1.5.1), unticked: bind the actual FreeBSD target, action inventory, external inputs, privileged cleanup and protected signer; qualify current native receipts, artifact custody and release enforcement.

Next action (deferred half, ADOPT-003): bind the actual source/ports compiler, sysroot, input closure and
native action inventory to executable retained profiles and earn installed native
admission. The [first-binding checkpoint](../../verification/standard-first-binding-development.json)
now records an exact reviewed Standard configuration apply on the controller using
qualified framework `73311c69`; all seven existing receipt requirements, 43 historical
evidence files, the default CLI and active workspace selection are preserved. The
same plan identity passed five real installed CLI operations on a disposable
FreeBSD product copy, and all 13 installed contract cases pass. At that
checkpoint, [framework PR #108](https://github.com/jordanhubbard/literate-ai/pull/108)
was a draft; it was subsequently consolidated into merged PR #110. Its isolated
CLI established lifecycle planning only. This binding is not native execution,
SDK/pkg/ISO admission or release
qualification. Current authority and all eight host contract locks pass after an explicit lock/audit refresh; the configured project receipt remains missing. A read-only retained-harness plan now reports
`retained_harness.not_adopted`; this first-binding wheel does not expose
`project adopt-original`. The next candidate combined this repair with
in-place native admission from [framework PR #87](https://github.com/jordanhubbard/literate-ai/pull/87),
then author/admit the actual product profiles. The combined `e90cbadb` candidate
now passes full controller regression (2,035 passes, 70 skips, no failures), clean
wheel qualification, 18 installed FreeBSD binding cases and real installed
controller/FreeBSD binding plus metadata-only original-adoption probes. The
[combined checkpoint](../../verification/native-first-binding-integration-development.json)
preserves the first probe's documentation-review refusal and its corrected result.
The reviewed Standard rebind is now applied: only the driver changes, with all
seven receipt requirements, 44 evidence files and the default CLI preserved.
Current authority and all eight host contract locks pass with the new binding;
full verification still reports the missing native receipt. No lock mutation was
needed. The public reviewed original-adoption plan is now applied at source
revision `dbd3420`: all 272 tracked source entries preserve their bytes/modes;
only original-adoption evidence, authority metadata and its runtime mutex are
added. The mutex is explicitly ignored afterward; authored authority JSON remains
tracked. [Framework PR #109](https://github.com/jordanhubbard/literate-ai/pull/109)
retained the combined candidate at that checkpoint; it was later consolidated
into PR #110.

Next author the real FreeBSD source/binary/toolchain action inventory as a complete
retained manifest/profile and use the public `build`/`test --retained-project`
route. The legacy `project retained-harness readmit` command now reports missing
`.literate/legacy-lift-shift.json`; it is not an original-project initializer and
no legacy conversion metadata will be synthesized. Metadata-only original
adoption does not grant execution or acceptance; the native lifecycle receipt
remains missing. A separate original-source loader test ISO now passes native
payload/runtime audits and disposable UEFI installation/reboot; see TESTISO-001.
Preserve original source placement and earn lifecycle admission.

The [SDK runtime candidate](../../verification/native-sdk-public-development.json)
now has a separate [framework contribution #110](https://github.com/jordanhubbard/literate-ai/pull/110).
That contribution merged on October 23 with its hosted matrix passing.
PRs #87, #108 and #109 were closed as superseded by it. On October 24 the
controller's clean framework checkout was fast-forwarded to `d17881fa0`, but
its installed `litai` still reports `90d5b6e9`. The Daemonarchy project still
selects its earlier framework distribution identity, and `litai verify` still
fails the configured native receipt gate. An exact installed candidate and real
FreeBSD retained profile must be qualified before changing that authority.
Exact code `f65e0c62` passes 2,046 controller tests with 70 skips and no failures,
clean wheel qualification and offline FreeBSD installation of 37 distributions.
Its source fixtures supply project discovery and local Git routing; installed
native fixture checks ended at their 1,800-second deadline after nine observed
passes; the 40-case batch is incomplete. A separate real SSH source acquisition and
capture check passes without routing mocks. A real canonical project now passes
installed FreeBSD CLI validation with its 16-kind default receipt policy preserved;
canonical build/test acceptance remains open. These preparation checks do not
admit the actual compiler/sysroot, product lifecycle or ISO. Next bind the complete
actual retained profiles and earn native admission; all 24 release rows remain open.

A subsequent real installed FreeBSD/KVM attempt now completes native library-SDK
production, project validation, reviewed original-source adoption and retained
planning with the default 16-kind receipt policy preserved. Separate checks refuse
missing host-execution acknowledgement and missing exact retained-plan
authorization. Earlier authored capability, ignored-output and unsorted-case
refusals remain retained; their corrections do not relax the framework guards.
The supervised preparation and execution attempt ended after 951.990 seconds with
`retained_project.execution_failed`: the SDK command scope rejects an import or
loader override. The retained runner projects `LD_LIBRARY_PATH` from its reviewed
captured runtime directory, while the SDK scope rejects that key unconditionally;
that installed candidate retained both behaviors.
[Framework issue #118](https://github.com/jordanhubbard/literate-ai/issues/118)
owns their fail-closed composition. The subsequent repair binds the complete
captured loader projection to live dependency and command owners, preserving
ambient-injection, shadowing, drift and revocation refusal. Exact code `4eab5e25`
passes all 2,198 controller cases (2,128 passes, 70 declared skips), its clean
wheel qualification and the complete 223-test framework host lifecycle with
independent acceptance and a current framework receipt. Published review head
`cb648dc9` has the same source/test trees; its exact CI remains pending. Offline
FreeBSD installation verifies all 37 distributions. Ten installed context cases
and a fresh canonical native CLI replay are now terminal. All ten installed
context cases pass with 469 production modules verified from the installed prefix.
The real public CLI replay passes native SDK production, original-source adoption,
retained planning and both separate authorization refusals, then times out during
authorized execution at its unchanged 3,600-second deadline. Partial compiled
products and three original test results do not establish a completed receipt or
independent admission. Framework issue #117 owns the performance repair.
The [renewal checkpoint](../../verification/native-sdk-runtime-context-development.json)
keeps that preparation separate from unearned consumer, compiler/sysroot, product
and release admission. All 24 release obligations remain open.

A separate successful read-only plan under cProfile took 68.762 seconds and
recorded 41,930 stat calls plus four installed-distribution observations. This is
diagnostic evidence with profiling overhead, not a release performance benchmark.
[Framework issue #117](https://github.com/jordanhubbard/literate-ai/issues/117)
owns bounded observation/revalidation work with tamper and revocation guards
preserved. No performance fix or lifecycle pass is claimed.

The [current-framework preparation record](../../verification/framework-c345e652-native-preparation.json)
binds clean framework source `c345e652`, an exact wheel and seven passing
Linux ARM64 captured-runtime cases. The wheel copy has the same SHA-256 on the
FreeBSD build host, but an isolated no-dependency install cannot start the CLI
because `referencing` is absent. It is neither a complete dependency install
nor a native product receipt. Install from an exact FreeBSD dependency closure,
then run the real public retained build and test path before updating product
lifecycle authority.

- **Evidence:**
  - [x] The retained-handler audit and the binding records above exist and are linked; they state that native execution, receipts and release enforcement are not earned.
  - Moved to ADOPT-003 (1.5.1): actual installed CLI accepts retained native execution (see that item).

### [ ] ADOPT-003 — Qualify retained native execution and release enforcement (deferred half of ADOPT-002)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (split from ADOPT-002 and deferred from 1.5.0 by operator decision, 2026-11-03; blocked on the framework; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** native lifecycle integration and framework boundary
- **Direction:** As ADOPT-002: integrate existing FreeBSD build, test, signing and release procedures without transferring source authority. The evidence state is the long record under ADOPT-002 ("Next action").
- **Depends on:** ADOPT-002
- **Implementation:**
  - [ ] Bind the actual FreeBSD target, action inventory, external inputs, privileged cleanup and protected signer.
  - [ ] Qualify current native receipts, artifact custody and release enforcement.
- **Evidence:**
  - [ ] Actual installed CLI accepts retained native execution; source and binary invalidation works; native tests and artifact hashes are current; failed or omitted evidence blocks publication; existing release workflow is reproduced.

### [ ] UI-001 — Deliver measured retro installer visualizers

- **Release:** 1.4.1 (carried from 1.4.0 headline feature; [A15 in the 1.4 ledger](1.4-coverage-ledger.md#acceptance-rows).)
- **Priority:** P1 (raised from P2 on 2026-10-26 by operator direction)
- **Owner:** installer and desktop Components
- **Direction:** Use colorful Winamp-inspired ANSI animation to show useful installation stage, disk, package and network activity.
- **Operator direction (2026-10-26, Jordan Hubbard, owner):** A real MacBookPro16,1 installation of 1.3.1 gave almost no visible progress: the screen said the installation was still running and then showed nothing until it ended. The retained log stops while pkg extracted package 976 of 1188. For 1.4 the install screen must give "dazzling and impressive visuals" and is a headline feature, while staying truthful: never invent a completion percentage. The screen must be continuously alive with real activity in every stage (disk throughput and IOPS, network, per-core CPU, memory, ZFS/GELI where cheap), show a stage timeline with elapsed time per stage, scroll the package names pkg reports with count/total, and draw a spectrum and scope from real I/O rates with 256-color gradients, the Daemonarchy logo and smooth animation at bounded CPU. Plain mode, reduced motion, small terminals, 16-color/VT100 fallback, serial/SSH output and resize must keep working; the FreeBSD vt(4) console is the primary target. The graphical installer (LIVE-001) must show the same stages and metrics from one producer.
- **Operator direction, laptops without function keys (2026-10-26):** The Touch Bar MacBookPro16,1 has no physical F-keys, so it cannot switch vt(4) consoles with Alt+F1–F8; this is common on laptops. Nothing a user needs may depend on F-keys or console switching: the log, diagnostics and a shell must be reachable from the install screen while the installation keeps running, console-approved remote debugging must keep running from the configurator through the installation (the operator had to leave the listener to start the install, which ended SSH observation), and instructions that rely on Alt+F2 or similar need a non-F-key path. The operator then chose tmux's model and default keys for this: windows and panes, a status line listing windows, the `Ctrl-b` prefix, `%` `"` `o` arrows `x` `z` `c` `n` `p` `0-9` `&` `w` `[` `?`, `d` that never detaches or kills, `C-b C-b` for a literal prefix, `exit` closing a shell pane; window 0 is the progress view and cannot be closed while installing; small terminals are zoom-only; plain/serial mode keeps line output.
- **Operator direction, charm and sound (2026-10-27, Jordan Hubbard, owner):** "We want a lot of pizazz — Daemonarchy 1.4 needs to be a lot more charming and interesting to watch through all phases of installation and also be willing to use sounds liberally", and "animations should make noise". Every phase gets charm while staying truthful: the loader splash, the configurator's screens, network bring-up, the firmware step, the disk confirmation, each install stage, completion, the first boot and the live desktop. Transitions, an animated banner and mascot, stage-change flourishes, a celebratory completion and attract-mode animation only where the wait is genuine; graceful fallbacks keep the 16-color, serial/plain and reduced-motion paths. Sounds are tied to real events (stage start and finish, package milestones with a ticker blip, network results, the disk-commit warning, errors, the completion fanfare, a boot chime), with an optional ambient/chiptune layer driven by the same measured rates as the spectrum. Sounds are generated procedurally (no third-party samples) and played through FreeBSD OSS without blocking; the image loads the sound drivers. Controls: an on-screen mute/volume indicator, `C-b m` and `C-b +`/`C-b -` (listed in `C-b ?`), a configurator option and a loader default (`daemonarchy.sound=on|off|quiet`). Silence is automatic on serial/headless consoles, in unattended CIDATA installs unless requested, and without an audio device; a sound failure never affects the install. The graphical installer plays the same sounds from the same event stream. UEFI has no reliable audio, so the loader gets visual charm only, in daemonarchy-src.
- **Conclusion:** Drive animation from actual progress while retaining plain output, diagnostics, reduced motion and terminal compatibility. Run the real tmux (already in the desktop package closure; about 4 MiB with libevent and utf8proc) as a locked-down session on the console and over SSH rather than reimplement a terminal multiplexer: it emulates shells correctly, maps colors to what the outer terminal declares (16 on vt(4)), and its copy mode and resize handling are mature. Serial-class terminals keep the direct screen without tmux.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly: implemented and on the SDK; physical sound and MacBook runs open; statistics header in progress. [Detail](release-1.4.1-audit.md#ui-001).
- **Implementation:**
  - [ ] Prototype multiple styles from recorded events; implement stage-aware presentation; validate on physical console and SSH/serial.
  - **Implementation checkpoint:** [Draft PR #21](https://github.com/jordanhubbard/daemonarchy/pull/21) retains a dashboard that now reads bounded incremental observations and offers bars, spectrum and scope styles, pin/sequence-checked acquisition events, explicit waiting/failure, plain output, reduced motion and resize handling. Storage milestones and archive counts advance only after their native commands succeed; pkg download reports and processing positions remain distinct from verified transaction completion. Twelve controller and twelve native FreeBSD/PTY checks pass, including small terminals, 16/256 colors, signal cleanup and backlog drain. [Scoped evidence](../../verification/installer-progress-development.json) retains exact source hashes and limits; the intentional retained source baseline is refreshed.
  - **Recorded replay checkpoint:** A verbatim retained native pkg journal passes all three styles through real PTYs: 16 ordered events, eight archives and 29,831 verified bytes. Its input hash, journal hash and current retained imported database hash agree with the original signed acquisition result; replay produces no installer result. The expanded twelve-case controller and native suites pass, including rejection of backward package counts and changed totals. The existing controller workflow now triggers and runs these controls on renderer, installer hook and fixture changes. It does not perform a live fetch or installation.
  - **1.4 live install screen checkpoint:** `progress-model.py` is the one producer for the console screen and the graphical installer: stage timeline from `@@phase` and new `@@step NAME EPOCH` markers (partition, encrypt, pool now emit their own), `@@target` disk and pool, the pkg package ticker, and activity rates from kernel counters (`kern.cp_times`, `kern.devstat.all`, interface MIB, `vm.stats`, ARC, per-pool ZFS `nwritten`) without a subprocess per sample. The download stage, which had no measured meter in either installer on the LIVE-001 run (pkg prints only dots when not on a terminal; a 64-minute graphical install showed no fetch progress), now counts pkg's `Fetching NAME: ... done` lines against its package count and reports received bytes from pkg's event pipe (`pkg-events`, `@@fetch`). The screen draws a Winamp-style spectrum, a braille scope, exact activity lines, the measured counter and the logo, redraws only changed cells at up to 10 fps and backs off when drawing is slow. It runs as window 0 of a locked-down tmux session with tmux's default keys; splits and windows show the install log, diagnostics, remote debugging or a shell. Remote debugging can stay in the background from the configurator through the install, with console approval from the `C-b R` window or the installer menu. On vt(4) the screen uses its 16 colors and never 24-bit color, verified by feeding the real output (direct and through tmux) to sys/teken. A scrubbed real MacBook 1.3.1 log is the replay fixture. 36 controller cases (one native-only case skipped) pass on Linux and natively on FreeBSD 16 (Python 3.12, tmux 3.7c); as root the native real-pkg fetch case passes too, plus four native teken cases and the native background remote-debug and existing session tests. Recorded demos are in [docs/demos/installer-visuals](../demos/installer-visuals/README.md). [Development record](../../verification/installer-visuals-1.4-development.json).
  - **Charm and sound checkpoint (2026-10-27):** `progress-model.py` now derives an event stream from its observations (stage started and finished, packages reported with a milestone every 50, warning, acquisition failure, a genuine wait of 20 seconds without a report, the installer's result); the console screen and the graphical installer animate and sound only on those events. `sound.py` synthesizes 17 cues and an ambient chiptune layer (oscillators, noise and envelopes; no samples) and plays them through OSS from one per-user player process that front ends reach with non-blocking datagrams; it loads `snd_hda`/`snd_uaudio` with `kldload -n` when root, and the live image loads `snd_uaudio`. Modes are `on`, `quiet` (the moments that matter) and `off`; `daemonarchy.sound` in the loader environment, `DAEMONARCHY_SOUND`, a `sound=` answer in a CIDATA file and the configurator's new Sound option choose it; serial and headless consoles, unattended installs and missing devices are silent and the indicator says why. The install screen shows the state at the bottom right and in tmux's status line, takes `m`, `+`, `-` and `a` directly and `C-b m`, `C-b +`, `C-b -`, `C-b a` in tmux; it adds a curtain opening, stage cards, sparkles on finished stages, a milestone banner, a ticker note per package, a banner glint and logo drift whose speed is the measured activity, a mascot whose trident keeps time with it and who announces a genuine wait, and fireworks with a fanfare held four seconds (any key skips) only for a successful result. `charm.py` gives the configurator a boot chime with an idle logo and mascot animation on the welcome screen, typed-in screen titles with a whoosh, a sparkling mark and sound per network and firmware check (`nb_hook_result`), a pulsing disk-commit warning with a klaxon and a confirmation sound. The installed system gets `daemonarchy_greeting` (a boot chime, and on first boot an animated welcome; an 8 kHz raw fallback needs no Python) and `daemonarchy.sound` from the installer choice; the live desktop plays a greeting chime; the GTK installer plays the same cues through the same `Director`, adds mute and volume controls (muting, or a mode chosen in the session, becomes the installed `daemonarchy.sound` through the backend's `sound` answer) and CSS keyframe flashes for stage starts, the disk warning and the result. The loader splash is open [source PR #36](https://github.com/jordanhubbard/daemonarchy-src/pull/36) (`daemonarchy_splash=YES|static|NO`). 54 cases of `tests/installer-progress.py`, `tests/installer-charm.sh`, 21 of `tests/live-installer.py` and `tests/vt-console-colors.py` pass on Linux and natively on FreeBSD 16 (Python 3.12, tmux 3.7c); on FreeBSD 16 the player opened `/dev/dsp0` and sound(4) reported `userland -> feeder_root(s16le:1.0) -> feeder_rate(22050 -> 48000) -> feeder_matrix(1.0ch -> 2.0ch)` for it. Recorded demos with their audio tracks and previews of every sound are in [docs/demos/installer-visuals](../demos/installer-visuals/README.md) and [docs/demos/installer-sounds](../demos/installer-sounds/README.md). [Development record](../../verification/installer-charm-1.4-development.json). No image was built and nothing was heard on an exact image.
  - **live4 image checkpoint (2026-10-27, [record](../testing-1.4-live4-20261027.md)):** The first 1.4 image with our own kernel and loader (daemonarchy-src `74f81f1949d5`) and this charm code, unsigned. Under QEMU the vt installer started the player with an HDA device; from `ttyu0`, `sound status` was `off (serial console)` and no second player started. Nothing was heard, because the audio backend was null. **The loader splash never draws.** The loader's Lua has no `table` or `math` library, so `splash.lua` fails inside its `pcall`. The fix is on daemonarchy-src `fix/splash-loader-libs` and is not merged.
  - **live5 candidate checkpoint (2026-10-28, [record](../testing-1.4-live5-20261028.md)):** An unsigned release candidate built from merged sources (daemonarchy-src `b582921ee928`, product `2066e62`). The loader splash now draws: a video-only QEMU console shows the wordmark, mascot and tagline before the menu. The image's 20 loader Lua files pass the stdlib guard, and `base.txz` carries the same Lua, so an installed system gets it. Under QEMU the vt player ran with an HDA device while `ttyu0` stayed silent. Nothing was heard.
  - **Next action:** Build the 1.4 image with tmux in the live set, run a full installation on the physical vt(4) console (MacBookPro16,1 without F-keys, a 16:10 panel at terminus-b32) and in a bhyve VM with a serial console, record the screen and the timeline against the install log, and connect LIVE-001's GTK progress page to `InstallProgress`. On a machine with an audio device, record every phase's flourishes with their sound (and a serial, an unattended and a no-device run that stay silent), and review source PR #36 for the loader splash on a real loader console. UI-001 remains open.
- **Evidence:**
  - [ ] Useful readable metrics, genuine waiting/failure states, resize and reduced-motion behavior, bounded cost and native console demonstrations.
  - [ ] A full installation of the exact 1.4 image on the physical console, including the MacBookPro16,1 with no function keys, using only the tmux keys for the log, diagnostics, a shell and remote-debug approval.
  - [ ] The same stages and metrics in the graphical installer (LIVE-001) from `progress-model.py`.
  - [ ] Every phase's flourish and sound seen and heard on the exact 1.4 image with a real audio device (loader splash visual only), mute/volume/mode controls working, and serial, unattended and no-device runs silent with the install result unchanged ([A17](1.4-coverage-ledger.md#acceptance-rows)).

### [ ] PKG-001 — Implement the release package DAG and safe parallel transactions

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** package-engine Component
- **Direction:** Plan the complete release package closure and pursue parallel download and leaf-package installation.
- **Conclusion:** Use exact catalogue identities and one coordinator; graph independence alone does not establish safe script, database or file-side-effect concurrency.
- **Depends on:** none
- **Implementation:**
  - [x] Implement pinned catalogue dependency-graph collection and controller refusal checks. Preserve exact package/archive/manifest identities, repository selection, ABI/OSVERSION constraints and per-selection transitive closure; retain unresolved native version/solver requirements explicitly. [Collector contract](../package-dag.md).
  - [x] Compare actual native pkg dry-run plans with captured development graphs in fresh private databases. All 952 desktop and 960 NVIDIA package identities and imported dependencies match; native version-drift and omitted-transitive-package controls refuse. Sixteen controller/native checks pass. [Native checkpoint](../../verification/native-package-plan-development.json). Signed final inputs, actual installation and lifecycle admission remain open.
  - [x] Authenticate frozen public-key catalogues and verify package payloads through native pkg. The immutable 1.1.1 regression feed passes all 510 archives and independent GitHub hash/size checks; final-code seed replay and real wrong-key/signature/payload corruption controls pass. Twelve controller/native snapshot checks pass. [Signed-input checkpoint](../../verification/signed-package-snapshot-development.json). This does not select final 1.2 inputs or qualify installation/lifecycle admission.
  - **Parallel acquisition checkpoint:** The explicit version-2 signed-snapshot mode authenticates before scheduling, isolates each fetch database/cache and publishes ordered verified-byte progress. All 112 controller cases and all 40 process/snapshot controls on FreeBSD pass. Exact corrected source passes real pkg 2.8.4 on an eight-package immutable 1.1.1 subset: peak four overlapping fetches, byte-identical serial/parallel inventories, corrupt-payload/wrong-key/altered-signature refusal, successful fresh retry and unchanged host package database. The initial source-template refusal and its strict correction remain retained. This subset does not qualify final release inputs, installation or performance. [Scoped checkpoint](../../verification/parallel-package-fetch-development.json).
  - **1.6 ARM solver checkpoint:** Actual delivered pkg 2.9.4 matches all 1,161 package identities and imported dependency edges in the frozen full39 runtime closure, using a fresh RAM-only database/cache. The live package database is unchanged. The original parser refusal for pkg 2.9.4 required-by annotations is retained; the corrected verifier preserves exact counts, identities, refusal controls and native command deadlines. [Scoped checkpoint](../../verification/native-package-plan-pkg294-arm-20261205.json). This does not qualify signatures, installation, recovery, physical hardware or release admission.
  - [ ] Capture complete real release catalogues and every supported selection; qualify native solver results, signature/hash verification and graph invalidation.
  - [ ] Implement coordinated bounded scheduling; publish structured progress; exercise retry, failures and recovery.
  - **Next action:** Integrate the qualified acquisition event contract with the shared transaction planner and installer/GUI. Designate complete final release catalogues and supported selections, then qualify full-input fetch and recovery. Installation scheduling, script/database/file conflicts and measured parallel installation remain open.
- **Evidence:**
  - [ ] Native dependency closure and integrity pass; real parallel installation improves measured time; side-effect conflicts, interruption and rollback are handled.


### [ ] PKG-002 — Self-host the installer's package closure for both architectures

- **Priority:** P1 (with INSTALL-PERF-001)
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **GitHub issue:** [#142](https://github.com/jordanhubbard/daemonarchy/issues/142)
- **Owner:** package-engine and release Components
- **Direction:** Stop depending on `pkg.FreeBSD.org` at install time. Publish the exact, signed, versioned package closure the installer needs for each architecture as Daemonarchy release feeds on GitHub, and keep the FreeBSD mirror only as a fallback.
- **Conclusion:** `latest` is a moving target, the mirror is a single external point of failure, and on aarch64 it does not carry `chromium` or `hyprland` at all, so the arm64 install cannot finish from it. Packages are already zstd-compressed (`tzst`) in both feeds, so compression is not a lever; delivery locality, count and parallelism are.
- **Depends on:** PKG-001 (exact catalogues and parallel acquisition); feeds INSTALL-PERF-001 step (2).
- **Completion prerequisites:** none
- **Implementation:**
  - [x] Measure the closure. `scripts/package-mirror-plan.py` resolves the installer's fixed roots (`pkg bash sudo daemonarchy chromium octopkg wifi-firmware-kmod`) through the Daemonarchy feed and a FreeBSD catalogue in priority order, and reports per-source packages and bytes, unsatisfied roots, licences and a release-shard split. First result on 2026-10-30 for amd64 (`FreeBSD:16:amd64/latest`, application feed 1.4.0): 1,004 packages, 5.13 GiB of archives, 15.53 GiB installed; 811 packages and 3.47 GiB come from pkg.FreeBSD.org and fit one release shard under GitHub's limits (about 1,000 assets and 2 GiB per asset). On `FreeBSD:16:aarch64/latest` the roots `chromium` and `hyprland` are unsatisfied. The GPU-selected packages and the CUDA/`xwayland` addition are not in these roots yet. [Test](../../tests/package-mirror-plan.py).
  - [x] Add the GPU-selected, Wi-Fi, CUDA and per-machine roots. The amd64 closure now includes the fixed roots, `xwayland`, `vulkan-loader`, `mesa-dri` and every GPU, Wi-Fi and firmware package the ISO carries (resolved through the ISO's own catalogue, our application feed and `pkg.FreeBSD.org`): 1,221 packages, 5.76 GiB of archives, 17.87 GiB installed, of which 786 packages (3.49 GiB) are upstream and must be hosted, with nothing unsatisfied (measured 2026-10-30). The aarch64 selection is still open (ARCH-001).
  - [ ] Review redistribution licences for every package the feed would newly carry; exclude or link out anything that does not permit it.
  - [ ] Build the aarch64 packages upstream does not publish (at least `chromium`, `hyprland`) and qualify them; amd64-only kernel modules stay out of the arm feed.
  - [ ] **Mandatory release step.** Publish the closure as signed, versioned, non-latest feed releases per architecture (`packages-16-<arch>-<version>-upstream[-N]`, under 900 packages per shard), every asset compressed, signed on the build host with the release key, recorded in the release-inputs record (`closure_feeds`) and checked by `scripts/verify-release-assets.py --closure-assets/--published`; the ISO build refuses a missing, unsigned or non-resolving feed (`REQUIRE_PACKAGE_MIRROR=yes`, `scripts/check-closure-feed.sh`). **The amd64 shard is published (2026-10-30):** `packages-16-amd64-1.4.1-upstream`, 790 assets, 3,751,899,650 bytes, signed on the build host with the release key, a non-latest release (`daemonarchy-1.4.0` is still latest), verified by re-downloading and hashing every asset, and recorded in `verification/closure-feeds/`. It is a feed, not a release: no 1.4.1 image exists yet. Still open: copy the entry into the release-inputs record at release time, refresh the snapshot as a new tag if upstream moves before mastering, and the aarch64 closure. See the closure feed checklist in HACKING.md.
  - [x] Point the installer at that feed first and at pkg.FreeBSD.org only as the fallback: signed shards listed in the image's `package-mirror` file (`PACKAGE_MIRROR_URLS`) are preferred (priority 5 over FreeBSD's 0), a shard that does not answer is skipped, and `parallel-fetch` defaults to 16 connections for our feeds and 4 for pkg.FreeBSD.org, from the MSI measurements; the trace records the repository of every archive. Unit-tested; not yet run inside an installed image on the MSI or MacBook.
- **Evidence:**
  - [ ] An install on each architecture that uses only the self-hosted feed (FreeBSD mirror blocked), with unchanged signature/hash and installed-integrity checks and a working desktop.
  - [ ] Fallback and failure behaviour: feed unreachable, shard missing, wrong key, corrupt archive.
  - [ ] Fetch-phase time against the retained live8 baseline (2,565 s) on an equivalent link, so the gain is attributed to delivery and not to a smaller selection.

### [ ] GUI-001 — Deliver a colorful fast graphical package manager

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. 1.5.0 shipped the packaged first part, but the graphical manager had no real-desktop install, update or remove evidence; see [the published notes](../release-1.5.0.md#what-is-not-done-and-why).
- **Owner:** desktop and package-engine Components
- **Direction:** Provide the same useful visual progress and parallel execution in graphical package management, contributing a port if a new application is needed.
- **Conclusion:** Evaluate the current manager; share the transaction engine and progress semantics rather than build a competing planner.
- **Depends on:** PKG-001
- **1.5.1 acceptance:** verify native GTK input and responsive install/update/remove plans on an installed desktop, including signed feed display, accurate progress, failure and retry, before replacing OctoPkg in the menu.
- **1.4.1 audit (2026-10-30):** not started; octopkg is the current graphical package manager; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#gui-001).
- **Implementation:**
  - [x] Evaluate extension path: OctoPkg has no plan object, no parallel acquisition, no event hook and does not show feed signatures, so a new application sharing `parallel-fetch` and the progress model is the plan. [Design](../gui-package-manager.md) (written; nothing implemented yet).
  - [x] Ship the first application and `ports-mgmt/daemonarchy-pkg` in 1.5.0; the published release notes scope it as partial.
  - [ ] Qualify responsive install/update/remove plans and visuals on a real installed desktop, then select it in the menu.
- **Evidence:**
  - [ ] Actual native UI, input, shared plan identity, accurate progress, failure/retry and packaging tests pass.

### [ ] SRC-001 — Establish owned FreeBSD source builds and packages

- **Priority:** P1
- **Release target:** 1.5.0
- **Release:** 1.5.0 (moved from 1.4.1 by operator decision, 2026-10-30; not claimed done by 1.4.0 or 1.4.1; renamed from 1.4.2 on 2026-10-31; see [the 1.5.0 plan](release-1.5.0.md))
- **Owner:** release and diagnostics Components; daemonarchy-src fork
- **Direction:** Build modified FreeBSD-CURRENT from the owned source fork, retaining upstream provenance and coherent kernel/world/source package selections.
- **Conclusion:** Introduce clean exact-commit native builds with isolated objects/staging, GENERIC and diagnostic profiles, pkgbase and installer-set outputs, bounded jobs and verifiable build records. Do not install on build workers or publish unsigned development outputs as releases.
- **Depends on:** ADOPT-002 for framework execution and release qualification
- **1.5.0 scope (re-scoped 2026-11-03):** only the two delivered, ticked controller and capture boxes. The native qualification, first baseline build and VM/signing qualification moved to [SRC-002](#src-002-qualify-native-freebsd-source-builds-and-packages-deferred-half-of-src-001) (1.5.1) with their unticked boxes and the evidence notes they carry; nothing was ticked in the move.
- **1.4.1 audit (2026-10-30):** partly (2 of 6); the 1.4.1 base was built by a hand pipeline in 3,518 s incremental; controller run open; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#src-001).
- **Implementation:**
  - [x] Author the native plan/build/verify controller in [source PR #4](https://github.com/jordanhubbard/daemonarchy-src/pull/4); 11 refusal/custody tests pass locally, in CI and on FreeBSD.
  - [x] Prepare optional filemon/meta-mode capture and immutable per-phase snapshots in source revision `a2f44e0b96c0`; seventeen controller checks pass locally and in controller CI. The declared worker bootstrap now enables owner-only filemon access and its unprivileged readiness inspection passes; all 26 current controller/bootstrap checks pass on FreeBSD. Full traced-build execution remains unqualified.
  - Moved to SRC-002 (1.5.1), unticked: native end-to-end build/package/verify qualification; the first baseline world/kernel/package/set build; VM boot, installer set admission, jail/module matching, signing and rollback.
- **Evidence:**
  - [ ] The controller and capture tests named in the two boxes above pass as recorded (source PR #4, source revision `a2f44e0b96c0`). Not re-run for the 1.5.0 re-scope; the earlier recorded result is not re-verified here.
  - Moved to SRC-002 (1.5.1): exact source/config/toolchain/log/artifact identities, failure refusal checks and native package output.

### [ ] SRC-002 — Qualify native FreeBSD source builds and packages (deferred half of SRC-001)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (split from SRC-001 and deferred from 1.5.0 by operator decision, 2026-11-03; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** release and diagnostics Components; daemonarchy-src fork
- **Direction:** As SRC-001: clean exact-commit native builds with isolated objects and staging, pkgbase and installer-set outputs, bounded jobs and verifiable build records.
- **Depends on:** SRC-001, ADOPT-003
- **Implementation:**
  - [ ] Complete native end-to-end build/package/verify qualification. The quiet traced run reached completed set generation but failed metadata capture on a 39 MB source-archive record. The bounded streaming correction passes 30 native checks and captures the actual record; an independent audit verifies 537 artifacts and all eight sets. [Outcome evidence](../../verification/native-traced-build-quiet-result.json) preserves the original failure; full lifecycle acceptance remains open.
  - [ ] Produce the first baseline world/kernel/package/set build and retain identities. The 12-job GENERIC build at `92276fc76c65` passed world, kernel and pkgbase, then failed its first set-staging attempt. An isolated replay of the exact 219-header install passed; the root cause remains unproven. An exact-plan resume retained the failure and completed sets; 533 artifacts byte-verify and all eight MANIFEST set hashes independently verify. The source archive audit found all 138 symlinks dereferenced and build-user ownership; an isolated corrected source archive now matches every Git file and symlink with root ownership. ISO and native acceptance remain open. Its [plan and scope](../source-builds.md) are retained.
  - [ ] Qualify VM boot, installer set admission, matching jail/external modules, signing and rollback before production selection.
- **Evidence:**
  - [ ] Exact source/config/toolchain/log/artifact identities and failure refusal checks; native package output; VM/hardware results remain separate.

### [ ] DEBUG-001 — Qualify earlier wired network debugging for 1.2

- **Current release scheduling:** The complete network bootloader, `mountroot>`, early-kernel and panic transport, and MSI built-in-NIC capture belong to DEBUG-003 as **1.4 P0**. Prior release artifacts and the development history below retain their original scope.

- **Priority:** P0 — next-release blocker
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** diagnostics and verified-boot Components
- **Direction:** Implement and qualify loader and early-kernel network debugging using a supported hard-wired NIC. The product and its runtime qualification are FreeBSD-only; implementation proceeds while parent CI is pending.
- **Conclusion:** Existing GENERIC networking facilities do not establish loader-to-early-kernel transport; design source-fork, trust and crash coverage before claiming support.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly (1 of 6), blocked on hardware; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#debug-001).
- **Source implementation:** [daemonarchy-src issue #6](https://github.com/jordanhubbard/daemonarchy-src/issues/6), owned by SRC-DEBUG-001. The first phase provides an authenticated, bounded UEFI console and controller; ordinary loader input retains show/set/boot semantics. It must preserve local recovery and explicitly report the firmware-to-kernel coverage gap.
- **Current source evidence:** [source PR #7](https://github.com/jordanhubbard/daemonarchy-src/pull/7) now contains the integrated console/controller. Native FreeBSD build and initial OVMF VM checks pass: authenticated show/set/boot, reconnect and replay refusal, output retry/ACK reflection, shared-NIC TFTP kernel loading, bounded RX pressure, missing-NIC normal boot and missing-peer local keyboard boot. A separate login/SSH observation confirms the remote kernel boot. Physical firmware/NIC, shared-netboot and injected firmware faults remain unqualified; this is not release acceptance.
- **Fault hardening:** Native scripted SNP/boot-service callback checks pass timeouts, late/error completion, shutdown quarantine, receive/allocation errors and polling/ownership bounds under address/undefined-behavior sanitizers. They reproduced and fixed frame-size overflow. The native ELF boot path now refuses an active/quarantined NIC; actual failed-firmware handoff remains unqualified. The latest binary repeats UEFI network/recovery checks, and its loader boot ID and MAC match the kernel environment/native NIC. EFI bootinfo errors now propagate, with native production-code tests for map/allocation/exit/retry/success paths. A production-parser fixture and actual UEFI NFS transfer reproduce and fix fragment theft: 8192-byte reads now complete with debugging active, and NFS kernel boot independently reaches a FreeBSD login. The latest EFI repeats adversarial session, TFTP/queue-pressure and remote boot/SSH checks. Runtime-map failure recovery, alternate exec paths and physical firmware remain unqualified.
- **Handoff identity renewal:** Source `f45d86b21143` and its exact rebuilt EFI pass native sanitizer export-failure controls and actual two-e1000 UEFI/kernel identity checks. Independent SSH verifies that the boot ID, selected debug NIC and local/peer addresses survive handoff. Both owned guests shut down successfully with original disks preserved. The [identity checkpoint](../../verification/loader-network-identity-development.json) retains the separate failed transfer: a `net0` file request reused the cached `net1` connection. [Source issue #11](https://github.com/jordanhubbard/daemonarchy-src/issues/11) owns unit-specific selection and live debug lifetime; fixing the unit comparison alone would close the active console NIC. The subsequent ownership checkpoint below records that repair and its scoped renewals. Early-kernel transport and physical firmware remain open.
- **Network ownership repair:** The [ownership checkpoint](../../verification/loader-network-ownership-development.json) records stable physical owners, separate raw debug sockets, driver/unit-aware ordinary access, close accounting, explicit protocol restoration and interface-bound DHCP cache reuse. Three native owner/cache suites and three native parser/SNP/bootinfo suites pass under sanitizers; 62 controller cases pass with four declared skips. The exact new EFI passes cross-NIC and same-NIC TFTP, two revocation/restart cycles, adversarial sessions, 112 queue-pressure drops with working control, fragmented 8192-byte NFS reads and NFS kernel boot. Four independent SSH observations match boot IDs/MACs; all six final owned guests shut down successfully. The NFS debug address remains metadata rather than active kernel networking. The source work has merged; native SDK admission, physical firmware, early-kernel transport and release acceptance remain open.

- **Panic transport baseline and recovery repair:** The
  [baseline checkpoint](../../verification/netgdb-panic-baseline-development.json)
  binds the actual kernel and matching full/debug symbols to ELF build ID
  `8139e27d002dc81d7f3a342d74ecc346e2787bb3`. An isolated guest refuses non-panic
  NetGDB entry, resumes locally and connects over e1000 after a controlled panic.
  The first Linux GDB client lacks the FreeBSD ABI; no successful native debugger
  inspection is claimed. Peer closure reaches debugnet but leaves NetGDB polling.
  [Source issue #12](https://github.com/jordanhubbard/daemonarchy-src/issues/12)
  owns the missing finish callback and single teardown owner. Its source repair
  is in progress; a changed native kernel and successful inspection, detach and
  peer-close/local recovery remain required. The FreeBSD client is prepared.
  Both guests and owned tunnels are stopped, with original disks preserved.
  The protocol remains unauthenticated and panic-only; physical NIC, pre-driver
  and continuous early-kernel transport qualification remain open.

- **Native debugger baseline:** The [FreeBSD client checkpoint](../../verification/netgdb-native-baseline-development.json)
  now passes actual e1000 NetGDB register and panic-memory reads, a kernel
  backtrace, enumeration of 100 threads and orderly detach with matching ELF
  symbols. Independent serial control verifies return to DDB, local register
  inspection, pager recovery and reset. Both guests exit zero before their
  deadlines. Two debugger re-entry messages and the absent source-text paths
  are retained observations. This uses the unmodified retained `bdcfeac3e1cb`
  kernel baseline, not repair `791ac20a21ad`. Build and qualify that candidate's
  peer-close recovery next; native netdump, physical NIC and early-kernel
  activation remain open.

- **Implementation:**
  - [x] Inspect loader/kernel transport foundations: EFI Simple Network Protocol and standalone UDP exist; an interactive loader network stub does not. Current NetGDB explicitly requires a panic and an initialized supported NIC. Firmware networking stops at `ExitBootServices`; boot flags do not establish an early network debugger. This is source-backed scope discovery, not runtime qualification.
  - [ ] Qualify an explicitly selected loader command/console stub, including environment inspection/update and kernel boot over the reviewed wired transport.
  - [ ] Qualify existing NetGDB/netdump operation with the selected native NIC and exact symbols, preserving the panic-only limitation until separately resolved.
    The linked native Netdump baseline now passes for the private e1000 VM and
    exact kernel. Next: inspect driver-ready activation and the pre-driver coverage
    boundary; retain the separate physical NIC and authenticated transport gates.
  - [ ] Implement and qualify early-kernel driver/transport activation and debugger entry; retain the loader handoff identity and document the remaining pre-driver gap.
  - [ ] Define transport and authorization boundaries; select supported NICs and matching symbols; implement and qualify the explicit debug profile.
- **Evidence:**
  - [ ] Actual early boot and crash traffic is retained on a controller with documented unsupported phases and protected private state.

### [ ] HW-001 — Close remaining physical hardware qualification gaps

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** desktop, compatibility and diagnostics Components
- **Direction:** Keep unresolved GPU, radio, boot and restart behavior explicit while extending physical acceptance.
- **Conclusion:** HP desktop/application acceptance passed. On the MacBook, a refreshed graphics package and T2 keyboard test kernel reached a visible desktop and accepted a password; the pointer worked after initial lag. A private BCM4364 driver and board firmware joined WPA2, obtained DHCP and reached the gateway, and the desktop Wi-Fi panel connected. The operator confirmed on October 24 that all Intel 16-inch MacBook Pro pre-production checks passed and waived a final-ISO physical rerun. Earlier preview gaps and failures remain historical observations on their original images, not current 1.3.1 publication blockers. The final public ISO has no claimed physical run or hardware-rooted T2 attestation. Other hardware platforms and future driver improvements remain tracked here. See [preview evidence](../testing-macbookpro16-1-wifi-preview-20261022.md) and the [release decision](../../verification/macbook-release-decision-1.3.1.json).
- **ASRock availability:** The operator reports the RTX system still hangs in firmware and cannot enter setup or the boot menu, even with other USB devices disconnected and the keyboard directly attached. Firmware recovery is pending; no current Daemonarchy boot or physical acceptance result can be obtained from it. Keep R12-11 open.
- **MSI video:** The October 18 recording ends readable output at `atrtc0: Warning: Couldn't map I/O.` before the display blanks, with no visible panic. The second video confirms the RTC-disable/panic flags and advances to `sc0 failed to probe on isa1` before blanking, without a visible panic. Repeated Intel SPMC constraint-format warnings motivated a `debug.acpi.disabled="spmc"` comparison, which the operator reports made no difference; the exact installer artifact remains unidentified. The [analysis](../testing-1.1-hardware-observations.md#msi-startup-video-reviewed-2026-10-18) records the movie identity, observed scope and source-backed diagnostic; no default quirk or fix is qualified.
- **MSI current report, October 23:** ACPI enabled still produces an early reset without a visible panic; disabling it produces a missing-APIC panic and debugger entry. The operator confirms the MSI Raider 18 HX/RTX 5080, latest pre-1.3 ISO and `APIC: Could not find any APICs`; exact artifact filename/hash and current BIOS remain unrecorded. [The source-backed diagnostic](../testing-1.1-hardware-observations.md#msi-acpi-on-reset-and-acpi-off-apic-panic-reported-2026-10-23) explains why ACPI-off can also remove MADT-based APIC discovery. The operator confirms the proposed ACPI-on/SMP-disabled and panic-retention settings were already tried without changing the reset; do not request that repeat. Loader networking is implemented only through firmware handoff; continuous early-kernel capture remains unfinished. No boot fix is claimed.
- **Depends on:** none
- **1.5.1 carry-over from published 1.5.0:** retain exact final-image identities for the RTX Spark boot failure, MSI and MacBook physical runs, the MacBook Wi-Fi link-down retest and channel-1 handshake, Windows/Steam real desktop use, and Aquamarine hotplug, resume, lid and VT-switch checks. Record each as pass, fail or explicitly unrun; a prior build does not qualify the final image.
- **1.4.1 audit (2026-10-30):** partly: the standing hardware evidence log; closes only when every case runs on the final image. [Detail](release-1.4.1-audit.md#hw-001).
- **Implementation:**
  - [ ] Retain exact hardware and artifact scope; investigate known failures without conflating transport loss and reboot; qualify actual rendering, wireless and recovery.
- **Evidence:**
  - [ ] Native/operator results identify exact hardware and build, with unresolved or unrun cases remaining open rather than waived into passing.

### [ ] RELEASE-001 — Deliver a qualified Literate AI release workflow in 1.4

- **GitHub issue:** [#11](https://github.com/jordanhubbard/daemonarchy/issues/11)

- **Priority:** P1
- **Release target:** 1.5.0
- **Release:** 1.5.0 (moved from 1.4.1 by operator decision, 2026-10-30; not claimed done by 1.4.0 or 1.4.1; renamed from 1.4.2 on 2026-10-31; see [the 1.5.0 plan](release-1.5.0.md))
- **Owner:** whole product, release and acceptance
- **Direction:** Finish the retained backlog and publish a future release entirely through qualified Literate AI execution across the owned repositories. The original 1.2.0 milestone was not published; 1.3.1 records the intervening development but uses its separately verified native release workflow.
- **Conclusion:** This remains a 1.4 goal. Its existence proof must include actual native build, complete declared testing, artifact custody and publication; authority-only adoption, waived backlog, or the 1.3.1 native release cannot close it.
- **Depends on:** ADOPT-002,UI-001,PKG-001,GUI-001,DEBUG-001,HW-001,SRC-001,COMP-001 (full release program, now RELEASE-002); for the 1.5.0 scope below: none beyond the delivered work
- **1.5.0 scope (re-scoped 2026-11-03):** acceptance is the delivered 1.4.x release gate (`scripts/release-check-1.4.py`, `tests/release-check-1.4.py`), the release-media sync, and the prepare/fill tooling (`scripts/prepare-release.py`, `scripts/fill-release.py`, `tests/release-prepare-fill.py`). The rest (upstream FreeBSD platform and retained execution support, a release run entirely through Literate AI, every inherited backlog obligation) moved to [RELEASE-002](#release-002-run-a-release-entirely-through-qualified-literate-ai-execution-deferred-rest-of-release-001) (1.5.1); nothing was ticked in the move.
- **1.4.1 audit (2026-10-30):** partly (2 of 4), blocked on the framework; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#release-001).
- **Implementation:**
  - [x] Inventory current roadmap and queue obligations in [the 1.2.0 completion ledger](release-1.2.0.md), including inherited Bluetooth, enterprise Wi-Fi, dual-boot, bhyve and physical trust/graphics gaps.
  - [x] Keep release media and documentation in sync: [`release/current.json`](../../release/current.json) records the latest published release and all its image types and asset digests; `scripts/release-current.py` updates and checks it against GitHub; `tests/docs-release-sync.py` runs in the release-controls workflow and fails on a current-state document that names an older release as current, an older image name, checksum or size, or an unreleased version as available. HACKING.md's release step 3 is the checklist. The 1.4.0 publication must pass it ([ledger row A16](1.4-coverage-ledger.md)).
  - [ ] The 1.4.x release gate `scripts/release-check-1.4.py` passes on the release record. Its test `tests/release-check-1.4.py` passes (run 2026-11-03), but the gate itself refuses until `verification/release-1.5.0.json` exists and the signed assets are present; that is the release step, not yet done.
  - [x] The release preparation and fill tooling (`scripts/prepare-release.py`, `scripts/fill-release.py`) and `tests/release-prepare-fill.py`, `tests/release-asset-names.py` pass (run for this re-scope, 2026-11-03).
  - Moved to RELEASE-002 (1.5.1), unticked: contribute and qualify upstream FreeBSD platform and retained execution support; bind private native workers and VM supervision; complete backlog implementations and acceptance; run the exact final release through Literate AI and verify publication.
- **Evidence:**
  - [x] `tests/docs-release-sync.py`, `tests/version-sync.py` and the gate tests above pass on this tree.
  - Moved to RELEASE-002 (1.5.1): every inherited backlog obligation has direct completion evidence; native and virtual/physical acceptance match exact final artifacts; full LitAI verification and release gates pass; published new release and immutable assets are verified.

### [ ] RELEASE-002 — Run a release entirely through qualified Literate AI execution (deferred rest of RELEASE-001)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (split from RELEASE-001 and deferred from 1.5.0 by operator decision, 2026-11-03; blocked on the framework; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** whole product, release and acceptance
- **Direction:** As RELEASE-001: publish a release entirely through qualified Literate AI execution across the owned repositories.
- **Depends on:** RELEASE-001, ADOPT-003, SRC-002, COMP-001, UI-001, PKG-001, GUI-001, DEBUG-001, HW-001
- **Implementation:**
  - [ ] Contribute and qualify upstream FreeBSD platform and retained execution support; bind private native workers and VM supervision; complete backlog implementations and acceptance; run the exact final release through Literate AI and verify publication.
- **Evidence:**
  - [ ] Every inherited backlog obligation has direct completion evidence; native and virtual/physical acceptance match exact final artifacts; full LitAI verification and release gates pass; published new release and immutable assets are verified.

The [subsequent October 22 refresh](../../verification/upstream-refresh-2026-10-22-night.json)
confirms sources remain current at `775e421dc38f`; source PR #9 still has four
passing Linux cross-builds and two queued macOS cells. [Ports PR #18](https://github.com/jordanhubbard/daemonarchy-ports/pull/18)
is merged at `72c758ea367d`, importing 44 upstream commits through
`a7c9a97bae26` across 172 paths. All 64 downstream blobs/modes and the complete
downstream binary delta are preserved; the imported delta exactly matches
upstream. Its 141 whitespace diagnostics match the upstream patch files verbatim.
Native changed-port builds and clean bulk qualification remain unrun.

The [final October 22 refresh](../../verification/upstream-refresh-2026-10-22-final.json)
confirms the owned source mirror still matches upstream at `775e421dc38f`.
Source PR #9 retains four passing Linux cross-builds and two queued macOS cells;
its integration remains pending. [Ports PR #17](https://github.com/jordanhubbard/daemonarchy-ports/pull/17)
is merged at `702e0e3cc491`, importing two further upstream commits through
`e4abbf95f5b8`: the new optique port and octave-forge-drafting 0.2.4.
All seven changed paths match upstream exactly; all 64 downstream blobs/modes
and the complete downstream binary delta are preserved. Whitespace checks pass.
Native changed-port builds and clean bulk qualification remain unrun. Active
workspaces and published release pins retain their preceding selections.

The [latest October 22 refresh](../../verification/upstream-refresh-2026-10-22-late.json)
keeps sources current at `775e421dc38f`. Source PR #9's exact-head run now has
all four Linux cross-builds passing; both macOS cells remain queued, so source
integration is still pending. [Ports PR #16](https://github.com/jordanhubbard/daemonarchy-ports/pull/16)
is merged at `e132ac13a895`, importing another 27 upstream commits through
`4df6b05e0803` across 57 paths, including Keycloak security fixes and PowerDNS
Recursor updates. All 64 downstream blobs/modes and the complete downstream
binary delta are preserved; the imported delta exactly matches upstream.
Six whitespace warnings match the original upstream patch files. Native builds,
active workspace selections and published release inputs remain unchanged.

The [evening October 22 refresh](../../verification/upstream-refresh-2026-10-22-evening.json)
adds three source commits through `775e421dc38f` and 14 ports commits through
`ca96d11f77ad`. The owned source mirror matches upstream exactly. [Source PR #9](https://github.com/jordanhubbard/daemonarchy-src/pull/9)
now retains 98 upstream commits plus the existing mandoc/libz bootstrap repair
at `b051901b0ff1`. Fresh exact-head [cross-build run 39818544271](https://github.com/jordanhubbard/daemonarchy-src/actions/runs/39818544271)
is pending; the preceding head's four passing Linux cells and two queued macOS
cells do not qualify this new head. [Ports PR #15](https://github.com/jordanhubbard/daemonarchy-ports/pull/15)
is merged at `17bebe849ef2`, updating 586 upstream paths, including Unbound
security fixes and Chromium. All 64 downstream blobs and modes, the complete
downstream binary delta and the exact upstream import are preserved. Ports has
211 whitespace warnings identical to upstream; patch bytes remain unchanged.
Source whitespace checks pass. Native world/kernel, changed-port and clean bulk
qualification remain open. Active development workspace selections and published
release inputs are unchanged.

The [preceding October 22 refresh](../../verification/upstream-refresh-2026-10-22-followup.json)
adds one source commit through `c7523e8cfbd0` and 15 ports commits through
`9517a531083e`. The source mirror is current; [source PR #9](https://github.com/jordanhubbard/daemonarchy-src/pull/9)
now retains 95 upstream commits and the existing mandoc bootstrap dependency
repair at `4b64fb49d22e`. Exact-head [cross-build run 39802806112](https://github.com/jordanhubbard/daemonarchy-src/actions/runs/39802806112)
is pending, so source integration remains open. [Ports PR #14](https://github.com/jordanhubbard/daemonarchy-ports/pull/14)
is merged: 41 upstream paths changed, all 64 downstream blobs and modes and the
complete downstream delta are preserved. Both imports match their upstream
deltas exactly and pass whitespace checks. Ports has no hosted workflows;
native changed-port and clean bulk builds remain unrun. Active workspace and
published release selections are unchanged. The preceding checkpoint below
retains its historical revision and test scope.

The [October 22 upstream checkpoint](../../verification/upstream-refresh-2026-10-22.json)
records the latest conflict-free ports import: 21 further commits through
`38ef2e0cd3e6`, merged in [ports PR #13](https://github.com/jordanhubbard/daemonarchy-ports/pull/13)
at `bb2dac41b789`. All 64 downstream paths retain their blobs and modes, the
complete downstream delta is preserved, and the imported delta exactly matches
upstream. Fifteen whitespace warnings inside verbatim upstream patch files are
retained; no hosted workflows are configured for the ports repository. The
preceding six-commit import remains recorded separately. Source tracking is
current at `ad0f86694157`; [source PR #9](https://github.com/jordanhubbard/daemonarchy-src/pull/9)
retains 94 commits pending integration plus a scoped bootstrap repair at
`883295fb6aa`. The earlier exact-upstream run failed its ARM64 Ubuntu 24.04
`mandoc` link while zlib was still compiling. [Source issue #10](https://github.com/jordanhubbard/daemonarchy-src/issues/10)
records the missing graph edge. All four Linux cross-build cells now pass on the
repair in run `39776145660`; both macOS cells remain queued, so source integration
remains pending. Active workspace selections are unchanged. Native changed-port
tests, clean bulk builds, coherent final input admission and the remaining R12-18
requirements stay open.

The [ordinary network context checkpoint](../../verification/loader-network-context-development.json)
adds source `17872b0d6b4`: failed DHCP/RARP setup now refuses stale parameters
from another interface, and a new configuration without MTU removes the stale
published value. Both failures are reproduced before repair. The production
native sanitizer fixture passes, and a complete verified `983b4315ec01` source
baseline plus the pinned change builds the new EFI. Actual cross-NIC TFTP,
same-NIC revocation/restart and small/fragmented NFS with kernel loading pass.
Three independent kernel observations match boot IDs and NIC identities; the
NFS debug IP remains metadata only. All four owned guests shut down normally.
The controller passes 62 cases with four native-only skips; authority and all
five explicit FreeBSD locks pass. Source PR #7 is now merged; native SDK,
compiler admission, physical firmware, early-kernel transport and final release
qualification remain open.

The [native NetGDB recovery checkpoint](../../verification/netgdb-peer-close-development.json)
qualifies exact kernel `791ac20a21ad` from a clean native GENERIC build
(609.905 seconds; 610.475 supervised), with matching kernel/full/debug build IDs.
FreeBSD GDB 15.1 reads registers, actual panic memory, a panic backtrace and 104
threads. Two orderly detach sessions return to DDB, including a renewed complete
version-output check after retaining a harness truncation failure. A third client
exits without detach: captured FINISHED now reaches generic GDB termination,
restores mbuf zones and returns to DDB. Local registers and reset work after the
close; non-panic refusal and local continue also pass. Both owned VMs exit zero
before deadline and all disks are retained. [Source issue #12](https://github.com/jordanhubbard/daemonarchy-src/issues/12)
was implemented and natively qualified on PR #7, now merged into source `main`.
Physical NICs, Netdump, authenticated kernel sessions, continuous early-kernel
transport, compiler/SDK admission and release acceptance remain open.


The [native Netdump baseline](../../verification/netdump-native-baseline-development.json)
now passes on the same exact `791ac20a21ad` kernel with matching full symbols.
A pinned upstream `netdumpd` receiver builds natively in 0.93 seconds; the owned
VM's controlled panic sends a 165,371,904-byte minidump with valid header parity.
Native `kgdb` reads the full kernel version, panic pointer/string and backtrace,
and enumerates 100 threads. Independent reconstruction of all 116,076 data
messages from the packet capture reproduces the received core's SHA-256 exactly,
with no gaps or overlapping unique data. The receiver exits zero and both bounded
guests stop before deadline with all backing disks read-only. Initial CLI-option
and driver-text harness failures remain retained. This is a private-wire VM
baseline: physical NICs, authenticated kernel sessions, continuous early-kernel
activation, compiler/SDK admission and final release acceptance remain open.

The [debugnet pool-readiness repair](../../verification/debugnet-pool-readiness-development.json)
now reproduces an earlier-panic safety defect: the original allocator activation
replaces global mbuf pointers even when its reserved pools are absent. The candidate
returns `ENXIO` before changing ownership and propagates refusal without finishing
an inactive pool. All seven absent/partial combinations, retry and complete cycles
pass in sanitized controller and native FreeBSD function fixtures. The controller
suite passes 62 cases with four native-only skips; style checks and hosted controller
CI pass. [Source issue #14](https://github.com/jordanhubbard/daemonarchy-src/issues/14)
and [merged PR #15](https://github.com/jordanhubbard/daemonarchy-src/pull/15) retain this
repair. A fresh native checkout reached its 300-second bound; its remaining owned
Git child is stopped and all partial files/logs are retained. A clean, unused cold
canonical checkout then reaches exact `7a4b58c717bc` in 2.13 seconds after process,
cwd, mount/export and Git audits, preserving its old revision and index. Primary
refs/HEAD are unchanged. The full native kernel now builds in fresh objects with
four jobs and unchanged 2400-second supervision, within the 3 GiB write budget
and 40 GiB physical host reserve. Earlier bare-repository and checkout failures
remain retained. The [exact kernel and early guard checkpoint](../../verification/debugnet-early-kernel-development.json)
now passes its clean GENERIC build in 521.803 supervised seconds. All three
products share build ID `38821cf580ffed76cdffc9109ee84bd6f5f4d71a` and transfer
hashes reverify. A direct boot-time DDB call before driver initialization returns
`ENXIO` with ten inspected allocator/saved-state words unchanged; registers and
ordinary boot then pass, with independent UUID, kernel and NIC observations.
The guest shuts down normally before deadline. The same-guest completion of a
truncated serial continue request remains recorded. The [ready-kernel NetGDB renewal](../../verification/debugnet-ready-recovery-development.json)
passes two detach sessions and one abrupt peer closure, with three allocator
restorations and local DDB recovery. The [Netdump renewal](../../verification/debugnet-ready-netdump-development.json)
passes on the same exact kernel: native postmortem reads the panic and 100 threads,
and reconstruction of all 165,330,944 core bytes from the private-wire capture
matches the received dump hash. Both test pairs stop before their deadlines.
Continuous early-kernel networking, authentication, physical NIC and final
source/compiler/product admission remain open.

The [standalone NetGDB contribution patch](../contributions/netgdb-peer-close.md)
applies to current upstream and passes its style checker. It remains unsubmitted
pending human review and native qualification on that exact upstream base;
the downstream runtime also contains three guarded mbuf pullup calls absent
upstream. Preserve this distinction when contributing or refreshing source.

The [isolated native public SDK checkpoint](../../verification/native-sdk-isolated-cli-development.json)
now passes exact framework wheel `4ed7e5a1` in 575.845 supervised seconds, within
the unchanged 3,600-second authorized execution budget. The real public CLI
builds the original consumer, passes three tests, documentation and two withheld
acceptance cases, and admits a local-runtime receipt. All 28 retained records
reverify from current CAS bytes. The accepted app fails without the reviewed
loader context; both authorization refusals remain intact. The owned source
server exits zero, and six binding controls pass in this new prefix. All ten installed
context controls pass with zero skips; all 469 production modules resolve from
the installed prefix. This does not admit the source-built
compiler, actual FreeBSD source SDK, packages, product receipt, ISO or release.
The [Windows/descriptor composition](../../verification/composed-framework-qualification-development.json)
now passes the complete controller regression (2,206 selected, 2,135 passing,
71 declared skips) and exact installed Linux wheel qualification, including
changed-payload refusal. Its fresh FreeBSD prefix installs offline, initializes,
and passes six binding controls. Its [real public CLI renewal](../../verification/native-sdk-composed-cli-development.json)
now passes in 573.597 supervised seconds: three original tests and two independent
acceptance cases pass, the local-runtime receipt is admitted, all 28 retained
records reverify from current bytes, and the owned source server exits zero.
All ten installed context controls now pass in 625.485 supervised seconds,
with zero skips and 469 installed production modules verified. Native Windows passes preflight,
environment, compile, lint, OpenSpec and documentation checks, then its wheel
check refuses missing Git objects in the qualification partial clone before unit
testing. The failed run is retained. Fetching the complete Git object closure
reduces 4,142 missing objects to zero, and connectivity verification passes.
The renewed native gate then refuses newly reported critical/high DOMPurify
advisories before wheel or unit tests. [Framework issue #120](https://github.com/jordanhubbard/literate-ai/issues/120)
owns the compatible 3.4.17 transitive-lock update and native gate renewal; no audit
exception is added. Production Python source is unchanged.
The first complete host lifecycle refuses a generated frontend BigInt error
without a candidate receipt. Fresh complete regeneration with the same configured
model now passes 228 tests and independent acceptance in 1,595.584 seconds.
Supported promotion yields current parent receipt `0e2f897c8b6e`; the original
failure remains retained. The compatible DOMPurify 3.4.17 repair passes clean
controller audit and documentation checks without exceptions. The full native
Windows gate on patched composition `23d0b678` reached its unchanged
5400-second limit during wheel qualification. Its finite supervisor terminated
the process tree; the unit suite did not start. The failed workspace and wheel
remain retained for targeted profiling; no native Windows gate pass is claimed.
The [targeted import investigation](../../verification/framework-project-import-development.json)
now finds 39 optional URI parser constructions during ordinary project CLI startup.
The parent repair in [draft framework PR #122](https://github.com/jordanhubbard/literate-ai/pull/122)
defers MAC validation imports until its command is selected; strict schema rejection
still passes through the actual CLI. Two focused and seven CycloneDX cases pass;
repository lint, formatting, authority and declared framework verification pass.
A single unprofiled Windows baseline/deferred import pair takes 7.48/2.91 seconds
with installed bytes unchanged. Profile times include substantial overhead; neither
measurement proves complete wheel qualification. Exact candidate `8f1b7df6` is staged
for a fresh canonical Windows checkout with its original 5400-second gate bound;
Git hydration and connectivity now pass with zero missing objects, preflight passes,
and the live gate is creating its dedicated environment. The primary checkout and
failed preceding workspace remain preserved.
The [patched-wheel public CLI renewal](../../verification/native-sdk-postaudit-cli-development.json)
also passes on a fresh FreeBSD allocation with exact framework `23d0b678`:
536.095 supervised seconds, three original tests, two independent acceptance
cases and all 28 retained records reverified. Its 3600-second authorization limit
is unchanged. A separate tree-alias case now observes real hard-link inode equivalence and
exact symbolic-link text from its live producer. Its [public CLI tree lifecycle](../../verification/native-sdk-tree-public-cli-development.json)
now passes in 535.622 seconds: three original tests, two independent acceptance
cases, all 28 receipt records reverified and a clean owned-server exit. Its scope
is local-runtime; the completed run reports SDK admission false. All ten exact patched installed context controls also pass in 592.634 seconds,
with zero skips and 469 installed production modules verified. The separate
[real source-package C diagnostic](../../verification/source-compiler-relocation-development.json)
now preserves 28 symbolic aliases and nine hard links and compiles/runs after
retiring its initial compiler/sysroot path. Actual loader and linker-input
observations remain within the declared resources. Live source-producer/SDK
admission and complete per-unit package provenance remain open.

No compiler SDK, product receipt, ISO or release admission follows from these
partial checks.

The optional-import framework CI passes 2179 selected unit cases (2090 passes,
89 declared skips) and documentation checks, then correctly refuses the stale
lifecycle-driver pin. Reviewing the sole changed TCB import location through the
canonical command records `4ec3013bae99`; documentation authority passes and the
old receipt becomes stale. Exact framework `191887c0` then passes its complete
230-test configured host lifecycle with independent acceptance in 1664.006 seconds.
Its receipt is canonically promoted and committed in `bd76625f`; driver review and
framework verification pass. The final receipt commit has new
hosted CI is queued. The Windows gate remains bound to preceding `8f1b7df6`;
its result cannot qualify later project metadata.

The [native worker investigation](../../verification/native-sdk-worker-investigation-development.json)
now profiles the installed descriptor candidate for a deliberate 300-second
execution window. File closes consume 134.537 self seconds and stat calls
109.699 seconds. A bounded syscall trace sees some closes take up to 249 ms;
read-only kernel samples identify the vnode batch/mutex path. A root-owned
periodic security scan is concurrently traversing the worker filesystems; it is
left running and kernel settings are unchanged. The same 1,235 current wheel
members yield identical identities in fresh observations: 7.7–8.4 seconds on the
primary role and 0.18–0.20 seconds in a disposable aligned FreeBSD VM. The
kernels, filesystems and load differ; this is diagnostic evidence of a worker
bottleneck, not a controlled speedup attribution. The isolated offline install
and project initialization pass. Its unchanged-budget canonical SDK command
was live at that checkpoint and has now passed as recorded above. The ten installed
context controls have now passed as recorded above.
Windows/descriptor composition is isolated for fresh full regression and later
exact-wheel/lifecycle renewal. The missing product receipt and release gates
remain open.

The [descriptor-read checkpoint](../../verification/native-sdk-descriptor-read-development.json)
records framework code `4ed7e5a1`, published with qualification at `9b834cde`.
Its uninterrupted regression passes 2,132 cases with 70 declared skips; the exact
clean Linux wheel passes. Six binding controls pass from the installed FreeBSD
prefix, including open-boundary symlink refusal. The complete configured host
lifecycle passes 228 tests and independent acceptance; its receipt is promoted
through the supported command and verifies current. The real installed FreeBSD
SDK replay timed out at its unchanged 3,600-second command budget
(4,103.472 seconds supervised total). The owned source server exited zero;
no native SDK admission was earned. Profile the installed descriptor candidate
before another canonical replay.
This does not admit the actual compiler/sysroot or Daemonarchy lifecycle. A new
passing public replay, installed context controls and Windows composition are required before landing
the parent contribution. The preceding checkpoint retains its older artifact and
233-test receipt scope.

The [observer performance checkpoint](../../verification/native-sdk-observation-performance-development.json)
records the exact `760bfa09` wheel, 2,131 controller passes with 70 declared
skips, clean Linux wheel qualification and a complete 233-case configured host
lifecycle with a current framework receipt. The subsequent installed FreeBSD
canonical public SDK build still times out at the unchanged 3,600-second
execution budget (4,162.132 seconds total), despite passing its preparation and
authorization refusal controls. Its owned source server exits successfully.
Canonical native admission remains unearned; profile actual authorized execution
before claiming the observer optimization resolves that release blocker.

### [ ] COMP-001 — Model complete FreeBSD source and ports trees as Components

- **Framework issues:** [#74](https://github.com/jordanhubbard/literate-ai/issues/74), [#93](https://github.com/jordanhubbard/literate-ai/issues/93), [#234](https://github.com/jordanhubbard/literate-ai/issues/234), [#235](https://github.com/jordanhubbard/literate-ai/issues/235): complete native trees as Component catalogs, internal aliases through SDK admission, catalog and pinned-input ceilings at src and ports scale, and per-unit link-aware packages.
- **Detailed plan:** [Complete source/ports Component coverage](freebsd-components.md)

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** source and ports Component inventories; framework retained native lifecycle
- **Direction:** Represent all of /usr/src and all of /usr/ports as Literate AI Components, not opaque external trees.
- **Conclusion:** Require complete pinned tree ownership, native build-unit and port-origin contracts, target/options variants, dependency composition and honest per-component evidence while preserving upstream implementation authority.
- **Depends on:** SRC-001, ADOPT-002
- **1.4.1 audit (2026-10-30):** partly (4 of 11), blocked on the framework; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#comp-001).
- **Implementation:**
  - [x] Record complete-tree coverage, component granularity, variant and dependency requirements in G8 and the release Component contract; file framework issue #74.
  - [x] Retain pinned-tree diagnostic inventories and nine portable discovery checks; [producer/result identities](../../verification/native-tree-discovery.json) record candidate ownership separately from canonical admission.
  - [x] Observe the native `bin/ls` directory closure with explicit amd64/host contexts, shared Makefile inputs and cycle/failure refusal; [scope and identities](../../verification/native-dirdeps-observation.json) retain its diagnostic limits. The first full sweep exposed unqualified extra-directory/context parsing errors. The corrected collector preserves those paths and returned query output; eleven portable checks and a native two-seed probe pass their observation/refusal expectations. Re-observe full coverage and reconcile stale declarations with actual build actions before canonical binding. Full native catalog/action resolution remains open.
  - [x] Author and lock the first original header/parser/utility contracts in the source fork, apply reviewed in-place original authority and bind the installed Standard lifecycle. [Current checkpoint](../../verification/original-source-authority.json) keeps three registered/locked units separate from zero admitted units and zero qualified per-unit packages. Explicit FreeBSD/pkg Flavors resolve; the HP's isolated development CLI validates `/usr/src`. Compiler/runtime admission, complete ownership, execution and system framework renewal remain open.
  - [ ] Admit every source/build/support input and ports origin through canonical Component catalogs and locks; reject missing or ambiguous ownership.
  - [ ] Connect native actions and conditional dependencies to retained execution, receipts and the exact release closure.
  - [ ] Qualify the [first native source composition proof](freebsd-components.md#first-native-source-composition-proof): compile original application/library source with admitted compiler resources, headers and sysroot; run original tests and independent cases; produce per-unit pkg products; observe actual invalidation and relocated VM installation/recovery. Exported precompiled-helper and package-format fixtures retain their narrower custody/integration scope.
  - [ ] Acquire the [observed bootstrap compiler closure](freebsd-components.md#bootstrap-compiler-closure), including native linker-script references, with explicit seed provenance and input budgets; prove relocated sysroot resolution before treating it as an admitted compiler SDK. The retained read-only inventory is diagnostic evidence only.
  - [ ] Qualify internal alias provenance through the canonical native SDK producer, materialization and consumer owners; framework [issue #93](https://github.com/jordanhubbard/literate-ai/issues/93) tracks the current regular-file-only SDK boundary separately from retained input custody.
- **Evidence:**
  - [ ] Full selected trees have zero unowned inputs, all origins are represented, and catalogued/admitted/built/accepted states remain distinct.
  - [ ] Changed source, options, dependencies, toolchain or artifact invalidates the applicable receipts; exact native release closure passes installed framework and runtime qualification.

### [ ] PERF-001 — Execute native Components and substantially accelerate ISO builds

- **December 4 independent-acceptance cost:** [The retained native profile and source reconciliation](../../verification/retained-acceptance-cost-review-20261204.json) identify a 297 MB exported closure, including 4,880 bootstrap input members, revisited around each independent case. The explicit observer structure implies at least 728 complete export verifications if all 171 cases finish. The original run still times out at 1,500 seconds with ample memory; no exact causal share or current-parent native reproduction is claimed. Existing parent issues #117/#432 own the next measured correction; keep all cases, freshness checks, provenance and original bounds.

- **December 5 clean-exec diagnostic:** [Three fresh-process verifications](../../verification/clean-exec-verifier-host-diagnostic-20261205.json) check 15,360 members per positive batch without changing the verifier or reusing filesystem observations. Host ABBA timings are 2.021/2.024seconds serial and 0.703/0.694 parallel; one changed fixture is correctly refused. The original semaphore-allocation failure is retained, and direct subprocess pipes require no shared-memory semaphore. Both readers verify all 15,568 context members. Next action: prove a bounded, distribution-bound clean-exec protocol and complete-currentness composition before any production change, independent driver review or native admission. This component result grants no whole-run speedup or release completion.

- **December 4 physical diagnostic limit:** [The retained failed Pi4 diagnostic](../../verification/pi4-parsing-diagnostic-failure-20261204.json) establishes no native parsing timing. Private source-directory traversal first refuses; the repaired staging then reaches the original five-second CPU cap without a result. The launcher returns zero despite the kernel-reported Python termination, so completed evidence is required. Both readers verify the twenty-member packet and all 3,184 native archive members with exact PAX timestamps; only those accepted temporary cases are reclaimed. Desktop process identities remain unchanged. No larger-budget physical retry, runtime upgrade or release qualification follows.

- **December 4 repaired-media handoff:** [The frozen-candidate admission record](../../verification/live-installer-candidate-native-admission-20261204.json) binds installer candidate `95f4c040`, all 1,225 Git members and the same complete 39-root ARM selection. Both readers verify all fourteen preparation-packet members. One live owner and one live handoff observer wait on queue ticket 126; no lease, VM or construction has started at this checkpoint. The handoff requires actual image-worker alignment, reuses the existing native constructor/verifier and retains its original deadlines. This preparation does not qualify new media, change the installed framework runtime, renew documentation approval or close a release goal.

- **December 4 upstream source repair:** [Dependent PR #532](https://github.com/jordanhubbard/literate-ai/pull/532), commit `4de56d9b`, enables operation-local bounded lexical reuse. [The retained development record](../../verification/retained-verifier-upstream-development-20261204.json) has six new passing controls, 55 related passing controls and two declared skips; both readers verify all 36 packet members. The unchanged baseline failure and original mock-signature failure remain retained. The 512-file paired fixture reduces pure lexical calls from 2,950 to 577 with identical counted native calls and 512 payload checks. Native/wheel/full-provider qualification and child rebind remain pending; the current qualified child runtime is unchanged. This closes no release goal.
- **December 5 parent qualification preflight:** [The scoped record](../../verification/parent-validation-preflight-development-20261205.json) preserves the complete late-failing CI evidence: 3,007 Python methods pass, 114 skip and the audit/rendering pass before a stale-driver refusal. The operator independently approves the exact two adapter changes and driver identity `48d32a78`; supported driver/documentation recording succeeds. Parent `1f97adf0` now checks authority before expensive validate work, preserves all original gates and later drift checks, and reuses the same managed environment. Eight initial counterexamples and a separate two-key failure are retained; all four current preflight methods, lint and formatting pass. CI47457575766 is pending/running; no installed runtime, Standard binding, downstream documentation approval or release goal changes.
- **December 5 fresh native source handoff:** [The prepared-input record](../../verification/native-source-handoff-preparation-20261205.json) binds a newly aligned FreeBSD ARM64 worker to 115,740 Git-verified files at source candidate `d3e5d9ac`, the unchanged retained SDK (4,694 files / 2,088 aliases), 5,184 captured bootstrap entries and 3,454 byte matches to built-source inputs. The basic profile prepares 24 original and eleven independent cases; the complete five-unit/171-case variant, qualified-framework adoption and execution remain pending. Both hosts verify the complete 5,281-member preparation packet, including failed launches, the original180s external-fetch failure, partial packs and captured bootstrap. A local exact shallow Git projection takes27.3s and transfers384.8MB into the owned worker in4.1s; corrected checkout and whole-tree verification take27.5s. This is transport preparation, not whole-release speedup. The reader initially confuses installed modes with declared file normalization and private creation modes; the unchanged packet passes both readers after the producer contract and a native creation control are enforced. Original1500s execution and300s action limits stay intact; no source build/test or runtime upgrade occurs. Parent PR457 still has three provider-reported security findings: exact private incidents are identified and maintainer disposition is requested, without a waiver.
- **December 5 complete ARM unit-profile preparation:** [The additive preparation record](../../verification/native-full-unit-profile-preparation-20261205.json) advances the prior basic-only checkpoint: five native ARM unit locks and the complete canonical policy are bound through the supported preparation owners. All 171 independent acceptance cases and 24 original tests remain unchanged; six actions retain their original300s limits and the planned execution retains1500s. Preparation takes51.3s. Both hosts independently verify every file in the39-member packet. This uses the existing framework only to prepare inputs; the newly qualified framework, supported Standard rebind, fresh execution plans and actual source/test execution remain required. The prior packet and its historical pending state remain unchanged.
- **December 5 worker memory-guard closure:** [The closed-window record](../../verification/native-worker-memory-closure-20261205.json) supersedes any claim that this worker remains available: its existing host-memory guard requests an orderly shutdown at 02:21Z, before runtime upgrade or source execution. FreeBSD syncs all buffers, QEMU exits zero, both closed child image container checks pass, backing inputs remain unchanged and the original reservation is released. Both readers verify the closure packet. The volatile RAM workspace is gone; exact Git/SDK inputs, all captured bootstrap payloads and the full 171-case profile remain independently preserved. A new allocation, restored workspace, qualified framework, supported Standard rebind and fresh plans are required; original 300s action and 1500s execution limits remain. The failed guard sample was not persisted; the preceding memory snapshot is retained as such.



- **December 5 qualified worker closure and complete custody:** [The worker closes](../../verification/native-qualified-worker-memory-closure-20261205.json) under its unchanged 20-percent host-memory guard after the complete failed/diagnostic context copies to shared storage. QEMU exits zero, all buffers sync, both closed container checks pass and the reservation releases. [Both physical readers verify every one of 185,917 context members](../../verification/native-qualified-context-custody-20261205.json), including payloads, hardlinks, ownership, effective ACL-aware modes, exact timestamps, inventory and symlinks. Failed archive/correction checks remain recorded. The corrected preserved copy restores timestamps from the sealed source manifest; source evidence stays unchanged. The RAM workspace is gone. Next: isolate fresh currentness cost without changing original assertions or limits; a future native execution needs restored inputs and a fresh allocation. No qualification or release goal closes.

- **December 5 measured currentness follow-up:** [The native initialization profile and paired read-only comparison](../../verification/native-retained-currentness-profile-20261205.json) identify repeated authority/input work: 106.7 million calls in a bounded 60.2-second profiled sample, including 2.84 million stat calls. An ABBA comparison of three plans per process finds no material benefit from the existing parse scopes; every plan succeeds with identical authorization and final output bytes. Reject that optimization for this workload. Preserve the closed failed/diagnostic context, then isolate repeated fresh observation cost under existing upstream #117/#432; no driver change or release qualification is claimed.

- **December 4 retained-input performance batch (in progress):** investigate repeated path parsing within one fresh retained-input verification, under existing upstream [#117](https://github.com/jordanhubbard/literate-ai/issues/117) and related [#432](https://github.com/jordanhubbard/literate-ai/issues/432). Current parent has a bounded lexical cache that the general verifier does not enable. Use the canonical parent checkout under `parents/literate-ai/`; keep the native-qualified child runtime unchanged while testing the candidate. One owner covers the upstream verifier, portable counterexamples and scoped evidence. Exit requires identical fresh native filesystem/hash observations, fewer pure lexical parses, bounded memory/descriptors and unchanged drift/refusal cases; native equivalent timings and the original complete source acceptance remain mandatory before any child rebind or performance claim. The [128-file host diagnostic](../../verification/retained-input-lexical-diagnostic-20261204.json) reduces lexical calls from 838 to 161 while retaining identical counted native calls and all 128 payload checks; it is not a native timing or installed-runtime result. This does not close either upstream issue or a release goal.

- **Detailed plan:** [Native Component execution and build performance](build-performance.md)

- **December 3 review:** [Turnaround assessment](release-engineering-review-20261203.md) records live native I/O pressure and the difference between incremental historical releases and current construction. Measure an equivalent frozen workload on suitable hot storage before claiming an optimization; retain the existing graph, invalidation and acceptance requirements.

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** release build graph, native Component lifecycle and build-system Flavors
- **Direction:** After establishing the source/ports graph, use LitAI to execute literal Components and substantially improve FreeBSD ISO build and packaging time; replacing make with Bazel, Buck2 or another suitable system is authorized.
- **Conclusion:** Measure the current native baseline, establish complete package/provenance/dependency coverage, and choose execution, caching, incremental and packaging changes from evidence. Preserve exact output correctness and native acceptance; a wrapper or renamed executor is insufficient.
- **Depends on:** COMP-001
- **1.4.1 audit (2026-10-30):** partly: a retained baseline of the real 1.4.1 build now exists (verification/build-baselines/); the rest proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#perf-001).
- **Implementation:**
  - [ ] Capture baseline phase, action, packaging and end-to-end timings with exact inputs and resource limits.
  - [ ] Admit source/ports graph units as canonical executable Components with versioned pkg products and full provenance/dependency information.
  - [ ] Compare and implement supported native or alternative build execution, caching, parallelism and packaging strategies.
  - [ ] Demonstrate materially faster clean, unchanged and changed-component ISO workflows without missing rebuilds or weakening acceptance.
- **Evidence:**
  - [ ] Same-target baseline/optimized measurements retain source, configuration, toolchain, cache/resource state, action counts, output hashes and test results.
  - [ ] Native Component invalidation, per-unit pkg provenance, complete dependency closure, packaging, ISO installation and rollback remain correct.

- **December 4 compression correction:** [Budgeted native image compression](../../verification/image-compression-budget-20261204.json) preserves preset 9 and exact media bytes. The original eight-CPU guest uses one XZ encoder under its 960 MiB auto limit; the actual bounded helper uses seven threads and finishes the retained ISO in 125.331 seconds. All eight invocation controls pass locally and natively as UID 65534, with both-host custody. Consolidated workflows, final image assembly and normalized end-to-end acceptance remain open.

### [ ] PERF-002 — Coordinate all Daemonarchy repositories through Literate AI workers in 1.4.0

- **December 4 worker admission:** [The live admission review](../../verification/shared-worker-admission-review-20261204.json) records a complete 900-second wait with no VM started while another framework plan holds the single shared CPU/GPU reservation. The holder has a four-hour bound even though the observed host has spare CPU and RAM. Preserve FIFO and active work; coordinate sequencing or provision another legitimate executor. This is admission latency, not compiler time or a measured share of the whole release delay.

- **December 4 coordinator routing recovery:** the ambient client fails its SSH tunnel, while an existing explicitly selected profile passes authenticated checks against the operator-selected coordinator. Its missing Daemonarchy project metadata is now registered with the canonical main repository; the current interactive CLI identity is enrolled. Autonomous dispatch stays paused and no coding task is created. The [scoped readback](../../verification/release-coordinator-routing-development-20261204.json) preserves the healthy light-duty hold and distinguishes this from the still-missing authorized AMD64 receiving context. No global profile, agent capability, native input or qualified runtime was changed.

- **Live reservation observation (December 4):** [The queue/capacity snapshot](../../verification/release-worker-queue-capacity-observation-20261204.json) separates an expired release ticket and its still-waiting replacement from native build time. The exclusive capacity-one resource remains occupied while the sampled 20-CPU host reports 115 GB available RAM and load 2.05. Both prepared recovery controllers are live; no VM is started without a grant. This does not establish the holder's requirements or authorize concurrency. Measure lease-held active/wait intervals and actual resource demand before changing admission policy; existing fairness, host reserves and artifact-specific acceptance remain intact.

- **ARM continuation and repair preparation (December 4):** [The fourth incremental snapshot](../../verification/native-full39-closed-successes-fourth-delta-20261204.json) preserves 18 additional completed package/log pairs. Both physical readers reopen all five archives; fixed-case coverage is now 152 successes after rechecking the prior 134. The constructor remains live with three failures and one skipped dependent; no aggregate or release acceptance is claimed. The [next prepared controller](../../verification/native-full39-followup-preparation-20261204.json) covers Pinta, Aether and CLIAMP, uses the isolated no-follow public-cache parent helper and requires actual UID 65534 reads of every selected cache body. Its read-only native guard correctly refuses to proceed while the original controller and jails are live or final state/failure hashes are absent. No live cache or constructor input changed, and the original deadline remains intact. Bind the complete terminal failure set before launch; additional failures require a consolidated repair update.
- **Cold build cleanup (December 4):** [The independently verified preservation and reclamation](../../verification/stale-build-image-reclamation-20261204.json) frees 6,895,353,856 allocated bytes (6.42 GiB) from one inactive engineering QCOW2 image. Exact bytes, modes, owner, timestamps and extended attributes are retained on shared storage and reopened by Madmax before reclamation. The original pathname resolves through a symlink to that preserved image, retaining its absolute backing-file relationship. The active worker backing chain excludes it. Initial incomplete-copy and inherited-ACL failures remain preserved; no source tree, original case, active worker or release artifact was deleted.

- **Continued ARM custody (December 4):** [The third incremental snapshot](../../verification/native-full39-closed-successes-third-delta-20261204.json) preserves 32 more completed package/log pairs and rechecks all 102 pairs from the three earlier cohorts. Both physical readers verify every body, permission and owner in all four archives. Fixed-case custody now covers 134 successful package names; prior bodies are not duplicated and no cross-case unique count is claimed. The original constructor was still live at capture, so full aggregate and release acceptance remain open. Preserve the final complete failure set before selecting any repair.

- **Source controller renewal (December 4):** [Source PR #155](https://github.com/jordanhubbard/daemonarchy-src/pull/155) now binds the controller review to exact framework `2b29c1e6` through its reviewed plan/apply transaction. The Standard policy and all sixteen evidence kinds remain intact; source authority and five locks pass, with the receipt still missing. Candidate `ddbe1c01083e` passes 171 controller tests, including the same five native-only skips. The current native ARM64 project is being materialized for the unchanged 24 original cases and eleven independent cases; none is waived or claimed passed. Source SDK, per-unit package and complete-tree acceptance remain open.

- **Native framework bootstrap (December 4):** [The supported offline result](../../verification/native-framework-bootstrap-development-20261204.json) installs the exact selected framework distribution and all 37 dependency wheels, then passes public CLI startup and isolated native-extension imports without the private Rust library path. The initial CLI failure is preserved: this worker lacked FreeBSD’s separately packaged Python SQLite binding, a prerequisite already documented by the latest Literate AI skill. Normal native package checks add only `py312-sqlite3`, SQLite and libedit; an actual in-memory query passes, prior package versions and the verified framework receipt remain unchanged, and the original constructor stays live. Both readers verify all 195 packet members and 2,809 RECORD entries across all 38 wheels. The latest operational skill now passes Python, venv and SQLite probes; its complete sample-worker profile still reports Git package registration, Git LFS and Codex missing. No coding agent was installed or launched. Source Standard binding, original current-source tests, complete Component/performance acceptance and release qualification remain open.

- **Current original-source acceptance (December 4):** [The installed ARM64 result](../../verification/native-arm64-original-source-acceptance-20261204.json) completes all four original actions and admits the selected local-runtime retained run. The original closed Kyua database has 24 passes, zero failures and zero skips; all eleven independent utility cases match exact exit/stream/file expectations, including one expected error exit. Actual allocation inspection, UID977 grants, private backing roots, read-only/nosuid views and cleanup pass. Both physical readers verify all 5,079 archive members, 5,022 input bodies, nine outputs and five selected package-payload members. Source PR #155 now records three completed execution/access/verifier subtasks. The run takes 1,116.560 seconds with original 300-second action limits. This is the selected five-lock source slice; canonical Standard/SDK, parser-independent acceptance, per-unit packages, complete source/ports catalogs and release qualification remain open.

- **Actual original-source execution (December 4):** [The native result](../../verification/native-source-secondary-view-refusal-20261204.json) passes original build and documentation commands, then refuses secondary-account activation. Both physical readers verify the 20-member packet, including two AArch64 ELF products and eight product/documentation files; read-only/nosuid view cleanup passes. A small native capture reproduces directory-mode dependence on caller umask; tracing confirms the existing lifecycle already makes its backing root private. The initial framework-defect inference is withdrawn. The caller must use normal child umask 022 inside the private workspace so selected runtime descendants and compiled outputs are usable by the nonroot account. The original 24 tests and eleven independent cases remain unrun. Next action: rerun complete original acceptance with that launcher correction, all access checks and original deadlines unchanged. No parent implementation change, broad chmod or weakened access check is required.

- **Original-source worker prerequisites (December 4):** [The retained controls](../../verification/native-source-worker-preflight-development-20261204.json) verify exact materialization of all 115,713 current source files and 3,454 selected bootstrap body matches to the current source-built SDK. Two rejected preparations and four preexecution failures remain preserved. The existing VM now answers fresh ownership inspections, rejects replay/mismatched/control requests, and has a separate disposable POSIX-ACL workspace. The unchanged hardware probe reproduces the caller PATH defect and passes after adding the system administration directories. Both physical readers verify all 10 packet and 83 nested native members. Original 24-test/11-case execution, canonical SDK/receipt admission and full release qualification remain open.

- **Cryptography native dependency (December 4):** [The offline result](../../verification/native-framework-cryptography-wheel-development-20261204.json) builds cryptography 50.0.1 with its exact locked 32-crate vendor closure, the verified native CFFI wheel and declared worker OpenSSL 3.5.9. Seven functional controls pass, including authenticated-encryption and signature rejection, HMAC known answer, RSA-PSS and PKCS8 round trip. Its complete upstream suite was not run. The serial UID 65534/CPU7/nice19 execution takes 100.12 seconds; all 485 original source files, inputs and private Rust SDK remain unchanged. Both physical readers verify all 32 retained packet members and 118 wheel RECORD entries; the production inspector passes. All 37 candidate dependency wheels are now present. Supported offline wheelhouse export, worker bootstrap, original current-source acceptance and complete release qualification remain open.

- **rpds native dependency (December 4):** [The offline result](../../verification/native-framework-rpds-wheel-development-20261204.json) builds rpds-py 2026.9.1 with the exact locked 18-crate vendor closure and passes all 132 original upstream tests, with no skips or failures. The successful serial UID 65534/CPU7/nice19 execution takes 31.24 seconds inside its 180-second bound. All 30 original source files, input bytes and private Rust SDK remain unchanged. Both physical readers verify all 29 retained packet members and eight wheel RECORD entries; the production inspector passes. The earlier busy-CPU refusal executes no build commands and remains retained. Cryptography is the last missing native runtime wheel; supported framework bootstrap and release qualification remain open.

- **Native Rust runtime (December 4):** [The execution controls](../../verification/native-rust-runtime-development-20261204.json) pass native Rust/Cargo 1.99.1 and maturin 1.16.0, loader checks, explicit sysroot selection, and an AArch64 standard-library/vector/thread program compile, link and run. All 367 selected SDK file bodies and 23 aliases retain their identities and private modes under UID 65534. The initial caller incorrectly gated on free pages alone; it executed no commands and remains preserved. The corrected caller uses the exact already-qualified production free-plus-inactive memory receiver with unchanged memory/CPU/time thresholds. No system packages, source Standard binding, active constructor or original deadlines changed. Exact offline cryptography/rpds wheel builds and supported framework bootstrap remain open.

- **PyYAML native dependency (December 4):** [The native result](../../verification/native-framework-pyyaml-wheel-development-20261204.json) builds libyaml 0.2.7 as a private PIC static library, passes its original three-test `gmake check`, and builds PyYAML 6.0.3 with its C extension required. Its unchanged original legacy runner passes 2,609 tests; all 778 original source files remain unchanged. The successful serial UID 65534/CPU7/nice19 case takes 20.01 seconds within its original 180-second bound. Both readers verify all 48 packet members and 24 wheel RECORD entries; the production inspector passes. Three earlier attempts execute no build commands and remain retained. The transfer verifier now follows the SDK alias contract (type/target, without nonportable symlink mode bits), and the private SDK maps ownership to its execution UID while preserving private modes and contents. No system package, source Standard binding, active constructor input or deadline changes. Cryptography/rpds wheels, complete framework bootstrap and canonical acceptance remain open.

- **Bounded CFFI pilot (December 4):** [The native result](../../verification/native-framework-cffi-wheel-development-20261204.json) completes the exact CFFI 2.1.1 wheel and current-worker API smoke in 8.36 seconds, alongside the unchanged aggregate. Capacity at launch is 15.6 GiB free with a 95% idle interval. The child runs as UID 65534 on CPU7 at nice19, with a 1 GiB per-process address-space limit and unchanged 180-second outer bound. Existing guest libffi 3.8.0 and compiler inputs are explicitly hashed; this does not use the prepared libffi 3.8.2 package. Both physical readers verify all 24 packet members and all 31 wheel RECORD entries; the production framework inspector passes. This refines the blanket wait for small dependency builds. Heavy Rust/toolchain execution, three remaining native wheels, original upstream-suite acceptance, framework bootstrap and canonical admission remain open; no system package, source Standard binding, active constructor input or deadline changes.

- **December 4 prepared native inputs:** The [follow-up record](../../verification/arm64-bootstrap-cache-development-20261203.json) adds isolated native cache traversal/refusal controls and independently verified custody for the 37-package framework runtime candidate plan: 33 compatible wheels, four exact native sources, unchanged Rust lockfiles and 50 registry crate entries. A separate 18-package build-tool candidate closure has 23 verified edges. No native wheel, SDK execution, worker installation or canonical admission is claimed. The next action remains guarded by the active aggregate's authoritative terminal state: qualify the isolated build tools and native wheel outputs, then run the supported exact-closure offline export/bootstrap. Keep the existing source Standard binding until a deliberate qualified change; retain the original deadlines and all earlier failed attempts.

- **December 3 source-cache recovery:** [The bootstrap and cache record](../../verification/arm64-bootstrap-cache-development-20261203.json) retains a native installed-bootstrap inventory/capture and independent two-host archive verification. Its provenance remains `unknown-host-bootstrap`, with no SDK or native lifecycle admission. At 23:36 UTC, CLIAMP's checksum-correct regular module file is unreadable by extract UID 65534 because two shared cache directories are root-owned mode 0700; the frozen seeder only sets file modes. Next unchecked action: after the active full39 case is authoritatively terminal, bind the complete failure set in a new repair, preserve the original failures, validate only the explicit public cache namespace without following symbolic links, and qualify source readability as the actual extract identity before bulk. Do not run the older two-failure repair guard or widen private evidence/seed permissions. The supported framework wheelhouse export also fails without usable resolver detail; [upstream issue #531](https://github.com/jordanhubbard/literate-ai/issues/531) owns the diagnostic defect. Exact native dependency closure and framework bootstrap remain unqualified; no pin or acceptance is relaxed.

- **December 3 review:** [Turnaround assessment](release-engineering-review-20261203.md) records 38,789 unique controller tool calls, 214 compactions and real lease/resource interruptions. Qualify durable ownership, independent stage state and correlated native timing without extending original deadlines or treating a resource lease as a RAM reservation.

- **Framework issues:** [#4](https://github.com/jordanhubbard/literate-ai/issues/4), [#5](https://github.com/jordanhubbard/literate-ai/issues/5), [#235](https://github.com/jordanhubbard/literate-ai/issues/235), [#236](https://github.com/jordanhubbard/literate-ai/issues/236), [#67](https://github.com/jordanhubbard/literate-ai/issues/67): production DAG dispatch and shared LAN caches, remote native package construction, tree-aware worker transport and the FreeBSD cache keying that two physical workers need.
- **GitHub issue:** [#39](https://github.com/jordanhubbard/daemonarchy/issues/39); [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from the 1.4.0 milestone on 2026-11-04).
- **Detailed plan:** [1.4.0 cross-repository build and release graph](release-1.4.0.md).
- **Priority:** P1 for 1.4.0; outside the 1.3.1 release and 1.3.2 MSI acceptance paths.
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** LitAI native lifecycle, owned source/ports/desktop/compatibility forks and product release integration.
- **Direction:** Select exact commits across all owned release-input repositories, resolve their complete native build/test/package/release dependency graph, and schedule ready actions across multiple physical machines with LitAI's parallel workers and a shared verified artifact cache. Treat ports and packages as build artifacts; evaluate Bazel incremental builds, remote cache/execution and other suitable tools. FreeBSD make and Poudriere are optional executors.
- **Fork authority:** The owned FreeBSD source and ports forks are in scope for any 1.4 build, ports, package, ABI or cache integration changes needed to deliver this flow. Keep their native contracts and reviewable FreeBSD CURRENT refreshes; land changes in each fork's main before the release selection is locked.
- **Conclusion:** LitAI must coordinate cross-release reuse of unchanged builds, binaries, packages and release inputs; fine-grained input custody and invalidation; resource-bounded distributed concurrency; test receipts, package provenance and exact release publication. A single opaque wrapper around the legacy build and distribution pipeline does not meet this item.
- **Depends on:** ADOPT-002, COMP-001, DEV-001, PERF-001.
- **1.4.1 audit (2026-10-30):** not started, blocked on the framework; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#perf-002).
- **Implementation:**
  - [ ] Bind product, source, ports, desktop and FreeBSD compatibility fork revisions, plus any selected owned Omarchy input, in one reviewed release plan with upstream ancestry and target/options/toolchain identities.
  - [ ] Implement authoritative dependency, package, ABI and cache metadata at the source and ports producers where needed; qualify and merge the fork changes, rather than inferring a complete graph from an outer wrapper alone.
  - [ ] Admit complete relevant Component/action ownership and conditional dependencies. Key cached outputs by source subtrees and shared inputs, port metadata, generated inputs, toolchain/sysroot, relevant target ABI, build-time dependency contents, runtime ABI/version constraints, command and environment; retain exact OSVERSION and package versions as provenance, and repair missing graph edges before admitting a cache hit.
  - [ ] Separate actual build-time inputs from runtime-only dependencies. For a changed OSVERSION or runtime package, qualify reuse of unchanged userland payloads against the selected ABI, version constraints, package scripts and native application behavior; retain the exact payload digest and new receipt. Rebuild changed headers, static inputs, kernel modules or incompatible/uncertain cases. Exercise the 1.1.1-to-1.3.1 Chromium/CEF case.
  - [ ] Execute and cache native source, tests, binaries, ports packages, feeds, boot products and ISO inputs through LitAI workers on multiple physical machines. Share verified immutable artifacts, avoid duplicate actions and race-free package database or protected signer access. Select Bazel, remote cache/execution or another incremental executor by equivalent native correctness and measured speed.
  - [ ] Compare clean, unchanged and changed-input single-machine and distributed workflows against the 1.3.1 baseline, qualify native/VM/physical results on exact assets, and publish a verified 1.4.0 release from the selected plan.
- **Evidence:**
  - [ ] Per-repository locks, zero unowned selected inputs, complete dependency and package closures, correct invalidation and verified cross-release reuse are retained. Unchanged action keys cause no recompilation; missing edges refuse reuse.
  - [ ] Compatible base/runtime-dependency version changes requalify and reuse unchanged userland payloads without recompilation; incompatible ABI, changed build inputs or failing native tests rebuild the correct closure.
  - [ ] The 1.3.1 Chromium/CEF regression is eliminated in an admitted 1.4 run: unchanged release inputs compile no packages, compatible base/runtime version changes requalify and reuse both browser payloads, and changed build inputs or incompatible ABI rebuild only the affected closure. On equivalent build/package/sign/ISO gates and worker pool, finish a compatible update at least 4x faster and an unchanged rerun at least 10x faster than a clean rebuild. Record wall-clock time, cache bytes and every decision; duplicate full builds on additional machines do not satisfy this item.
  - [ ] At least two physical machines run independent native actions concurrently from one plan and shared verified cache within recorded resource budgets; duplicate-key, failure, retry and serialization controls pass.
  - [ ] Measured full release creation and unchanged repeat are materially faster without omitted tests or packages, and the tagged ISO, signed feeds, receipts and scoped hardware evidence agree on exact bytes.

### [ ] DEV-001 — Provide an operator-ready native Component development system

- **Disposable worker implementation:** The versioned QEMU supervisor owns its
  child and finite lifetime and exposes only fresh, context-bound read-only
  inspections through a private socket. Its FreeBSD root relay keeps QMP on the
  controller. Twelve controller checks pass. The separate
  [native checkpoint](../../verification/native-qemu-worker-development.json)
  boots the actual FreeBSD guest, verifies three fresh root-relay inspections
  and refuses replay, wrong-plan and control-field requests. It uses an operator
  fixture context. A subsequent supervisor interruption cleanly powers off the
  guest, syncs buffers, records QEMU exit zero and removes the inspection socket;
  both owned processes are confirmed gone. Native automatic expiry and installed
  lifecycle qualification remain required. See the
  [worker runbook](../native-qemu-worker.md).

- **Preceding candidate renewal:** Framework `587ad3f1` passes a fresh Python 3.11 full
  regression and its exact committed installed-wheel gate. The isolated native
  FreeBSD installation verifies all 37 distributions, the 1,212-member framework
  identity, unchanged Standard policy, Ed25519, SQLite and the numeric secondary
  account. The [checkpoint](../../verification/native-development-cli-587ad3f1.json)
  preserves the refused manifest-less invocation and successful explicit-manifest
  retry. Hosted CI, installed original-source lifecycle, SDK admission and physical
  workspace cut-over remain open.

- **Source SDK baseline:** A separate owned KVM FreeBSD guest now runs the pinned
  native make build as an unprivileged account with four jobs, eight guest CPUs,
  16 GiB RAM and a 160 GiB disk. `buildworld` completes with exit 0 in 7,930.977
  seconds, with its retained log hash independently checked and the pinned source
  worktree still clean. Kernel compilation then passes in 600.195 seconds,
  package generation in 352.074 seconds and release object preparation in 0.471
  seconds. Installer-set staging then passes in 469.502 seconds. The complete
  producer exits zero in 9,357.606 seconds and records 537 artifacts; an independent
  unprivileged verification rechecks every artifact, phase log and installer
  manifest reference. A separate streaming archive audit matches all 114,710
  tracked members and 138 symlinks against exact Git blob identities, executable
  modes and root ownership, without extracting the archive. Package payload
  acceptance, SDK admission, ISO creation, boot testing and performance qualification remain
  open. The installed source lifecycle attempt separately exposed disabled
  UFS ACL support; the verified mount correction and retry retain the failed
  attempt. [Checkpoint](../../verification/native-sdk-build-development.json).

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** release Component, source and ports forks, native framework lifecycle
- **Direction:** Make the complete source and ports Component build, test, package, ISO creation and installation system available on the operator development workstation at /usr/src and /usr/ports, managed by Literate AI.
- **Conclusion:** Preserve the running desktop and existing data; deploy editable fork checkouts and the qualified framework, then prove unchanged and changed-input incremental builds, tests, package provenance, ISO creation and installation against exact native inputs. Checkout availability alone does not complete this work.
- **Depends on:** COMP-001, PERF-001
- **1.4.1 audit (2026-10-30):** partly (5 of 12), blocked on the framework; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#dev-001).
- **Parallel migration:** [Workspace and executor comparison](native-workspace.md).
  The operator prioritizes a common `litai-dev` interface and substantial elapsed
  time reduction over preserving old build interfaces. Establish an independent
  `/usr/daemonarchy` hierarchy and wrap selected native make targets first;
  choose Bazel or another executor using equivalent native measurements.
  **Next action in progress:** deploy the reviewed ports metadata from
  [ports PR #7](https://github.com/jordanhubbard/daemonarchy-ports/pull/7) through
  a new exact workspace selection, then connect source/ports retained build
  profiles to the installed common CLI;
  qualify real target execution before selecting the cut-over.
- **Source prototype:** [Five-owner retained profile](../../verification/native-source-profile.json)
  at source commit `0d7583758a2f9eadc83fd5077ec2957522cbc9ab` passes both source CI
  runs. Installed native execution has produced selected compiled products;
  terminal run evidence, original privileged tests, independent acceptance and
  per-unit packages remain open. Preserve the running build-worker overlay and
  the operator's preceding preview selection. Framework #84 owns the separately
  measured strict-SBOM overhead; its repair needs full and installed/native renewal.
- **Subsequent build-worker preview:** framework `ca604c00` passes the complete
  local regression (1,855 passed, 42 skipped) and seven installed native SBOM
  checks. The [preview record](../../verification/native-development-preview-ca604c00.json)
  binds its canonical wheel, reviewed source rebind and corrected native profile.
  All 62 source-controller checks pass on FreeBSD. The source lifecycle is
  finished with captured CLI exit 2 after 2,037.584 seconds. Compilation and
  documentation have empty stderr; original tests report 23 passes and one
  root-required skip. The lifecycle correctly refuses the unauthorized skip;
  independent acceptance, source/ports package admission and cut-over remain
  open. Framework #85 owns scoped secondary-test-user access.
- **Qualified controller renewal:** framework `d6070ba5` passes the full
  regression (1,865 passed, 42 skipped) and installed-wheel qualification. Its
  [renewal record](../../verification/native-development-preview-d6070ba5.json)
  binds the verified controller dependency wheelhouse and reviewed source
  rebind. Native dependency production completed with exit 0 in 991.19 seconds;
  the verified 37-distribution closure bootstraps on the native worker and the
  disposable guest. Installed native checks report 29 passes, one optional
  source-corpus skip and no failures. Three warm input verifications have a
  median of 9.227105 seconds versus 19.794351 seconds for the baseline; this
  is not a whole-build comparison. The guest also verifies installed module
  bytes and real Ed25519 signing. Seven isolated
  native ACL checks cover selected reads, denied unrelated/new-file access,
  denied writes, revocation and exact original ACL restoration. This backend
  probe does not implement framework grants or complete original acceptance.
  A subsequent [original-suite guest probe](../../verification/original-native-suite-guest-probe.json)
  passes all 24 reviewed cases with no skips, including privileged deallocation
  and both unprivileged cases. It transfers the retained native products and
  uses guest base tools. The failed first probe exposed default-deny inheritance
  inside writable fixtures; the second scopes writable inheritance to that
  subtree and restores all pre-existing ACLs exactly. This remains a manual
  capability probe, not installed framework grants or lifecycle admission.
- **Installed candidate renewal:** Framework `6e370033` passes the complete
  controller regression (1,912 passes, 86 skips), exact clean-commit wheel gate
  and isolated native installation with 37 verified distributions. Native module
  bytes, Standard policy, signing and SQLite match. All 24 original source cases
  pass with no skips, including both previously denied launchers. All 11
  independent acceptance observations match their declared exits and exact stream
  hashes, including the expected invalid-input failure. Cleanup succeeds, the
  prefix ACL is root-only again and no nullfs mounts remain. The retained
  local-runtime receipt is admitted and all 34 records verify. This is not a
  canonical Standard lifecycle receipt, SDK, pkg or release qualification. The
  [checkpoint](../../verification/native-development-cli-6e370033.json) preserves
  that boundary. No physical workstation selection changes.
- **Installed prefix access gap:** The preceding `587ad3f1` framework run compiles
  the reviewed source and builds its documentation, then passes 22 of 24 original
  cases. Two unprivileged launchers fail before their test bodies because the
  allocation prefix remains private mode 0700. Mount cleanup succeeds; independent
  acceptance and admission are not reached. The scoped upstream repair passes
  16 native source-level checks, including integrated receipt handling with a
  protocol-peer allocation. The renewed installed candidate now reports all 24
  original cases and all 11 independent checks passed, with successful cleanup
  and retained local-runtime admission. Canonical SDK and package admission remain open.
  [Development evidence](../../verification/native-prefix-search-development.json)
  preserves the failed command identities and distinguishes the repair probe
  from actual installed qualification.
- **Secondary access development:** [Framework PR #87](https://github.com/jordanhubbard/literate-ai/pull/87)
  now contains the numeric identity and descriptor ACL backend; full local
  regression passes (1,879 passed, 51 skipped). A live allocation-bound source
  prototype passes all 24 original cases and restores permissions and account
  state. The captured SDK has 352 directories and 28 links, so a separate
  read-only-view capability probe now supplies the selected integration direction.
  Its kernel flags, rejected writes, alias reads and cleanup pass. With the
  complete byte-verified SDK mounted readonly, all 24 original cases also pass
  with no skips, using two permission resources and two readonly/nosuid mounts.
  Original compiled programs/body, accounts and cleanup remain verified. The
  launcher is probe-generated; reviewed root/unprivileged dependency observations,
  installed lifecycle integration and receipt/package admission remain open.
  [Development evidence](../../verification/native-secondary-access-development.json)
  separates published backend code from the private source probes.
  The later local framework checkpoint `d3b8c278` passes eleven native source-level
  checks without skips in 797.989 seconds, including local orchestration,
  secondary-account access, independent acceptance, cleanup-bound admission and
  payload use after run retirement. That lifecycle fixture uses a protocol-peer
  inspector. A separate allocation-owner probe now uses fresh process and QMP
  observations of the actual supervised guest, verifies two inspections of the
  same instance and refuses insufficient lifetime with permanent revocation.
  Neither result qualifies an installed distribution or reusable provisioner.
  Source checkpoint `dcac180c844` prepares the original suite for reviewed runtime
  and product views and explicit unprivileged-user selection; 62 controller checks
  pass with four native-only skips. Its selected native profile is not yet run.
- **Historical framework evidence:** [69 native retained-project checks pass](../../verification/native-retained-acceptance.json) at checkpoint `567e0f8a4092`. Its full regression, installed-wheel qualification and public runtime/receipt integration were pending at that checkpoint. The newer runtime and source-level results above retain their separate scopes; complete native wheel-smoke and product lifecycle qualification remain open.
- **Implementation:**
  - [x] Prepare conventional editable source and ports checkouts, framework tooling and a documented operator entry point. [Native checkpoint](../../verification/operator-development.json): `/usr/src` is current at the reviewed source-fork commit, and isolated `litai-dev` validates it with the exact bound framework wheel. The stable CLI remains installed; complete lifecycle remains open.
  - [x] Deploy independent source/ports checkouts, control, objects, staging,
    packages, cache and evidence below `/usr/daemonarchy`. The
    [workspace checkpoint](../../verification/native-workspace.json) verifies the
    same exact selection on both native roles and separate ZFS storage outside
    boot environments; all eight workspace checks pass on each FreeBSD host.
  - [ ] Qualify regular upstream imports without wrapper edits throughout upstream
    source directories. The independent-Git fixture passes fetch/pin preservation;
    full native refresh and selection/cut-over acceptance remain open.
  - [x] Probe actual make targets for the original parser/utility and the LZ4 port
    in isolated outputs. The PIE library variant links correctly; default upstream
    port checks and native pkg creation pass. Preserve the first link failure.
    The original 24-case source ATF inventory now records 23 passes and one
    root-required skip; privileged and independent acceptance remain open.
    These direct-make diagnostics are not installed LitAI target qualification.
  - [x] Install the exact candidate wheel on both native roles and validate
    both reviewed projects and all five native locks in separate review checkouts.
    The [candidate checkpoint](../../verification/native-development-cli.json)
    records dependency/import smoke checks, preserved active selection and
    missing receipts. This qualifies metadata availability, not target execution.
  - [ ] Expose selected source and ports targets through the same installed
    `litai-dev` build/test/package interface; retain native make as the first
    execution bridge and compare candidate action executors honestly.
  - [ ] Designate and exercise cut-over with equivalent output/acceptance,
    clean/warm/change timings and rollback to the preceding workspace selection.
  - [ ] Admit native source and ports units, dependencies and versioned packages into the installed Literate AI lifecycle.
  - [ ] Run clean, unchanged and changed-input build/test/package/ISO workflows with isolated outputs and demonstrate installation and recovery.
- **Evidence:**
  - [x] Native checkout identities and cleanliness, installed CLI and discoverable commands are verified on the operator workstation.
  - [ ] Complete Component ownership and dependency closure, exact provenance, correct incremental invalidation, actual tests and package outputs pass.
  - [ ] Measured ISO creation and actual installation/recovery evidence match the exact source and ports selections.

### [x] TESTISO-001 — Prepare the 1.2 hardware test ISO before physical qualification

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** release assembly and source/ports integration
- **Direction:** Produce an isolated exact-input test ISO carrying the reviewed fixes before asking the operator to run hardware qualification.
- **Conclusion:** Prepare and qualify assembly independently of final release publication; physical acceptance is downstream of the test artifact.
- **Depends on:** DEBUG-001
- **1.4.1 audit (2026-10-30):** done with evidence (both boxes); closed by the audit. [Detail](release-1.4.1-audit.md#testiso-001).
- **Loader selection:** [Exact live-only EFI/Lua selection](../../verification/test-loader-selection.json)
  is prepared and hash-checked against committed source and native development
  evidence. Eight controller/native staging and selection controls pass, including
  hardlinked jail preservation and signed-payload conflict refusal. Native exact
  bundle preparation passes. Native assembly now produced `daemonarchy-1.2-test1-amd64.iso`
  (SHA256 `146d0a7127472f1d2e8c05cedc2d54e6c91c1aa0988c5cc8506b03d12fbc7aaa`).
  Actual EFI boot payload, installer sets, live kernel, embedded packages and full
  live-runtime audit pass. Disposable UEFI install/reboot qualification passed,
  including exact installed ABI/kernel and all three stock loader copies. The
  live-shutdown WITNESS lock-order warning remains an explicit known observation.
  [Artifact record](../../verification/test-iso-1.2-test1.json) binds these results.
  This explicitly requested preview uses retained original-source assembly;
  canonical native lifecycle admission and final release qualification remain open.
- **Implementation:**
  - [x] Allocate a private per-run ISO staging directory; preserve preceding artifacts; bind exact loader, kernel/world sets, jail, ports, modules and checkout selections; coordinate native dispatch with active worker ownership.
- **Evidence:**
  - [x] Retain staging isolation/refusal controls, input identities, native assembly results and ISO hash; announce readiness only after a real test artifact exists. Keep hardware and final 1.2 release obligations open.

Patched composition `23d0b678` is undergoing exact Linux wheel renewal while its
native Windows gate continues. Completed SDK/PTY guest work is retired by normal
shutdown before the original deadline; QEMU exits zero and the original disks,
prefixes and raw evidence remain retained. Wheel and subsequent native guest
renewal are serialized to preserve the 40 GiB backing-volume reserve; no cache or
evidence deletion is performed. This is resource scheduling, not a gate waiver.

The [iflib debugnet ownership correction](../../verification/iflib-debugnet-ownership-development.json)
addresses another prerequisite found during the resumable-debugger audit.
Production START changes receive allocator pointers and batching, but END leaves
them changed; the multi-list loop also repeats list zero. The original callback
fails three sanitizer controls on macOS and FreeBSD. The candidate passes exact
pointer/batching restoration across repeated sessions and every receive list.
Exact kernel/recovery renewal, ring-buffer provenance and non-panic resume remain
open; no panic-only guard is removed. Source issue #16 owns this correction.
The exact `4f46a741fb2` candidate kernel passes its clean GENERIC build in
526.747 supervised seconds with four jobs and unchanged 2400-second supervision.
All three products share build ID `0a71d6f0677d45edf987fbd288d58febd07a949a`;
build evidence and transfers reverify by hash. A new bounded private-wire pair
has handed off through the loader. Before/during/after live allocator inspection
and ordinary recovery renewal remain required.

The optional-import Windows full gate on preceding `8f1b7df6` is now terminal:
it times out in wheel qualification after 5400.328 seconds, before unit tests.
Its supervisor terminates the owned process tree and preserves all temporary
evidence. Earlier compile, lint and documentation checks passed. This is a failed
qualification, not a later-metadata or release result; inspect retained wheel
stages before another complete attempt without widening the bound.

The [live iflib recovery check](../../verification/iflib-debugnet-live-recovery-development.json)
now passes three native sessions on the exact repaired kernel: two detachments
and one abrupt client exit. Before/during/after memory reads prove allocator
restoration, cleared saved/active state and the original batching setting;
registers and reset work after peer closure. Native GDB sees 104 threads. Both
owned VMs stop normally within their original bounds. Real-NIC coverage is one
2048-byte receive list; Netdump renewal and non-panic resume remain unqualified.

The [iflib-kernel Netdump renewal](../../verification/iflib-debugnet-netdump-development.json)
passes with native panic/version/backtrace and 104-thread inspection. Independent
reconstruction from 116,400 captured data messages covers all 165,834,752 bytes
without gaps or overlap and matches the received core hash. Both bounded VMs
stop cleanly. The new ESP omits unselected modules/firmware and shares immutable
product files by verified read-only inode; retained cases are preserved. This
completes the scoped VM recovery renewal, while buffer provenance, non-panic
resume, authentication, physical NIC and final lifecycle admission stay open.

The [preserved Windows fixture diagnostic](../../verification/framework-windows-validation-diagnostic.json)
separates an 11.172-second stale-review refusal from successful initialized-project
validation in 9.187 seconds (6.206 seconds inside the operation). Manifests and
installed module bytes stay unchanged. These single ordered observations do not
identify the full gate bottleneck or qualify its wheel. Next: retain per-operation
wheel-smoke timings and investigate the expensive native stages.

The [Windows wheel timing follow-up](../../verification/framework-windows-wheel-timing-development.json)
is implemented in [framework PR #124](https://github.com/jordanhubbard/literate-ai/pull/124):
each native gate attempt selects a unique report, and completed spans replace
atomically. Partial-write integrity fails against the original writer and passes
on macOS and real Windows. Eight focused tests and driver review pass. Exact
`46c14963` now runs complete configured host lifecycle renewal under its existing
3600-second bound. Its receipt is not promoted, and final full native qualification
remains open; report files do not establish a passing gate.

### [ ] HW-002 — Diagnose MacBook installer interruption and qualify storage recovery

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** installer and diagnostics Components with native FreeBSD storage
- **Direction:** Resolve the reproduced Apple ANS2 fatal storage event before MacBook hardware acceptance for the next release.
- **Conclusion:** Package registration and progress do not establish completion; preserve the interrupted target and controller evidence, then qualify a storage correction and complete native installation and desktop acceptance.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly: the fix is in the 1.4.0 and 1.4.1 sources; closes with the fresh MacBook install's integrity record. [Detail](release-1.4.1-audit.md#hw-002).
- **Implementation:**
  - [x] Reproduce and isolate the ANS2 fatal I/O and implement a tested correction. The fault is the driver releasing command IDs before the CQ head doorbell acknowledges their completions; see daemonarchy-src PR 34 and docs/testing-macbookpro16-1-nvme-20261026.md.
  - [ ] Select the correction into the source integration branch, then repeat fresh-image installation, package integrity and hardware checks with a release kernel that contains it.
- **Evidence:**
  - [ ] 2026-10-22 physical reproduction, exact cached package recovery under four trackers, and full integrity after a forced power-off are recorded in docs/testing-macbookpro16-1-installer-20261022.md. Instrumented Navi14 tests isolate a graphics-queue initialization boundary. A 2026-10-23 FreeBSD-current review produced an isolated native-compiling NVMe candidate with upstream reset recovery, but it is not selected or hardware qualified. Storage cause, false-success explanation and complete hardware acceptance remain open.
  - [x] 2026-10-26: the ANS2 fatal status (CSTS.CFS) reproduces in seconds with raw random writes at queue depth 4 or more, on both the 1.1.1 and 1.3.1 kernels, so it is not a 1.3.1 regression. Acknowledging each completion through the CQ head doorbell before its command ID can be reused, and never repeating an unchanged doorbell write, passed 2.4M QD-8 and 4.8M QD-48 random writes, the original 3-round stress, and 5 rounds over all 1,906 cached packages, with no recovery events. The machine now boots that kernel by default. Recorded in docs/testing-macbookpro16-1-nvme-20261026.md; fresh-image installation and the false-success explanation remain open.

### [ ] HW-003 — Acquire and install required laptop firmware

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** installer and compatibility Components with native FreeBSD driver integration
- **Direction:** Support laptops that need device-specific firmware during installation, including a MacBook whose macOS installation was wiped.
- **Conclusion:** Firmware acquisition is part of installer completion when a selected built-in device requires it; a network panel cannot compensate for an unattached driver or absent firmware.
- **Depends on:** HW-001
- **1.4.1 audit (2026-10-30):** partly, blocked on hardware; the fresh MacBook install and the offline path are the evidence. [Detail](release-1.4.1-audit.md#hw-003).
- **Implementation:**
  - [ ] Identify required firmware and board configuration from the actual PCI/device and driver identity; select an online source with verifiable provenance or operator-supplied local media, including an Apple recovery-image path for BCM4364 without installed macOS.
  - [ ] Verify integrity and model match before copying into the target, retain source and digest evidence without private data, and make acquisition retryable without repeating disk partitioning or package installation.
  - [ ] Install firmware in the driver's expected target path, enable its loading at boot, and check actual device attachment, scan, association, traffic and reconnect after reboot; report a clear incomplete-device result when the driver or firmware is unavailable.
- **Evidence:**
  - [ ] Fresh physical MacBook installation proves acquisition and rebooted BCM4364 operation; offline-media and failure/retry cases pass. A private diagnostic module attaches BCM4364/4 to net80211 and returns access points on repeated physical scans using B3 firmware, `bali-HRPN-u` board data, the Apple seed footer, CLM and TxCap blobs. Earlier physical WPA2 association, DHCP and gateway traffic passed on the installed system, but the 2026-10-23 installer session lost data traffic while the driver ignored a firmware link-down event and continued reporting association. An experimental link-loss change did not pass DHCP testing and was rolled back; see docs/testing-macbookpro16-1-wifi-preview-20261022.md. Fresh-image loading, stable reconnect after reboot, maintainable driver integration and installer firmware acquisition remain open. Manually staged files do not qualify redistribution.
  - [ ] Offline acquisition candidate, controller-tested only: the MacBook firmware step reads the internal APFS disk (never mounted or written) or a second FAT/UFS stick mounted read-only, ahead of the Ethernet download. Both use the same file pins and provenance, and Apple files stay off the public ISO. Physical proof of 7-Zip APFS reads from the FreeBSD disk device and of the stick search is still required; see docs/application-note-macbookpro16-1.md.
  - [ ] An isolated signed-handoff candidate now offers Apple recovery download or local-image import in the MacBook installer menu, verifies the private stage before disk writes, records provenance in the target, and binds the four board-file hashes to both signed boot and runtime inventories. FreeBSD's existing veriexec hook allows an ordinary read of a mismatched registered file; the candidate policy patch denies that read. The pinned native policy kernel and both EFI loaders built with disposable credentials. A separate OVMF Secure Boot guest booted the patched policy kernel and reported `EAUTH` for a tampered registered firmware file; identities and limits are in docs/testing-macbookpro16-1-firmware-handoff-20261023.md. Physical firmware acquisition, stable Wi-Fi traffic, rebooted driver attachment and physical enforcement are still required. This candidate is not release qualification.

  - [ ] On October 23, a kernel-matched diagnostic module on the installed MacBook completed WPA, DHCP, 60 gateway probes and 27 access-point entries; a Wi-Fi-only route returned eight Internet probes after releasing a stale wired address. Roaming briefly dropped carrier and recovered. The installer candidate now clears a disconnected wired lease before selecting the wireless gateway; its targeted test passes on Linux and native FreeBSD. A fresh installation, packaged-driver reboot and sustained traffic remain open.

### [ ] DEBUG-002 — Preserve approved hardware-debugging sessions across reboot

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** diagnostics and installer Components
- **Direction:** Support repeated hardware bring-up cycles without deleting the previous grant or requiring fresh approval of the same agent.
- **Conclusion:** Retain private approval and host identity on installed storage; refresh runtime generation, refuse unknown keys on background resume and preserve explicit revocation.
- **Full-storage development follow-up (2026-11-30):** The [native recovery record](../testing-remote-debug-space-recovery-20261130.md) passes real 2-MiB tmpfs exhaustion, tracked approved SSH recovery, unknown-key/symlink refusal, reserve replenishment and Unpair, plus original session/lease/background tests and portable fixtures. All six commands exit 0; all 48 source/result files independently reopen on a second physical host. The failed PASS-before-timeout lease cases remain failures. Physical recovery, packaged-image integration, canonical lifecycle receipts and this work item's full acceptance remain open.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly: native fixtures pass on FreeBSD; physical unattended resume unproven; the boot resume now logs every step. [Detail](release-1.4.1-audit.md#debug-002).
- **Implementation:**
  - [ ] Implement and natively exercise durable resumption, legacy adoption, boot-console startup and explicit Unpair; verify on the physical MacBook.
  - [ ] Show the installed desktop's remote-debugging state in its menu bar while a grant or listener is active. Include whether the agent is connected, the listener address/port, and a clear path to revoke access; update promptly after reboot, disconnect and Unpair. The rescue menu is hidden once the desktop is up, so it cannot serve as the only local status display.
- **Evidence:**
  - [ ] Native real-SSH persistence, existing lifecycle and delayed-network console fixtures pass. Physical reboot retains the same agent approval and host identity; manual Resume works. One reboot resumed unattended SSH about fifteen seconds into boot, but a later boot reached the desktop with the listener inactive until manual Resume. The 60-second network retry limit is a plausible cause, not yet proven by boot timing. A retry-while-approved correction passes native console tests, including simulated readiness after 60 seconds. The watcher previously exited after its first successful listener start, leaving a later listener failure without recovery; a continuous-watch correction passes the console fixture on Linux and native FreeBSD, including simulated listener loss and explicit revocation. Neither correction has passed a fresh physical reboot yet. Desktop menu-bar status is physically visible; packaged-image integration remains pending.
  - [ ] A desktop status candidate publishes only grant, listener, connected-agent, address and port fields to a world-readable runtime file. The native real-SSH fixture passes approval, SFTP, disconnect, reboot suspension, resume and Unpair status transitions. On October 23, the updated helper and network panel were live-installed on the MacBook with the retained grant intact; the public status named both IP addresses and the listener, QML formatting passed, and the restarted desktop shell answered IPC. The operator confirmed that the visible menu shows the remote-debugging section, listener address and Unpair control. Control actions and reboot behavior still need physical checks. The installed desktop package remains 1.1.1 after its Wi-Fi setup failure.
  - [ ] The installed debugger now retains the active Wi-Fi profile and wireless parent with the root-only pairing grant. On the MacBook, a live update saved a mode-0600 profile matching the active configuration, then recreated `wlan0`, completed WPA and reacquired DHCP after a controlled wireless teardown while Ethernet and the approved listener stayed active. Public-status publication also saved the profile automatically. A full reboot over Wi-Fi awaits the packaged driver in the new ISO; the live USB still needs a durable medium for cross-reboot state.

### [ ] DEBUG-003 — Deliver bidirectional loader, mountroot and panic network debugging for 1.4

- **GitHub issue:** [#33](https://github.com/jordanhubbard/daemonarchy/issues/33), [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from 1.4.0 on 2026-11-04); source [#21](https://github.com/jordanhubbard/daemonarchy-src/issues/21), still in the daemonarchy-src 1.4.0 milestone.
- **Release scope:** [Current 1.4 plan](release-1.4.0.md) supersedes the [earlier 1.3.2 plan](release-1.3.2.md). Preserve the published 1.3.1 ISO, tags, feeds, signing material, source and native evidence. Historical product #27 closed after prerequisites merged; complete-feature acceptance remains open here.
- **Priority:** P0
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. The published 1.5.0 image has the trace foundations, but loader, mountroot and panic control did not pass the complete native and physical matrix; see [its release limits](../release-1.5.0.md#what-is-not-done-and-why).
- **Owner:** diagnostics, owned FreeBSD source and release integration
- **Direction:** Provide explicitly enabled plain wired console control without SSH, a new key or pairing from boot blocks/loader through a forced `mountroot>` prompt, early startup and deliberate panic. Include kernel/module selection, variables and Lua, bounded polled bidirectional transport, retained last-stage output after reset and orderly native-NIC takeover.
- **Conclusion:** A preloaded NIC kernel module does not supply loader networking or establish the early transport. Loader-only output, inventory and initialized-driver NetGDB do not satisfy the MSI reset use case.
- **Depends on:** DEBUG-001 prerequisites; actual hardware reports for physical NIC/backend admission. Loader, VM mountroot and panic work proceed independently of the MSI report. Firmware SNP must never be called after `ExitBootServices`.
- **1.4.1 audit (2026-10-30):** not started beyond foundations, blocked on hardware; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#debug-003).
- **Preflight evidence:** Existing [inventory](../../verification/earlynet-131-inventory-development.json) and [USB report persistence](../../verification/earlynet-usb-report-development.json) retain their original scope and hashes. Neither captures kernel logs.
- **Native VM progress:** The [October 26 native run](1.4-coverage-ledger.md#october-26-native-debug-003-run) passed 8 of 10 bhyve cases on source `4bfe2344af74`. The [rerun on source `fd259a1787ab`](../testing-1.4-network-debug-20261026.md) (merged source PR #33) then passed the three open cases on their first attempt: `d1-loader-ops` with a TFTP `net0:/kernel` load, `d3-handoff-vtnet` with the rootconf marker, and the two-NIC `d3-early-em` with a pre-driver panic and DDB over the e1000 early transport. These are VM backends only. Physical NICs, the MSI built-in NIC, anything before `SI_SUB_KMEM`, downloaded module selection and release acceptance stay open, and the passing cases from the first run have not been repeated on the new build.
- **Implementation:**
  - [ ] Specify protocol/CLI and implement plain-mode activation, remote commands, variables and local Stop/recovery.
  - [ ] Implement bounded direct UDP staging, TFTP pulls, disk/staged kernel/module boot and downloaded Lua execution through standard loader APIs.
  - [ ] Identify the actual NIC/backend from retained reports, implement kernel-owned polled transport and loader handoff, and exercise remote input/output at a forced `mountroot>` prompt.
  - [ ] Qualify deliberate pre-driver/later panic, hard-reset retention, normal boot, transport faults and safe native-driver takeover; package the controller and separate 1.4 diagnostic image in isolated output roots.
- **Evidence:**
  - [ ] Complete the plan's native/UEFI loader, boot-block, forced-mountroot, panic, disk-boot, fault and recovery matrix with exact artifact identities and the earliest covered stage stated honestly.
  - [ ] Retain independent pre-driver panic/reset captures, successful normal boot and actual MSI built-in-NIC evidence.
- **Reset-surviving boot trace (MSI):** The MSI's RTL8125 has no early kernel backend, so a [hardware trace stick](../boottrace.md) records each SYSINIT, device probe/attach, config hook, mountroot and panic in the UEFI variable `DaemonarchyBootTrace` before the step runs (opt-in `debug.boottrace=1`; coarse by default within a `QueryVariableInfo` byte budget, `debug.boottrace.from=N` zooms in). The loader files each boot's trace on the stick's `DATRACE` partition and boots the next queued experiment unattended; `tools/windows/read-boottrace.ps1` is the Windows fallback. The loader change also accepts UNDI 3.1 ROMs reporting minor version 0x10 (the MSI's RTL8125). The [first MSI run](../testing-1.4-boottrace-20261027.md#first-physical-run-msi-raider-18-hx-ai-ami-e1824ims317) proved the loop on AMI E1824IMS.317 but found only 55 KiB of NVRAM free; 64-byte breadcrumbs and an 8–16 KiB reserve now fit about 250 steps from `SI_SUB_CONFIGURE` in that space (QEMU with a store filled to 52 KiB). The dedicated image is tracked as DEBUG-004. Preserve controller logs on loss; do not repeat exhausted ACPI/SMP/panic tunable comparisons or infer a reset cause from silence.

### [ ] ARCH-001 — Add aarch64 as a second supported architecture for 1.4.0

- **GitHub issue:** [#62](https://github.com/jordanhubbard/daemonarchy/issues/62), [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from 1.4.0 on 2026-11-04).
- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** release integration, owned FreeBSD source and ports, installer and desktop packaging
- **Direction:** Build, package, install and boot Daemonarchy for aarch64 alongside amd64 from the same selected source, ports, desktop and compatibility revisions. Use virtual machines as the qualifying test bed now; enlist Apple M1-M4 laptops as test machines only after the virtualized image passes its matrix.
- **Conclusion:** Each architecture keeps its own artifacts, feeds, timings and evidence; amd64 results never qualify aarch64. Virtualized acceptance qualifies only virtualized operation, and a laptop result is scoped to its exact model and execution mode (hosted VM or bare metal).
- **Depends on:** PERF-002, DEBUG-003
- **Implementation:**
  - [x] Inventory aarch64 build, ABI and package gaps in the selected source and ports closure, and add aarch64 as a typed variant in the release input graph. The read-only [aarch64 inventory](../aarch64.md) lists the blocking gaps: the desktop closure (Hyprland, Chromium, `mise`, `edk2@bhyve`), no aarch64 DRM KMS, amd64-only source build tooling and diagnostic kernel, and the loader entropy fallback. The release graph keys every unit on one [architecture variant](../release-input-graph.md#architecture-variants). The product build, installer and release asset check are architecture-aware without a native aarch64 run.
  - [ ] Build world, kernel, signed aarch64 package feeds and an aarch64 UEFI installer image under the same LitAI custody, cache and graph rules as amd64. Native progress, outside LitAI custody so far: world and the GENERIC kernel are built at `d63d77f4`, and `poudriere testport` of `x11-wm/hyprland` passed with ports#28 at ports `3e782916` ([record](../aarch64.md#worker-record-native-kernel-jail-and-hyprland-2026-10-26)). A native bulk of the image package closure then built 580 packages and fetched 463. One failed: `x11-themes/aether`, whose npm cache has no FreeBSD arm64 bindings. It used [ports#30](https://github.com/jordanhubbard/daemonarchy-ports/pull/30), which drops `chromium` and `aether` on aarch64 and is still open. From that bulk came an unsigned development feed (360 payloads) and an unsigned `daemonarchy-1.3.1-aarch64-dev.iso` (`6d6f1fe3…`), built by the unmodified `build-iso.sh` from `d63d77f4` release sets. The ISO boots under QEMU/EDK2 to the installer menu ([record](../aarch64.md#worker-record-native-bulk-unsigned-feed-and-uefi-iso-2026-10-27)). No signed or published feed or image exists, and nothing here is under LitAI custody.
  - **1.4.1 staging (2026-10-30):** the chain now exists at the 1.4.1 base and is staged, not published ([record](../aarch64.md#worker-record-aarch64-staging-at-the-post-14-base-2026-10-30)). Sets at `daemonarchy-src` `303b3646270f` (8 minutes, incremental); ports at `daemonarchy-ports` `0e8fb88350c7` (the amd64 `main` pin lacks the aarch64 fixes); a bulk that built 12 of 13 packages (`x11-themes/aether` still fails); a signed application feed (496 payloads), a signed checkout feed and a signed closure shard (552 upstream packages, 3.26 GB); and `daemonarchy-1.4.1-aarch64.iso`. The first aarch64 install ran to completion under QEMU with HVF and the installed system booted: 23 checks passed and 2 failed as expected (no KMS driver for SDDM; the public feed is unpublished). It found and fixed two installer defects: `chromium` was selected where no package exists ([#167](https://github.com/jordanhubbard/daemonarchy/pull/167)), and `parallel-fetch` crashed on the live image's Python without sqlite3 ([#176](https://github.com/jordanhubbard/daemonarchy/pull/176), which also affected amd64). Remaining: operator approval to publish the feeds, a release image built with the closure mirror gate and tested against the public URLs, a KMS driver for virtio-gpu, and the virtualized matrix.
  - [ ] Install the initial aarch64 worker: a FreeBSD arm64 VMware guest on an Apple silicon Mac from the operator-supplied, checksum-verified arm64 `dvd1` ISO; admit it as the native aarch64 build host and first test target. The [bring-up plan](../aarch64.md#worker-bring-up-freebsd-arm64-under-vmware-on-apple-silicon) gives sizing, the 15.1-RELEASE `dvd1` to selected-16 step and the separate test guests. The guest is installed from 15.1, and a verified 16.0-CURRENT snapshot (20261019, `041802b362aa`) is staged and activated in boot environment `be16`, with 15.1 kept for rollback ([record](../aarch64.md#worker-record-151-to-160-current-in-a-boot-environment-2026-10-26)). The guest now runs the native GENERIC kernel built at `d63d77f4`, from be16 alone; 15.1 is gone. Its `16aarch64` jail was built from the same source ([record](../aarch64.md#worker-record-native-kernel-jail-and-hyprland-2026-10-26)). It passes the `native/worker-template.json` checks. Release-graph admission is still to be defined: `native/inspect-worker-allocation.py` serves only QEMU-supervised workers. The 200G disk is below the 400 GiB sizing.
  - [ ] Run install, boot, upgrade, rollback, desktop and network-debug cases in separate aarch64 VMware guests.
  - [ ] After the virtualized matrix passes, enlist M1-M4 Mac laptops for the execution modes they can actually support, recording model, firmware and mode.
- **Evidence:**
  - [ ] Native aarch64 build, package, signature and ISO records with exact artifact identities, separate from amd64.
  - [ ] Retained aarch64 VM install/boot/upgrade/rollback/desktop/debug matrix results, failures included.
  - [ ] Scoped per-model Apple silicon laptop records, if and when enlisted, with any unsupported mode stated honestly.

### [ ] SPARK-001 — Boot, install and run the desktop on the NVIDIA RTX Spark laptop

- **GitHub issue:** [#291](https://github.com/jordanhubbard/daemonarchy/issues/291), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** Owned FreeBSD arm64 source and release integration
- **Direction:** Deliver a native installed desktop on the NVIDIA RTX Spark laptop, with all usable firmware-enabled CPUs.
- **Conclusion:** The four-CPU physical control reaches init and the durable collector preserved seven files. Broad sysctl enumeration timed out; ACPI was the last started probe. The CPU4 cause and the laptop enabled-core topology remain unresolved; the detailed research separates facts from candidate causes.
- **Depends on:** ARM-002, ARM-003
- **Implementation:**
  - [ ] Discovery: Start from the four-CPU physical baseline and capture the laptop MADT enabled flags, MPIDRs, MIDRs, PPTT, IORT and firmware. Resolve its 18-core marketing versus 20 ACPI-entry discrepancy without importing the DGX count.
  - [ ] Discovery: Compare Linux and FreeBSD PSCI conduit/function width, context zero versus logical ID, physical entry address, EL/cache/translation state and startup order. Establish a persistent pre-call and return checkpoint before trying the next full-core boot.
  - [ ] Run one-variable experiments with a known-good four-CPU control; instrument already-online CPUs to distinguish a non-returning firmware call from a late secondary fault or first-idle failure. A context-zero test needs a matching secondary identification path.
  - [ ] Independently implement and validate required Cortex-X925 4193781 TLBI completion handling (Linux config 4118414), and audit A725/X925 speculative-SSBS errata. Match MIDRs and all BSD TLB paths; do not call these the proven CPU4 cause.
  - [ ] Repair the identified CPU, NUMA, firmware mapping or driver defect; upstream a minimal BSD change. Qualify SMMUv3/DMA, NVMe, MT7925, display, input and installed boot rather than stopping at a four-core workaround.
- **Evidence:**
  - [ ] All firmware-enabled usable cores pass cold/warm boot, concurrent load, TLB/mmap/fork stress and idle transitions; core count is bound to the laptop tables.
  - [ ] Exact release media installs to selected NVMe, preserves unrelated data, boots the desktop, and passes real Wi-Fi/network traffic and the shared ARM acceptance matrix. A reduced-core fallback remains a limitation until explicitly accepted.

### [ ] LIVE-001 — Offer a live desktop from the installer media without touching the disk

- **December 4 layout repair batch (host and native process controls pass; new media pending):** fix the observed 624px live-installer clipping when Foot tiles alongside it. One owner covers `live-installer` and native GTK layout regression controls. Preserve every page, disk confirmation and backend request. Exit requires reachable navigation and sound controls, scrollable oversized page content at narrow/short sizes, and unchanged logic checks. Freeze the implementation before native qualification; PR #450 documentation authority remains unchanged pending its separate review. Consolidated defect: the shared footer and stack minimum exceed the assigned tile. Host GTK controls exercise all eight pages at 624x420, 480x300 and 900x640, plus bidirectional oversized-page scrolling; both unchanged-baseline controls fail and both repaired controls pass. Original 21 logic cases pass. See [the scoped layout record](../../verification/live-installer-layout-development-20261204.json). Native FreeBSD/Hyprland now also passes the observed 624x384 tile, mouse-wheel scrolling to the lower account fields, two actual Foot launches and normal full-width restoration. All 37 local workflow blocks pass on `b59654d1`; the 209-member source/workflow/native packet is independently verified on both physical readers, with initial harness and observer failures retained. The exact repaired process is qualified on the earlier media; no new image is qualified. Original full-frame captures: [terminal and installer](../demos/live-installer-layout-20261204/terminal-and-installer.png), [short scrolled account form](../demos/live-installer-layout-20261204/short-tile-scrolled-account.png), [restored account form](../demos/live-installer-layout-20261204/restored-account.png). Full installation, Pi4 and release acceptance remain open.

- **GitHub issue:** [#67](https://github.com/jordanhubbard/daemonarchy/issues/67), [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from 1.4.0 on 2026-11-04).
- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** installer, live image and desktop packaging
- **Direction:** Add a boot option that starts a minimal Daemonarchy desktop entirely from the ISO and RAM, matching what the FreeBSD installer media already offers. It must show whether the desktop boots on the target hardware and provide enough application surface to run the complete installation graphically instead of on the TUI.
- **Conclusion:** The live set is deliberately minimal: compositor, terminal and a graphical installer front-end over the existing install engine and configuration file, not the full application set. The read-only ISO root is made usable without unionfs: /etc, /usr/local/etc, /root and /home are copied into tmpfs at boot, and GPU payloads are added only on tmpfs layers mounted with -o union, which can add files but never replace ISO files. A unionfs probe over the ISO's /etc stopped a FreeBSD 16-CURRENT host during pw's password database rename (crash dump pending), so unionfs is not used. GPU modules come from the ISO repository, so no network is required. Nothing is written to any disk until the operator starts an installation, and a failed desktop start falls back to the TUI installer. The live account has passwordless sudo: the operator decided on 2026-10-26 that a live demo and installer controlled entirely by the person at the keyboard is not a server install, so no password prompt is needed.
- **Depends on:** PERF-002
- **1.4.1 audit (2026-10-30):** partly: shipped in 1.4.0; the exact-image run with disk digests is a mastering step. [Detail](release-1.4.1-audit.md#live-001).
- **Implementation:**
  - [ ] Install a minimal live desktop package set into the image at build time and move the 2 GiB budget from the raw ISO to the published .xz asset. The .xz budget is in place (#70); the live set, trim and package checks are in draft PR #74 and await a native image build.
  - [ ] Add a loader menu entry and live rc path: tmpfs copies of /etc, /usr/local/etc, /root and /home, GPU module selection from the ISO repository, an unprivileged live user and automatic desktop start with fallback to the TUI installer.
  - [ ] Provide a graphical installer front-end that writes the same install configuration and renders the installer's @@progress stream.
  - [ ] Keep pool import, disk swap and every disk write disabled on the live path until an installation is confirmed.
  - Controller implementation and stub tests for the remaining items are in draft PR #74; none is checked until exact-image native evidence exists.
  - First native preview ([record](../testing-1.4-live-desktop-20261026.md)): raw ISO 3,504,902,144 bytes, `.xz` 1,573,059,812 bytes; the runtime audit passed; under bhyve the live boot, the no-supported-GPU fallback and the TUI default left the target disk unchanged. Desktop rendering, the graphical installation and the compositor-failure branch need QEMU/VirGL.
  - QEMU/VirGL on madmax ([record](../testing-1.4-live-desktop-virgl-20261027.md)): live1 fell back because of a module-extraction defect. Rebuilt live2 (`358b16b`) rendered Hyprland and the graphical installer, passed the forced compositor-failure fallback and network-page parity, left the target unchanged in every live boot, and completed a graphical whole-disk install that boots to the installed desktop. Operator ruling: firmware without a SecureBoot variable counts as Secure Boot off; `secureboot_detect_enforcement` now says so instead of refusing, and an unknown value is still refused (`tests/secureboot-options.sh`).
  - live4 development candidate ([record](../testing-1.4-live4-20261027.md)): under bhyve the live boot by menu entry 2 and the TUI default left the target unchanged, as in live1 to live3. **`T` no longer selects the live desktop:** src#35's "Boot Trace" entry also aliases `t`/`T`, and the menu runs the Boot Trace entry. One of the two aliases must change.
  - live5 candidate ([record](../testing-1.4-live5-20261028.md)): **`T` selects the live desktop again** (src#41 moved Boot trace to `i`). Under bhyve the TUI default and the live boot by `T` left the target unchanged, and the live boot fell back to the TUI without a supported GPU. A full unattended bhyve install passed. On the installed system the bhyve framebuffer has no DRM driver, so #107's path held: the `nodriver` marker was present, SDDM stayed off and the rescue log gave the reason. The rescue menu clears the reason from `ttyv0` within about 15 s. The installed system also has `daemonarchy_clock` (#106) with its `cron.d` entry.
- **Evidence:**
  - [ ] Exact-image VM runs reaching the live desktop and completing a graphical installation, with before/after disk digests proving the live path wrote nothing until install.
  - [ ] Fallback to the TUI installer when the compositor cannot start, and the TUI installer default unchanged.
  - [ ] Scoped physical live-desktop records per tested machine, including the MacBookPro16,1.

### [ ] NET-001 — Make the installer network bring-up proactive and robust

- **GitHub issue:** [#80](https://github.com/jordanhubbard/daemonarchy/issues/80), [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4) (moved from 1.4.0 on 2026-11-04).
- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** installer, live image and unattended install
- **Direction:** Before any disk change, find every wired, USB-tethering and wireless adapter (including devices still waiting for firmware), probe all wired ports for DHCP concurrently with bounded timeouts, choose the primary connection, prove DNS with direct lookups (DHCP servers, then Cloudflare, Google and Quad9, then a user server that must answer), make the clock usable, load missing firmware, and bring up Wi-Fi; Wi-Fi first when no cable works.
- **Conclusion:** One shared pipeline (network-bringup) serves the text configurator, the live graphical installer and unattended CIDATA installs. DNS is proven by a record lookup sent to the server, never by ICMP. A usable clock is no earlier than the image build and inside the signing certificate validity; network time is tried before the manual clock. Every step is bounded, retryable, reported in plain language and logged; unattended installs honor net_* answers and fail with a clear message instead of prompting.
- **Depends on:** none
- **1.4.1 audit (2026-10-30):** partly: implementation and tests pass; the exact-image matrix and the MacBook Wi-Fi-first run are open. [Detail](release-1.4.1-audit.md#net-001).
- **Implementation:**
  - [ ] Shared `network-bringup` library and step runner (discover, dhcp, dns, clock, firmware, wifi-prepare, Wi-Fi join), sourced by the configurator and run by `launch` for CIDATA installs; the configurator's network screen shows its findings and offers a primary override, a DNS server entry and a rerun. Verified DNS that replaced broken DHCP DNS is pinned on the installed system with `supersede domain-name-servers`. Code-level only: `tests/network-bringup.sh` exercises every step against shimmed FreeBSD commands in hosted CI.
  - [ ] The live desktop's graphical backend (LIVE-001) calls the same steps instead of its own DHCP and Wi-Fi commands.
  - [x] The Apple T2 internal link is not a network adapter. On T2 Macs (MacBookPro16,1) bridgeOS appears as `cdce(4)` on USB `05ac:8233` (`Apple T2 Controller`, fixed MAC `ac:de:48:00:11:22`) with a `ueN` interface that always has a link and never a DHCP server; the T2's own services, Touch ID's BiometricKit among them, answer on IPv6 link-local there (the T2 is `fe80::aede:48ff:fe33:4455`). Discovery recognizes it by `net.ue.N.%parent` and that cdce's USB vendor and product (the number varies with attach order; the MAC is only a logged cross-check), leaves it out of the adapter list, DHCP probes, primary choice and DNS, stops any boot-time dhclient on it, removes IPv4 and brings it up `inet6 -ifdisabled auto_linklocal`, and says so in the discovery report. Code-level only: `tests/network-bringup.sh` covers a T2 link that attached as `ue1` beside a USB Ethernet `ue0` and an Apple iPhone tethering `cdce`, and an unexpected MAC.
- **Evidence:**
  - [ ] Exact-image VM matrix: several NICs with only one offering DHCP, DHCP DNS broken, public DNS blocked with a user resolver, ICMP blocked, a wrong clock fixed by NTP and then by hand, and an unattended CIDATA run, with the retained network-check logs.
  - [ ] The MacBookPro16,1 BCM4364 path on physical hardware: offline firmware first, Wi-Fi-first ordering with no cable, then DNS and clock over Wi-Fi.

### [ ] DEBUG-004 — Ship a hardware bring-up trace image for developers and agentic researchers

- **Priority:** P1
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** diagnostics, owned FreeBSD source and release integration
- **Direction:** Master a separate hardware bring-up / trace image (daemonarchy-hwtrace-VERSION-amd64.img) beside the install/live ISO: boottrace kernel and modules, the boottrace loader with the unattended experiment cycle as its only behaviour, /boot/d presets, a rescue root that saves dmesg/sysctl/pciconf/devinfo/acpidump to DATRACE when a boot reaches init, and the DATRACE queue/trace partition.
- **Conclusion:** Unattended cycling cannot coexist with the install ISO's interactive menu, so the trace loop is its own image type; the standard ISO keeps at most the interactive single traced boot.
- **Depends on:** DEBUG-003
- **1.4.1 audit (2026-10-30):** partly; a developer tool; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#debug-004).
- **Implementation:**
  - [ ] build-hwtrace-image.sh on the FreeBSD builder; tools/boottrace/stick.py for queues and traces; release-asset handling when published
  - `daemonarchy-hwtrace-1.4.0-dev3-amd64.img` (`f4aec0e6…`, unsigned) was built by main's `build-hwtrace-image.sh` from the live4 ISO and that ISO's kernel and loader (daemonarchy-src `74f81f1949d5`). Its serial copy under QEMU/OVMF filed a `configure_first` hang as INCOMPLETE and a normal boot to init with DUMPS, then stopped ([record](../testing-1.4-live4-20261027.md)).
  - `daemonarchy-hwtrace-1.4.0-dev6-amd64.img` (`be39683c…`, unsigned, empty queue) was built by main's `build-hwtrace-image.sh` from the live5 ISO and its kernel and loader (daemonarchy-src `b582921ee928`, including the raw-block writes). Its serial copy under QEMU/OVMF filed a `configure_first` hang as INCOMPLETE and a normal boot to init with DUMPS through `SLOTS.MAP`, then stopped ([record](../testing-1.4-live5-20261028.md)).
  - 1.5.0 network hand-over ([record](../testing-1.5-trace-mvp-20261031.md)): a boot that reaches init brings up wired DHCP, starts sshd on 2222 for the key on the stick (`KEYS/authorized_keys`), records the address on DATRACE and holds for a bounded time before the loop continues. Passes four QEMU/OVMF scenarios; not yet run on hardware.
- **Evidence:**
  - [ ] QEMU/OVMF multi-boot checks with a crowded NVRAM store; physical MSI Raider iterations

### [ ] GPU-001 — Qualify cross-vendor GPU diagnostics and a Daemonarchy showcase

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** desktop and physical hardware qualification
- **Direction:** Add glmark2 diagnostics and a visually impressive Daemonarchy showcase with exact renderer evidence on AMD, NVIDIA and the Intel MacBook under FreeBSD.
- **Conclusion:** Planned 1.4 work; software fallback is diagnostic only and physical GPU qualification remains pending.
- **Depends on:** LIVE-001
- **1.4.1 audit (2026-10-30):** partly: daemonarchy-gpu-report added with real MSI evidence; frame times and the AMD and MacBook runs are open. [Detail](release-1.4.1-audit.md#gpu-001).
- **Release / tracking:** [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4); [issue #101](https://github.com/jordanhubbard/daemonarchy/issues/101); acceptance row A18. DEBUG-003 remains P0.
- **Implementation:**
  - [ ] Select retained packages where possible; record renderer/vendor/driver/API and measured FPS/frame times; SuperTuxKart is an optional existing alternative.
  - [ ] Identify the actual selected GPU on hybrid hardware; retain exact-image/package identities and settings. Software fallback never qualifies acceleration.
- **Evidence:**
  - [ ] Pending exact-image AMD, NVIDIA and Intel MacBook physical FreeBSD checks, explicit software-fallback classification and retained logs/visual evidence.

### [ ] NET-002 — Boot with the first usable connected interface without waiting for disconnected Ethernet

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **Owner:** installed-system networking and compatibility integration
- **Direction:** Trace installed boot separately from installer NET-001; skip missing/no-carrier interfaces and race bounded candidate DHCP safely.
- **Conclusion:** Source-level diagnosis (FreeBSD 16 `libexec/rc`, `sbin/devd`, `sbin/dhclient`; not yet a timestamped trace from an installed machine): with the installed `ifconfig_DEFAULT="DHCP"`, rc.d/netif only brings ports up and devd(8) starts `dhclient` on each `LINK_UP`. devd runs actions one at a time, and a foreground dhclient on a port with a link but no DHCP server (the MacBookPro16,1 `ue0` case, which on 2026-10-28 proved to be the T2 controller's internal USB link rather than an Ethernet port; see below) keeps sending DISCOVERs for its 60-second `timeout` before it backgrounds, so later `LINK_UP` events, such as `wlan0` associating, wait behind it. Meanwhile rc.d/defaultroute waits up to `defaultroute_delay` (30 s) because a DHCP port has a carrier but no default route exists. A port with no carrier costs at most `defaultroute_carrier_delay` (5 s); an absent port costs nothing. Separately, each dhclient-script adds a default route if none exists and rewrites resolv.conf, so concurrent leases publish in arrival order with no ownership. `ntpd -g` (`ntpd_sync_on_start`) and `netwait` (disabled) do not block boot. Implemented at code level (installer + `daemonarchy-netselect`); exact-image and physical timing evidence is pending, and no speedup is claimed yet.
- **Depends on:** NET-001 (shared installer semantics; installed-boot diagnosis is a separate boundary).
- **1.4.1 audit (2026-10-30):** partly (4 of 6); boot-time evidence from the fresh installs is open. [Detail](release-1.4.1-audit.md#net-002).
- **Release / tracking:** [1.5.1 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/4); [issue #102](https://github.com/jordanhubbard/daemonarchy/issues/102), related to [#80](https://github.com/jordanhubbard/daemonarchy/issues/80); acceptance row A19. DEBUG-003 remains P0.
- **Implementation:**
  - [x] First usable connected interface wins; serialize route/DNS publication, bound offline boot and retain failed-candidate diagnostics. DHCP and Wi-Fi installs add `background_dhclient="YES"` (no dhclient holds devd or rc), and the dhclient enter/exit hooks hand every lease result to `/usr/local/libexec/daemonarchy-netselect`, the only publisher of the default route and `/etc/resolv.conf`. It checks each lease outside its lock (gateway by ARP after one ping, as NET-001; DNS by a direct `drill` from the lease address, where any rcode proves the server reachable, so no ICMP or public endpoint is required), then under `lockf` records it and elects: class 3 (gateway + DNS) > 2 (gateway) > 1 (lease only); the first interface at the best class keeps ownership, only a strictly better class replaces it, and a devd `LINK_DOWN` or an ended lease fails over at once. Losers keep their address and background dhclient for late-link recovery but never publish. Static installs are unchanged, and a default route DHCP does not manage is left alone. Timestamped events with seconds since boot, the first-usable time and failed candidates are logged to `/var/log/daemonarchy-net.log`; `daemonarchy-netselect status` shows the per-boot state. Code-level only: `tests/installed-boot-network.sh` runs in hosted CI against shimmed FreeBSD commands (with real `timeout` and `flock`) and, when `DHCLIENT_SCRIPT` names FreeBSD's dhclient-script, the hooks inside the real script.
  - [x] The MacBookPro16,1 `ue0` is the Apple T2 internal link (`cdce0: <Apple Inc. Apple T2 Controller>` on USB `05ac:8233`, MAC `ac:de:48:00:11:22`), not Ethernet: it has a link, never a DHCP server, and carries the T2's IPv6 link-local services (Touch ID, HW-004). Every install now adds `/usr/local/libexec/daemonarchy-t2link`, a devd `attach` rule keyed on `cdce` with vendor `0x05ac` and product `0x8233` (never on an interface name), and `/usr/local/etc/rc.conf.d/network/daemonarchy-t2link`, which `load_rc_config network` sources so that, whatever its `ueN` number, the link gets `ifconfig_ueN="up"` and `ifconfig_ueN_ipv6="inet6 -ifdisabled auto_linklocal"`: `ifconfig_DEFAULT="DHCP"` no longer starts dhclient there, neither from rc.d/netif nor from devd's `LINK_UP` rule. The attach action stops any dhclient on the link, removes IPv4 and enables IPv6 link-local. `daemonarchy-netselect` ignores any lease reported for the link, drops an old candidate record for it, never elects it, and `status` reports it. `tests/installed-boot-network.sh` covers detection with the T2 at `ue1`, the rc.conf.d fragment against network.subr's `ifconfig_IF`/`ifconfig_DEFAULT` lookup, the devd rule, the attach action (dhclient, IPv4, IPv6, other interfaces untouched, no interface appearing, unexpected MAC) and netselect exclusion and status.
  - [x] Declared budgets: a candidate check takes at most 3 s (ping 1 s, then concurrent DNS queries 2 s each, at most 3 servers); boot waits at most 10 s for the first owner (`defaultroute_delay="10"`) and 5 s when no DHCP port has a carrier (`defaultroute_carrier_delay="5"`), so a fully offline boot waits at most 10 s; a late lease or link is used after login without blocking boot. A lock wait is bounded at 15 s.
  - [ ] Retain timestamped installed rc/DHCP traces from the exact image and prove offline boot meets its budget.
- **Evidence:**
  - [ ] Pending exact-image multi-NIC, absent/no-carrier Ethernet, Wi-Fi-only, late link, competing DHCP and offline boot timing tests, with boot-to-usable times against the 1.3.1 baseline. No VM or physical run has exercised the netselect change; the MacBookPro16,1 boot still needs a physical run.
  - [x] 2026-10-28, MacBookPro16,1 (installed 1.3.1 with the T2 NVMe kernel, no reboot): with the files from this change installed by hand, `daemonarchy-t2link is` accepted `ue0` (`cdce0`, USB `05ac:8233`) and rejected the USB Ethernet `ue1` (`axe0`, `05ac:1402`); FreeBSD's own `network.subr` then reported `dhcpif ue0` false with `ifconfig_getargs ue0` = `up` and the IPv6 arguments `inet6 -ifdisabled auto_linklocal`, while `ue1` and `wlan0` kept DHCP; `service dhclient quietstart ue0` (devd's `LINK_UP` action) exited 1 without starting a client; `daemonarchy-t2link configure ue0` stopped the boot-time dhclient on `ue0` only and brought up `fe80::aede:48ff:fe00:1122%ue0`; the T2 answered at `fe80::aede:48ff:fe33:4455%ue0`; `daemonarchy-netselect status` showed `owner: none` and the T2 line. `ue1` kept its lease, route and the SSH session throughout. Not yet exercised: the devd `attach` rule firing on a real attach (cdce was not detached) and a boot with the files in place.

### [ ] HW-004 — T2 Touch ID login through fprintd

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. The 1.5.0 image does not provide Touch ID login; transport testing on a Mac without enrolled fingers cannot qualify PAM, SDDM or hyprlock.
- **Owner:** MacBook hardware support: security/t2-touchid port, installed-system networking (daemonarchy-t2link) and PAM integration
- **Direction:** Let a MacBookPro16,1 (and other Apple T2 Macs) accept a macOS-enrolled finger for login, sudo, SDDM and hyprlock through stock fprintd and pam_fprintd, using KaiT2en's t2-touchid bridge over the T2 internal link's IPv6 link-local BiometricKit service and libfprint's virtual storage device.
- **Conclusion:** Transport works on FreeBSD: on 2026-10-28 the security/t2-touchid package (KaiT2en commit 16b58080ebc8, [ports PR #33](https://github.com/jordanhubbard/daemonarchy-ports/pull/33)), started by hand on the MacBookPro16,1, found ue0 by USB 05ac:8233, reached the T2 at fe80::aede:48ff:fe33:4455%ue0, opened BiometricKit (RemoteXPC port 59602 advertised it on 49166; sensor reset, readiness and FDR calibration load in 4-8 s, the first attempt after idle twice timing out with EAGAIN before a retry succeeded), and the Secure Enclave answered for macOS uids 501-503: SKS_LOCK_STATE 0x15, PROVISIONING_STATE 5, USER_IDENTITIES empty, GET_FREE_IDENTITY_COUNT 0, REQUEST_MAX_IDENTITY_COUNT 5, GET_ENABLED_FOR_UNLOCK 0; the daemon found no enrolled finger in uids 501-520. That is the expected locked or empty inventory: this MacBook has no macOS. Login by finger requires fingers enrolled under macOS (the bridge never enrolls, it only binds a SEP identity to a FreeBSD account) and the before-first-unlock gate: the SEP keeps its biometric keybag locked, and reports an empty inventory, until the macOS account password has unlocked it once since the T2 last powered on. The daemon was left stopped and not enabled; PAM, SDDM and the lock screen are unchanged. The enabling procedure in docs/application-note-macbookpro16-1.md is untested end to end.
- **Depends on:** NET-002
- **1.4.1 audit (2026-10-30):** not in the image, blocked on hardware; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#hw-004).
- **Implementation:**
  - [ ] security/t2-touchid in daemonarchy-ports pins upstream 16b58080ebc8542d7b11486a45722350f277ed33 (GPL-3.0-or-later with the 7(b) attribution term, LICENSE installed) and patches it for FreeBSD: libinput Esc monitoring is Linux-only (dropped elsewhere; a prompt ends on a match or the 10 s window), /sys and ip(8) discovery become net.ue/dev.cdce sysctls and ndp(8), /proc/net/if_inet6 becomes ifconfig inet6, /proc/net/unix becomes sockstat -luw, SO_BINDTODEVICE is Linux-only (the link-local scope id selects the interface); the systemd units become rc.d t2_touchid (t2_touchid_enable=NO by default), which also runs fprintd with FP_VIRTUAL_DEVICE_STORAGE and --no-timeout because D-Bus activation cannot pass the variable; libfprint gains a default-on VIRTUAL option (-Ddrivers=all) so the virtual_device_storage driver exists. The product side (daemonarchy-t2link, NET-001/NET-002) keeps the T2 link IPv6 link-local only with no DHCP.
- **Evidence:**
  - [ ] 2026-10-28 MacBookPro16,1 transport test with the package installed and the daemon run by hand (application note, Touch ID section); amd64 poudriere build of security/t2-touchid, security/libfprint and security/fprintd on the fast builder. Pending: a Mac with macOS-enrolled fingers and an unlocked SEP, fprintd-list/fprintd-verify through the virtual device, then PAM for login, sudo, SDDM and hyprlock, suspend/resume and T2 power-loss behavior.

### [ ] WORKER-001 — Run long builds on durable SSH-controlled remote workers

- **Priority:** P1 for 1.4.0
- **Release:** 1.4.1 (carried over; not claimed done by 1.4.0)
- **Owner:** remote worker (tools/worker), its release payload and the builder hosts
- **Direction:** Move job supervision onto each builder so multi-hour builds run with no client connected, and control them only over SSH with forced-command keys.
- **Conclusion:** Design and implementation notes are in docs/remote-worker.md: recipes from the repository, checkpointed steps, pause/drain/resume/cancel/retry, per-key roles, no new listener, no signing keys on workers. The worker, the client, the rc.d service and the sample recipes are implemented in tools/worker with hosted tests. They are deployed on the amd64 builder, the KVM-hosted builder guest and the aarch64 worker, which have run sample workloads only, including reboot recovery on the aarch64 worker ([record](../testing-remote-worker-20261028.md)). No real build has run through the worker.
- **Release / tracking:** 1.4.0. Ships on the media, off by default; the project's own builds use the same worker and recipes.
- **Depends on:** None; complements PERF-002 (LitAI workers could submit to it).
- **1.4.1 audit (2026-10-30):** partly (3 of 9); recipes and media install open; proposed to leave 1.4.1. [Detail](release-1.4.1-audit.md#worker-001).
- **Implementation:**
  - [x] Implement daemonarchy-worker and daemonarchy-remote (POSIX sh + jq) with the rc.d service, keys.conf roles, forced-command authorized_keys, the recipe format and the sample and sample-long recipes, with hosted tests of every state transition, refused actions per role, path confinement, a simulated reboot with auto-resume and a disconnecting `log -f` (tests/remote-worker.sh in CI).
  - [ ] Recipes for real builds: src-world-kernel is written but has not run; hwtrace-image is not written; the sudoers-listed root wrappers are not implemented.
  - [ ] Install the worker on the 1.4 media off by default (rc.d disabled, no keys), with `enable`, `key add/remove` and `disable`; document it in getting-started.md and HACKING.md.
  - [ ] Add release-sets, live-iso, poudriere-bulk and vm-qualify recipes.
- **Evidence:**
  - [x] Sample workloads on the three builders: `sample` submitted, completed and fetched with hashes verified on each; `sample-long` on the amd64 builder survived a client disconnect during `log -f`, then pause/resume, drain/resume, cancel and retry from the cancelled step; the forced-command key got no shell, PTY, forwarding, sftp or scp.
  - [ ] On the amd64 FreeBSD builder, a real src-world-kernel job survives client disconnect, drain/resume and a builder reboot mid-step, and refuses actions outside each key's role.
  - [x] A builder rebooted mid-step auto-resumes its job: sample-long on the aarch64 worker, recovered after a graceful `shutdown -r` and after an ungraceful `reboot -q` using the per-boot id in /var/run, with the interrupted step rerun and earlier steps kept.
  - [ ] The candidate image installs the worker and leaves it disabled; enabling it on an installed system and adding a key works as documented.
  - [ ] A full candidate is built through the worker alone.

### [ ] INSTALL-PERF-001 — Make exact-image installation at least 10x faster

- **Priority:** P0
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **GitHub issue:** [#134](https://github.com/jordanhubbard/daemonarchy/issues/134)
- **Owner:** installer and package-engine Components
- **Direction:** Measure the exact 1.4.1 package path, remove bulk network transfer from the install critical path, then safely parallelize remaining acquisition and transaction work.
- **Conclusion:** Baseline first on the MSI, MacBookPro16,1 and a VM. Carry the authenticated closure on local media where possible; preserve exact package identities, signed-feed verification, transaction safety, recovery and working-desktop acceptance.
- **Depends on:** PKG-001
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] **Network speed first.** The download is the long pole (2,565 s of 2,747 s on the live8 run; hours on real hardware). `pkg fetch -d` runs one transfer at a time; fetch the whole resolved closure with bounded parallel workers from a signed feed we control (PKG-002), measure per-archive time and concurrency in the trace, and treat the fetch phase as the primary 10x lever before any scheduler work. Compare against the retained baseline on an equivalent link.
  - [x] **Parallel fetch in the installer.** `parallel-fetch` runs bounded `pkg fetch` workers (default 8, `DAEMONARCHY_FETCH_WORKERS`) on the dry-run plan against the cache `pkg install` reads, so pkg still verifies every archive; failed archives retry singly with exponential backoff, deterministic errors stop at once, and the serial fetch remains the fallback (its fixed 10 s sleep is now exponential). Measured on daemon.local against pkg.FreeBSD.org, one run each: firefox + kdenlive (304 packages, 890 MiB) took 498 s with one worker and 95 s with eight (5.2x, mean concurrency 6.0); half the batches at eight workers saw a transient mirror error and were retried. One giant archive bounds the gain: with `llvm19` (269 MiB) in the set it ran 114 s on its own connection, so a 59-package set improved far less. Verified on real FreeBSD with real pkg and unit tests with a fake pkg; **not yet run inside the installer on the MSI or MacBook.** Splitting very large archives across connections needs ranged requests and is the next step (PKG-002's own feed).
  - [x] **Installer trace.** Every installation writes a microsecond-resolution trace of timed events (phases, storage and filesystem operations, base extraction, package downloads and unpacks, device events, network/disk/CPU samples and network probes) with `scripts/install-trace-summary.py` to read it; see [install-trace.md](../install-trace.md). Unit-tested from real FreeBSD counter output; a physical-hardware run to confirm every parser and the pkg unpack event names is still open.
  - [ ] **Install weight.** Act on [install-weight-vs-omarchy.md](../install-weight-vs-omarchy.md): Omarchy v4.0.6 installs about 918 packages (7.9 GiB installed, against our 1,189 and 16.8 GiB) mostly up front but from local media, so delivery, not selection, is the gap; trim the defaults that exceed Omarchy's (all-language OCR data, full .NET SDK, per-script CJK fonts, Intel media driver on non-Intel machines, full Nerd font) and offer heavy applications as a choice.
  - [ ] Retain equivalent per-phase baselines; carry the selected authenticated closure on the ISO or attached cache; fetch any remainder through bounded authenticated acquisition; parallelize only independently safe extraction while serializing package registration and conflicting side effects; measure and qualify the exact candidate.
  - [ ] Compare the exact Daemonarchy and Omarchy default installation
    manifests, not just elapsed time: retain package identities, dependency
    closure, archive and installed bytes, package categories, default/optional
    selections and the marginal cost of Daemonarchy-only packages. Reproduce
    Omarchy's 10-15 minute path under a recorded link/cache context or retain
    its authoritative install plan and measurements when equivalent execution
    is unavailable. Use the comparison to distinguish delivery latency from a
    materially larger selected system before trimming or redesigning transport.
  - **Measurement checkpoint:** `scripts/installer-measurements.py` binds a terminal installer diagnostic bundle and log to the exact image, package selection/catalogue, physical or virtual worker, storage, link speed and cache mode. It reports content-identified stage durations, package counts and pkg event-pipe bytes without granting installation or release acceptance. Portable refusal checks cover incomplete stages, inconsistent terminal state, ambiguous context, repeated clocks and evidence overwrite. Native baselines remain open.
  - **Recovered live8 observation:** The retained 1.4.0 VM disk was reopened through a disposable copy-on-write overlay and its terminal diagnostics, native repository databases, installed manifest, integrity logs and desktop evidence were retained without changing the source disk. `scripts/installer-baseline-context.py` joined all 1,189 installed package identities to the native catalogues, replacing the post-install-refreshed `Daemonarchy` DB with the immutable catalogue inside the exact ISO and preserving the installer's reviewed `Daemonarchy-Dependencies` annotation. The content-identified observation is 2,747 seconds total: 2,565 fetch, 141 package install and 32 finish; 784 measured network archives transferred 3,778,340,358 bytes, while the complete selected closure is 5,553,478,434 archive bytes and 16,847,424,955 installed bytes. The original run did not measure its host link, so `link_condition_known` is false and this is not one of the required equivalent-link baselines. See the [development record](../../verification/installer-live8-recovered-baseline-development.json).
- **Evidence:**
  - [ ] At least 10x lower total install time on both physical machines against retained same-machine baselines, exact VM regression, unchanged signature/hash and installed-integrity checks, working desktop, and safe refusal/recovery for missing or corrupt cache, interruption, low disk, and transaction failure.
  - [ ] Content-identified Omarchy/Daemonarchy manifest comparison accounts for
    package-count and byte deltas by category and identifies how much of the
    observed hours-versus-minutes gap comes from selection size, delivery,
    extraction/registration and post-install work.

### [ ] GAME-001 — Add playable classic arcade games to the installer

- **Priority:** P1 (1.4.1)
- **Release:** 1.4.1
- **GitHub issue:** [#137](https://github.com/jordanhubbard/daemonarchy/issues/137)
- **Owner:** installer Component with LIVE-001 graphical integration
- **Direction:** Offer at least four (aiming for five or six) small playable classic-arcade homages during a running installation, including a Space Invaders-style fixed shooter, through the installer's text and graphical experience. Four distinct games are the minimum because they are what proves the SDK's plugin design for the installer.
- **Conclusion:** Consume the versioned VISUAL-SDK-001 renderer, input and audio plugin contracts while installation remains authoritative; ship only original names, code, artwork and generated sound, with no ROMs or copied assets.
- **Depends on:** VISUAL-SDK-001; integrate with LIVE-001 and do not weaken INSTALL-PERF-001.
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] Select and document a legally safe portfolio of at least four
    mechanics (aiming for five or six), including the fixed shooter. Build one bounded shared game
    runtime over common renderer, input and audio interfaces.
  - [ ] Add launch, suspend, resume and exit paths that return immediately to
    live progress. Critical prompts and terminal outcomes interrupt or end play
    without losing the progress/log stream.
  - [ ] Preserve small-terminal, 16-color, reduced-motion, mute, no-audio,
    serial, SSH and unattended behavior; hide or explicitly refuse games where
    input or presentation cannot be isolated safely.
  - [ ] Package and crash-isolate the games on the image with bounded CPU,
    memory and storage so game failure cannot change the installation result.
- **Progress:** four original games (Hordeshot, Shatter, Rockdrift, Wyrm) are the first installer extensions ([EXT-001](#ext-001-installer-extensions-menu-sdk-windows-signed-compressed-feed)): not on the ISO, downloaded from a signed compressed feed when chosen from the Extensions menu and run in their own windows, hash-verified, capability-scoped and failure-isolated, stopped by the install screen when the installation finishes or fails or a pairing request needs the operator, and suspended while another window shows ([installer-extensions.md](../installer-extensions.md)). Verified on Linux and on FreeBSD 16.0-CURRENT (a plugin started as root runs as `nobody`, unable to write or fork). Not verified: play on a `vt(4)` console or real hardware, the feed published on GitHub, or the exact-image runs the evidence below requires.
- **Evidence:**
  - [ ] Exact-image native FreeBSD runs launch every game during different
    network, disk, package and finish stages and preserve installation integrity
    and desktop results equal to a no-game control.
  - [ ] vt(4), graphical installer, tmux input ownership, resize, 16-color,
    reduced-motion, mute/no-device, prompt preemption and crash recovery pass.
  - [ ] Measured CPU, memory and elapsed-time overhead is bounded with no
    material INSTALL-PERF-001 regression; asset/license provenance and an audit
    for absent third-party ROMs/assets are retained.

### [ ] EXT-001 — Installer extensions: menu, SDK windows, signed compressed feed

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **GitHub issue:** [#161](https://github.com/jordanhubbard/daemonarchy/issues/161)
- **Owner:** installer and release Components
- **Direction:** Generalise the games into installer extensions: install-time plugins that do work inside the installer when the user chooses them. The installer gets an Extensions menu; every run has its own tmux-compatible window; extensions are downloaded from GitHub at install time, never carried on the ISO.
- **Conclusion:** The installation stays authoritative: extensions never read or change progress, prompts or the outcome, and the installation preempts them. Distribution is compressed, content-identified and signed with the repository key the image already pins, verified before anything runs.
- **Depends on:** VISUAL-SDK-001; the package-repository signing key already pinned on the image.
- **Completion prerequisites:** none
- **Implementation:**
  - [x] SDK windows (open, close, resize, select, list, title, with resize and close events), host-mediated and bounded, with tmux, inline-panel and refusing backends ([visual-sdk.md](../visual-sdk.md)).
  - [x] The Extensions menu (name, description, size, source, network needed), reachable from the welcome/options screen, the progress screen and tmux; every run in its own window; the games as its first category ([installer-extensions.md](../installer-extensions.md)).
  - [x] Bundle format, compressed index, signing and verification (size, SHA-256, signature, bounded decompression, safe extraction, manifest against the signed index), the builder and the staging tool, and fetch with time and bytes in the install trace ([extension-feed.md](../extension-feed.md)).
  - [x] The four games out of the ISO and into the feed.
  - [ ] Publish the staged feed (`extensions-16-amd64-1.4.1`, `extensions-16-aarch64-1.4.1`) as non-latest releases signed with the release key, and record its asset table.
  - [ ] Decide and, if wanted, build an SDK form layer so `gum` prompts can be replaced one screen at a time (see the decision in installer-extensions.md).
- **Evidence:**
  - [ ] An install from the exact image against the published feed: choose a game, see the download and verification, play it in its own window, the install result unchanged; once with the network blocked, showing the offline message; once with a corrupted bundle, refused.
  - [ ] The same on the MSI and the MacBookPro16,1, on the `vt(4)` console and over SSH.

### [ ] EXT-002 — Sandboxed Lua extensions for content we did not write

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. 1.5.0 shipped the API 1.5 Lua runtime and fish-tank source, but exact-image sandbox and published-feed play evidence remains open.
- **Owner:** installer Component with the visual SDK
- **Direction:** Let the installer run an extension whose code is not ours (a community toy or game published from a release page) without trusting it: a Lua entry file in a real sandbox, loaded through the same manifest, signed feed, menu, windows and preemption as the Python extensions. Retire the "not a sandbox for hostile code" caveat for this kind of content.
- **Conclusion:** Additive to 1.4.1: SDK API 1.5 only adds `Audio.blip` and the `.lua` entry type; the four Python games, the feed and the trust model are unchanged. GAME-001's four games are already the shipped Python games; this is not a second games portfolio.
- **Depends on:** EXT-001, VISUAL-SDK-001.
- **Completion prerequisites:** none
- **Implementation:**
  - [x] The Lua runtime: 64x40 pixel surface, process-isolated sandbox with limits, host-validated protocol, held-key input, the `.lua` manifest rules, `Audio.blip` and the player's `blip` message, and the fish tank as the first Lua extension, with tests ([sandboxed-extensions.md](../sandboxed-extensions.md)).
  - [ ] `cap_enter` in the child on FreeBSD, and confirm `flua`, `RLIMIT_AS` and the root-to-`nobody` drop on the exact image.
  - [ ] Publish the fish tank in the feed; an authoring guide; decide whether third-party content uses a separate signing key from the package repository.
  - [ ] A read-only "progress" capability, if wanted.
- **Evidence:**
  - [ ] An escape-attempt suite and a runaway/flood suite run on the exact image as root, showing the extension dies as a failed result and the install is unchanged.
  - [ ] The fish tank played from the published feed on a `vt(4)` console, over SSH and in tmux.

### [ ] VISUAL-SDK-001 — Extract a reusable installer visual SDK and plugin runtime

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (moved from the 1.4.0 milestone on 2026-11-04 with its issue; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#github-milestone))
- **GitHub issue:** [#139](https://github.com/jordanhubbard/daemonarchy/issues/139)
- **Owner:** installer and desktop Components
- **Direction:** Extract the shared rendering, effects, input and audio presentation surface into a supported standard SDK, then load installer animations, visualizers and games as versioned plugins.
- **Conclusion:** Keep installation state and privileged operations outside the SDK; plugins consume immutable observations through capability-scoped APIs, are preemptible and failure-isolated, and the SDK must work in a non-installer host. The installer must use the SDK for all of its own visualization (welcome, progress, animations, effects and prompts' presentation), so the installer is the SDK's first and most demanding consumer: no installer-private renderer, graphics/effects implementation or parallel presentation tree may remain beside it. A third-party widget or graphical toolkit may be an SDK backend or host integration, but it is not an exemption from the public capability and lifecycle contracts.
- **Depends on:** UI-001, LIVE-001
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] Specify a versioned public API for scenes, layout, palette and terminal
    capability negotiation, animation timelines, transitions, particles and
    effects, text and graphical drawing, resize, reduced motion, input actions
    and non-blocking audio cues. Keep progress mutation, target writes, root
    operations and installer-private state out of the API.
  - [ ] Package the SDK independently with API documentation, compatibility and
    deprecation policy, examples and an ordinary non-installer sample host. The
    vt/ANSI and graphical backends must implement the same capability model;
    small/16-color terminals, serial/headless contexts and mute/no-device modes
    remain explicit rather than silently approximated.
  - [ ] Define content-identified, versioned plugin manifests and discovery,
    compatibility negotiation and load/start/suspend/resume/preempt/stop
    lifecycle operations for animation/effect, visualizer and game plugins.
    Search roots are explicit and trusted; the privileged installer never
    imports ambient or user-controlled executable content into its process.
  - [ ] Isolate plugin failure and bound CPU, memory, frame rate, storage, input
    and audio ownership. Critical prompts, diagnostics, failure and completion
    preempt content immediately. Unsupported API versions, undeclared
    capabilities, malformed assets and path escapes refuse without affecting
    the host.
  - [ ] Migrate installer visuals and the GAME-001 portfolio to the SDK and
    plugin contracts without keeping a parallel installer-private rendering
    tree. Preserve original asset/code/license provenance and independently
    owned package and uninstall boundaries.
- **Progress:** SDK 1.4 is in the tree ([visual-sdk.md](../visual-sdk.md)): capability negotiation, canvas and screens (overlay and alternate screen), layout, motion and effects, input actions, audio cues, scenes, the plugin runtime, arcade helpers, host-mediated windows (open, close, resize, select, list, title), `ansi` helpers, a sample host that is not the installer, and 43 unit tests. The install screen, its flourishes, the welcome frame and the logo, the log and diagnostics views and the Extensions menu all draw through it; `tests/installer-sdk-audit.py` allows only the listed remaining escape sites and fails on new ones. The remaining `gum` prompt presentation, optional `ttfx` welcome effect, install-log colour prefix and live-desktop GTK installer are transitional extraction gaps, not accepted permanent exceptions ([installer-extensions.md](../installer-extensions.md)); each must move behind an SDK backend/host contract or be removed before VISUAL-SDK-001 completes. Verified on Linux and (SDK, plugin, window and installer-extension suites) on FreeBSD 16.0-CURRENT; not on a `vt(4)` console, serial or SSH on real hardware.
- **Evidence:**
  - [ ] Native FreeBSD exact-image tests prove plugin discovery, version and
    capability refusal, lifecycle/preemption, resize and backend changes, input
    isolation, crash/timeout/resource-limit recovery and immutable installer
    progress across vt(4), tmux/SSH and the graphical installer.
  - [ ] An independently installed non-installer consumer renders representative
    animations and effects through the public SDK; packaging, upgrade
    compatibility, documentation and complete uninstall pass independently of
    the installer.
  - [ ] Exact-image comparison retains install integrity and completion with
    bounded SDK/plugin CPU, memory, storage and elapsed-time overhead and no
    material INSTALL-PERF-001 regression.

### [ ] BUILD-001 — Cut FreeBSD source, ports, ISO and release-cycle time 10x with Literate AI

- **Framework issues:** [#234](https://github.com/jordanhubbard/literate-ai/issues/234), [#235](https://github.com/jordanhubbard/literate-ai/issues/235), [#236](https://github.com/jordanhubbard/literate-ai/issues/236), [#74](https://github.com/jordanhubbard/literate-ai/issues/74), [#93](https://github.com/jordanhubbard/literate-ai/issues/93), [#4](https://github.com/jordanhubbard/literate-ai/issues/4), [#5](https://github.com/jordanhubbard/literate-ai/issues/5), [#67](https://github.com/jordanhubbard/literate-ai/issues/67) (see [the plan](release-1.5.1.md#framework-issues-for-the-140-gaps)); the framework tracks them under its 1.4.0 work.
- **Detailed plan:** [1.5.1 plan: build speed and framework-executed goals](release-1.5.1.md#build-speed-and-framework-executed-goals-deferred-from-150)
- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (deferred from 1.5.0 by operator decision, 2026-11-03: the framework cannot execute it on the released runtime v1.3.1; nothing was ticked in the move; see [the 1.5.1 plan](release-1.5.1.md#deferred-from-150-operator-decision-2026-11-03))
- **Owner:** release engineering, native Component lifecycle and the framework boundary
- **Direction:** Decrease the time to compile all of FreeBSD src, FreeBSD ports and the ISO mastering process using every applicable Literate AI feature, upgrade Literate AI to version 1.4 (top of tree) in daemonarchy, daemonarchy-src and daemonarchy-ports (daemonarchy-desktop is already bound; no other repository), gated on framework 1.4.0 because COMP-001, PERF-002, DEV-001 and RELEASE-001 depend on it, and improve the entire release engineering cycle by 10x.
- **Conclusion:** Baselines come first and are recorded with where they were measured. The 10x target applies to the end-to-end cycle from "main frozen" to "published and verified", on equivalent gates and with no omitted test, package or signature. It is delivered by the mechanisms of ADOPT-002, COMP-001, PERF-001, PERF-002, DEV-001 and SRC-001 (verified cache and incremental native builds, parallel workers, scripted key windows, parallel QA), which stay open and keep their own acceptance. 1.4.2 did not deliver any build-efficiency gain: none of those items ran natively under Literate AI in 1.4.2.
- **Depends on:** ADOPT-002, COMP-001, SRC-001, DEV-001, PERF-001, PERF-002 (framework issues [#74](https://github.com/jordanhubbard/literate-ai/issues/74) and [#93](https://github.com/jordanhubbard/literate-ai/issues/93) gate COMP-001)
- **Implementation:**
  - [ ] Record the baselines named in the plan, each with host, revision, vCPU, memory, clean or incremental, and run count; mark every figure the repository has no measurement for.
  - [ ] Upgrade Literate AI to 1.4.0 in daemonarchy, daemonarchy-src and daemonarchy-ports through reviewed Standard rebinds, with the roadmap goal manifest and `Release target:` lines the framework requires; qualify each repository's `litai verify` afterwards. Prepared as read-only plans and a draft change; applied only once 1.4.0 exists.
  - [ ] Deliver the per-stage mechanisms with measured results against the plan's targets.
  - [ ] Measure the end-to-end cycle on a release rehearsal and a real release.
- **Evidence:**
  - [ ] Baseline records, per-stage and end-to-end results, and the 10x comparison on equivalent gates are retained with exact inputs; correctness (tests, signatures, artifact identity) is identical to the baseline cycle.

### [ ] DESKTOP-001 — Ship the desktop launchers and menu entries in the daemonarchy-desktop package

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. The 1.5.0 image still contains overlay-owned launchers; package ownership and upgrade delivery were not established.
- **Owner:** installer overlay and the daemonarchy-desktop repository (`x11-wm/daemonarchy` in daemonarchy-ports)
- **Direction:** Move the desktop-style launchers and menu entries that live in the installer overlay into the daemonarchy-desktop package, so users receive fixes through `pkg upgrade` without a new ISO.
- **Conclusion:** Today the overlay carries `daemonarchy-cudalab`, `daemonarchy-wine` and `daemonarchy-steam` (in `overlay/usr/local/bin/`), their `.desktop` files and SVG icons and the System > FreeBSD menu entries (`overlay/usr/local/share/daemonarchy-installer/`), while the desktop repository carries a different `omarchy-menu.jsonc` and `x11-wm/daemonarchy` installs that one. The installer places the overlay copies on the system, so a fix reaches users only with a new image. Which copy wins on a given system, and whether the overlay's wine, steam and cudalab entries and the README's statement that Linux-only applications are withheld until Linuxulator qualification agree, are not yet established.
- **Depends on:** the daemonarchy-desktop project binding and a port revision that pins the new desktop commit (daemonarchy-ports).
- **Implementation:**
  - [ ] Inventory every launcher, `.desktop` file, icon and menu entry in the overlay, the desktop repository and the port, and record which copy a fresh install and an upgraded system actually use.
  - [ ] Move the launchers, desktop entries, icons and menu entries into daemonarchy-desktop and have `x11-wm/daemonarchy` install them; remove the installer's overlay copies and their installer steps.
  - [ ] Move the tests with them (`tests/windows-launchers.sh`, `tests/cudalab-launcher.sh` and the Wine and Steam install checks) to run against the package contents, keeping the installer's integration checks.
  - [ ] Reconcile the Cudalab wording: the desktop repository already shows Cudalab only when its optional launcher is installed and withholds unqualified Linux applications from the menu, while the README says they are withheld until Linuxulator qualification. One statement, matching the shipped behavior, in the README, [the application policy](../freebsd-application-policy.md) and [the Windows apps note](../windows-apps.md).
- **Evidence:**
  - [ ] A fresh install delivers the launchers, entries and icons from the package, and a `pkg upgrade` of an existing system delivers a changed launcher without a new ISO; both are shown on exact artifacts.
  - [ ] The overlay copies are gone from the installer tree, the moved tests pass in the package's checks and the installer's, and the documentation states the Cudalab and Linux-application behavior once.

### [ ] NETUP-001 — Upgrade an installed system's base, kernel, modules and boot files over the network

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (opened 2026-11-01 after the network-upgrade assertion was checked; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md))
- **Owner:** installer, secure-boot maintenance and release engineering
- **Direction:** Let an installed system move from release N to N+1 with no ISO, including a change of FreeBSD snapshot or ABI: a signed, versioned base and kernel feed (pkgbase packages or a signed set bundle, published as GitHub release assets like the application feeds), the matching kernel-module packages, the signed Secure Boot boot bundle and module inventory, and the EFI loader and ESP files, applied through one supported command into a new ZFS boot environment with rollback.
- **Conclusion:** Today only application packages upgrade over the network. `daemonarchy-secureboot stage` and `activate` (`secureboot/maintenance.py`) are a development tool for same-snapshot boot maintenance, with a whitelist of known source commits, and the 1.1-era evidence is development-authority QEMU only. No base, kernel or pkgbase feed is published, a feed built for a newer OSVERSION is refused on an older base (`scripts/adopt-candidate-packages.sh`), and kernel-module packages are locked to the signed snapshot. See [the upgrade model](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md#the-upgrade-model-today).
- **Depends on:** SRC-001 (owned, repeatable base and pkgbase outputs) for any new-snapshot upgrade; not for a same-snapshot one.
- **Implementation:**
  - [ ] Decide the artifact: pkgbase packages in a signed feed, or a signed base-and-kernel set bundle; record the decision with the ABI and `OSVERSION` rules (what is a same-snapshot update, what needs a new base).
  - [ ] Publish it per release and architecture, signed with the pinned key, listed in the release record and verified by `scripts/verify-release-assets.py`.
  - [ ] One command (`daemonarchy upgrade`) that creates the boot environment first, installs base, kernel, matching module packages and boot files into it, checks the signed manifests, activates for the next boot only after every check passes, and leaves the running environment bootable; refuse and report on an OSVERSION or module mismatch rather than partial work.
  - [ ] Update the loader and ESP files and the signed manifests in the same transaction, including ZFS pool feature and boot-code compatibility checks.
  - [ ] Firmware sets that ship with the image (for example the Apple BCM4364 set) update or are explicitly out of the upgrade's scope, stated.
- **Evidence:**
  - [ ] A same-snapshot upgrade (for example 1.4.1 to 1.5.x, which share OSVERSION `1600029`) and a new-snapshot upgrade pass on exact published artifacts under enforced Secure Boot, ZFS and GELI, with the rollback exercised after an injected failure at each stage.
  - [ ] Documentation states which releases can upgrade without an ISO and which cannot.

### [ ] NETUP-002 — Update trust over the network: package key and Secure Boot certificate rotation

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (opened 2026-11-01; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md))
- **Owner:** release engineering and secure boot
- **Direction:** Let an installed system accept a new package-signing key and a new Secure Boot certificate from a signed, authenticated update, without reinstalling, keeping the old trust until the new one has been proven.
- **Conclusion:** The 1.3.1 rotation was handled by shipping a new image and a separate feed: [the rotation record](../package-repository-key-rotation-1.3.1.md) preserves the old feed for systems that trust the old key, and [secure-boot.md](../secure-boot.md#update-and-recovery-contract) says certificate rotation and a loader-protocol change need a separately qualified migration. No in-band trust update exists.
- **Depends on:** NETUP-001
- **Implementation:**
  - [ ] Design key rollover: the new public key is delivered signed by the old key (or by a threshold), the old key stays trusted until the new one has verified a feed, and a revoked key can be removed.
  - [ ] Secure Boot certificate rotation through the signed maintenance path, adding the replacement before switching, preserving OEM entries, with a tested revocation.
  - [ ] Record the custody and recovery requirements without putting any key in the repository.
- **Evidence:**
  - [ ] An installed system rotates its package key and its boot certificate over the network on exact artifacts, a feed signed only by a revoked key is rejected, and a failed rotation leaves the old trust working.

### [ ] NETUP-003 — Qualify upgrade paths on exact artifacts

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 (opened 2026-11-01; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md))
- **Owner:** release QA
- **Direction:** Make upgrade acceptance part of every release: install the previous published release, upgrade to the candidate through the supported path, and compare against a fresh install.
- **Conclusion:** No upgrade was accepted for 1.4.0 or 1.4.1 ([1.4.1 notes](../release-1.4.1.md#upgrading), which list image-based upgrade and rollback as not done). The last accepted application-package upgrade and rollback is the 1.1 record ([testing-1.1-upgrade.md](../testing-1.1-upgrade.md)), on development artifacts. The 1.5.0 release carries a rebuilt Wi-Fi module and a re-signed boot bundle on an unchanged snapshot, and no installed 1.4.1 system has been taken to it.
- **Depends on:** NETUP-001
- **Implementation:**
  - [ ] A scripted upgrade matrix in the QA tooling: previous release to candidate, amd64 and aarch64, plain and GELI, enforced and off Secure Boot, with failure injection (interrupted download, bad signature, module mismatch, power loss) and rollback.
  - [ ] Physical upgrade runs on the MSI and the MacBook for each release that claims an upgrade path.
- **Evidence:**
  - [ ] Retained upgrade records for each supported pair of releases on exact published bytes; a release that has no accepted upgrade path says so in its notes.

### [ ] FORK-001 — Let another developer fork the repositories and publish their own installer, packages and feeds

- **Priority:** P2
- **Release target:** 1.5.1
- **Release:** 1.5.1 (opened 2026-11-01; nothing here is claimed done; see [the 1.5.1 plan](release-1.5.1.md))
- **Owner:** installer, release engineering and documentation
- **Direction:** Make the installer, package feeds, extension feed and release scripts configurable from one place, so a fork changes a small, documented set of values (owner and repository, feed tags, signing and pinned keys, checkout sources) instead of editing code, and write the fork guide.
- **Conclusion:** A fork is possible but not easy. The repository, feed URLs and some validation patterns are hard-coded to `jordanhubbard/daemonarchy` in the installer and image scripts, the pinned public key is a committed file, there is no fork guide, and the build needs a FreeBSD builder with poudriere. The checklist is in [Forking Daemonarchy](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md#forking-daemonarchy).
- **Depends on:** none for the guide; NETUP-001 for upgrade feeds of a fork.
- **Implementation:**
  - [ ] One configuration (owner, repository, feed tags, key paths, checkout remotes) read by `build-iso.sh`, the installer, `pkg-repo.sh`, the feed scripts and the release scripts; remove the hard-coded `jordanhubbard` URLs and the validation patterns that pin them.
  - [ ] A fork guide: generate keys, build the ports with poudriere, publish the feeds to the fork's GitHub releases, build and test an ISO, and what a fork does not inherit.
  - [ ] An example fork CI that runs the repository's static and documentation tests without the builder, and a dry-run of the publish scripts against a test repository.
  - [ ] State what a fork must keep (licenses, trademark notices, the Omarchy and FreeBSD credits).
- **Evidence:**
  - [ ] A clean fork under another GitHub account builds an installer, publishes signed feeds to its own releases, installs from them and upgrades from them, with no edit to source code beyond the configuration file; a test fails if a `jordanhubbard` URL reappears outside the configuration and documented defaults.

### [ ] SIGN-001 — One signing session per release: stop the key-window churn

- **Priority:** P1
- **Release target:** 1.5.1
- **Release:** 1.5.1 carry-over. The 1.5.0 notes describe the signing process, but `verification/release-1.5.0.json` does not contain the operator command count or signing wall-clock time required by this item's acceptance. Preserve the published record; demonstrate and record the one-session result on the next release.
- **Owner:** release engineering; parent and related item BUILD-001 ("improve the entire release engineering cycle by 10x")
- **Direction:** Make signing a single, planned operator action per release, with no key material ever handled by an agent.
- **Conclusion:** During 1.5.0 preparation the operator ran six key windows by hand. The cause was process and policy as much as security: three windows were avoidable, one was a genuine QA finding, and the rest were needed once the order was wrong. The record and options are in [the 1.5.0 plan](release-1.5.0.md#sign-001-one-signing-session-per-release). **Operator decision, 2026-11-03: option A**, a process rule (freeze signed inputs, finish QA, sign once). The published 1.5.0 release record lacks the count and timing needed to close this item; apply and measure option A for 1.5.1. Options B, C and D need a separate operator decision.
- **Depends on:** none (option A is a process, no code).
- **Implementation:**
  - [ ] Follow option A for the 1.5.1 signing: freeze every signed input (boot tree files, feeds, extension feeds, release label), finish QA, then sign once. The rule is documented in [HACKING.md](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md#one-signing-session-per-release) and [mastering-1.5.0.md](../mastering-1.5.0.md#one-signing-session-per-release-the-rule).
  - [ ] Record the operator signing command count and wall-clock time in the 1.5.1 release record.
  - Not in 1.5.0: options B (one manifest-driven window script), C (a signing service) and D (a simplified policy) remain recorded in the plan for a later release; any of them needs a new operator decision, and any code needs throwaway-key tests only (`tests/key-windows-design.sh`).
- **Evidence:**
  - [ ] The 1.5.1 release is signed in one signing session after inputs were frozen and QA finished, and its release record shows the operator command count and wall-clock time.
  - [ ] No agent read, copied, moved or printed key material in that release (the key-window design checks and the session record agree).

### [ ] TREE-001 — Browse /usr/src and /usr/ports on the system as nested HTML cards

- **Priority:** P3
- **Release:** after 1.5 (proposed 1.6.0; unscheduled, nothing here is claimed done)
- **Owner:** Literate AI surfaces and the Daemonarchy source and ports Components
- **Direction:** Generate, on the installed system and with `litai`, an HTML tree explorer for `/usr/src` and `/usr/ports`: one nested card per directory with a top-level `index.html`, so a user can browse the trees offline.
- **Conclusion:** This is a new literate-ai surface, so an ADR comes first. Research summary (2026-11-03): today literate-ai has six single-file, project-scoped views and no per-directory cards; its limits are 64 MiB, 256 bindings, 4096 records and 128 requests, which a tree of this size exceeds. It cannot be built into the signed checkout packages, because generating files there would dirty `git status` and force a signing window. It must therefore be generated on the system, on demand, outside the checkouts.
- **Depends on:** [COMP-001](#comp-001-model-complete-freebsd-source-and-ports-trees-as-components) and framework issue [#235](https://github.com/jordanhubbard/literate-ai/issues/235) (per-unit packages and tree-aware transport); LITAI-PKG-001 to have `litai` on the system.
- **Implementation:**
  - [ ] Write the ADR: the new view's contract, output location outside the checkouts, how it respects the framework limits (paging or sharding), and regeneration.
  - [ ] Implement the surface in literate-ai and the generation command; nested cards per directory and a top-level `index.html`.
  - [ ] Wire it to the installed system's `/usr/src` and `/usr/ports` checkouts without modifying them.
- **Evidence:**
  - [ ] On an installed image, the explorer is generated for both trees, `git status` of both checkouts stays clean, the limits are met or paged, and the output opens offline in a browser.

### [ ] MON-001 — Worker activity monitor and graphical package browser on the installer visual SDK

- **Priority:** P3
- **Release:** after 1.5 (proposed 1.6.0; unscheduled, nothing here is claimed done)
- **Owner:** installer visual SDK (`daemonarchy_visual`) and release engineering
- **Direction:** A worker activity monitor (jobs and actions with progress, network and disk I/O) and a graphical package browser and inspector, both built on the `daemonarchy_visual` installer SDK.
- **Conclusion:** A worker telemetry feed has to exist first: job and action progress, network I/O and disk I/O per worker. Rendering today is terminal only. The package browser is separate from the GTK package manager of [GUI-001](#gui-001-deliver-a-colorful-fast-graphical-package-manager) and should share its plan and catalogue data, not duplicate them.
- **Depends on:** a worker telemetry feed (defined here as the first step); [VISUAL-SDK-001](#visual-sdk-001-extract-a-reusable-installer-visual-sdk-and-plugin-runtime); WORKER-001 for workers to observe.
- **Implementation:**
  - [ ] Define and implement the worker telemetry feed (job and action progress, network and disk I/O) with its schema and retention.
  - [ ] Build the worker activity monitor on `daemonarchy_visual`, terminal rendering first.
  - [ ] Build the graphical package browser and inspector on the same SDK, sharing GUI-001's catalogue and plan.
- **Evidence:**
  - [ ] The monitor shows live progress and I/O from real workers during a build; the browser lists and inspects packages from a signed feed; both run on the exact image.

### [ ] LITAI-PKG-001 — Ship Literate AI as a port and package so users run src/ports operations with litai

- **Priority:** P2
- **Release:** after 1.5 (proposed 1.6.0; unscheduled, nothing here is claimed done)
- **Owner:** daemonarchy-ports and the Literate AI framework
- **Direction:** Provide literate-ai itself as a FreeBSD port and a package in the Daemonarchy feeds, so users can run source and ports operations with `litai` on their own system.
- **Conclusion:** Today litai is a developer runtime built side by side from a framework tag. Shipping it as a port makes TREE-001 and any user-run build usable. It follows the framework's own release (v1.3.1 is the latest) and the port rules of daemonarchy-ports.
- **Depends on:** a framework release suitable for packaging; daemonarchy-ports.
- **Implementation:**
  - [ ] Write the port (dependencies, license, plist) and build it for amd64 and aarch64.
  - [ ] Add it to the package feeds with the signed feed workflow and the installer's package lists, if the operator wants it in the default image.
  - [ ] Document the user-run `litai` operations on `/usr/src` and `/usr/ports`.
- **Evidence:**
  - [ ] `pkg install` of the package on an installed image runs `litai` successfully against the system's checkouts; the package is in the signed feed and its version is pinned to a framework release.

### [ ] ARM-001 — Maintain the ARM platform and upstream evidence register

- **GitHub issue:** [#295](https://github.com/jordanhubbard/daemonarchy/issues/295), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** ARM release integration
- **Direction:** Deliver the 1.6 ARM platform program with explicit discovery, implementation and final-distribution qualification for every enrolled board.
- **Conclusion:** Operator expanded the former SPARK-only scope on 2026-11-07. Source research is recorded; hardware support remains unqualified.
- **2026-11-09 inventory:** [47 retained scope rows](arm-platforms.json) now record unresolved identity, hardware allocation and all thirteen feature states. The [register checker](../arm-platform-register.md) rejects missing targets and incomplete matrices. Concrete variant enrollment, individual owners, hardware allocations and final-image receipt admission remain open; no platform acceptance is claimed.
- **Depends on:** none
- **Implementation:**
  - [ ] Record exact board, SoC, firmware, boot chain, ABI, source pins, owner and available test hardware for every platform.
  - [ ] Refresh both requested repositories and their Asahi, Aurora, NVIDIA/NixOS and BSD predecessors; distinguish merged code, reports and hypotheses.
- **Evidence:**
  - [ ] Every enrolled model has a release-ledger row and traceable source evidence.
  - [ ] No family or blocked board is silently removed from release coverage.

### [ ] ARM-002 — Make hwtrace discovery durable across ARM boot chains

- **Offline ACPI reader repair batch (December 4):** One owner covers the ACPI summary reader, its shared volume-read boundary and the existing boottrace tests. Scope: reject captures exceeding the preallocated index/state/table sizes before retaining whole-file output, for mounted-directory and mtools readers; preserve epoch/checksum/signature checks and original assertions. Exit: reproduce the oversized-input acceptance on unchanged code, pass the affected host controls and separate bounded native controls, then retain exact evidence. This batch does not qualify firmware capture, reset persistence, platform support or the release, and does not change the running constructor.
- **Initial bounded-read control:** [The development record](../../verification/acpi-read-bounds-development-20261204.json) retains three oversized-file cases accepted by the unchanged reader. The candidate passes all 38 existing/extended host boottrace tests, including actual mtools image reads and a FIFO refusal. FreeBSD 16 UID-65534 execution reproduces the three original oversize failures, passes thirteen candidate controls, then separately passes the new native pipe/selector/output-limit/reaping control with a foreign byte-producer fixture. Desktop identities remain unchanged. Both physical readers verify all eleven packet members and twenty-three selected Git commit/tree/blob objects. The separate FreeBSD 16 UID-65534 FAT control now passes exact-size state, oversized trace refusal and missing-file cases with real mtype. Its two private bootstrap archives match the earlier observed signed-catalog fetch; no global package database changes. Both hosts independently extract and verify the ten-member packet and selected source proof. The desktop session identities remain unchanged, and the temporary 65 MiB fixture is removed. Human documentation review remains pending; firmware, physical-storage and release acceptance remain open. No release goal is closed.

- **GitHub issue:** [#296](https://github.com/jordanhubbard/daemonarchy/issues/296), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** Diagnostics and owned FreeBSD loader/kernel
- **Direction:** Retain synchronous FAT/checksum/readback safeguards; add recovery after interruption, foreign-epoch completion, exhausted queues, full media and trace-budget failure. Provide explicit fallback transport when earliest CPU failure precedes any disk driver.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-001
- **Implementation:**
  - [ ] Discovery: Capture ACPI APIC/PPTT/FADT/IORT/SRAT/SLIT and FDT/Apple handoff data before risky kernel probes, with bounded lengths, checksums, address-range validation and private raw custody.
  - [ ] Discovery: Measure reset and power-cycle survival of EFI variables, raw-block slots, reserved RAM and available serial/proxy transports on every firmware profile. Missing runtime NVRAM is a supported diagnostic outcome.
  - [ ] Add platform-selected discovery presets and pre-call/return/secondary-entry/MMU/interrupt/check-in/scheduler/idle milestones. Never invoke EFI Boot Services after ExitBootServices or assume EFI runtime is callable before its initialization.
  - [ ] Replace broad sysctl -a and default acpidump /dev/mem access with isolated allowlisted probes and offline ACPI decoding. Preserve command output and status at each checkpoint; distinguish timeout, kernel stall, incomplete collection and complete capture.
  - [ ] Retain synchronous FAT/checksum/readback safeguards; add recovery after interruption, foreign-epoch completion, exhausted queues, full media and trace-budget failure. Provide explicit fallback transport when earliest CPU failure precedes any disk driver.
- **Evidence:**
  - [ ] Native and firmware-VM fault injection plus physical warm reset and power-cycle records preserve the last committed checkpoint and earlier files.
  - [ ] A deliberately hung probe cannot erase completed evidence; early CPU and firmware-stage gaps are reported instead of inferred from absent records.

### [ ] SPARK-002 — Qualify DGX Spark and GB10 partner systems separately

- **GitHub issue:** [#297](https://github.com/jordanhubbard/daemonarchy/issues/297), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P1
- **Owner:** Owned arm64 source and NVIDIA platform integration
- **Direction:** Qualify built-in networking, ConnectX-7 power/hotplug where fitted, storage, firmware framebuffer and EC/thermal behavior. Keep Blackwell GPU/CUDA claims open unless an actual FreeBSD implementation and runtime result exists.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **2026-11-28 discovery:** The [bounded DGX Linux refresh](../../verification/dgx-linux-reference-20261128-development.json) captures the matching P4242/A04 firmware tables, installed source package versions, exact kernel configuration and selected CBB/power/KHO/PCIe policy arguments. All 20 online CPU IDs match enabled MADT and PPTT IDs; IORT mapping references pass bounded offline checks. All 234 private evidence files verify independently on a second host. Complete source/firmware provenance, physical FreeBSD allocation and every final-image feature remain open.
- **Linux source discovery checkpoint:** The [complete source binding](../../verification/dgx-linux-source-1025-development-20261203.json) authenticates Ubuntu `linux-nvidia-7.0` version `7.0.0-1025.26~24.04.1`, matches the live P4242/A04 package/configuration reference, and independently reopens all 93,346 patched source files on a second host. Archive authentication and the locally unverified maintainer descriptor signature are recorded separately. No kernel, host configuration, active constructor or firmware was changed. Full firmware provenance, remaining DMA/device/boot-policy analysis and physical FreeBSD acceptance remain open.
- **Depends on:** ARM-002, ARM-003
- **Implementation:**
  - [ ] Discovery: Read a working Linux DGX baseline: exact NVIDIA source/config, effective cmdline, firmware components, topology, memory carveouts, IORT/SMMU and PCIe/EC inventory. Treat Founders Edition, Ascent GX10 and other partner boards as distinct rows.
  - [ ] Discovery: Investigate factory-firmware reports, CBB probe suppression, PCIe payload policy, KHO memory reservations, SVA/config-baseline mismatches and later power-daemon resets by boot stage; do not transplant Linux parameters.
  - [ ] Implement demonstrated BSD firmware/CPU/NUMA/IOMMU/PCIe fixes with board and MIDR qualification. Keep 4 KiB as the proven baseline; gate any 64 KiB experiment on the complete ABI/module closure.
  - [ ] Qualify built-in networking, ConnectX-7 power/hotplug where fitted, storage, firmware framebuffer and EC/thermal behavior. Keep Blackwell GPU/CUDA claims open unless an actual FreeBSD implementation and runtime result exists.
- **Evidence:**
  - [ ] Each named partner model boots all enabled CPUs and passes sustained CPU/memory/storage/network load on the final distribution.
  - [ ] Record display renderer and thermals, model-specific firmware baseline, DMA faults and rollback/recovery; a DGX result never qualifies the N1X laptop.

### [ ] RPI-001 — Port Raspberry Pi 4 before Raspberry Pi 5

- **December 5 display regression investigation (in progress):** The operator confirms whole-display flicker remains with software cursors and reports an earlier 1.6 desktop worked. [The live investigation](../../verification/pi4-mouse-flicker-investigation-20261205.json) reproduces black frames during 53 controlled four-pixel pointer moves in both full-monitor and normal damage modes; forcing redraws also fails to eliminate them. One bad current compositor DRM framebuffer matches the physical EFI scanout byte for byte, directing investigation upstream of the final copy without establishing the cause. A delayed flush is denied with EACCES and supplies no fix evidence. Runtime cursor and damage settings are restored; the original compositor and installer remain running. Own raw captures exhausted temporary storage; every export member is verified before reclaiming only those nine raw files, and subsequent samples stay in memory. Exact loaded identities distinguish running candidates from older package-database entries. The earlier working image/session identity, root cause, repair and physical release acceptance remain open.
- **December 5 temporary display recovery:** Read-only mappings identify a three-buffer rotation: two buffers hold black pixels plus pointer damage, while the third contains the desktop. A full-monitor redraw and blur-setting refresh populates all three. After restoring normal damage mode, blur and the original cursor settings, 75 dispatched pointer moves over15seconds produce no blank grid samples in2703 observations (144points each, peak40.5C). The compositor, installer, focus and cursor position remain intact. This combined recovery does not isolate the causal operation, prove a cold-session repair or replace pending physical confirmation; no persistent configuration or package change is made.
- **December 5 cold-session comparison:** [The staged current-compositor controls](../../verification/pi4-cold-partial-redraw-controls-20261205.json) reproduce partial-redraw blanking on 0.57.2 even though it contains the upstream software-renderer detection fix. Full-monitor damage with blur enabled has no blank frame in 1,428 independent observations; disabling blur or the invalidation hint alone does not resolve normal damage. Explicitly drawing all three buffers before returning to normal damage still produces 557 blank samples in 1,420 observations, rejecting a startup-only repair. Scale 1 remains unqualified because control queries time out. Every trial restores console 1 and the same original compositor, installer and seat manager. A final 72-move check leaves that original session steady under normal damage mode. Both readers verify all 367 closed native members and 237 host source/result files. The diagnostic prefix reuses the older physical kernel and some system libraries; no complete current-image, installed-desktop, permanent-policy or release acceptance is inferred. The partial-redraw fault remains open.


- **December 5 framebuffer-clear control:** [Two additional cold sessions](../../verification/pi4-FBO-clear-diagnostic-20261205.json) test the proposed scratch-buffer retention mechanism. Trace-only interposition reproduces 431 blank grid samples in1,418 independent observations. Suppressing repeated compositor color clears and color invalidation hints makes375 actual interventions but still produces477 blank samples in1,419 observations, rejecting that diagnostic as a repair. Native loader controls preserve first clears per EGL context, framebuffer deletion/reuse and calls from other libraries. Both sessions close, the original desktop/installer/terminal survive, and console1 is restored. New native and host context is independently read back on two hosts. No persistent change or release acceptance is claimed.


- **December 5 guarded live-desktop repair candidate:** [The exact EFI-marked live configuration](../../verification/pi4-efi-live-full-redraw-candidate-20261205.json) selects full-monitor redraw only for the validated firmware-display path. The actual GTK installer reaches a stable physical frame in28.3seconds and passes39 pointer moves with1,434 independent observations, all144 grid points nonblack, at43.4C peak. Host tests cover marker emission from Pi4 selection and strict launcher values. Both contexts of small and full-resolution offscreen GBM tests preserve every expected pixel; that narrow control does not reproduce the compositor fault. Earlier GUI-startup query timeout and obsolete-command helper failure remain recorded. Original applications and console1 survive; two-host native/host readbacks pass. Visual usability, unrestricted-profile/sustained thermals, the complete fresh-image launch path and installed desktop remain open; this is a guarded live workaround, not final physical acceptance.


- **December 5 default-profile sustained check:** The same [EFI redraw candidate](../../verification/pi4-efi-live-full-redraw-candidate-20261205.json) also passes with no CPU-affinity, thread-count or priority override (all four CPUs eligible). A short control dispatches74 mouse moves with1,246 independent observations and no blanks, at48.1C peak; median IPC response is57ms, not a measured frame rate. A separately declared180-second scenario dispatches677 moves with15,322 independent observations, all144 grid points nonblack. It peaks at54.1C and ends at52.6C, below the unchanged60C guard; the original sessions and console1 are restored. Both hosts reopen all68 new native context members and21 host companion files. The candidate is committed for review; visual confirmation and complete fresh-image/installed-desktop acceptance remain pending.


- **December 4 passive session observation:** [The bounded live inspection](../../verification/pi4-passive-session-observation-20261204.json) finds the same Hyprland10130 and installer10165 UID1000/start-time identities, with one mapped, non-hidden `live-installer` window. Its current-instance startup log records llvmpipe on efifb_drm. No rendered capture is obtained because grim is absent; no package is installed or screenshot attempt repeated. The absent desktop.env is not fabricated; runtime comes from the actual compositor environment. No restart, configuration or physical-media change occurs. A completed full desktop, accelerated GPU, new exact-image and physical acceptance remain unqualified.

- **December 4 passive continuity:** the preserved diagnostic compositor and mapped installer remain live after 42 hours at 1920x1080. Its actual renderer log identifies llvmpipe software rendering on efifb_drm; GPU acceleration is not qualified. The [scoped observation](../../verification/pi4-passive-desktop-20261204.json) retains the older kernel/compositor identity and missing temperature sensor. No session, display, media or hardware action was taken; native SD/Ethernet and current-release acceptance remain open.

- **GitHub issue:** [#298](https://github.com/jordanhubbard/daemonarchy/issues/298), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** SBC boot, owned FreeBSD source and release integration
- **Direction:** Finish Pi 4 media, installer, installed boot and recovery first; reuse the common infrastructure for Pi 5 without treating Pi 4 drivers as RP1 support. Per the November 20 operator requirement, onboard Ethernet and native SD controller operation are required for completion on both boards.
- **Conclusion:** The [current software checkpoint](../testing-pi-bootstrap-checkpoint-20261108.md) binds source `4cf77572` / kernel `d520d762` to five passed native Pi 4 simulator controls: SD/FDT and USB-only FDT/GENET at 2/8 GiB, plus uncapped 8 GiB UEFI/ACPI USB. Actual payloads, seven probes and natural reset pass. Earlier physical Linux/media observations remain historical controls. The D520 regular USB candidate has passed assembly/readback and exact-queue simulator controls; attended physical boot and final install/desktop/update/rollback acceptance remain open.
- **2026-12-03 physical live UI:** The [normal-configuration checkpoint](../../verification/pi4-normal-live-console-development-20261203.json) renders the graphical installer at 1920×1080 through the real EFI framebuffer using the retained Hyprland/Aquamarine fixes. The operator reports navigating the setup UI. Rendering is llvmpipe on the CPU; no hardware 3D acceleration is claimed. The controller readiness-path failure and the 78°C diagnostic stop remain retained. A separate one-CPU/one-render-worker interactive profile stays open with the original 75°C guard; it reached a 64.2°C peak in the recorded snapshot on passive cooling. Both hosts independently reopen all 21 private evidence members and verify every captured pixel. This is the older USB development image, not fresh-media, unrestricted-profile or installed-application acceptance; native SD, full RAM, reboot and final-distribution gates remain open.
- **Depends on:** ARM-002, ARM-003
- **Implementation:**
  - [ ] Discovery: First SBC bring-up target by operator decision: Pi 4B; record BCM2711 stepping, RAM variant, EEPROM, power supply, U-Boot/EDK2, DTB/ACPI mode and SD/USB boot. Enroll Pi 400 and CM4 as separate carrier/model records.
  - [ ] Discovery: Use a known-good Debian or Debian-based Raspberry Pi OS run, upstream Linux and Raspberry Pi downstream source as behavioral references. Record exact image, resolved config, DTB/overlays, firmware and feature results rather than assuming every Debian image is equivalent.
  - [ ] Establish the standard SBC hwtrace SD/USB layout and deterministic firmware handoff. Match BCM2711 clocks, mailbox/interrupts, SDHCI, GENET Ethernet, xHCI PCIe/DMA and framebuffer; preserve the distinction between firmware-visible and OS-driven devices.
  - [ ] Test the UEFI 3 GiB memory cap and full-RAM DMA correctness explicitly, including 4/8 GiB variants. Build native storage/network/input plus the actual desktop path, then package boot firmware and DTBs as retained inputs.
  - [ ] Finish Pi 4 media, installer, installed boot and recovery first; reuse the common infrastructure for Pi 5 without treating Pi 4 drivers as RP1 support.
- **Evidence:**
  - [x] Five scoped Pi 4 software controls pass with exact kernel, payload and durable reset evidence.
  - [ ] Pi 4B completes the shared exact-image install/desktop/network/update/rollback suite, cold/warm boots and full-RAM USB/storage DMA stress.
  - [ ] Pass physical onboard GENET link, DHCP and bidirectional payload hashes, plus native SD attach/read and approved scratch-write/readback, with cold/warm boot repetition. The November 29 R10 physical ACPI return passes native GENET link/DHCP and 32 MiB payload hashes each way; both SD controllers now attach, but neither finds a card and presence is unconfirmed. Native card I/O, approved writes, full RAM and repeated boots remain open. The November 20 source99 return is historical. Use the [per-board network and SD acceptance](../testing-pi-net-sd.md); simulated FDT success does not close physical support.
  - [ ] Pi 400/CM4 extensions require their own input, carrier, network and storage evidence; Pi 4 completion does not close the Pi 5 item.

### [ ] RPI-002 — Port Raspberry Pi 5 and resolve RP1 and firmware quirks

- **GitHub issue:** [#299](https://github.com/jordanhubbard/daemonarchy/issues/299), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P1
- **Owner:** SBC boot and owned FreeBSD RP1/BCM2712 source
- **Direction:** Deliver the board-specific final image and installed boot, default application/graphics stack and working network; document peripherals still under development per model. Onboard Ethernet and native SD controller operation are completion requirements for Pi 5 as well as Pi 4; firmware-only SD access is insufficient.
- **Conclusion:** The [current software checkpoint](../testing-pi-bootstrap-checkpoint-20261108.md) binds native selected PCIe2 MSI-X/MSI, USB payloads, message-specific interrupts and finite PL011 overflow recovery to source `4cf77572` / kernel `d520d762`. The explicit synthetic profile uses a standard QEMU endpoint; it is not a physical Pi 500 or RP1 peripheral result. Source changes remain draft. Separate D520 regular SD-control/PCIe/full-RAM candidate lanes are prepared with readback evidence; physical boot/MMC ordering, runtime full RAM and real RP1 qualification remain pending. Pi 4 stays first.
- **Depends on:** RPI-001, ARM-002, ARM-003
- **Implementation:**
  - [ ] Discovery: Follow Pi 4 in the SBC implementation queue while researching Pi 5 independently. Inventory C1/D0 stepping, RAM, EEPROM, power/cooling, RP1 and SD/USB/NVMe paths; include CM5 and Pi 500-family carrier/input differences.
  - [ ] Discovery: Compare working Debian/Raspberry Pi OS images, upstream Linux and Raspberry Pi downstream RP1/BCM2712 drivers and bindings. Preserve the reference kernel/config/DTB and EEPROM identities; distinguish mainline gaps from downstream support.
  - [ ] Discovery: Investigate the unmaintained UEFI reference, newer EEPROM display regressions, missing runtime-variable persistence and ACPI/FDT differences. Compare Linux bcm2711 4 KiB and bcm2712 16 KiB builds without assuming Pi 5 requires 16 KiB.
  - [ ] Implement the required RP1 PCIe nexus, interrupts, clock/reset, USB, pinctrl/PWM and Cadence GEM Ethernet support, plus SD/NVMe, display and cooling. Do not equate a DTB import or old UEFI boot report with these drivers.
  - [ ] Choose and retain a maintained boot path per revision; qualify fallback trace persistence without EFI variables, boot-order behavior and power-cycle recovery.
  - [ ] Deliver the board-specific final image and installed boot, default application/graphics stack and working network; document peripherals still under development per model.
- **Evidence:**
  - [x] Selected synthetic PCIe2 MSI-X/MSI data/IRQ/reset and finite UART recovery controls pass; full RP1 and hardware acceptance remain open.
  - [ ] Pi 5 C1 and D0 plus enrolled RAM variants pass final-image boot, full memory/DMA, SD/USB/NVMe, desktop/input, network, thermal and update/rollback tests.
  - [ ] RP1 Ethernet and cooling are exercised natively; USB adapters or manual fan settings do not establish built-in-device acceptance. CM5/Pi 500 results remain separate.
  - [ ] The Pi 5 Model B BCM2712 D0 physical profile passes native SD attach/read and approved scratch-write/readback, plus onboard RP1 Ethernet link, DHCP and bidirectional payload hashes through the actual RP1 interrupt/DMA path. Apply the [per-board network and SD acceptance](../testing-pi-net-sd.md). The prepared early-stage control image only locates firmware/U-Boot/EFI/kernel progress and does not deliver these peripheral results.

### [ ] APPLE-001 — Bring up native Apple Silicon across board generations

- **GitHub issue:** [#300](https://github.com/jordanhubbard/daemonarchy/issues/300), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** Owned FreeBSD Apple platform and boot integration
- **Direction:** Implement graphics/display, input and platform services under ARM-004; examine Apple M4+ WFI register/SIMD state preservation by MIDR independently of PSCI experiments on NVIDIA. Keep new-generation firmware/display/GPU prerequisites open until proven.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-002, ARM-003
- **Implementation:**
  - [ ] Discovery: Enroll M1/M2 reference Macs first and maintain explicit M3/M4/A18 Pro/M5 and emerging-generation rows. Capture board/SoC IDs, ADT/FDT, AIC/DART generation, enabled cores, reservations, firmware and per-OS ESP/Recovery ownership.
  - [ ] Discovery: Record both system firmware and the OS stub stage-2 firmware. Investigate the Apple-confirmed M5 Pro/Max/Ultra raw-boot core restriction using the newer-stub J716s report; do not assume a main macOS update refreshes the stub or apply beta firmware automatically.
  - [ ] Discovery: Use m1n1 proxy/tethered capture and BSD predecessors where appropriate. Separate the default Asahi matrix, Aurora work and unmerged proposals; inspect the latest results rather than an early dead-end claim.
  - [ ] Deliver a recoverable APFS-stub/m1n1/U-Boot/FreeBSD EFI path that preserves macOS and Recovery, identifies the correct ESP and binds board DTB, kernel, firmware payload and loader versions. No generic whole-disk wipe.
  - [ ] Audit existing FreeBSD T8103 support, then implement missing AIC generations, CPU start/idle, DART/busdma, ANS/NVMe, RTKit/SMC and USB/HID before claiming later SoCs. Check entry trampolines and reserved regions in untethered boots.
  - [ ] Implement graphics/display, input and platform services under ARM-004; examine Apple M4+ WFI register/SIMD state preservation by MIDR independently of PSCI experiments on NVIDIA. Keep new-generation firmware/display/GPU prerequisites open until proven.
- **Evidence:**
  - [ ] Each enrolled Mac passes native cold and untethered boot, all enabled cores, idle/SIMD stress, storage and working input before encrypted-root prompts; a QEMU/HVF guest is a different result.
  - [ ] Exact distribution installs without destroying Apple recovery, reaches a usable desktop and network, updates and rolls back its matched boot set, and passes per-model power/peripheral validation.

### [ ] SBC-001 — Port other popular ARM boards with model-specific profiles

- **GitHub issue:** [#301](https://github.com/jordanhubbard/daemonarchy/issues/301), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P1
- **Owner:** Owned FreeBSD FDT/ACPI board support
- **Direction:** Qualify external peripherals and safe board recovery without reusing another model firmware or voltage tables merely because its SoC matches. Integrate each board into the common media and desktop tracks.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-002, ARM-003
- **Implementation:**
  - [ ] Discovery: Enroll ROCK 5B and Orange Pi 5/5 Plus (RK3588), RK3399/RK356x Pine64/Radxa boards, CIX Orion O6-class boards, and representative Allwinner, Amlogic and NXP i.MX8/MNT Reform boards. Record exact carrier and SoC, not just the family name.
  - [ ] Discovery: Compare maintained board firmware, Linux bindings and BSD implementations for regulator/clock/reset, CPU, memory, PCIe/USB/storage and display/network dependencies. Treat Windows-oriented RK3588 ACPI and mainline/vendor FDT modes as separate profiles.
  - [ ] Implement model-specific boot containers/DTBs, clocks/regulators, interrupts, DMA, storage, network and display. Preserve firmware-storage reservations and document runtime NVRAM limitations on SD/eMMC firmware.
  - [ ] Qualify external peripherals and safe board recovery without reusing another model firmware or voltage tables merely because its SoC matches. Integrate each board into the common media and desktop tracks.
- **Evidence:**
  - [ ] Every enrolled board has physical final-image results for its own firmware/mode, media, full RAM, I/O, desktop and network.
  - [ ] Neither RK3588 firmware support nor an OpenBSD/Linux result qualifies FreeBSD; unresolved board prerequisites remain visible in 1.6.

### [ ] QUALCOMM-001 — Bring up Qualcomm ARM laptops as distinct hardware targets

- **GitHub issue:** [#302](https://github.com/jordanhubbard/daemonarchy/issues/302), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P1
- **Owner:** Owned FreeBSD Qualcomm platform and desktop integration
- **Direction:** Integrate native installed boot, graphical installer, battery/lid/suspend and public firmware/package dependencies into the final release profiles.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-002, ARM-003
- **Implementation:**
  - [ ] Discovery: Enroll a Snapdragon 8cx Gen3/X13s and Snapdragon X Elite/Plus laptop profile with exact model and SoC. Inventory firmware, ACPI versus Linux-selected DTB, PSCI, memory/SMMU, UFS/NVMe, USB/HID, WLAN and display.
  - [ ] Discovery: Use upstream Linux/board firmware and BSD predecessor evidence. Existing FreeBSD Qualcomm router drivers or aarch64 architecture support are not evidence for an Oryon laptop.
  - [ ] Implement missing interrupt/CPU/clock/reset/IOMMU and storage/input prerequisites, then native GPU/display and firmware-dependent networking. Retain OEM recovery and a known-good boot entry.
  - [ ] Integrate native installed boot, graphical installer, battery/lid/suspend and public firmware/package dependencies into the final release profiles.
- **Evidence:**
  - [ ] Each model boots all enabled cores, installs, reaches a usable desktop, passes network traffic, device DMA and sleep/resume tests on final media.
  - [ ] Document firmware and driver blockers by model rather than representing VM or another Snapdragon generation as acceptance.

### [ ] ARM-003 — Qualify ARM base, page-size ABIs and package closures

- **December 5 unsigned feed preparation:** [The staged-closure record](../../verification/unsigned-ARM-closure-feed-preparation-20261205.json) resolves every one of the 39 selected image roots from the preserved native repository with no external catalogue or missing dependency. Its 1,161 packages (5,358,274,564 bytes) stage into 900- and 261-asset shards through the unchanged feed tool. The complete source repository archive is rehashed; original shard verification passes on Sparky, and Madmax independently compares every staged payload against the native repository manifest. Preparation takes 343.1 seconds. After both host checks, the current-cycle duplicate extraction cache is reclaimed (the same 5,358,274,564 bytes); the original repository archive and staged payloads remain preserved. Signed catalogues, final input freeze, protected-host signing, native signed resolution and installation qualification remain open. No release goal closes.

- **GitHub issue:** [#303](https://github.com/jordanhubbard/daemonarchy/issues/303), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** FreeBSD base/ports, native build and package release
- **Direction:** Require native aarch64 worker and actual target tests; distinguish cross-build correctness from emulated or hardware runtime. Keep variants isolated in feeds and upgrade selection.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-001
- **Implementation:**
  - [ ] Discovery: Inventory CPU translation granules, IOMMU granules, ELF alignment and actual page size for every profile; distinguish Apple 16 KiB DMA constraints, working DGX 4 KiB, optional DGX 64 KiB and Pi 5 optimized Linux 16 KiB from its 4 KiB-capable baseline.
  - [ ] Discovery: Capture resolved kernel configs, effective boot arguments, dependencies and downstream patch results. Reject silent config-delta losses, patch rejects and wrong target builds.
  - [ ] Choose supported FreeBSD kernel/world/module/package variants through measured compatibility, retaining exact toolchain and source identities. Do not assume Linux user4k or FEX/muvm behavior exists in FreeBSD.
  - [ ] Build and qualify the complete signed base, desktop, compatibility, DRM/firmware, checkout and application closures for each admitted ABI. Check ELF segment alignment, mmap/shared-memory/JIT and DMA behavior.
  - [ ] Include ISO, live and installer-selected roots in native construction, including Epiphany on ARM. Copy the image's required Hyprland/Aquamarine pair into its local repository and refuse missing or mismatched pairs during mastering. Preserve the running 31-root construction; supplement its inputs after it becomes idle rather than changing them in place.
  - [ ] Require native aarch64 worker and actual target tests; distinguish cross-build correctness from emulated or hardware runtime. Keep variants isolated in feeds and upgrade selection.
- **Evidence:**
  - [ ] Native boot and application evidence covers each admitted page-size/ABI variant; incompatible modules and feeds are refused before installation.
  - [ ] Package solving and offline/online installs use the pinned signed closure, with correct missing-application reporting and no x86-only substitutes claimed as native ARM.

**2026-12-03 construction inputs:** The [scoped input/collector record](../../verification/image-package-inputs-development-20261203.json)
retains the missing ARM installer-browser root and missing ISO-local desktop pair.
The selector now emits 39 ARM and 45 amd64 construction roots; the collector
copies and admits the exact Hyprland/Aquamarine pair before mastering. All six
fixture cases pass on the controller and FreeBSD, and both physical custody
hosts reopen every one of the 15 evidence members. These are fixture controls;
normal full-root solving, real archive/media qualification and signed feeds remain
open. The active 31-root constructor stays unchanged and its deadline is retained.

### [ ] ARM-004 — Deliver ARM graphics, input, network and power integration

- **GitHub issue:** [#304](https://github.com/jordanhubbard/daemonarchy/issues/304), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** Desktop, compatibility, owned drivers and ports
- **Direction:** Provide default browser, terminal, editor, file manager and graphical package manager workflows on every desktop profile; keep headless server roles separately declared.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-003, ARM-002
- **Implementation:**
  - [ ] Discovery: Record real DRM/KMS renderer/API capabilities and firmware-framebuffer fallback separately; inventory keyboard/trackpad/external USB, WLAN/Ethernet, audio, cameras, Bluetooth, display outputs and power features per board.
  - [ ] Discovery: Carry forward Mac HID registration order, early encrypted-root input, Broadcom scan-versus-association/resume distinctions, speaker protection and measured sleep drain; separate all Intel T2-only workarounds.
  - [ ] Implement missing native drivers and package matching firmware/Mesa/compositor components; qualify software rendering only with a working display/input path and explicitly record its performance/limitations.
  - [ ] Wire FreeBSD services for network, battery/thermals, lid, safe speaker audio and recovery after peripheral/display loss. Gate features by capability and device revision, with bounded failure behavior and no Linux service substitution.
  - [ ] Provide default browser, terminal, editor, file manager and graphical package manager workflows on every desktop profile; keep headless server roles separately declared.
- **Evidence:**
  - [ ] Real input, native clipboard, display/hotplug, renderer evidence and actual default applications work on each final desktop profile.
  - [ ] Network transfers, Wi-Fi reconnect, audio safety, USB/input after boot/resume and measured idle/suspend drain pass per-model tests; enumerated devices alone never pass.

### [ ] ARM-005 — Ship coherent ARM discovery, installer and recovery media

- **GitHub issue:** [#305](https://github.com/jordanhubbard/daemonarchy/issues/305), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** Installer, verified boot and release engineering
- **Direction:** Qualify signed upgrades/rollback and atomic matched boot-set updates (loader, DTB, kernel, modules and firmware). Retain recovery entries and diagnostics; preserve published bytes and follow the one-session signing rule.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **2026-11-09 integration:** The [RAM installer builder](../arm-ram-installer.md) now takes a complete pinned native kernel set and replaces live kernel/modules, DTBs and matching debug trees together with the exact installation archive. Seven portable archive tests, real native-built kernel-set inspection and seven native ARM64 preflight refusal cases pass ([checkpoint](../../verification/arm-kernel-set-20261109.json)). The refusal inputs retain Omarchy 4.0.4_28; native rebuilt-image/current-Omarchy runtime and final-board acceptance remain open. This does not qualify an ABI or driver.
- **Package-closure extension:** The RAM builder requires a separately pinned, complete native package archive closure, verifies archive identities and dependency edges, installs in dependency order inside a chroot, and checks exact installed versions/ABIs and dependency health. Its local ISO repository receives the same selected archives and a path-free inventory. Sixteen controller controls cover corruption, missing/extra/duplicate/cyclic dependencies, script confinement and pkg-success/script-failure separation. Native input/staging results do not close current-image boot, desktop or physical acceptance; signed-repository and lifecycle admission remain separate.
- **Native RAM checkpoint:** The [current-Omarchy RAM control](../../verification/arm-ram-native-20261109.json) builds the full selected closure, boots through EFI/USB with all eight VM CPUs and 16 GiB RAM, preserves the complete package inventory through `/var` initialization, and writes diagnostics to its own trace partition with post-shutdown controller readback. The initial control retains the 1.5.0 installer UI and produces an oversized image; this is not a rendered desktop or physical-board result.
- **Packed-root handoff and size control:** The [LZMA checkpoint](../../verification/arm-ram-handoff-20261109.json) preserves every original filesystem byte, fits the unchanged raw-media limit, boots through EFI/USB and repeats manual trace readback. Both platform profiles independently inspect the actual UFS2 payload and stage successfully with the pinned real Apple bootstrap. This is a repack of the earlier native filesystem; the standard XZ control fails the unchanged asset-size limit. The full fresh producer with the updated codec now completes natively and repeats exact-image eight-CPU USB boot and manual trace readback. Full 1.6 world/overlay and final acceptance remain open.
- **Bounded media transport development:** [Split-media controls](../split-media.md) preserve a complete raw-image hash in independent XZ parts without removing payloads or increasing either media/asset budget. Thirty real-codec reconstruction, tamper and refusal controls pass. The [full retained-image control](../../verification/split-media-development-20261110.json) is running under a 512 MiB controller cap against the exact earlier full RAM installer; its roundtrip is not yet complete. Release-verifier/current-record/publication integration, matched refreshed-world media and final target acceptance remain open.
- **Depends on:** ARM-001, ARM-002, ARM-003
- **Implementation:**
  - [ ] Discovery: Determine board-specific first-stage prerequisites, EFI/FDT/ACPI boot paths, owned ESP, disk/media layout and firmware redistribution rights. Enumerate raw SD/USB, EFI ISO and platform bootstrap outputs explicitly.
  - [ ] Discovery: Bind source, firmware, DTBs, board revision, ABI, loader/kernel/modules and signed package closures in a manifest. Keep active hardware experiments distinct from normal install/live boot; bounded tracing is automatic under TRACE-001.
  - [ ] Build platform-selected hwtrace and install/live media without pretending one generic USB image provisions every ARM platform. Reuse common payloads while retaining board boot containers and Apple recovery ownership.
  - [ ] Implement SD/eMMC/USB/NVMe selection, preserve-data installs and installed boot, with clear model discovery and unsupported-device explanations. Wrong firmware/board/ABI combinations fail before destructive writes.
  - [ ] Qualify signed upgrades/rollback and atomic matched boot-set updates (loader, DTB, kernel, modules and firmware). Retain recovery entries and diagnostics; preserve published bytes and follow the one-session signing rule.
- **Evidence:**
  - [ ] Fresh and retained-data installs, installed cold boot, interrupted install/download, checksum/signature/ABI rejection and boot-set rollback pass on exact final media per board.
  - [ ] Release manifests and public feeds match downloaded artifacts; packaged image contents and every distributed firmware/license are verified, with no test keys or private captures.

### [ ] ARM-006 — Qualify and document the complete 1.6 ARM distribution

- **GitHub issue:** [#306](https://github.com/jordanhubbard/daemonarchy/issues/306), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P0
- **Owner:** Release QA and documentation
- **Current next action:** Diagnose graphical startup on the [completed full ARM QA image](../../verification/arm-corrected-full-image-20261204.json), then continue exact-image install/desktop/hardware acceptance. The [first two boot profiles](../../verification/arm-full-image-boot-20261204.json) pass the default EFI/kernel/multiuser welcome and keyboard menu, but the live entry reaches the text installer after preparing its RAM overlays. Capture its live-session log before changing graphics or selecting another build. The earlier labelled image and every failure remain retained; rebuilding the already verified QA image is not the next action.

- **Current next action:** Complete installed/native framework and original-source qualification using the repaired parent candidate after exact-head wheel qualification. The repaired ARM image now passes native construction, original verification, independent readback, default-boot trace persistence and all seven packaged-GUI layout cases ([latest record](../../verification/packaged-installer-GUI-native-acceptance-20261205.json)). Original failures remain retained. Complete amd64 closure, full installation/update/recovery, signing and physical acceptance remain open.
- **Direction:** Retain amd64 install/desktop/network regressions and the required release security/signing workflow. Plan publication only after every claimed target has the required release ledger evidence.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-001, ARM-002, ARM-003, ARM-004, ARM-005
- **Implementation:**
  - [ ] Discovery: Allocate a real worker/owner and baseline for every enrolled matrix row, including Pi 4 before Pi 5. Keep evidence identities, missing hardware and upstream prerequisites visible.
  - [ ] Discovery: Design failure cases for reset persistence, malformed firmware tables, NVRAM/media exhaustion, probe hangs, corrupt downloads, wrong ABI, loss of network/input and interrupted upgrades.
  - [ ] Run the discovery/driver matrix and the final exact-image suite as distinct gates; rerun affected checks after changes to signed inputs. Keep native hardware, VM, cloud and synthetic evidence separate.
  - [ ] Refresh hardware support tables, getting-started/install/recovery guides, release notes, README, tutorial/video/slides and other collateral around the actual 1.6 artifacts and limitations. Audit all current support/version claims without rewriting historical records.
  - [ ] Retain amd64 install/desktop/network regressions and the required release security/signing workflow. Plan publication only after every claimed target has the required release ledger evidence.
- **Evidence:**
  - [ ] All required per-target final-distribution checklists have exact artifact/firmware/source identifiers and observed results; no research, four-core workaround or installer exit substitutes for acceptance.
  - [ ] Every unresolved target or feature remains explicitly open; it cannot be silently dropped to make the release green. Published support claims match the reviewed ledger and signed downloaded artifacts.

### [ ] ARM-007 — Qualify ARM servers, cloud systems and virtual machines

- **GitHub issue:** [#307](https://github.com/jordanhubbard/daemonarchy/issues/307), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P1
- **Owner:** Server platform, native workers and release QA
- **Direction:** Qualify headless operation and remote administration explicitly; where a desktop profile is offered, test the real virtual/physical DRM path and input rather than reusing a console-only build worker result.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-002, ARM-003, ARM-005
- **Implementation:**
  - [ ] Discovery: Enroll an Ampere Altra/ARM server profile, AWS Graviton, and a supported ARM cloud alternative; separately retain QEMU/HVF/KVM/UTM and VMware Fusion guest profiles. Record provider instance, virtual firmware, devices and console/recovery channel.
  - [ ] Discovery: Discover NUMA, GIC/ITS, SMMU, PCIe, NVMe, virtio/ENA/network, balloon/entropy/timekeeping and virtual GPU dependencies. A VM on Apple hardware does not test native Apple SoC support.
  - [ ] Implement native boot, cloud/disk-image provisioning, serial/provider-console discovery and recovery, network/storage/device drivers and signed package/bootstrap workflows. Validate large-memory/core-count and page-size behavior.
  - [ ] Qualify headless operation and remote administration explicitly; where a desktop profile is offered, test the real virtual/physical DRM path and input rather than reusing a console-only build worker result.
- **Evidence:**
  - [ ] Exact provider/physical/VM profiles pass boot, all expected CPUs/memory, sustained I/O/network load, timekeeping, update and recovery.
  - [ ] Physical-server, cloud-instance and VM results retain separate scope; desktop claims require the shared graphical acceptance.

### [ ] ARM-008 — Resolve legacy ARM32 coverage and feasibility explicitly

- **December 3 boot-input follow-up:** The [official-image inspection](../../verification/armv7-baseline-inputs-20261203.json) retains the FreeBSD 15.1 ARMv7 GENERICSD download with both published hashes, a complete integrity-checked decode and read-only partition/boot-file inspection. Its fallback EFI application is ARM/Thumb; read-only UFS extraction confirms FreeBSD ARM ELF32 kernel and shell files, and separate 32-bit firmware inputs are present. A second host verifies the full image and both private evidence packets. This is a pristine GA image on a currently maintained release line; patch/source admission, prototype execution and full distribution/board acceptance remain open. The failed inspector option is retained; download and decoding were not repeated. No second VM, active-constructor change, ARMv6 removal or release-goal closure.

- **December 3 prerequisite review:** The [ARM32 record](../../verification/arm32-prerequisites-20261203.json) reconciles the current upstream Tier 2 ARMv7 table, maintained release candidates and selected source support. The allocated ARM64 host reports no 32-bit EL1 KVM capability, while the ARM emulator and 32-bit firmware are present. Exact board enrollment, baseline admission, an emulated/native prototype and full resource/role acceptance remain open; ARMv6 scope rows are retained.

- **GitHub issue:** [#308](https://github.com/jordanhubbard/daemonarchy/issues/308), [1.6.0 milestone](https://github.com/jordanhubbard/daemonarchy/milestone/5).
- **Release target:** 1.6.0
- **Plan:** [Research](arm-research-20261107.md), [implementation and discovery](arm-implementation.md), [release gates](release-1.6.0.md).
- **Priority:** P2
- **Owner:** Architecture and base/ports release engineering
- **Direction:** Present any unsupported ARMv6 or infeasible desktop target as an explicit scope decision with source evidence and prerequisites; retain it in the inventory rather than inventing successful coverage.
- **Conclusion:** Planned for the operator-directed 1.6 ARM program; research and detailed phases are in docs/roadmap/arm-implementation.md. No new platform support is claimed.
- **Depends on:** ARM-001
- **Implementation:**
  - [ ] Discovery: Inventory still-popular ARMv7 boards and older Pi/Zero/BeagleBone-class devices separately from aarch64-capable Pi 3/Zero 2. Record available FreeBSD versions, toolchains, drivers, RAM/storage and intended desktop or headless role.
  - [ ] Discovery: FreeBSD lists ARMv7 separately and newer releases do not support ARMv6. Establish the actual native baseline and product feasibility; do not relabel aarch64 support as all ARM.
  - [ ] Prototype an ARMv7 base/kernel/boot/package pipeline only against an admitted maintained FreeBSD baseline, and measure whether the complete distribution is usable within device resources.
  - [ ] Present any unsupported ARMv6 or infeasible desktop target as an explicit scope decision with source evidence and prerequisites; retain it in the inventory rather than inventing successful coverage.
- **Evidence:**
  - [ ] Each claimed ARM32 target has native boot, working application/role, package/update and recovery evidence for its actual ABI.
  - [ ] Unsupported architectures and unresolved feasibility are disclosed in the 1.6 support matrix and are never hidden by the ARM theme.

<a id="sync-001"></a>
<a id="sync-001-synchronize-current-upstream-omarchy-450-and-freebsd-current-source-and-ports-for-16"></a>

<a id="sync-001-synchronize-omarchy-v460-rc1-and-freebsd-current-source-and-ports-for-16"></a>

### [ ] SYNC-001 — Synchronize final Omarchy v4.6.0 and FreeBSD-CURRENT source and ports for 1.6

- **December 6 final selection:** [The exact input and adaptation record](omarchy-4.6-final-selection-20261206.md) selects final upstream 4.6.0, retains the unchanged CURRENT base and records the operator-designated ASUS H7607BA. Source/ports/compatibility draft reviews are prepared; native packages, rendered desktop, final media and release gates remain pending. Earlier RC1 observations retain their original scope.

- **RC1 battery AC fallback development:** [The paired control](../../verification/battery-UPower-development-control-20261204.json) reproduces the missing charge-hold state when no sysfs AC reading exists. The second commit in [Omarchy draft PR #8](https://github.com/jordanhubbard/omarchy/pull/8) uses UPower line-power state while retaining valid sysfs precedence. All ten Linux test groups pass; six UID-65534 FreeBSD 16 parser executions verify original/patched online, offline and precedence cases with explicit UPower/sysfs data fixtures. Madmax independently verifies the source/test Git objects and reports. Desktop identities and temperature remain unchanged. Real battery/provider behavior, rendered panels, source/port integration and package/image qualification remain open.

- **RC1 Foot retint development:** [The real-terminal control](../../verification/foot-procfs-development-control-20261204.json) reproduces silent theme-update loss when procfs fd links are absent. [Omarchy draft PR #8](https://github.com/jordanhubbard/omarchy/pull/8) adds a kernel `ps` terminal fallback; its new regression fails on unchanged code and all fifteen checks in the corrected test file pass on Linux aarch64. A separate UID-65534 FreeBSD 16.0-CURRENT control without mounted procfs reproduces zero original output and verifies 228 candidate terminal bytes, including the expected background/alpha sequence. Both native cases exit zero; desktop process identities and temperature remain unchanged. Madmax independently verifies all six source bodies through ten closed Git objects and checks the terminal bytes. Rendered Foot evidence, source/port integration and package/image qualification remain open. The queued constructor retains its frozen inputs; the physical desktop was not modified.

- **AMD64 constructor inputs:** The [prepared input record](../../verification/amd64-constructor-inputs-20261203.json) binds both complete selected Git trees and all 45 construction roots to independent two-host readback. Closed bootstrap/cache parents match their retained hashes and pass read-only checks. Ordinary SSH correctly cannot start a VM without its own actual-host WebMux context; no current-source AMD64 build or acceptance is claimed.

- **Reported Snapper migration:** The [native original/patched control](../../verification/issue-334-native-migration-20261203.json) reproduces issue #334's command-not-found failure with the selected upstream source and passes the same migration with the already-selected ports patch. This is an isolated arm64 FreeBSD control; the reported amd64 installed-package update and the issue remain open.

- **Matched ports checkout seeds:** The [closed native source-seed result](../../verification/matched-ports-checkout-inputs-20261202.json) now binds ports `74c6c78d8520` to the exact reviewed code used by the live ARM package build. Both ABI-labelled source packages pass native ARM/AMD64 isolated installation, production materialization, full Git/mode checks and UID-65534 reads, with independent two-host custody. The running build remains unchanged; signed feeds, complete image closures and all original release goals remain open.

- **December 2 integration:** The [cumulative integration record](../../verification/release-1.6-integration-20261202.json) retains all eight open candidate/diagnostics/qualification reviews in one ancestry. All 59 affected portable checks and the current-source ARM64 helper compilation/capability probe pass. Human authority review, canonical receipts, complete package feeds and exact final-media/physical acceptance remain open. The next construction action is completing the full 31-root ARM package selection against the matched current-source jail.

- **Priority:** P1
- **Release target:** 1.6.0
- **Plan:** [1.6 upstream synchronization scope and acceptance](release-1.6.0.md#upstream-synchronization-goal-sync-001)
- **Owner:** desktop, compatibility, source, ports and release integration
- **Direction:** Synchronize the FreeBSD desktop adaptation with final upstream Omarchy v4.6.0 and refresh the owned source and ports forks from upstream FreeBSD-CURRENT before selecting 1.6 release inputs.
- **Conclusion:** The [November 27 RC1 selection record](rc1-upstream-selection-20261127.md) supersedes the 4.5.0 selection and records the exact RC1 import and scoped native evidence. The historical [November 24 synchronization and PMC refresh](pmc-1.6-review-20261124.md) records the imports, all six main/release branch pairs synchronized and all 28 review heads containing main at that observation. The [November 23 review](pmc-1.6-review-20261123.md) retains the earlier cutoff. Matched native rebuilds, adaptation of the newest desktop package and release qualification remain open. Preserve the Pi 4-before-Pi 5 priority.
- **Historical development candidate, November 9–10:** [Source PR #82](https://github.com/jordanhubbard/daemonarchy-src/pull/82) imports CURRENT at `d0fd70983b6b` while retaining the ARM preload and normal-trace work; the explicit full-tree common ancestor avoids misleading vendor-root merge conflicts. Two NVMe conflicts retain both owned and upstream behaviors with distinct flag bits. The [preflight and candidate record](../../verification/sync-001-development-20261109.json) preserves exact parents and the original ports-conflict preflight. [Ports PR #56](https://github.com/jordanhubbard/daemonarchy-ports/pull/56) now records the resolved import: all 229 upstream differences are within the retained downstream set, 35,528 category entries resolve, and native ARM64 make evaluates 35 current owned origins with two explicit amd64-only guards. All 300 declared direct dependency origins exist; 23 controller cases and four real Aquamarine source patch controls pass, with one hosted-native controller skip. The historical desktop-origin probe failure and its earlier rename remain explicit. [Native Aquamarine compilation](https://github.com/jordanhubbard/daemonarchy-ports/blob/2f98c787cf7ac28ea815b843597096ba01aefa89/verification/native-aquamarine-20261110.json) now succeeds under UID 1017 with read-only inputs and one low-priority compiler job. Three upstream tests pass; `simpleWindow` fails without a running Wayland compositor, so package creation and graphics acceptance remain unqualified. The global CLI rejects the inherited scale-limits field, while the developer CLI parses it and reaches the human authority-review gate; no policy pin or limit was relaxed. The ports manifest review branch now matches the owned GitHub default `main`. Native amd64, signed package closures, rendered desktop acceptance and lifecycle/human review remain open. The explicit ARM64 controller now passes 29 native FreeBSD cases and a clean pinned CLI plan, while preserving amd64 plans and refusing root/cross-architecture execution. The pinned unprivileged ARM64 aggregate build on a 16 GiB worker was [interrupted before any completed phase was established](../../verification/native-arm-source-build-recovery-20261110.json). The original disks remain preserved; recovery in disposable overlays found no terminal controller record and a zero-filled log candidate. The [clean independent rebuild](../../verification/native-arm-source-build-r2-20261110.json) completed all five native ARM64 phases with exit zero: world, kernel, base packages, release objects and distribution sets. All [529 artifacts](../../verification/native-arm-source-build-r2-artifacts-20261110.json) and phase logs were independently hash-verified after export. Private covered mountpoint permissions were corrected without restarting the controller or changing read-only source bytes. The kernel archive matches the compiled object and the new EFI/Lua retain automatic-trace markers; the subsequent [private CURRENT ARM64 worker boot](../../verification/native-current-arm-worker-boot-20261110.json) passes with matching kernel/userland OSVERSION `1600031`, exact compiled kernel and set-bound EFI, shell, libc and header identities. This lab-key-bearing disk is not publishable installer media; matched package closure and final installer boot/install/desktop/recovery remain open. The [packed mastering controls](../../verification/packed-media-mastering-development-20261110.json) now distinguish static `inspect` from native `verify`, refuse unavailable native verification without success, validate complete packed contents and bounded package aliases, and exercise real read-only native Python/SQLite import with a missing-extension failure. These retained/helper controls do not qualify final CURRENT installer media. The [matched CURRENT compatibility controls](../../verification/native-current-omarchy-compatibility-20261110.json) now pass all 31 tests without skips using read-only pinned Omarchy 4.5/compatibility sources, including real native GIO and WPA parsing with explicit fixture boundaries; the initial QA setup failures remain retained. Rendered desktop, real AP/radio and final release acceptance remain open. Native amd64 execution, full matched desktop closures, signed ARM/x86 media, physical and lifecycle acceptance remain required.
- **Depends on:** none
- **November 28 native progress:** The [bounded ARM/amd64 record](../../verification/native-current-kvm-build-development-20261128.json) retains the expired original ARM attempt and separate operator-allocated M5/HVF cold build (8 CPUs, 16 GiB, four jobs), with all 168 controller tests passing and all five cold source phases returning zero. All 531 artifacts, 516 package records, eight full installer sets and 115,685 source blobs pass independent review and two-host custody. The isolated 751-node kernel consumer and fresh full host/source guards pass. Its private matched ARM world now boots at API 1600032 with exact set-bound files, loaded modules and 7,268 core metadata entries; changed-port closures and final product acceptance remain open. The [private LLVM19/ATF record](../../verification/native-llvm19-atf-development-20261128.json) records native 64/32-bit C/C++ consumers, ATF's original full 383-case installcheck plus five bootstrap tests, and two-host custody. Draft ports fixes retain all original tests and frozen release pins. Matched ARM products, full canonical SDK/TCB/lifecycle, hardware and final release acceptance remain open.
- **Qualified dependency consumer:** The [native SDK record](../../verification/native-llvm19-atf-development-20261128.json) now includes the original Python3 meta-port's eight payloads, a 35-provider private SDK and the unchanged full pkg suite (609 passes, the same two root-only skips, all 150 C cases passing). Independent raw-report and copied-database review passes on two hosts. Inspector sidecar effects and wrapper identifier-oracle failures remain retained; the new pkg artifact now passes separate verification of all 77 payloads and original hooks, its exact packaged frontend suite (459 passes/two root skips), and first privileged execution of both skipped bodies. All 358 new custody files, raw reports, payload checksums and 34 unchanged non-pkg SQL rows independently verify on both hosts.
- **ARM package context:** The [separate native ARM record](../../verification/native-arm-bootstrap-pkg-development-20261129.json) verifies 32 official bootstrap packages and 15,735 payloads, then the original eight-payload Python meta-port in a private 33-provider context. Pkg's original nine targets pass. A retained first full-suite failure exposes an extra wrapper cache export; paired controls isolate it. The same built artifact passes all unchanged 611 cases as 609 passes/two root skips in the corrected context. Its exact sealed frontend run passes 459 of 461, and both original root-only bodies pass separately. All 5,641 source/derivation/report and 352 sealed-runtime evidence files independently verify on two hosts. The official bootstrap dependencies remain outside source-qualified SDK/TCB/advisory admission. The completed amd64 QA VM is cleanly stopped and its reservation released; full changed closures and release acceptance remain open.
- **ARM zstd candidate:** The [original native security-candidate record](../../verification/native-arm-zstd-security-development-20261129.json) retains passing original construction/check targets and all 29 sealed payloads. The old library fails three of six streaming-history controls; the exact packaged candidate passes all six. All 353 evidence files, inner checksums, raw results and full worker/core guards independently verify on two hosts. No normal installation or release-pin selection occurs; ARM Python/LLVM19/ATF closures and canonical release admission remain open.
- **ARM Python312:** The [separate original native follow-up](../../verification/native-arm-python312-development-20261129.json) passes the full unchanged 492-module suite once (462 passes, 29 skips, one resource denial), all 8,031 payloads and the native extension/grammar/ABI/embedding consumers. Eight private real-hook transactions complete without replaying the first five; an independently reproduced meta digest cache transition and a separate directory-timestamp-only diagnostic postguard failure remain retained. All 21,078 source/report/payload/SQL evidence members reopen on two physical hosts. XML skip/identity limits remain explicit; combined ARM closures and canonical acceptance stay open.
- **Implementation:**
  - [x] Select upstream Omarchy v4.6.0-rc1 at `745271ccd293fc2e7a233b269004a9926a5c6cb4`, as directed by the operator; the [RC1 record](rc1-upstream-selection-20261127.md) records the annotated tag identity and superseded stable selection.
  - [ ] Review the delta from the packaged 4.0.4 baseline and synchronize applicable desktop and compatibility changes with native FreeBSD service behavior; document adaptations and omissions.
  - [x] Import upstream FreeBSD src main (CURRENT) and ports main into their owned forks, retaining Daemonarchy changes and recording upstream/fork revisions and conflict decisions in the [November 24 refresh](../../verification/upstream-sync-pmc-review-20261124.json).
  - [ ] Rebuild matched world/kernel/modules, checkout seeds, package closures and installer images for amd64 and aarch64 with exact ABI/toolchain and feed identities.
- **Evidence:**
  - [ ] Reviewed upstream-to-fork revision manifests, ancestry and conflict decisions for all three upstreams.
  - [ ] Exact-artifact native, VM and required physical desktop, installation, update and rollback regression records, including existing amd64 and enrolled ARM targets.

The [November 30 matched-source checkpoint](../verification/native-current-source-systems-20261130.json)
records complete native `e63a89ed5d7a` CURRENT construction on amd64 and aarch64. Independent
custody verifies all 539 AMD64 products (527 packages) and all 531 ARM64 products
(519 packages), original phase logs and all eight installer-set references.
Separate fresh native systems boot the exact new kernel/userland, compile and
execute a C probe, and each pass all 81 original UFS cases with zero failures or
skips. Both VMs shut down cleanly and their immutable inputs remain unchanged.
The selected runtime suite is one original UFS program; it is not the full FreeBSD
ATF suite. These private build and test images do not qualify final media, the
Pi 4 USB handoff, changed desktop/package closures, signing, physical profiles or canonical
lifecycle/SDK/TCB admission. No 1.6 goal or platform row is closed by this checkpoint.

The [December 1 kernel/module/package checkpoint](../verification/native-current-kernel-modules-pkg-20261201.json)
records supported external source-revision metadata and genuine native kernel
rebuilds without changing the audited source trees. Fresh private source-system
images again pass native boot, compiler execution and all 81 original UFS cases
on each architecture. Kernel-matched module repositories contain 259 AMD64
packages (240 built, 19 fetched) and 222 ARM64 packages (all built), with zero
failures or skips, complete dependency/hash/ABI checks and independent full-byte
custody. Both native DRM/VirtIO module install/load/unload/delete consumers
restore the original inventories and core files; they do not test GPU rendering.
Each architecture's actual new bulk `pkg` passes 459 unprivileged frontend
cases, both root-only cases and all 150 original C-unit cases linked to its
exact packaged library. Original actors, assertions and bounds remain intact.
The record retains failed observers and the LLVM retention-hook failure; full
LLVM tests and desktop/application closures remain open. These engineering
images are not the Pi 4 USB image. Canonical lifecycle, final media, signing and
all original release/platform requirements retain their scope.

### [x] ARM-PI5-MEM-001 — Explicit Pi 5 bootstrap memory profiles

- **Priority:** P1
- **Owner:** product diagnostics tooling
- **Direction:** Keep capped discovery compatible and make uncapped experimental inputs explicit
- **Conclusion:** Explicit bundle profiles and validation are implemented; native base-image readback and usable-RAM acceptance remain separate
- **Depends on:** none
- **Implementation:**
  - [x] Add validated memory profile, queue and retained base-profile audit identity
- **Evidence:**
  - [x] Eighteen host controls plus retained-input default/uncapped staging and repeatability checks; no image or physical boot claim

### [ ] TRACE-001 — Make installation media trace every boot and installation

- **December 4 complete-image boot:** [The original offline decoder](../../verification/arm-full-image-boot-20261204.json) reads the actual default-boot COW child after clean shutdown: loader/pre-exit and init stages persist, with all 32 initialized slots accounted for. The init console payload is truncated at its declared 2,048-byte limit, installer-stage trace is not recorded, and the early-kernel backend is not enabled. This does not close reset, installer or physical persistence acceptance.

- **December 4 exact-image VM persistence checkpoint passed:** [The repaired native case](../../verification/default-installer-trace-persistence-native-20261204.json) observes the console before any input, exercises the shipped installer with an absent configuration, and records its expected exit1 without reaching disk layout. After normal shutdown, the unchanged decoder recovers pre-exit, init and the exact two delivered installer events. Both independent hosts verify all 119 packet members and replay the original decoder. The second reader initially lacks mtype; its original unreadable result is preserved, then a private distribution-package prefix supplies that prerequisite without changing system packages, decoder bytes or assertions. Successful full installation, reset survival, physical acceptance and release readiness remain open.
- **December 5 packaged-image GUI checkpoint passed:** [Native packaged GUI acceptance](../../verification/packaged-installer-GUI-native-acceptance-20261205.json) binds image `a3ba5218` to frozen candidate `95f4c040`. Seven UID1000 Wayland allocation cases pass: full width, terminal-tiled welcome/keyboard/account, short account before/after scrolling, and restored full width. Persistent footer controls remain in bounds and stationary during scrolling; screenshots were inspected. Full native source readback proves only the declared Python shebang rewrite, and no packaged GUI file or compositor was replaced. The VM uses virtio_gpu with llvmpipe; this proves no physical GPU acceleration. Normal shutdown, closed-COW check and ending whole-source-image hash pass; both independent readers verify all 196 packet members. Initial source-hash and obsolete-dispatcher admission failures remain preserved. Full installation, physical acceptance, current documentation approval and all eighteen release goals remain open.


- **December 4 serial-control repair under native qualification:** [The source controls](../../verification/serial-installer-duplex-repair-development-20261204.json) reproduce the unchanged sender timeout with an 801-byte echoed socket-pair payload and deliberately small buffers; the duplex sender transfers and receives all 801 bytes exactly. Ownership, original-deadline and byte-budget refusals pass. Reversing only duplex transfer and passive post-boot readiness restores every original source byte. The guest control and original decoder are unchanged. A distinct fresh native case is running under its own queue ticket; installer and offline persistence results remain pending.

- **December 4 rebuilt media and first execution:** [Native image construction, original verification and both independent raw/XZ reads pass](../../verification/repaired-installer-native-image-development-20261204.json) for `95f4c040`; the builder closes normally with a clean unmounted work volume. [The distinct trace attempt](../../verification/default-installer-trace-transport-failure-20261204.json) boots to a root console and preserves pre-exit/init records through normal shutdown. Its serial sender times out on the final staging command after forty successful transfers, so installer events remain unrun/not recorded. Review also finds an early newline that makes full default-timeout preservation unproven. The next repair covers duplex serial transfer and passive console readiness together, with an unchanged-baseline backpressure control and a distinct fresh native case. All image identity, actor/fence, line/byte and deadline bounds remain; no trace or release goal closes.

- **December 4 native execution started:** [The current build and watcher record](../../verification/ARM-candidate-build-and-trace-watcher-recovery-20261204.json) confirms the actual candidate QEMU process and original FIFO grant. Repository, preparation, real-provider and live-desktop controls exit zero; native image construction is running. The first follow-up watcher stops because the CLI returns nonzero for its valid queued receipt. Recovery inspects and resumes that exact admitted ticket, preserving the original helper/frozen inputs and all predecessor/export/readback/closure checks; it requests no replacement ticket or builder. Default-boot/offline trace acceptance remains unrun, and current candidate documentation approval remains stale.

- **Validation subject clarification:** The prepared controls validate their controller worktree. [The execution-preparation record](../../verification/default-installer-trace-execution-preparation-20261204.json) now also records the actual `95f4c040` check: documentation authority remains stale at required SHA-256 `69ca168d…`, pending the already-requested human review. No marker was changed; preparation validation is not candidate authority approval.

- **December 4 repaired-media execution preparation armed:** [The exact preparation record](../../verification/default-installer-trace-execution-preparation-20261204.json) binds the serial companion, pinned guest control, FIFO follower and unchanged offline decoder. Local transport roundtrip, refusal and 900-byte line-bound checks pass; both hosts verify all ten packet members. A live watcher waits for the existing builder to actually run before enqueuing its distinct default-boot job. It requires complete image readbacks and clean normal predecessor closure before acquiring that job. The 1,800-second disposable VM attaches only its serial-tagged boot disk; native preflight and post-shutdown offline event equality remain unrun. The original builder and physical Pi4 are unchanged. Project authority validates; the existing missing project test receipt still fails the aggregate verifier. No trace/reset/installation or release goal closes.

- **December 4 installer preflight control prepared:** [The bound disposable-media control](../../verification/installer-preflight-trace-control-preparation-20261204.json) invokes the unchanged shipped installer with an absent configuration before disk-layout code loads. It requires actual local trace and delivered installer facts, plus a separate original offline decode after shutdown; no installation target is attached. Syntax, lint/format and refusal on this non-FreeBSD controller pass. The native case remains unrun pending repaired media and its worker window; this preparation closes no trace, reset, installation or release gate.

- **Priority:** P0
- **Release target:** 1.6.0
- **Owner:** Diagnostics, loader/kernel, installer and release engineering
- **Direction:** For 1.6, trace standard boots and installations automatically to a writable hwtrace partition on default media; prefer target-described, LLM-assisted hwtrace customization for new hardware and collect early boot/post-mortem evidence without a Run experiment menu.
- **Conclusion:** Operator direction 2026-11-09. Preserve published artifacts and normal installation behavior; implementation, default-media persistence and physical acceptance remain open.
- **Development checkpoint:** Native EFI construction now appends initialized 256 MiB DATRACE storage and verifies both GPTs and 201 raw-map files. The augmented image boots as USB with a virtual entropy device, but its same-disk ISO root prevents a writable trace mount; independent native write/remount/readback passes. [Exact results and remaining scope](../../verification/install-trace-native-20261109.json); RAM-root persistence, amd64 BIOS integration and automatic capture remain open.
- **RAM-root write control:** [Native EFI/USB RAM boot and readback](../../verification/arm-ram-native-20261109.json) demonstrate manual same-medium trace persistence without the raw-root conflict. The later [LZMA repack](../../verification/arm-ram-handoff-20261109.json) fits the unchanged raw-media budget. Automatic loader/kernel/installer capture, final default layout and the failing compressed-publication budget, interrupted writes, reset/power loss and physical acceptance remain open.
- **Boot-medium binding prerequisite:** [Source PR #81](https://github.com/jordanhubbard/daemonarchy-src/pull/81) and its [exact checkpoint](../../verification/install-trace-media-20261109.json) add read-only EFI discovery of the owned trace partition, with seventeen production-parser sanitizer controls and six native-built EFI VM outcomes. Foreign, ambiguous, read-only, malformed-tag and optical cases cannot retain a stale writable identity. No normal-boot capture or image/raw-map write admission is claimed.
- **Automatic loader-start checkpoint:** The subsequent [native evidence](../../verification/normal-boot-trace-20261109.json) proves an automatic `loader-ready` record before menu input, retained records across fresh-process restart and controlled warm reset, partial-slot preservation, repeat-call idempotency and thirteen zero-write media refusals. New EFI media carries 32 NORMAL slots and 233 mapped files with declared archive/image identity and fresh FAT extent admission. Kernel/pre-exit/init/installer capture, clone-independent target/session identity, full-media reconstruction, actual interrupted writes, physical power loss and amd64 acceptance remain open. The historical RAM-root and discovery controls above retain their original scope.
- **Pre-exit development checkpoint:** [Native ARM64 evidence](../../verification/normal-preexit-20261110.json) adds a separately checksummed pre-exit bank before the memory-map window, restart/partial retention and read-only/foreign-disk controls. It retains one writable-primary backup-GPT discrepancy; kernel/init/installer, final-media, amd64 and physical gates remain open.
- **Hybrid layout checkpoint:** [Native BIOS/EFI preservation](../../verification/hybrid-trace-layout-20261110.json) retains the amd64 boot partition, both firmware boot paths and single-ESP automatic capture. Default amd64 identity/loader integration and automatic BIOS capture remain open; the unchanged raw-size gate fails for the augmented retained payload.
- **Default assembler integration:** [Native dual-boot/ARM controls](../../verification/default-hybrid-trace-20261110.json) cover the shared archive-based default path, amd64 EFI both-stage capture, preserved BIOS boot, optical/read-only/foreign refusal and ARM regression. Complete selected Poudriere composition, automatic BIOS tracing, deeper stages, final budgets and physical gates remain open.
- **Boot correlation checkpoint:** [Native v3 nonce controls](../../verification/normal-boot-identity-20261110.json) distinguish cloned ARM64/amd64 boots, bind the two banks, retain restart history and explicitly handle unavailable RNG. Stable target descriptors, kernel/userspace query, deeper capture and physical/final-media gates remain open.
- **Kernel/userspace correlation:** [Four native RAM-root controls](../../verification/normal-boot-userspace-handoff-20261110.json) query the exact loader partition/session/nonce through kernel kenv in init/rc, with explicit RNG absence on both architectures and only current-slot writes after shutdown. Minimal fixtures retain separate ARM CURRENT and amd64 historical-runtime scope. Automatic deeper-stage persistence, full refreshed media and physical acceptance remain open.
- **Complete retained live root:** [Native RAM assembly and EFI USB control](../../verification/full-ram-live-control-20261110.json) preserves every original payload path and owned Lua hook, verifies 269 live package identities and SQLite, and reads back same-medium writes with native/Linux FAT checks. Raw and xz budgets pass. BIOS attempts, final CURRENT composition, ARM shared-helper runtime, installation, desktop, signing and physical qualification remain open; retained 1.5.1 inputs do not qualify the release.
- **BIOS/root-inode follow-up:** [Large-preload handoff control](../../verification/bios-large-ram-handoff-20261110.json) corrects a first-GiB bootstrap alias and reaches native init with the full retained payload. Returned manual files and inventory pass, but the input root inode was 0700 and the final serial shutdown oracle was absent. The earlier inventory excluded that inode. Native authoring now refuses malformed/missing root entries and applies their exact declared metadata; a full repaired rebuild and non-root runtime checks remain pending.
- **Repaired full root:** [Exact root-inode/readback and BIOS control](../../verification/full-ram-root-corrected-20261110.json) verifies 62,776 entries including root, all 269 package identities and SQLite as UID 65534, guest-requested synced shutdown and returned native/Linux FAT integrity. Only 19,892 DATRACE bytes change. Raw/xz budgets and round-trip hashes pass. The exact same image also passes EFI USB boot, root/UID-65534 inventory and SQLite, both-stage loader/kenv correlation, shutdown and native/Linux FAT readback with only 20,430 DATRACE bytes changed. Final CURRENT/install/desktop/physical gates remain open.
- **Default rc capture:** [Bounded USB device-I/O repair](../../verification/usb-bounded-device-io-20261110.json) retains the original 522,240-byte CAM read failure and two passing same-LBA fixture boots. The corrected complete retained root now captures all 6,232 kernel-log bytes through its actual default rc service, with all three boot banks, only 10,754 current-session bytes changed, untouched installer log and passing native/Linux FAT checks. Real installer, final CURRENT, ARM/BIOS, deeper-stage, interruption and physical gates remain open. The initial separate read-only runtime audit timed out in its ELF dependency scan after passing tool/import/GTK checks; its failure is retained. The replacement audit described below completes the full scan.
- **ARM64 v4 build and runtime:** [Native pinned-source EFI build](../../verification/normal-v4-arm64-build-20261110.json) passes the ARM64 stand build and media/record/FAT/block-map/Lua controls with separate unprivileged objects and read-only source. [Two actual EFI/USB CURRENT-base boots](../../verification/normal-v4-arm64-runtime-20261110.json) now pass v4 kernel/userspace handoff and production default rc capture, retaining all 5,296 sampled kernel bytes per boot. Each changes only 9,837 current-session bytes; the second preserves the whole first session with a fresh nonce. Both returned FATs pass native/Linux checks. Complete packaged ARM media, real installation, earlier kernel/panic capture, reset/power loss and physical acceptance remain open; amd64-only fixtures supply no ARM result.
- **Installer source integration:** [Bounded evidence relay and real engine hooks](../../verification/installer-evidence-integration-20261110.json) now cover phase/archive/selected target/partition/package registrations and the actual post-export EXIT status. Privacy projection, sequence/retry/refusal, safe trace-file replacement and the real handler retaining a mocked export failure pass 81 groups natively without skips. A real EFI/USB relay control now records ten typed events and controlled status 37 without the fake secret marker; a second control proves two-frame incremental append and first-bank preservation. All four banks and native/Linux FAT checks pass. It also reproduces and repairs missing-provider init readiness using a bounded read-only wait, with no payload-write retries. Complete installation and failure during a real export remain unqualified. The separate retained amd64 read-only audit now completes all 8,006 paths/2,395 dynamic ELF dependencies with unchanged-image and owned-cleanup checks.
- **Depends on:** ARM-002, ARM-005
- **Implementation:**
  - [ ] Design observe-only loader/kernel/installer tracing with bounded early capture, exact media identities and a standard writable hwtrace partition; keep active experiment queues separate from normal installation.
  - [ ] Update new-hardware documentation and tooling around a conversational hardware description and a coding LLM; reassess separate generic pre-built diagnostic assets without changing published bytes.
- **Evidence:**
  - [ ] Exact-image VM and physical boot/install, failure/reset and post-mortem readback prove automatic trace persistence without opting into an experiment menu; unsupported persistence windows remain explicit.

### [ ] RECOVERY-001 — Expose the rescue console after graphical startup fails

- **GitHub issue:** [#326](https://github.com/jordanhubbard/daemonarchy/issues/326)
- **Release target:** 1.6.0
- **Priority:** P1
- **Owner:** diagnostics Component
- **Direction:** For issue #326, stop a failed SDDM restart loop and activate ttyv0 automatically after the existing startup/crash grace period; preserve authenticated recovery and healthy graphical sessions.
- **Conclusion:** The unchanged 1.5.1 image reproduces a hidden rescue menu after a normal package update. The rescue-only candidate now passes portable and native amd64/ARM64 controls plus actual amd64 UEFI/GELI/KVM startup, authentication, failed-retry, healthy-desktop, desktop-loss and successful-retry checks. See the [bounded native record](../../verification/rescue-console-development.json). Resulting release-media qualification remains open; package-closure repair is separate and no deployed fix is claimed.
- **Depends on:** none
- **Implementation:**
  - [x] Handle initial graphical failure and an unsuccessful authenticated desktop retry without requiring function keys, SSH or persistent SDDM configuration changes.
- **Evidence:**
  - [x] Run original portable rescue/security controls and independent exact released-image FreeBSD VM checks for automatic menu visibility, healthy-desktop preservation, authenticated retry and boot-environment recovery.

### [x] RELEASE-FLOW-001 — Keep release branches forward integrated into owned main

- **Priority:** P1
- **Owner:** release
- **Direction:** Use release/1.6 across the six owned repositories; keep main cumulative except explicitly documented release-only workarounds.
- **Conclusion:** Main and the 1.6 release line are integrated through PRs #360 and #361. The local hourly service passed all six repository audits on December 3, using complete-graph ancestry where proved and the original local patch/exception checks where needed. The [integration and cleanup record](../../verification/release-integration-cleanup-20261203.json) retains the exact revisions and audit evidence. The operator-approved documentation marker remains current; this closes release-branch flow controls, not native or final-release acceptance.
- **Depends on:** none
- **Implementation:**
  - [x] scripts/check-release-branches.py; release/branches.json; .github/workflows/release-branches.yml
- **Evidence:**
  - [x] tests/release-branches.py; all six live owned main/release audits pass.
  - [x] Activate the local hourly audit and verify a successful six-repository service run; hosted CI is bypassed by operator direction.
  - [x] Operator approved the exact `394702c1` candidate and authority `sha256:8aed5877f64ac3760907823315cfb4496fc20ff11a92b80a16fe9933366548a8` on December 3, 2026; recorded with the canonical documentation-review command. This is documentation approval only; native and release acceptance remain separate.

- **ARM LLVM19/ATF follow-up:** The [scoped native record](../../verification/native-arm-llvm19-atf-development-20261129.json) verifies the official LLVM/Lua bootstrap payloads, a private Automake dependency fixture and ATF construction plus its full 383-case runtime (374 passes, two expected failures, seven skips) and five bootstrap tests. All 112 ATF payloads and both C compiler probes pass. All 7,975 custody members independently reopen on two physical hosts. Both original Automake full suites time out at 1,200 seconds and six completed failures remain open; local-add cleanup, cache derivations, wrapper failures and exact boundaries remain retained. Full GNU/source-compiler qualification, combined ARM closures and canonical release admission remain open.

- **Combined ARM SDK consumer:** The [changed dependency context](../../verification/native-arm-combined-sdk-development-20261129.json) now passes source Python312 revision 5 solver/payload/API checks and the unchanged original pkg611 as 609 passes/two root skips. The exact installed pkg artifact separately passes all 77 payloads, frontend459/two skips and both privileged bodies. Original sample-file and private registry directory timestamp effects remain explicit, with failed oracles preserved and no successful transaction replay. All 8,998 custody members and owned SQL comparisons independently verify on both physical hosts. GNU profiles, selected compiler/source qualification, canonical receipts and final release acceptance remain open.

- **ARM full GNU tool profile:** The [separate original full check](../../verification/native-arm-GNU-complete-tools-development-20261129.json) passes in 540.85 seconds under the unchanged 1,200-second bound: 2,782 passes, 172 skips, 37 expected failures and zero failures/errors. All 1,378 selected files have terminal results. Actual GNU strip and Objective-C++ runtime probes, 6,473 added payloads, 35 preserved provider rows and all 37 stable runtime rows pass. Both hosts reopen all 11,851 custody members. Earlier BSD make failures/timeouts and added verifier failures remain retained; selected source LLVM19 revision 6, canonical receipts and final release acceptance remain open.

- **ATF/zstd integration:** [Ports PRs #134 and #133 have merged](../../verification/ports-atf-zstd-integration-development-20261129.json) into owned `daemonarchy` at `e7f27e8c` and `a3f5479c`. Both tested PR heads are ancestors of the live remote. The full resulting tree changes only three original source metadata files and adds the two reviewed development records; every other original Git body/type/mode is exact. These fixes have native amd64 and ARM results and independently reopened evidence. Frozen release pins, public packages/tags, canonical receipts and final acceptance remain unchanged/open.

- **Current AMD64 Pathspec:** The [original source and exact installed qualification](../../verification/native-amd64-pathspec-development-20261129.json) passes all ten original targets and both full pytest runs: 200 methods and 148 subtests each, with all 294 optional-backend subtest skips retained. All 105 target and 1,625 bootstrap payloads, five real-Git cases and inherited provider rows verify. Both hosts independently reopen all 2,524 regular custody members and four symlinks. Ports PR #103 has merged into owned `daemonarchy` as `6d9196f7`, preserving the existing ATF/zstd tree plus exactly its five reviewed paths. The separate AMD64 worker shuts down gracefully with all four parent image identities unchanged and its own lease released. Earlier metadata/readback failures remain retained; current ARM, canonical and final release acceptance remain open.

- **Selected ARM LLVM source product:** The [source revision 6 record](../../verification/native-arm-llvm19-source6-development-20261129.json) records the original default/DOCS build passing in 3,894.85 seconds, its retained test-bridge failure before any upstream cases, and exact packaging plus native C/C++20/LLD/IR consumers. Both hosts independently reopen all 39,371 custody members and 156 symlinks, all 11,182 target and 16,727 bootstrap payloads, and full provider-row guards. The original test prerequisite performed staging; the separate continuation reuses its unchanged completion cookie. Existing PR #93 and full upstream suites remain open. Image production is the immediate priority; the completed qualification VM shuts down cleanly before its deadline and its artifacts are retained for reuse.

### [ ] RC-PHYSICAL-001 — Prepare and qualify fresh 1.6 RC physical installs

- **Priority:** critical
- **Owner:** jkh
- **Direction:** Prepare traceable arm64 and amd64 release-candidate media and test fresh physical installation on the Pi4 SD card and authorized Intel MacBookPro16,1 SSD.
- **Conclusion:** In progress. Native Pi4 and amd64 RAM-live candidates are assembled and independently hash-verified, and retained Intel Mac work is preserved. The first physical Intel Mac reboot attempt did not restore remote access within its original ten-minute observation limit; console evidence is needed to identify the failure stage. No fresh 1.6 RC physical installation or acceptance yet.
- **Depends on:** none
- **Implementation:**
  - [x] Set the candidate version in VERSION and literate.project.json.
  - [x] Run the original native build-iso.sh workflow and retain exact RAM-live candidate identities.
  - [ ] Complete the selected native installed package closures and frozen feeds for both ABIs.
  - [ ] Qualify fresh physical installation, installed boot, desktop, networking, update and recovery.
- **Evidence:**
  - [x] [Native RC assembly and first physical boot observation](../../verification/rc1-physical-preparation-20261202.json) binds the exact candidate bytes and preserves unresolved outcomes. The private Intel Mac bootstrap retains its existing SSH identity locally; its kernel/userspace entry remains unconfirmed. Pi4 SD writing still awaits its approved debug channel.
  - [ ] Existing 1.5.1 publication remains current. Complete package closure, physical acceptance, signing and publication gates remain open.

### [ ] RPI-DISPLAY-001 — Boot a private Pi software desktop control without Ethernet

- **Priority:** P1
- **Owner:** desktop and diagnostics Components
- **Direction:** Retain Pi 4 display progress and prepare separately selected Pi 5 firmware test media on the build controller.
- **Conclusion:** Opt-in startup passes exact-image generic ARM64 UEFI desktop, framebuffer, emulated USB keyboard and no-network-device boot controls. Compositor exit resumes the trace cycle and clean guest reboot. Physical Pi 5 and full product acceptance remain open; this control uses software rendering.
- **Depends on:** RPI-001
- **Implementation:**
  - [x] Additive root/firmware inputs, opt-in startup before network handover, isolated RAM runtime and bounded socket readiness.
- **Evidence:**
  - [x] Five overlay preservation checks, existing network/capture checks, native ARM64 compile/socket/fresh-shell controls, native image readback and exact-image automatic software desktop with emulated USB input. See the [development checkpoint](../testing-pi-display-control-20261122.md).
  - [ ] Physical Pi 5 boot, input, SD, network and full-RAM acceptance; acceleration and the installed product session; canonical lifecycle receipt.

### [ ] RPI-ACPI-NS-001 — Preserve actual ACPI namespace tables for Pi device qualification

- **Priority:** P1
- **Owner:** Hardware discovery images and offline controller
- **Direction:** Reserve bounded DSDT and SSDT slots without changing old images or invoking AML.
- **Conclusion:** Source discovery currently omits the namespace tables needed to inspect Pi SDIO/GPIO wiring.
- **Depends on:** none
- **Implementation:**
  - [x] Reserve eighteen additional 16 KiB slots; validate table signatures and report bounded namespace completeness independently of physical hardware acceptance.
- **Evidence:**
  - [x] All 33 original boottrace/controller checks pass on the current owned-main candidate, including ten ACPI controls. Native reader controls pass 24 sanitized FreeBSD ARM64 cases; original stand build and three independent AArch64 EFI product checks pass.
  - [x] Exact private image boots the new EFI loader; all 29 capture/index/state files match the returned disk after power-off. Complete native work archive independently reopened against selected inputs.
  - [x] Complete native work archive independently reopened on a second healthy physical host; all selected source/bootstrap inputs, actual products, retained work and gzip integrity validate.
  - [ ] Physical capture, human authority and canonical lifecycle gates remain open. See [the scoped record](../../verification/pi-acpi-namespace-20261122.json).


### November 25 Python conversion checkpoint (historical)

The [release checkpoint](../testing-release-recovery-20261125.md) recorded 128
installed development packages with an explicit installed Python feature hold;
that count did not establish release SDK health or admission. Nose was
uninstalled at that checkpoint. The unticked work below retains that observed
repair queue; subsequent results do not rewrite those failures.

- [ ] Repair and qualify unprivileged Python grammar delivery through retained
  source/package changes; the registered original artifact ships both grammar
  pickles root-owned mode 0600. Preserve its bytes and source-provenance gap.
- [ ] Restore Nose package conversion and original custom test registration;
  retain all five parameterized runners, original assertions/cases/deadlines,
  complete declared test-tool closure and independent normal acceptance.

Full canonical Component/provenance/lifecycle/SDK/TCB, matching source/kernel/
AMD64, complete desktop, all 47 physical platform profiles, Pi4 before Pi5,
installer/update/rollback/media/freeze/signing/publication remain required.


### November 28 native Tk qualification checkpoint (historical)

The [current checkpoint](../testing-release-recovery-20261125.md#november-28-current-inputs-and-tk86-failure-checkpoint)
records preserved normal136/private132 development sets and fresh Tk86 build
with the exact upstream crash repair. Both focused regression controls pass,
but the full classic and ttk suites report 9,012 passes, 899 skips and 319
failures. The harness rejects the zero-exit make target. Complete failed-run
custody is independently verified on ARM and Intel; package and release
acceptance remain pending.

- [ ] Qualify font metrics and window-manager behavior in the declared fixture
  without altering the original full suites or assertions.
- [ ] Obtain a provisional Tk package and controlled dependency/installation
  fixture for the original installed-product post-test checks; then finish full
  suites, sealed/private lifecycle and normal delivery.
- [ ] Complete the remaining original Python/Nose profiles and five-runner
  dependency closure, followed by matched current source/kernel and amd64
  qualification and the full canonical, desktop, platform, media and release gates.

<a id="release-review-001-review-release-engineering-turnaround-and-persist-incremental-results"></a>

### [x] RELEASE-REVIEW-001 — Review release engineering turnaround and persist incremental results

- **December 4 current parent wheel prepared:** [The new development-wheel record](../../verification/framework-development-wheel-55809458-20261204.json) binds source `55809458`, 5,493 producer-checked Git members and the exact verifier/Cargo helper bytes. Both hosts verify all 1,406 wheel entries and the complete fourteen-member custody packet. The first driver invocation stops before packaging because ambient Python lacks referencing; the corrected invocation enforces the existing Make-managed environment and completes the backend build in 25.849 seconds. Full installed-wheel, FreeBSD and release qualification remain pending; the qualified runtime is unchanged.

- **December 4 complete Cargo companion correction:** [The additive record](../../verification/parent-Cargo-cache-companion-development-20261204.json) retains the next 2,961-test / 1,531.335-second CI failure. The preceding composition missed the already-reviewed cache fixture paired with PR513; this was a coordinator omission. Parent `55809458` restores the exact companion and audits all three Cargo Python files from that review. All ten original cache/lifecycle controls pass after correcting a task-local sccache socket-path admission error under unchanged bounds. Both hosts verify all 38 packet members. New-head CI47440371943 is submitted, not a pass; no child runtime or release goal changes.

- **December 4 stale resolver cleanup completed:** [The exact preservation/reclamation record](../../verification/stale-wheel-resolver-reclamation-20261204.json) preserves the inactive generated resolver from the completed failed December 3 single-dependency wheel diagnostic. Both hosts verify all 1,108 entries, including file hashes, modes, owners and exact nanosecond mtimes. Fresh source/namespace and active-user guards pass before removing only that environment. Free workspace inodes increase from 1,859 to 2,967; 78,651,840 regular-file bytes remain archived. Parent diagnostic logs, source/SDK candidates, qualified runtime and active native jobs are unchanged. Broad inode pressure and release acceptance remain open.

- **December 4 inherited Cargo-layout defect:** [The source-composition record](../../verification/parent-Cargo-layout-integration-development-20261204.json) binds parent candidate `64f7f859`. Its older integration base omitted the existing main/PR513 correction for Cargo artifact layouts, explaining the next full-CI refusal. The reviewed helper and six controls are restored in the shared v1/v2 preparer with streaming custody unchanged. Twenty complete focused controls pass; the v2 run records two of eight before runner exit137 and remains incomplete. Both readers verify all 28 packet members. Full new-head CI and installed/FreeBSD qualification remain pending; the development wheel at `26eb3804` is an older subject and the child runtime is unchanged.

- **December 4 framework wheel and CI checkpoint:** [The development wheel record](../../verification/framework-development-wheel-20261204.json) binds clean parent commit `26eb3804`, 5,490 source members and all 1,406 wheel records; Sparky and Madmax independently verify the twelve-member custody packet. No installed runtime changed; full wheel smoke, native and release qualification remain pending. Changed-head CI has now failed after 2,876 tests / 1,862.497 seconds: ten jobs pass, Ubuntu conformance rejects a Cargo runtime output directory, and two jobs skip. The prior checkpoint-race controls pass; this distinct refusal needs diagnosis, with the original failed log preserved. No release goal closes.

- **December 4 CI ordering repair:** [The parent CI counterexample](../../verification/parallel-checkpoint-CI-repair-development-20261204.json) retains a 2,820-test / 2,473.396-second conformance attempt ending in one checkpoint-fixture race. A delayed-worker control reproduces it before the repair. Parent commit `26eb3804` waits for the real persisted checkpoint and passes all fifteen affected controls with original assertions and 20/60-second bounds; both readers verify all 31 evidence members. Changed-head CI is submitted, not passing evidence yet. This repairs validation reliability, without a compiler, complete-build or release speedup claim.

- **December 4 bootstrap and admission correction:** [The scoped record](../../verification/failed-bootstrap-inode-reclamation-20261204.json) retains an ENOSPC bootstrap that ran no tests, independent preservation/readback and reclamation of 1,990 inactive generated inodes, plus cancellation of an unnecessary heavy-worker ticket before execution. New bounded source controls use the normal Make-managed environment on direct shared storage. Broad inode pressure remains; native reservations and original acceptance requirements remain.

- **Qualification repair batch (2026-12-03, [#389](https://github.com/jordanhubbard/daemonarchy/issues/389)):** The complete local workflow on `e91d00d0` retains 31 passed blocks, one drawing-cost failure and five blocks unrun after the failure; temporary-mount cleanup passes. The original 30,000 B/s assertion measures 33,368 B/s. A new fast/truecolor consumer case also fails on the unchanged product at 31,250 B/s. Consolidated defect list: animation is paced by frame rate and CPU cost without accounting for encoded output. One owner covers the dashboard, additive regression and evidence/documentation in PR #388. Repair scope: pace actual UTF-8 traffic, preserve original assertions, deadlines, keyboard/result/plain-output behavior and the running native aggregate; qualify the complete repaired candidate before landing. No unchanged retry or release-goal closure.
- **Package-phase follow-up batch (2026-12-03):** One owner records the complete 26-success journal snapshot, per-package dependency/build intervals and separate short device/CPU observations in the review and [development record](../../verification/native-package-phase-timing-development-20261203.json). All four sealed inputs and every phase total pass independent readback/recalculation. The median completed package spends 90.1% of its interval in dependency phases, while WebKitGTK remains compilation-heavy. No storage comparison, speedup or retrospective month-long causal share is established. This documentation/data batch changes no live build inputs, deadlines, assertions or release goal status; qualification remains separate.
- **Output pacing implementation checkpoint:** The [scoped repair](../../verification/installer-render-byte-budget-development-20261203.json) accounts for actual UTF-8 bytes while retaining frame-rate/CPU pacing and immediate input handling. Six original/additive controls pass locally and on native FreeBSD as UID 65534; a second host verifies all 75 packet members and 106 source-fixture files. The original drawing-cost test AST, output limit and measurement window are unchanged. The complete repaired workflow is qualified separately on its frozen commit before landing; focused checks do not close release acceptance.
- **Priority:** P0
- **Owner:** Release engineering and Literate AI workflow
- **Direction:** Compare earlier releases with the prolonged 1.6 cycle using native build records and all available Literate AI performance logs; commit verified results early and often.
- **Conclusion:** Audit the complete build and release generation system without relaxing 1.6 acceptance or interrupting active native construction. Distinguish measured causes, hypotheses and telemetry gaps; produce prioritized corrective actions.
- **Review:** [Completed assessment, evidence limits and corrective priorities](release-engineering-review-20261203.md). Three-host intake covers 1,436 distinct core spans plus 84 related qualification spans, with unmatched namespaces explicitly excluded; native phase records, storage samples, controller-scale metrics and two generation/resume defects are retained. Exact retrospective delay percentages remain unmeasurable from the surviving logs. RELEASE-FLOW-002 and PERF-001/PERF-002 own the corrections; no 1.6 release goal is closed by this assessment.
- **Follow-up batch (2026-12-03):** Single-owner evidence scope: DGX boot-policy/source comparison, native RO128 capability discovery, and interim four-builder timing. Exit: retain exact source/capture identities and independently recheck the bounded findings in one documentation/data batch. [Recorded findings](release-engineering-review-20261203.md#december-3-follow-up-current-construction-and-source-policy-checks) preserve the su/PAM prerequisite timeout, original atomic failure, older-CPU/ABI questions and all final acceptance limits. No product code or live constructor input changes; affected checks and authority results are recorded with the review revision.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [x] Inventory release publication dates, source/ports/product changes, worker/storage topology, Literate AI performance/profile logs and native phase records; reconstruct critical paths, repeats, cache reuse and time waiting; review generation and evidence policy; commit findings incrementally.
- **Evidence:**
  - [x] Reproducible source inventory and analysis; historical/current comparisons with scope and host normalization limits; measured loss and latency attribution; ranked corrective actions and verification criteria; no unsupported speedup or release-completion claim.

- **December 4 recovery follow-up:** [Terminal filesystem recovery and normal-boot evidence](../../verification/arm-workspace-recovery-terminal-20261204.json) separates recovery/startup delay from compilation. Both retained workers are terminal and their reservations released; a corrected image has not started. Both physical readers verify all thirteen evidence members. Fresh-workspace preparation does not close PERF-001/PERF-002 or a release goal.
- **December 4 inode correction:** [Scoped inactive CI preservation and reclamation](../../verification/inactive-CI-inode-reclamation-20261204.json) frees 2,996 distinct inodes after two-host acceptance; all twenty former paths remain symlinks. Three retained local workflow failures report ENOSPC. An original full evaluation after correction remains required; no performance or release goal closes.
- **December 4 fresh-workspace admission:** [Exact selected-input restoration and native admission](../../verification/arm-clean-workspace-admission-20261204.json) verifies 331,414 regular files, a clean unmounted filesystem, real normal boot and complete reader/tool alignment. All 1,387 repository packages reread successfully; the original 39-root unsigned constructor launches at 14:02 UTC. Its original verification and full release acceptance remain open.



- **December 4 completed ARM QA image:** [Corrected full image and native verification](../../verification/arm-corrected-full-image-20261204.json) binds the raw/XZ identities, original exact-version and SQLite checks and two-host complete readback. This resolves the retained preview-label failure for the pinned unsigned QA artifact; all eighteen release goals remain open.

### [x] RELEASE-FLOW-002 — Repair mastering input selection and resumable construction state

- **Product-cache follow-up:** Refuse unfinished/foreign/symlinked exports and publish a new export only after the selected Git archive and completion marker succeed. Retain failed staging data and reusable clones; qualification remains separate from cache completion.

- **Priority:** P0
- **Owner:** Release Component: mastering and package/image composition
- **Direction:** Apply the release-turnaround review findings to the existing release controller: bind resumable phases to actual selected inputs and outputs, use the complete architecture-safe root producer, and constrain incompatible legacy signing/feed paths.
- **Conclusion:** Bounded correctness repairs support existing release requirements. They add no new platform goal, waive no acceptance, and do not restart active frozen native work. Durable controller and storage design changes remain separately qualified performance work.
- **Implementation checkpoint:** Content-bound construction/output checkpoints, complete per-architecture roots, existing-set resume, normal 1.6 dependency validation, explicit current source pins, consistent configured paths and QA architecture, and refusal of legacy 1.6 signing dispatch are implemented. Twelve new local checkpoint/dispatch cases pass alongside the unchanged mastering, split/packed-media and image controls. The review-link regression found by the original documentation suite is corrected; original assertions are unchanged. Native FreeBSD arm64 execution passes all twelve new cases and the original mastering shell controls; the original bulk-root suite passes after a numeric whitespace portability fix. The initial failure and delta-only rerun are retained in the [scoped verification record](../../verification/mastering-controller-controls-20261203.json), with 65 archived members independently read and hash/mode verified on a second host. This closes the bounded controller repair only; no native package closure, image, speedup or release qualification is claimed.
- **Effective-configuration follow-up:** A [native counterexample and repair](../../verification/poudriere-effective-configuration-controls-20261203.json) finds the live constructor's intended four-job value in an ignored top-level file; actual LLVM/.NET commands select sixteen. The additive record corrects that metadata without altering the live run. Mastering now inventories consumed `poudriere.d` make files and hooks, and rejects the misplaced file before package plan/bulk output. Original assertions remain; thirteen checkpoint/dispatch cases and package shell controls pass locally and natively as UID 65534. Installed Poudriere selection controls and all closed failures/source/results independently verify on a second host. No measured speedup, package closure or release acceptance is claimed.
- **Qualification repair:** The first full workflow run after the configuration fix retains 31 passed commands, one failed progress command, five unrun commands and a busy temporary-mount cleanup failure. A [separate native signal counterexample](../../verification/installer-signal-handling-controls-20261203.json) proves that ordinary optional-feature and I/O handlers can swallow the view's shutdown exception. The repair uses a dedicated termination exception; four new regressions and the unchanged original PTY consumer pass on native FreeBSD as UID 65534, preserving every original assertion and deadline. The initial fixture import failure is retained as unrun. All closed source/failure/control records independently verify; landing requires a separate complete workflow result on the combined frozen revision. No physical console or active constructor was changed.
- **Install-resolution repair batch (2026-12-03):** Scope: forward target ARCH/ABI, use the image collector and exact desktop/GPU aliases, select the ARM Epiphany and amd64 hardware roots, and refuse unknown/conflicting selections or failed catalogue updates. One owner covers the two resolver/controller scripts, eight new controls, workflow and documentation/evidence. All eight controls fail on the unchanged original and pass on the repair locally and on native FreeBSD as UID 65534. The [scoped record](../../verification/install-resolution-development-20261203.json) retains the initial extraction-permission failure as unrun; both physical readers verify all 24 packet members, 36 native files and 14 Git-bound inputs. Consolidated workflow outcomes bind their executed review revision; actual complete-feed and final-media acceptance stay separate. The active native constructor is unchanged.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [x] Collect the mastering defects into one repair batch; key construction phases by relevant selected inputs; revalidate required outputs; unify root-list consumers; fail early on unsupported legacy architecture or signing topology.
- **Evidence:**
  - [x] Changed commit/architecture/source/ports/jail/options and missing or corrupt outputs refuse stale completion; unchanged valid work resumes; both complete image root sets agree with mastering; no production key is required on workers; affected controller checks and original assertions pass.

### [x] RELEASE-FLOW-003 — Check complete selected image verifier tools before construction

- **Priority:** P0
- **Owner:** Release Component: mastering prerequisites
- **Direction:** Eliminate late missing-tool failures exposed by the completed ARM image verification.
- **Conclusion:** Require packed ARM readers before planned mastering and direct inspection or verification. Preserve original image assertions, native runtime admission and historical release behavior; no platform scope or acceptance is waived.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [x] Check complete architecture-specific inspection prerequisites before expensive planned construction or direct verification, report all missing tools together, and document worker setup.
- **Evidence:**
  - [x] Regression controls reproduce missing mtype and ifind before payload reads or state success; full tool availability and historical paths retain existing behavior, with original mastering and packed controls passing.

- **Development checkpoint:** [Host and native control record](../../verification/master-image-reader-preflight-development-20261204.json): the original fails eleven assertions across the six new cases; the repair passes all six. Existing fourteen checkpoint, seventeen split-media, nine packed-image cases and the shell runbook pass. Tool presence does not qualify native mounts or live-root import. The same six controls pass on native FreeBSD, with the original eleven failures preserved and complete native evidence independently reread by Sparky and Madmax. The image worker prerequisites are declared in `native/image-worker-template.json`; explicit alignment reports actual missing readers. All 37 run bodies of the four selected workflows pass on frozen revision `f67728a8`, with original setup substitutions recorded and normal temporary-mount cleanup. Both readers verify all 83 packet members and the closed Git commit/tree/blob proof. The first independent reader fails because Madmax has no free project-filesystem space; that failure remains retained. No hosted or release qualification is inferred.

### [ ] BAZEL-001 — Transform FreeBSD source and ports into a native Bazel build system

- **Priority:** P1
- **Release target:** 1.7.0
- **Owner:** native build and release tooling
- **Direction:** For 1.7, replace opaque whole-tree make and Poudriere build wrappers with a complete native Bazel action graph for FreeBSD source, kernel, loader, applications and the selected ports closure on amd64 and aarch64.
- **Conclusion:** Operator decision 2026-12-05: ship 1.6 using its existing native build and packaging workflow; the complete transformation is assigned to 1.7, with Bazel selected as the build system.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] Implement native toolchain/bootstrap and generated-input rules, correct dependency invalidation, content-addressed reuse and dependency-ready parallel execution; qualify clean, unchanged and changed-input builds and complete images.
- **Evidence:**
  - [ ] Retain exact inputs, native correctness and end-to-end build measurements for both architectures; a wrapper around make buildworld or poudriere bulk does not complete this item.

### [ ] NIX-001 — Adopt Nix as the native FreeBSD package management system

- **Priority:** P1
- **Release target:** 1.7.0
- **Owner:** native packaging, updates and release tooling
- **Direction:** For 1.7, make Nix the native package management system for the FreeBSD distribution, consuming the native Bazel build products and managing complete versioned runtime closures on amd64 and aarch64.
- **Conclusion:** Operator decision 2026-12-05: defer the complete build and packaging reformation until 1.7; Nix is the selected package management system, with 1.6 retaining its current pkg-based workflow.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] Deliver the native Nix store and daemon, package definitions, authenticated binary caches, installer and desktop integration, upgrades, rollback and safe garbage collection; define base/kernel/module/boot ownership and the migration from 1.6.
- **Evidence:**
  - [ ] Demonstrate real Nix installation, dependency resolution, upgrade, rollback and garbage collection on both native architectures and complete distribution images; preserve published 1.6 artifacts and recovery paths.

### [ ] RC1-ARM-MASTER-001 — Keep ARM mastering free of amd64 boot defaults

- **Priority:** P0
- **Owner:** codex
- **Direction:** Correct architecture-specific public boot inputs without changing the native package run or frozen source views.
- **Conclusion:** Implementation and focused controller checks complete; full workflow, native construction and final release admission remain separate.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] scripts/master-release.sh
- **Evidence:**
  - [ ] verification/master-arm-trust-development-20261206.json

### [ ] RC1-STOCK-KERNEL-001 — Bind the revisioned native stock kernel to RC1 boot preparation

- **Priority:** P0
- **Owner:** codex
- **Direction:** Keep exact native artifact checks while selecting the verified source6cbe kernel rebuilt with supported revision metadata; preserve all original source, failures and artifacts.
- **Conclusion:** The original native world/kernel phases produced the revisioned kernel, and the public boot pin now selects those exact bytes. Six existing identity cases pass on the controller and native amd64 worker; actual old/new kernel probes retain the original refusal and prove the new acceptance and old-artifact refusal. Package/release-set completion, full workflows, corrected-image boot and signing qualification remain separate.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [x] secureboot/verify-stock-kernel.py
  - [x] secureboot/tests/test_stock_kernel.py
- **Evidence:**
  - [x] verification/stock-kernel-current6cbe-revisioned-binding-20261206.json

### [ ] RC1-PACKED-AMD64-001 — Verify packed RAM installers for the selected architecture

- **Priority:** P0
- **Owner:** Codex
- **Direction:** Use the selected amd64 or aarch64 architecture for packed kernel, EFI, ABI, module and Python checks while retaining every static and native import gate.
- **Conclusion:** Architecture-specific inspection is implemented. Sixteen packed/kernel-set controls, nineteen RAM parser controls and the original mastering shell checks pass locally. The original native amd64 verifier refusal remains recorded; complete workflows and independent verification of the retained image remain pending.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [x] scripts/master-release.sh
  - [x] scripts/check-packed-installer.py
  - [x] scripts/assemble-arm-media.py
  - [x] scripts/arm-ram-inspect.py
  - [x] scripts/check-arm-kernel-set.py
- **Evidence:**
  - [x] tests/packed-mastering.py
  - [x] verification/packed-amd64-development-20261206.json
  - [ ] Native retained-image verification and final boot qualification

### [ ] RC1-QEMU-EXIT-001 — Retain QEMU exits and reject failed installed boots

- **Priority:** P0
- **Owner:** Codex
- **Direction:** Preserve actual QEMU phase exit status and propagate the installed-boot background failure without changing guest assertions or VM deadlines.
- **Conclusion:** The original harness reports all checks passed after an installed QEMU exits nonzero or by signal. The corrected source passes seven real-process controller controls; native final-image acceptance remains pending.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] test-qemu.sh
  - [ ] tests/qemu-exit-status.py
  - [ ] .github/workflows/native-graph.yml
- **Evidence:**
  - [ ] verification/qemu-exit-status-development-20261206.json

### [ ] LIVE-CONSOLE-001 — Recover preloaded VirtIO installer console before login

- **Priority:** P0
- **Owner:** Daemonarchy installer
- **Direction:** Retry the failed preloaded VirtIO GPU transport after devmatch and before LOGIN on installer media.
- **Conclusion:** The no-RNG ARM optical image reaches serial login without ttyv0; adding virtio-rng causes a late rescan and starts installation. The same no-RNG guest now reproduces the failure and recovers VT/DRM after a manual late transport retry. Exact pre-login successor boot and installed acceptance remain pending.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] Isolated successor of e69e22db: installer-only rc service, active-console and exact PCI transport guards, focused refusal tests.
- **Evidence:**
  - [ ] verification/live-console-startup-development-20261207.json records focused native diagnosis and passing controller refusal checks; exact successor image acceptance remains required.

### [ ] RC-PUBLISH-001 — Verify RC publication without advancing stable latest

- **Priority:** P0
- **Owner:** Daemonarchy release
- **Direction:** Use an explicit candidate record for the rcN tag while retaining numeric image filenames and an exact stable-latest selection.
- **Conclusion:** Candidate support verifies the exact prerelease, tag target and asset identities while requiring the pinned stable release to remain latest. The original stable partial-record caller regression was preserved and repaired with its focused pagination test; native release gates remain separate.
- **Depends on:** none
- **Completion prerequisites:** none
- **Implementation:**
  - [ ] scripts/verify-release-assets.py and HACKING.md define the explicit candidate publication contract.
- **Evidence:**
  - [ ] tests/release-asset-names.py covers candidate acceptance and refusal, changed latest and changed asset rejection; actual RC1 artifact construction, native acceptance and publication remain pending.
