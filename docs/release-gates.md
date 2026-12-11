# Release gate inventory and value audit

Operator instruction, 2026-12-08: inventory all release gates; remove duplication and gates with no demonstrated bug-discovery value. This audit changes validation overhead, not requested features or published evidence.

The executable publication path and the process rules below remove the listed gates completely as publication prerequisites. Historical verifiers and useful development tests remain callable; their failures are not additional product release blockers.

## Scope and measurement

Frozen product main: `b96876e2c67b1722d53bbfcadcfa7d963ef09329`. The [complete machine inventory](../release/gate-inventory.json) includes **36 gate families, 43 original CI run steps, 222 CI command lines, 420 executable decision points, 177 original test files and 9 original RC1 profiles with current dispositions**. **Twenty-two gate families are removed, eleven finding-backed gates remain, and physical acceptance is conditional on an actual support claim.** The current runtime profile list has three combined cases rather than nine independent certifications.

The history inventory contains 2023 local Git-log metadata entries. Attribution uses targeted source/patch review, committed qualification records and retained current RC1 results; not every historical patch or private run was inspected. **The 19 attributed findings below are documented lower bounds, not invented all-time detection counts.** A fixture that rejects deliberately corrupted data demonstrates coverage; it does not prove that gate discovered a real defect. A bug discovered manually before a gate was added is not credited to the later gate.

**Superseded in part (operator decision, 2026-12-11).** 1.6.0 was withdrawn after physical hardware found regressions against 1.5.1: an amd64 ESP that shrank from 10 MiB FAT16 to 2 MiB FAT12, a loader that reserves 1792 MiB before booting, and a live desktop that no longer falls back to the installer. No retained gate compared a release with its predecessor. Regression gates are therefore exempt from the rule below and block publication: the media-layout comparison, feature parity with the previous release, and a physical boot on every machine the previous release booted. The physical row's "conditional" status does not apply to hardware that worked in the previous release. The 1.6.1 plan is `docs/roadmap/release-1.6.1.md` on the `release/1.6.1` branch.

**Decision applied: no documented discovery history is sufficient for removal.** The operator explicitly clarified this threshold after the initial audit. Every previously retained gate with no attributed finding is now removed as an independent release prerequisite. Unknown lifetime effectiveness is still labeled honestly; it is no longer a reason to keep the gate or request another decision.

GitHub reported no classic required status contexts and no active branch rules for `main` at this audit. CI runs are listed in full; that does not make every fixture or syntax command an independent release gate. The former mandatory framework release policy is archived as `release/retired-framework-policy.json`. Its staged-record, version/documentation and asset-certification command is an optional historical auditor, not a publication prerequisite. No no-op gate or fabricated passing receipt replaces it.

## Gate decisions

| Gate | Decision | Documented unique findings | Rerun only when |
| --- | --- | --- | --- |
| Release version, commit and immutable inputs | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Native world/kernel/sets construction and ABI alignment | retain | B18 | Changed selected base closure/toolchain/options |
| Selected original base tests and native consumers | retain | B13 | Changed affected base unit/kernel/ABI |
| Native port build, stage, plist, install/deinstall QA | retain | B17 | Changed port/dependency/ABI/options/toolchain closure |
| Complete selected original upstream tests and outcome parsing | retain | B12 | Changed tested products or test environment |
| Frozen feed dependency closure and target ABI | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Native package catalogue signatures and selected payload integrity | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Independent signing-workflow certification | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Image layout, architecture, module closure, size and compressed/split transport | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Actual live-root Python and SQLite import | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| RAM-root live desktop, graphical installer, input/network and untouched target | retain | B01, B02, B03 | Changed live/session/installer/GPU contents or relevant environment |
| Fresh installation, installed boot, account, services, network and file checks | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Actual installed login, compositor, keyboard/pointer, browser and package UI | retain | B04, B05 | Changed installed desktop/session/application closure |
| Installed application commands and FreeBSD compatibility routes | retain | B19 | Changed selected application/compatibility package or native ABI |
| Optional source/ports checkout installation and editable kernel identity | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| GELI unlock, encrypted installation and applicable login path | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Legacy BIOS image boot and installation path | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Actual enforced policy, handoff and protected-interface positive/negative checks | retain | B06, B07, B08 | Changed kernel/loader/policy/signed chain/firmware selection |
| Enforced installed desktop, plain/encrypted mode interaction | retain | B09, B10 | Changed enforcement/desktop/installation interaction |
| Package/base/boot-environment update, failed activation and actual rollback reboot | retain | B11 | Changed updater/boot tree/policy/storage/installed transaction closure |
| Physical target-specific support claims | conditional | B16 | A changed physical support claim or invalidated physical driver/firmware result |
| Source review, owned integration ancestry and explicit contribution dispositions | retain | B14 | Actual changed source/review scope |
| Current release notes, download/version metadata and explicit limitations | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Published tag, asset names/digests, signing certificate and stable/prerelease selection | remove | Unknown; none attributed in reviewed corpus | Never as an independent release prerequisite; explicit diagnostics remain available |
| Framework authority and Component locks as product publication prerequisites | remove | B15 | Never as an independent product release prerequisite |
| Missing framework receipts, binding rebind or framework matrix as product blockers | remove | Unknown; none attributed in reviewed corpus | Never as a product release prerequisite |
| Unconfigured framework CI workflow and framework-only publication ownership | remove | Unknown; none attributed in reviewed corpus | Never for the selected native publication workflow |
| Framework documentation lifecycle/attestation in the publication command | remove | Unknown; none attributed in reviewed corpus | Development documentation changes only |
| Daily moving-upstream catalogue as a frozen-release closure gate | remove | Unknown; none attributed in reviewed corpus | Never for an unchanged frozen closure |
| Hard-coded 1.3.1 missing-evidence gate in current CI | remove | Unknown; none attributed in reviewed corpus | Never for a 1.6 candidate |
| Unchanged full-matrix reruns after an unrelated phase or metadata-only commit | remove | Unknown; none attributed in reviewed corpus | Never without an applicable input invalidation |
| Standalone inspect gate before verify of the same image | remove | Unknown; none attributed in reviewed corpus | Never as an additional prerequisite |
| Extra generic smoke suite after the same installed GUI/router profile passed | remove | Unknown; none attributed in reviewed corpus | Never for identical tested products/environment |
| Second-host full-body read of unchanged files on the same shared filesystem | remove | Unknown; none attributed in reviewed corpus | Not an additional release gate |
| Native host identity, reservation, memory/disk bounds, shutdown and immutable-parent protections | operational | Unknown; none attributed in reviewed corpus | Each actual worker launch/lease/attachment |
| Path-scoped controller/fixture/syntax development checks | development | Unknown; none attributed in reviewed corpus | Changed covered code/test inputs |

The JSON gives each family's executable entrypoints, removal rationale and complete source decision-point appendix. The CI appendix records every run block, command, condition, matrix and source hash; the retained test-file inventory is not silently promoted to a mandatory full-suite run.

## Findings credited to their actual gate

| ID | Discovery boundary | Finding and source |
| --- | --- | --- |
| B01 | live-desktop (product) | Live GPU extraction failed on absolute package member names. [Evidence](../docs/testing-1.4-live-desktop-virgl-20261027.md): ## live1 |
| B02 | live-desktop (product) | Trial graphical install rejected a valid timezone through pipefail/SIGPIPE. [Evidence](../docs/testing-1.4-live-desktop-virgl-20261027.md): trial install exposed |
| B03 | live-desktop (product) | Trial graphical install silently exited when firmware lacked a SecureBoot variable. [Evidence](../docs/testing-1.4-live-desktop-virgl-20261027.md): trial install exposed |
| B04 | installed-desktop (product) | Fresh installation launched a Linux-only browser policy helper requesting administrator authorization. [Evidence](../docs/testing-1.1-native-apps.md): Fresh installs exposed |
| B05 | installed-desktop (product) | Installed ARM desktop could not focus a terminal because ConsoleKit reported the active local session inactive. [Evidence](https://github.com/jordanhubbard/daemonarchy-ports/pull/158): original installed desktop failure; changed ConsoleKit development evidence |
| B06 | enforced-runtime (product) | First runtime policy iteration left verification inactive when the handoff was missing. [Evidence](../docs/testing-1.1-secureboot.md): Earlier iterations are retained as failures |
| B07 | enforced-runtime (product) | Module-only policy blocked the ordinary runtime linker. [Evidence](../docs/testing-1.1-secureboot.md): Earlier iterations are retained as failures |
| B08 | enforced-runtime (product) | Memory-write probe exposed an unlocked-vnode assertion in trusted-process lookup. [Evidence](../docs/testing-1.1-secureboot.md): memory-write probe exposed |
| B09 | enforced-installed (product) | First enforced installed desktop omitted VirtIO from the graphics-startup allowlist. [Evidence](../docs/testing-1.1-secureboot.md): ## Installed ZFS profile and desktop regression |
| B10 | enforced-installed (product) | SDDM helper process inspection panicked in the upstream process-debug policy hook. [Evidence](../docs/testing-1.1-secureboot.md): SDDM exposed a kernel panic |
| B11 | update-recovery (product) | Native signed-maintenance attempt exposed a mountpoint guard defect. [Evidence](../docs/testing-1.1-upgrade.md): earlier attempt exposed a mountpoint guard bug |
| B12 | upstream-tests (test-reporting) | Complete Tk suites reported failures while the make target returned zero; aggregate parser rejected the false pass. [Evidence](../docs/testing-release-recovery-20261125.md): The make target returns zero despite those failed aggregates |
| B13 | base-tests (product) | Original ARM64 ptrace debug-register tests exposed incorrect breakpoint/watchpoint counts. [Evidence](../verification/arm64-ptrace-counts-booted-native-20261202.json): original ATF failure and actual consumer |
| B14 | review (documentation) | Manual post-publication review found stale release/download statements; this is not credited to the later documentation regression test. [Evidence](https://github.com/jordanhubbard/daemonarchy/blob/main/HACKING.md): After 1.3.1 shipped |
| B15 | framework-authority (development-metadata) | Framework validation found invalid roadmap headers, heading fragments and unreachable Markdown; the later mirror test receives no discovery credit. [Evidence](../tests/docs-lifecycle.py): three things this repository broke in 1.4.1 |
| B16 | physical-claims (product) | Physical MacBook installation reported 1,158 checksum mismatches across twelve packages. [Evidence](../docs/testing-macbookpro16-1-installer-20261022.md): 1158 checksum mismatches |
| B17 | port-build (packaging) | Original native Mono check-plist refused seven unlisted compiler AOT images. [Evidence](https://github.com/jordanhubbard/daemonarchy-ports/blob/e5f97c6c31715ca791c35f09f4e1c3dc6327e54d/docs/roadmap/active-work.md): revision 11 original check-plist gate refuses seven unlisted compiler AOT images |
| B18 | base-build (build-input) | Normal incremental native source construction rejected a structurally malformed retained LLDB object. [Evidence](../verification/current-source-6cbe-arm64-native-products-20261202.json): failure_history; corruption cause unestablished |
| B19 | installed-router (product) | Command-help audit found Linux-only dev install ydoo and dev pkg test routes exposed on FreeBSD. [Evidence](../docs/testing-1.1-native-apps.md): subsequent command-help audit found |

The framework documentation finding B15 remains development history; the corresponding documentation test is retained in CI. Removing its publication rerun does not erase its discovery credit. Native test-reporting findings are classified separately from product defects.

## Changes applied

- Retire the active framework release policy rather than point it at an always-successful command. Remove record/version/documentation and staged/public asset certification as publication prerequisites; preserve their optional auditors and past records.
- The QA planner uses the retained gate inventory directly, without framework plan/admission or artifact-certification prerequisites. Artifact fields are explicitly declared context, not verified evidence; `acceptance_complete` stays false. Its work list contains only the eleven retained finding-backed gates, with reuse/affected-scope rules.
- Delete the moving-upstream drift workflow and remove independent frozen-feed resolution/authentication certification. Normal feed selection and package operations continue as part of construction and the retained integrated tests.
- Remove the hard-coded 1.3.1 absent-evidence invocation and historical native-evidence suite from current CI. Preserve the historical verifier and 1.3.1 records; current asset-verifier controls remain.
- Remove blanket unchanged full-matrix reruns, standalone inspect-before-verify, repeated generic smoke after the combined GUI/router check and a second-host full-body reread of unchanged shared-storage files as additional release gates. Existing worker locks, lease/resource/deadline guards, per-transfer integrity and original failure records remain.
- Remove standalone image/static/SQLite checks, checkout/encryption/BIOS profile certification, and independent signing-workflow certification. The mastering default skips resolve, catalogue, inspect/verify and separate diagnostic-media production; explicitly requested diagnostic commands remain callable. Installation, booting and signing still perform the operations needed by retained functional checks, with operational protections.
- Remove the image builder's independent checkout ABI/kernel, GPU-package, size-budget and post-compression certification calls. GPU name/version metadata is still collected for runtime setup by `scripts/collect-gpu-packages.sh`, which propagates actual package-read failures without reinstating version/ABI certification.
- Reduce the nine-profile certification list to three combined runtime profiles: amd64 and aarch64 baseline desktop/router checks, plus the amd64 enforced desktop/policy profile. The extra encrypted enforced profile has no separately attributed finding beyond the retained enforced baseline and is retired too. Reuse existing results when applicable; this is not an instruction to rerun all three.

## Current acceptance credit and limits

The signed AMD64 UEFI baseline, with-checkouts and encrypted profiles passed their actual desktop/router checks and retain that credit. The BIOS profile was interrupted by a controller coordination-context failure; that is an operational interruption, not a newly found BIOS defect and not a passing profile. The subsequent ConsoleKit change needs affected native package/session integration coverage, not another whole prerequisite bulk. Its attempted AMD64 producer failed; no new passing package or final-image result is claimed.

Standalone checkout, encryption and BIOS certification profiles are retired even though the paths differ: distinctness alone does not meet the documented-discovery threshold. Enforced installed profiles and recovery remain because their actual findings are recorded. Physical acceptance is conditional on the release's actual support claim; previously scoped untested-hardware limitations remain limitations. Separate generic diagnostic images are not prerequisites for a normal installer unless the release actually publishes them.

The eighteen 1.6 feature requirements remain in the roadmap manifest. Incomplete implementation is not declared complete by removing process gates. Framework build-system reformation is already deferred to 1.7 by the 1.6 release plan; it must not be reintroduced through receipt, full-tree Component adoption or unrelated framework OS-matrix blockers.

## Evidence reuse and future maintenance

A retained pass is reused when its actual tested products, selected dependency closure, assertion semantics, ABI, firmware/security mode and relevant environment remain applicable. Changed contents invalidate only affected retained gates; a metadata-only commit or another phase finishing does not erase independent native results. Removed checks are not reintroduced under a new stage name or another declaration of theoretical value.

For a future gate-value decision, record the gate ID, source/artifact identity, actual run and outcome, incident/fix link, first-discovery boundary, and whether another retained gate found the same defect. Do not create a new mandatory telemetry/attestation gate to maintain this inventory. Treat the historical counts here as unknown where attribution is unavailable.
