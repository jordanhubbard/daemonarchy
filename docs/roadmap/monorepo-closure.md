# The 1.7 required closure

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; `//build/closure:check_targets` enforces that every default entry has a target; the last status report is [monorepo-closure-status.txt](monorepo-closure-status.txt) (the report tool `closure.py` was retired 2026-12-24)
- **Decision (operator, 2026-12-20):** the required closure for 1.7 is the union of the `base` and `desktop` manifests (`profiles/base.manifest.json`, `profiles/desktop.manifest.json`); `desktop` includes `base`. All distribution closures are manifest driven ([distribution manifests](distribution-manifests.md)). The `worker`, `docker-host`, `rescue` and hardware-overlay profiles are optional manifests and add nothing to the required closure or to the priorities. Anything a build worker needs (Bazel, the JDK, toolchains) is a build dependency, listed apart from the runtime closure.
- **Decided (operator, 2026-12-20):**
  1. The first desktop closure ships chromium (amd64) and epiphany (aarch64).
  2. Kernel-module ports (`nvidia-kmod`, `nvidia-drm-612-kmod`, `if_brcmfmac-kmod`, `gpu-firmware-kmod`, `wifi-firmware-kmod`) go under the `drivers-<class>` categories (`//pkgs/drivers-gpu/nvidia-kmod`, `//pkgs/drivers-gpu/nvidia-drm-612-kmod`, `//pkgs/drivers-wireless/if_brcmfmac`; `gpu-firmware-kmod` and `wifi-firmware-kmod` are `//pkgs/graphics/gpu-firmware-kmod` and `//pkgs/net/wifi-firmware-kmod`), not a top-level `//pkgs/drivers` (the pkgs/drivers/<module> directory was regrouped on 2026-12-23, see [monorepo-taxonomy.md](monorepo-taxonomy.md)).
  3. `ports-mgmt/daemonarchy-pkg` and `ports-mgmt/octopkg` are replaced by the make and pkg shims and are not imported. Neither is in a manifest; if one is added, the tool reports it as `replaced-by-shim`.
  4. The Nix package manager comes from the `sysutils/nix` port. The base manifest names it as `port:sysutils/nix` (it named `bazel://pkgs/core/nix:nix`).
  5. The import order below is confirmed.
  6. **Super-source & lockfile conversion rule ([monorepo-supersource-architecture.md](monorepo-supersource-architecture.md)):** Converting the 48 manifest roots (`sysutils/nix`, `ca_root_nss`, `curl`, `git`, `python312`, `tmux`, `sudo`, `bash`, desktop stack, drivers) unpacks and pre-patches native component source directly in-tree under `//pkgs/<category>/<name>` (drivers: `//pkgs/drivers-<class>/<name>`), emitting `PkgOutputInfo` under unified `/usr` (not `port_build` / `PortInfo` `/usr/local` tarball wrappers), while Python/Perl/Ruby/Cargo/Go library dependencies resolve via lockfiles (the `build/deps/` directory holds only `measure_wrappers.py` today; no lockfile conversion has landed, see [language ecosystem lockfiles](language-ecosystem-lockfiles.md)). In `profiles/*.manifest.json`, `port:<origin>` is a logical origin identifier that resolves to that canonical `PkgOutputInfo` target.
- Open and still a proposal: whether the 51 `drop-candidate` and `replace-by-intent` members stay left behind, and the heuristic that counts `tests/` members as validation.

## Definition

For each architecture (amd64, aarch64) resolve `base` and `desktop` with `build/closure/manifest.py`. The required closure is the union of:

1. every root the two manifests name: `bazel:<label>` and `port:<origin>` refs, and
2. every member of `//:world` (the `world:members` root), as classified in [monorepo-world-member-classification.tsv](monorepo-world-member-classification.tsv). The list a member is on (`WORLD_MEMBERS`, `_AMD64`, `_AARCH64`) decides which architectures need it.

Build dependencies (`port:devel/bazel9`, `port:java/openjdk21`) are reported on their own. Optional components (`cuda`, `nvidia`, `macbook-bcm4364`) are not part of the required roots.

## The tool (retired as a report; the check remains)

`build/closure/closure.py`, the status report (`--tree`, `--ports-tree`, `--pending`, `--graph`, `--format`), and `default_closure.py` were deleted on 2026-12-24 ([python-removal](python-removal.md)): the monorepo import they tracked is finished, so there is no open pull request, slice or old-layout member left to report, and the last report is kept as [monorepo-closure-status.txt](monorepo-closure-status.txt). They remain in git history (last in `611080faad`). What the check needs of them, the evaluation of one manifest ref, is `build/closure/closure.cpp`, used by `//build/closure:check_targets`, with the same states. The text below describes the retired report; the states are unchanged.

It read the manifests, the importer provenance (`build/fetch/provenance`), the converted ports index (`build/ports/ports_index.json`), the path map (`build/fetch/freebsd-path-map.json`: exclusions and prefix rules) and the world-member classification. Per root or member it reports one state:

| State | Meaning |
|---|---|
| `imported` | on main: the provenance names it and the file is in the tree |
| `src-wins` | a port origin that a source component already provides ("source wins over ports") |
| `in-open-pr` | in the provenance TSV of an open pull request given with `--pending` |
| `slice-not-landed` | a path rule or the ports index maps it, nothing imports it yet |
| `unconverted` | the port exists in the ports tree, not in the converted index |
| `missing` | provenance or a manifest names it, the tree does not have it |
| `replaced-by-shim` | a package-manager port the shims replace; never imported (decision 3) |
| `left-behind` | excluded from the monorepo on purpose (reason from the path map, for example `stand`, `rescue`) |
| `unresolved` | no input knows it. Never reported as imported |

Members under a `tests/` directory count as validation, not world, whatever the classification says (a heuristic; the tool reports the tier). `test-only` is validation. `drop-candidate` and `replace-by-intent` are operator decisions.

What it cannot see is printed at the end of every run: Bazel dependencies between targets (give `--graph` a `bazel query` dump to add them), whether an imported package builds or matches the old tree (that is the stagecmp check), open pull requests unless given, ports outside the index unless `--ports-tree` is given, and run-time dependencies of ports. The graph collector was not run for this first table (the tree is a sparse clone; no full Bazel load), so the closure below is roots and world members, not their transitive dependencies.

Tests: `//build/closure:check_targets_test` (synthetic trees: the ref states, the manifest schema and resolution; it replaced `build/tests/test_closure.py`). Deriving sets and the installer catalog from a manifest is `//build/tools:disttool` (`build/tools/mkdist.cc`) ([distribution manifests](distribution-manifests.md)): `disttool resolve|closure|set|catalog`. A set needs an index (`daemonarchy-index/1`) of built store paths; building that index is the job of the nix slice once packages exist, so a real set can only be made for the part of the closure that builds.

## Status at 2026-12-20

Historical snapshot (as of 2026-12-20, main at ebe9f8f5): the counts below are not refreshed. Since then `sysutils/nix`, `lang/go`, `lang/rust`, `lang/zig` and the kernel-module ports have been imported under `pkgs/<category>/<name>`; the report tool is retired, `check_targets` states the current default-entry gaps (`pending-targets.txt`).

Recorded output: [monorepo-closure-status.txt](monorepo-closure-status.txt) (main at ebe9f8f5, open PRs #696, #719, #726, run on msibsd with `/usr/ports`).

| Group | imported | in open PR | not landed | left behind | other |
|---|---|---|---|---|---|
| `//:world` members, world tier (2,048) | 632 | 954 | 404 | 58 | |
| world members, validation tier (1,088) | 9 | 2 | 1,075 | 2 | |
| world members, operator decision (51) | | | | 51 | |
| manifest roots (51) | 3 | 0 | 0 | 0 | 48 unconverted |
| build dependencies (2) | 0 | 0 | 0 | 0 | 2 unconverted |

World-tier members not yet on main, by source directory: kernel modules 944 (all in PR #696), `lib` 181, `sbin` 89, `usr.bin` 41, `bin` 37, `krb5` 33, `cddl` 18 (4 in PR #726), `secure` 5, `sys` 4 and `usr.sbin` 2 (PR #696 and #719).

The 51 manifest roots: three are on main (the installer, the shims, `textproc/jq`). The other 48 are ports present in the ports tree and absent from the converted index. That includes `sysutils/nix` (the Nix package manager; decision 4), git, python, lua, tmux, curl, rsync, sudo, bash, ca_root_nss, the omarchy and hyprland stack, chromium, epiphany, firmware and five kernel-module ports. Those five are homed under the `drivers-<class>` categories (decision 2); the tool lists them with that home. These, not `//:world`, gate the first installer closure.

## Import order (confirmed, decision 5)

1. **First world build** (needed before either cold build can run): finish the open PRs (kernel #696 with CTF #726, hostapd #719), then `lib` (181; includes libpam, libcasper, libalias, ofed), `sbin` (89), `usr.bin` (41), `bin` (37), `krb5` (33), `cddl` (18), `secure` (5), `usr.sbin` (2). That is 404 members plus the 954 in open pull requests. Hermetic libc and the LLVM slice stay on the existing lists.
2. **First installer closure, base** (needed to install and rebuild on a new system): `port:sysutils/nix`, then the 11 base ports: git, python3, python312, py-sqlite3, lua54, tmux, curl, rsync, ca_root_nss, sudo, bash. Convert them under the [super-source and lockfile architecture](monorepo-supersource-architecture.md) (unpacked pre-patched source emitting `PkgOutputInfo` under `/usr`, plus lockfiles), in that order of dependency, starting with ca_root_nss and curl (git and python need them).
3. **Build tooling for the builders:** `devel/bazel9` and `java/openjdk21`. Workers already have them from the base images, so this is not on the path to the first ISO; it is on the path to a worker that is built from the monorepo.
4. **First desktop closure:** 36 desktop roots. Order: omarchy ports and quickshell first (small, ours), then hyprland, aquamarine and their libraries, then fonts and utilities, then chromium (amd64) and epiphany (aarch64), then firmware and kernel-module ports. The five kernel-module ports go under `drivers-<class>` (decision 2). chromium (amd64) and epiphany (aarch64) are in (decision 1).
5. **Validation only:** 1,075 test members. They validate the import and the world build; neither the first world build nor the first installer needs them. Run them once the world builds.
6. **Still open:** confirm the 51 `drop-candidate` and `replace-by-intent` members stay left behind. They are already excluded from the world-tier counts.

What the cold amd64 and aarch64 world builds need: item 1 in full, plus the Nix layer lists regenerated after each slice (`lua5.4 build/gen_world_members.lua`). They do not need items 2 to 6.

## Re-running

Run the tool after each import slice lands and replace the recorded status file. A member that moves from `slice-not-landed` to `imported` is evidence only that its files are on main; a green stagecmp and a world build are the evidence that it is correct.

## Toolchain seeds (Go, Rust, Zig)

- **Go 1.27.5** (`//pkgs/lang/go`) is built from source by its own `make.bash`, offline. Only its bootstrap compiler (go1.26.12) is a pinned FreeBSD release tarball.
- **Rust 1.100.1** (`//pkgs/lang/rust`) is NOT a source build. rustc, cargo and rust-std are installed from the pinned official binary tarballs (sha256 in `MODULE.bazel` and `pkgs/lang/rust/SOURCE.json`). This is a seed exception. A from-source bootstrap (LLVM plus a stage0 compiler) is a later follow-up; until then do not describe Rust as built from source.
- **Zig 0.16.0** (`//pkgs/lang/zig`) is the same kind of seed exception: the pinned official FreeBSD tarballs (sha256 in `MODULE.bazel` and `pkgs/lang/zig/SOURCE.json`), not a source build. A from-source bootstrap is a later follow-up.
