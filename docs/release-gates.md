# Release gate inventory and value audit

Operator instruction, 2026-12-08: inventory all release gates; remove duplication and gates with no demonstrated bug-discovery value. This audit changes validation overhead, not requested features or published evidence.

The executable publication path and the process rules below remove the listed gates completely as publication prerequisites. Historical verifiers and useful development tests remain callable; their failures are not additional product release blockers.

## Scope and measurement

Frozen product main: `b96876e2c67b1722d53bbfcadcfa7d963ef09329`. The [complete machine inventory](../release/gate-inventory.json) includes **36 gate families, 43 CI run steps, 222 CI command lines, 415 executable decision points, 177 retained test files and 9 current RC1 normal/enforced profiles**. It includes the later ConsoleKit review inputs and extra prerequisites imposed during the current work, rather than treating only a CI workflow as the release process.

The history inventory contains 2021 local Git-log metadata entries. Attribution uses targeted source/patch review, committed qualification records and retained current RC1 results; not every historical patch or private run was inspected. **The 19 attributed findings below are documented lower bounds, not invented all-time detection counts.** A fixture that rejects deliberately corrupted data demonstrates coverage; it does not prove that gate discovered a real defect. A bug discovered manually before a gate was added is not credited to the later gate.

**Missing history is unknown, not a measured zero.** There is no reliable per-gate run/failure/escaped-defect ledger in the retained history. No claim is made that an unmeasured security, storage or firmware gate has never found a bug. Proven duplicates and out-of-scope framework prerequisites are removed now; unmeasured, distinct native checks remain explicitly identified pending the operator's history threshold.

GitHub reported no classic required status contexts and no active branch rules for `main` at this audit. CI runs are listed in full; that does not make every fixture or syntax command an independent release gate. The release policy invokes `scripts/release-check-1.4.py`, and native construction/acceptance retains the separate boundaries below.

## Gate decisions

| Gate | Decision | Documented unique findings | Rerun only when |
| --- | --- | --- | --- |
| Release version, commit and immutable inputs | retain | Unknown; none attributed in reviewed corpus | New selected release or changed input manifest |
| Native world/kernel/sets construction and ABI alignment | retain | B18 | Changed selected base closure/toolchain/options |
| Selected original base tests and native consumers | retain | B13 | Changed affected base unit/kernel/ABI |
| Native port build, stage, plist, install/deinstall QA | retain | B17 | Changed port/dependency/ABI/options/toolchain closure |
| Complete selected original upstream tests and outcome parsing | retain | B12 | Changed tested products or test environment |
| Frozen feed dependency closure and target ABI | retain | Unknown; none attributed in reviewed corpus | Changed roots/catalogues/ABI/key selection |
| Native package catalogue signatures and selected payload integrity | retain | Unknown; none attributed in reviewed corpus | Changed selected catalogue/key/payload bytes |
| Signing-key isolation, cleanup and exact public signing outputs | retain | Unknown; none attributed in reviewed corpus | Actual signing operation or changed signed payload |
| Image layout, architecture, module closure, size and compressed/split transport | retain | Unknown; none attributed in reviewed corpus | Changed actual image/transport bytes or image reader |
| Actual live-root Python and SQLite import | retain | Unknown; none attributed in reviewed corpus | Changed live Python/library closure |
| RAM-root live desktop, graphical installer, input/network and untouched target | retain | B01, B02, B03 | Changed live/session/installer/GPU contents or relevant environment |
| Fresh installation, installed boot, account, services, network and file checks | retain | Unknown; none attributed in reviewed corpus | Changed installer/installed closure or applicable firmware/storage path |
| Actual installed login, compositor, keyboard/pointer, browser and package UI | retain | B04, B05 | Changed installed desktop/session/application closure |
| Installed application commands and FreeBSD compatibility routes | retain | B19 | Changed selected application/compatibility package or native ABI |
| Optional source/ports checkout installation and editable kernel identity | retain | Unknown; none attributed in reviewed corpus | Changed checkout packages/selection/permissions or installer checkout path |
| GELI unlock, encrypted installation and applicable login path | retain | Unknown; none attributed in reviewed corpus | Changed encryption/installer/boot path |
| Legacy BIOS image boot and installation path | retain | Unknown; none attributed in reviewed corpus | Changed BIOS/layout/loader/installer path |
| Actual enforced policy, handoff and protected-interface positive/negative checks | retain | B06, B07, B08 | Changed kernel/loader/policy/signed chain/firmware selection |
| Enforced installed desktop, plain/encrypted mode interaction | retain | B09, B10 | Changed enforcement/desktop/installation interaction |
| Package/base/boot-environment update, failed activation and actual rollback reboot | retain | B11 | Changed updater/boot tree/policy/storage/installed transaction closure |
| Physical target-specific support claims | conditional | B16 | A changed physical support claim or invalidated physical driver/firmware result |
| Source review, owned integration ancestry and explicit contribution dispositions | retain | B14 | Actual changed source/review scope |
| Current release notes, download/version metadata and explicit limitations | retain | Unknown; none attributed in reviewed corpus | Changed release/version/current-state documentation |
| Published tag, asset names/digests, signing certificate and stable/prerelease selection | retain | Unknown; none attributed in reviewed corpus | Actual upload/publication or changed selected public bytes |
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

- Remove `litai verify --gate authority --gate locks` and the documentation-lifecycle suite from the product publication command. Keep release record, source/version, release-documentation and staged/public asset checks. No framework receipt is fabricated or marked passed.
- Remove the QA planner's unconditional authenticated-framework-receipt blocker. A valid native QA plan can be prepared; every native obligation remains pending, `acceptance_complete` stays false, and artifact/plan/policy identity refusal remains intact.
- Delete the moving-upstream drift workflow and release prerequisite. Resolve the frozen signed installer closure with upstream disabled; only an intentional snapshot refresh changes that selection.
- Remove the hard-coded 1.3.1 absent-evidence invocation and historical native-evidence suite from current CI. Preserve the historical verifier and 1.3.1 records; current asset-verifier controls remain.
- Remove blanket unchanged full-matrix reruns, standalone inspect-before-verify, repeated generic smoke after the combined GUI/router check and a second-host full-body reread of unchanged shared-storage files as additional release gates. Existing worker locks, lease/resource/deadline guards, per-transfer integrity and original failure records remain.

## Current acceptance credit and limits

The signed AMD64 UEFI baseline, with-checkouts and encrypted profiles passed their actual desktop/router checks and retain that credit. The BIOS profile was interrupted by a controller coordination-context failure; that is an operational interruption, not a newly found BIOS defect and not a passing profile. The subsequent ConsoleKit change needs affected native package/session integration coverage, not another whole prerequisite bulk. Its attempted AMD64 producer failed; no new passing package or final-image result is claimed.

Checkouts, encryption, BIOS, enforcement and recovery cover distinct paths. This audit does not claim a low bug count proves those paths equivalent. Physical acceptance is conditional on the release's actual support claim; the previously scoped untested-hardware limitations remain limitations. Separate generic diagnostic images are not prerequisites for a normal installer unless the release actually publishes them.

The eighteen 1.6 feature requirements remain in the roadmap manifest. Incomplete implementation is not declared complete by removing process gates. Framework build-system reformation is already deferred to 1.7 by the 1.6 release plan; it must not be reintroduced through receipt, full-tree Component adoption or unrelated framework OS-matrix blockers.

## Evidence reuse and future maintenance

A retained pass is reused when its actual tested products, selected dependency closure, assertion semantics, ABI, firmware/security mode and relevant environment remain applicable. Changed contents invalidate affected checks and composition checks; a metadata-only commit or another phase finishing does not erase independent native results. Staged versus publicly downloaded bytes, static inspection versus actual execution, and a signed boot versus a tamper refusal are different observations rather than duplicates.

For a future gate-value decision, record the gate ID, source/artifact identity, actual run and outcome, incident/fix link, first-discovery boundary, and whether another retained gate found the same defect. Do not create a new mandatory telemetry/attestation gate to maintain this inventory. Treat the historical counts here as unknown where attribution is unavailable.
