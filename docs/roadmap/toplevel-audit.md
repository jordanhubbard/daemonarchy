# Top-level audit: which trees are 1.6-only (MONO-001)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal MONO-001
- **Completion / archival evidence:** the 1.6-only trees were removed from `main` on 2026-12-23 (operator: "retire the 1.6-only trees now") by `build/cutover/retire_cutover.py --apply`: 301 tracked files in 169 paths. They remain on `release/1.6.x`. Held back, with reasons, in `build/cutover/retire-at-cutover.tsv`: `release/`, `components/` (literate-ai records), the hardware trace image tooling, the boot signing scripts and the release gate.
- **Method:** on 2026-12-23, for every top-level entry of `main` (at `5c344c7c89` plus the open taxonomy PRs): files tracked, commits that touched it since 1.7 work began (2026-12-16), and the non-documentation files outside the tree that name it (`git grep` outside `docs/`, `verification/`, `pkgs/`, the provenance records and the tree itself). Not done: no build or test was run to prove a tree unused, so "no consumer" means no reference was found, and each retirement must still pass `bazel query //...` and the test suite.
- **Related:** [monorepo taxonomy](monorepo-taxonomy.md), [monorepo unification plan](monorepo-unification-plan.md)

> **Tooling retired (2026-12-24, [python-removal](python-removal.md)):** `build/cutover/retire_cutover.py` was deleted after it did its work (`--apply`, #1131); `retire-at-cutover.tsv` and `reviewed.tsv` stay as the record. The tool remains in git history, last at `611080faad`.

## Directive (operator)

Audit first, then retire the 1.6-only trees (2026-12-23). Anything slated for removal is removed outright, never renamed first. Obsolete
components stay behind on `release/1.6.x` only (2026-12-20).

## Result

### Live in 1.7: keep

| Tree | Files | Since 1.7 | Why |
|---|---|---|---|
| `pkgs/`, `third_party/` | 248,117 / 772 | many | the monorepo's components |
| `system/` | 161 | 59 | farmd, installer UI, visual SDK, extensions runtime: all 1.7 C++ |
| `build/`, `tests/`, `docs/` | 932 / 5,575 / 218 | many | build tooling, tests, roadmap |
| `tools/` | 68 | 15 | worker recipes (`tools/worker`, the sh and jq remote worker; replaced by farmd and removed), boot trace presets; used by the fleet |
| `fleet/` | 4 | 11 | farmd fleet examples and costs, read by `scripts/fleet` and farmd |
| `profiles/` | 3 | 9 | base and desktop manifests with a `BUILD.bazel` |
| `boot/` | 8 | 1 | BOOT-001 loader core (#1100), new in 1.7 |
| `overlay-1.7/` | 1 | 2 | the old shell `pkg` shim over Nix (`usr/sbin/pkg`), used only by `tests/make-pkg-shims.sh`; not packaged, superseded by `daemonarchy-pkg`; removal is on the unmerged `review/1.7-architecture-shims-and-consolidation` branch |
| `extensions/` | 12 | 1 | Lua games for `system/extensions` |
| `sdk/` | 3 | 2 | visual SDK examples |
| `secureboot/` | 25 | 1 | boot key policy, ported to C++ on 2026-12-21; used by `scripts/key-windows` |
| `scripts/fleet`, `scripts/key-windows` | 6 / 15 | live | reboot guard, fleet monitor, signing windows |
| `licenses/`, `verification/` | 6 / 230 | 26 | licence records and evidence records |
| `.literate/`, `literate.*.json`, `routing/`, `workflows/`, `skills/` | 4 / 2 / 1 / 1 / 1 | 0 | literate-ai boundaries; held until litai is adopted on a green tree (operator, 2026-12-19) |

### 1.6-only: retire candidates

| Tree | Files | Last change | Who still names it | Note |
|---|---|---|---|---|
| `components/` | 40 | 2026-11-03 | only itself and docs | 1.4 to 1.6 component identity records (`component.lock.json`); 1.7 identity is `pkgs/INDEX` and the map |
| `native/` | 24 | 2026-10-28 | `native-graph.yml`, `release-14-controls.yml`, `scripts/native-workspace.py`, `HACKING.md` | 1.4 release-graph and hwtrace qualification records |
| `keys/` | 1 | 2026-10-23 | `scripts/aarch64-reroll`, `scripts/key-windows/checkout-arm64-*` | the pkg(8) repository public key; 1.7 has no pkg(8) |
| `overlay/` | 74 | 2026-12-21 | `build-iso.sh`, the 1.6 workflows | the 1.6 ISO payload; the 20 commits since 1.7 are removals and C++ ports, not new 1.6 work |
| `release/` | 5 | 2026-12-18 | `release-current.py`, `verify-release-assets.py`, release workflows | records of released 1.5.x and 1.6.x media; historical |
| root scripts `build-iso.sh`, `build-hwtrace-image.sh`, `live-post.sh`, `origins.sh`, `pkg-repo.sh`, `test-bhyve.sh`, `test-qemu.sh` | 7 | `build-iso.sh` 2026-12-21, the rest older | each other, `scripts/` | poudriere and pkg(8) era image and repository tooling; 1.7 has neither |
| `.github/workflows` `native-graph.yml`, `release-14-controls.yml`, `upstream-drift.yml` | 3 | | | trigger on the trees above or on the 1.4 release graph |
| `scripts/aarch64-reroll/` | 10 | 2026-10-31 | itself | 1.3.1 era re-roll |
| about 45 of the 71 `scripts/*` files (release, package-feed, installer-baseline, `release-check-*`, `master-release`, `fill-release*`, `package-dag`, `native-*`) | | 0 commits since 1.7 for most | each other and the trees above | release machinery for 1.4 to 1.6; list below |

Candidate scripts with no commit since 1.7: `adopt-candidate-packages.sh`, `build-checkout-packages.py`, `build-release-packages.sh`,
`build-timing-record.py`, `cache-release-sets.sh`, `capture-remote-debug.py`, `check-checkout-feed-abi.sh`, `check-closure-feed.sh`,
`check-gpu-packages.sh`, `check-image-size.sh`, `check-install-resolution.sh`, `diff-release-packages.sh`, `feature-parity.py`,
`fill-release-1.4.1.py`, `generate-gpu-ids.py`, `headless-rescue-rc.sh`, `image-architecture.sh`, `import-apple-bcm4364-firmware.py`,
`inspect-freebsd-graph.py`, `install-trace-baseline.py`, `install-trace-summary.py`, `installer-baseline-context.py`,
`installer-measurements.py`, `iso-stage.sh`, `make-checkout-catalog.py`, `master-release.sh`, `native-package-plan.py`,
`native-workspace.py`, `omarchy-package-closure.py`, `package-dag.py`, `package-feed-manifest.py`, `package-feed-stage.py`,
`package-feed-upload.py`, `package-mirror-plan.py`, `package-reuse-inventory.py`, `prepare-headless-rescue.sh`,
`recover-retained-package-inventory.py`, `release-check-1.3.1.py`, `release-check-1.4.py`, `release-input-graph.py`,
`release-measurements.py`, `release-qa-plan.py`, `resign-boot-bundle.sh`, `resolve-freebsd-dirdeps.py`, `scrub-install-log.py`,
`signed-package-snapshot.py`, `start-build-vm.sh`, `test-loader.py`, `verified-artifact-cache.py`.
Not candidates despite being in `scripts/`: `installer-e2e.py` (14 commits since 1.7), `bazel-test-inputs.py`, `nix-set-export.sh`, `peer-*.py`,
`extension*.py`, `seal-games.py`, `gen-pkg-names.py`, `farmd-firstboot-check.sh`, `make-efi-iso.sh`, `media-layout.py`,
`check-tree-clean.sh`, `prepare-release.py`, `release-current.py`, `fill-release.py`, `verify-release-assets.py`, `version.py`.

### Needs a decision, not just a deletion

- **`patches/brcmfmac/`: approved by the operator and moved, 2026-12-23, to `pkgs/drivers-wireless/if_brcmfmac/patches/`; its references and licence entry are updated.** It was named by `tests/inputs.bzl` (a Bazel test input), `HACKING.md` and `licenses/README.md`, which lists its licence as
  undetermined. It belongs with the driver it patches, `pkgs/drivers-wireless/brcm80211` or `if_brcmfmac`, not at the top level; moving it needs the
  licence question answered first.
- **The main-first rule: decided (operator, 2026-12-23).** From that date 1.6.x comes only off `release/1.6.x`; its fixes are made there and `main`
  is 1.7 only (`AGENTS.md`, `HACKING.md`). `main` no longer has to carry the 1.6 trees so that 1.6.x fixes can land on it first, which removes
  the reason to wait. The operator also said to retire them at the 1.7 cut-over, so they are listed in `build/cutover/retire-at-cutover.tsv`
  and removed by `build/cutover/retire_cutover.py --apply` in that change; retiring them earlier is now permitted and is the operator's call.
- **`release/` and `verification/`** are evidence for published releases. They should survive somewhere: on `release/1.6.x` and in the release assets,
  even if not on `main`.

### Outside the tree

- `.worktrees/` holds 104 registered git worktrees (4.7 GB) from 1.6-era agent work; it is git-ignored. Clean ones can be pruned; each has branches
  that are kept. `_build/` and `.artifacts/` are small build debris, also ignored.

## Cut-over worklist (done 2026-12-23)

The retire list is data: [`build/cutover/retire-at-cutover.tsv`](../../build/cutover/retire-at-cutover.tsv) (64 paths, 208 tracked files; `release/` is on hold).
`python3 build/cutover/retire_cutover.py --check` lists every tracked file outside that set that still names one (history in `docs/`, `verification/`
and the provenance records is not counted; neither is text inside imported third-party sources). On 2026-12-23 it finds **99 files**, in these groups:

- **Retire with the trees:** about 60 `tests/*` that test the retired scripts or the 1.6 overlay, `tools/retained-draft/` (12 files), and
  `build/tests` cases for the 1.4 graph. They go in the same change.
- **Live files that name a retiring path and need an edit, not a removal:** `scripts/key-windows/*` (9; they pin `keys/pkg-repo-1.3.1.pub` and call
  `scripts/resign-boot-bundle.sh` and the Apple firmware importer), `secureboot/` (3, the importer), `system/installer-ui` (`overlay`),
  `pkgs/sysutils/boot-maintenance/BUILD.bazel` (`live-post.sh`), `scripts/nix-set-export.sh`, `scripts/version.py`, `scripts/verify-release-assets.py`,
  `scripts/fill-release.py`, `fleet/config.json`, `literate.release.json`, `.claude/skills/{iso-builder,fleet-workers}`, `HACKING.md`, `PROJECT.md`,
  `licenses/README.md`.
- **Probably the same word, not the same tree** (to confirm one by one): `build/data.bzl`, `build/rules/providers.bzl`, `build/nix/world/components.bzl`
  (`components`), `build/closure/closure.py`, `build/deps/measure_wrappers.py`, `build/ports/fetch.bzl` (`native`), `.gitignore`.

`--apply` refuses to run while any of these remain.

### What the removal found

- `components/` is not 1.6-only: it holds the literate-ai component records that `build/tests` and `providers.bzl` read, so it is held with the litai work.
- `build-hwtrace-image.sh`, `tools/hwtrace` and `tests/hwtrace-net.sh` are the hardware bring-up image tooling, held. The boot signing scripts
  (`resign-boot-bundle.sh`, the Apple firmware importer) and the gate `release-check-1.4.py` named by `literate.release.json` are held with `release/`.
- `overlay/` was not wholly dead: `sound-cues.lua` moved to `system/installer-ui/`, `brand-daemonarchy.lua` to `secureboot/`, `checkouts.json` to `release/`.
- A fault in the earlier prune change surfaced: `build/nix/ports/tables/*.bzl` still held the 1,830 pruned wrapper rows, so `bazel query //...` failed in
  `build/nix/ports`; they are removed. `//...` now resolves 15,771 targets with 0 errors.
- `build.tests.test_taxonomy` (2 tests), `test_dist_targets` (1) and `test_unified_pipeline` fail the same way before and after this change.
