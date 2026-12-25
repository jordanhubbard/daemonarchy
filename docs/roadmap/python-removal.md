# Python removal from the default image and installer

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; complete when every `ours` row reads `ported` and no `base` row remains, verified by `check_targets.py --ports-tree` and a base-image install with no Python installed
- **Related:** [default closure](default-closure.md), [farm service](farm-service.md), [native workspace](native-workspace.md)

## Verification note (2026-12-24)

Checked against `main`. The `overlay/` tree (the installer overlay, `overlay/usr/local/libexec/daemonarchy-installer/*`, `.../lib/daemonarchy-visual`, `.../profiles/base.packages`) was removed from `main` (#1131 and earlier ports), so the rows that name those paths record what was ported, not paths that exist: the installer is the C++ `pkgs/sysutils/daemonarchy-install/cc/` (the Python engine was removed in #912; only `distlib`, `ed25519`, `mkset`, `verify` remain under `daemonarchy_install/`), the UI is `//system/installer-ui`, `//system/platform-boot`, `//system/extensions` and `//system/visual`, and the guard test `tests/installer-profile.py` was removed with the overlay. `system/farmd` (Python) was removed (#905) and is `system/farmd-cpp`. The 1.7 `pkg` and `make` shims are C++ (`pkgs/sysutils/daemonarchy-pkg`, `system/farmd-cpp/make_shim.cpp`; the sh/jq worker, `tools/worker` and `overlay-1.7/usr/sbin/pkg` were retired in #1157). `pkgs/misc/opensolaris` does not exist; the pyzfs sources are `pkgs/kernel/core/contrib/openzfs/contrib/pyzfs`. `tools/retained-draft` and `native/*.py` were removed (#1131). The shipped-software language policy is C/C++ and Lua only.

## Decision (operator, 2026-12-24): Python is not a build-time requirement of `//:world`

Python must not be a base build-time or run-time requirement: the world build (`//:world` and the Bazel rules it runs) must not invoke `python3`. Approved languages are C, C++ and Lua; `sh` only for UX and compatibility, no new shell scripts. This supersedes the 2026-12-21 narrowing for the tools the world build runs. One design: the build tools are C++ programs built by Bazel for the exec platform (rules take them as `executable = True, cfg = "exec"` attributes) that reuse the dnix library (`pkgs/sysutils/daemonarchy-pkg/dnix`: hashes, JSON, canonical manifests, chunk sources, NAR restore) instead of repeating it.

| Item | Class | Replacement | Status |
|---|---|---|---|
| `build/nix/stage.py`, `index.py` (`nix_pkg`, `nix_system_index`) | build-time | `//build/tools:nixtool stage` and `index` (`build/tools/stage.cc`, `index.cc`, `elf.cc`, `tar.cc` for the PAX tar, `gz.cc` for gzip -9 on the vendored zlib) | ported; Python deleted; outputs byte-identical (evidence below) |
| `build/nix/ports/nixport.py`, `nixindex.py` (`nix_port`, `nix_ports_index`) | build-time | `nixtool port`, `port-index` | ported; Python deleted; same unit tests with golden values; not built against a ports tree here |
| `python3` heredocs of `build/abi/abi.bzl` and `build/rules/kbi.bzl` | build-time | `nixtool abi`, `kbi` | ported; byte-identical (`//build/abi:fingerprint`, `//pkgs/kernel/linuxdrv:kbi`) |
| `build/nix/check_nix.py`, `gen_nix_components.py`, `world/apply-exports.py` | build-time (maintenance) | `nixtool check`, `gen-components`, `apply-exports` | ported; Python deleted; unit tested; `gen-components` (runs `bazel query`) not run against the full tree here |
| `build/dist/dist.py`, `mkindex.py`, `measure.py` | build-time | `//build/tools:disttool pack`, `stat`, `mkindex`, `measure` (NAR writer, FastCDC, zstd encoder, chunk store in `distlib.cc`); `unpack` and `verify` call dnix | ported; Python deleted; chunks, manifests, set digests and compressed chunk bytes identical |
| `build/closure/mkdist.py` (used by `build/dist/defs.bzl`) | build-time | `disttool resolve`, `closure`, `set`, `apps`, `restricted`, `catalog`, `dist-set` (`manifest.cc`, `mkdist.cc`) | ported; Python deleted; `dist_set` runs one `disttool dist-set` action instead of a shell script with two `python3` calls |
| `build/tests/test_dist_format.py`, `test_dist_peer.py`, `test_mkindex.py`, `test_gen_nix_components.py`, `test_unified_pipeline.py`, the mkdist half of `test_manifest.py` | tests | `//build/tools:disttool_test`, `//build/tools:nixtool_test` (C++) and `//build/tests:unified_pipeline_test` (C++ cc_test over the Bazel outputs) | converted; `test_dist_peer.py` is dropped: it tested the Python reader against `scripts/peer-serve.py`, and the reader is now dnix (covered by dnix `http_test`, `dnix_test`) |

Byte-identity evidence (2026-12-24, sparky aarch64 Linux, Bazel 9.3.3; the old tools are those of `0dd0720a8f` run with Python 3.14.7 and zlib 1.3.2, whose gzip and zstd output is the classic one: the Python 3.12 and 3.15 of this host link zlib-ng, which writes different gzip bytes for man pages than the zlib of the FreeBSD base). Not run on FreeBSD: the sysroot is not available on this host, so `--config=freebsd-*` builds (`//:world`, `base_set`, `desktop_set`, the ports `nix_port` targets) are for the farm workers.

- `nixtool stage`: 140 `nix_pkg` targets, 92 of which build on this host (the other 48 need the FreeBSD libc), staged by `stage.py` and by `nixtool stage` with the command line Bazel runs (`bazel aquery`), once on the tree artifact as it is and once as the sandbox shows it (absolute symlinks): tar, `install.list`, needs, provides, rdeps, `meta.json` and the tree identical in all 280 runs (the 92 include the six `//build/tests:sample_*_nix` targets: setuid mode and owner rows, hard and symbolic links, kbi, compiled deps, gzip man page). Comparing two whole Bazel builds does not work as a test of the tool: the upstream builds are not bit-reproducible (`jq`) and Bazel's disk cache turns the relative symlinks of a tree artifact into copies.
- `nixtool index`: the 92 `meta.json` files, three flag sets (fail closed, `--allow-unresolved`, with `--ignore-soname`): all four outputs, stderr and exit status identical (242 and 149 unresolved lines).
- `nixtool port` and `port-index`: 84 port-shaped roots made from the same stage trees (ELF, scripts, data, symlinks) and the index of the 92 packages: identical.
- `nixtool abi` and `kbi`: `//build/abi:fingerprint` and the six `//pkgs/kernel/linuxdrv:kbi*` digests identical (the two `//pkgs/kernel/core:kbi_*` need the FreeBSD headers).
- `disttool pack`: the same fixture (a tree with an executable, a 300 KB file, an empty file and directory, symlinks, a non-ASCII name, and a second path that refers to the first) packed by `dist.py` and by `disttool`: all 15 files of the store identical, compressed chunks included (the vendored zstd and Python's zstd 1.5.7 give the same frames at level 3); set digest `f87ffbbf...fde0b`.
- `disttool mkindex`: the 92 packages above (two with the LICENSE_PERMS column, one path conflict): store directories (names and content) and `index.json` identical; `disttool set base --arch amd64 --partial` on that index (88 packages, 295 files, 41 MB, three packages withheld by licence): set digest `a636cabc...e7918`, the whole store and stderr identical; `resolve` (base, desktop, both arches), `closure`, `restricted` (both lists), `catalog` and `apps` (with sets, no-sell and withheld entries) identical to `mkdist.py`.
- `dist_set`: the rule run through Bazel in the old and new tree on a one-package fixture (`//build/tests:sample_dist_set`, a stand-in for `nix_install`, which stages with BSD tar): report, log and the dist and store trees identical.

Still Python, outside this change (other waves): `build/closure/{manifest,closure,default_closure,check_targets,check_labels,ports_rank}.py` (the closure checkers; `disttool` has its own resolver, a port of `manifest.py`, kept equal by tests), `build/fetch/*.py`, `build/gen_world_members.py` (run by `build/check-world.sh`), `build/sysroot/gen_manifest.py`, `build/deps/measure_wrappers.py`, `build/cutover/retire_cutover.py`, `build/ports/driver/*.py` and the plist checker that `port_install` runs through `PLIST_PYTHON` (`build/ports/ports.bzl`), the Python build environment of `build/rules/gi_env.sh`, `pkgs/kernel/core/conf/ksrc.bzl` (names `python3.12`) and `kplan.py`, and the Python consumers of the deleted tools: `scripts/peer-serve.py` and `scripts/installer-e2e.py` (load `dist.py`/`mkdist.py`), `tests/nix-stage-modes.py` and `tests/inputs.bzl` (name `//build/nix:stage.py`), `tools/portgen/portgen.py` (comment) and `pkgs/sysutils/daemonarchy-install/daemonarchy_install/distlib.py` (loads `dist.py`).

## Rule (operator, 2026-12-21, narrowed the same day)

The no-Python rule applies only to code we author. Third-party ports and their build tooling may use Python (git needs no Python-free build; udiskie and the desktop ports keep theirs). Build-time importers, generators and tests under `build/` and `scripts/` are out of scope for removal and are converted only when trivial. The shipped helpers of ours (the four in the order of work below) are being ported.

### Original statement

Daemonarchy-authored software is C, C++ or Lua (Lua for dynamic runtime behaviour and omarchy configuration). FreeBSD base and the base image must not depend on Python. Python may be installed at install time only when really necessary, and avoided wherever an option exists. Desktop images may carry Python when a third-party desktop component genuinely needs it; that is not worked around.

Classes used below: `base` (must go), `ours` (we wrote it; port to C/C++/Lua or plain sh), `desktop-3p` (third party, desktop only, kept with a justification), `build-time` (runs only on builders; not rewritten, operator has not decided). Source of this table: origin/main `5153caf7c`. Port-level dependency rows come from the run-time table in default-closure.md and are not re-verified against a ports tree.

## Shipped items

| Item | Class | Owner | Replacement | Status |
|---|---|---|---|---|
| `progress-dashboard.py`, `sound.py`, `charm.py`, `platform-boot.py`, `debug-events.py` and their callers (`install-screen`, `sound-setup`, `debug-observe`, `rescue-setup`, `dashboard`, `install`, `make-efi-iso.sh`) | ours | port-dashboard agent | C++ (`//system/installer-ui`: `progress_dashboard`, `sound_player`, `charm_cli`, `debug_events`; `//system/platform-boot`) | ported; the Python files are removed; the scripts run the binaries (installed beside them under the old names without `.py`); the C++ `platform-boot` is not exercised on real pftf/rpi5-uefi ZIPs |
| `progress-model.py` | ours | port-dashboard agent | C++ (`system/installer-ui/progress_model.h`) | ported; the Python file is deleted |
| `daemonarchy-visual` (`overlay/usr/local/lib/daemonarchy-visual`), `daemonarchy-gpu-report` | ours | port-visual agent | C++ / Lua | gpu-report, the visual library, plugin runtime, windows, bundle verifier and games done; the Python package is removed |
| `pkgs/sysutils/daemonarchy-install`, `daemonarchy-pkg` and its `bin/` shebangs, installer engine | ours | dnix agent a4e82c52 | C++ (dnix, `daemonarchy-install`) | done: the engine and `daemonarchy-pkg` are C++ and the Python engine is removed; `distlib`, `ed25519`, `mkset`, `verify` stay as builder and test-host tools (language policy) |
| `parallel-fetch` (477 lines; drives `pkg fetch`) | ours | port-helpers | none: superseded by dnix fetch (1.7 has no `pkg`); the engine port (a4e82c52) removes the call sites | superseded |
| `pkg-events` (193; reads pkg's event pipe) | ours | port-helpers | none: superseded by dnix; call site removed in the engine port | superseded |
| `install-trace-sampler` (227) | ours | port-helpers | C++, `pkgs/sysutils/install-trace-sampler` with a cc_test | ported; the Python file is removed |
| `installer-evidence.py` (named by `install-trace`; no such file is in the tree, so the call silently does nothing) | ours | port-helpers | decided: drop the call from `install-trace` and report `evidence: unavailable` explicitly (no boottrace helper is wanted) | pending |
| `install-trace`, `install` (`trace_python`, `fetch_python`, `platform_boot_python`), `install-screen` python selection | ours | port-helpers (callers) | sh calling the C++ tools | pending |
| `login-trace` (186; rc service) | ours | port-helpers | C++, `pkgs/sysutils/login-trace` | ported (#833); the Python file is removed |
| `install-views` (186) | ours | port-visual agent | C++ (`//system/extensions:install-views`) | done; install at the old path |
| `daemonarchy-extensions` (478) and `extensions/games/{hordeshot,rockdrift,shatter,wyrm}/game.py` | ours | port-visual agent | C++ menu, bundle verifier (libarchive, openssl CLI) and sound client (`//system/extensions`); games in Lua | done; install `daemonarchy-extensions`, `daemonarchy-plugin-child` and `daemonarchy-window-view` together at the old paths |
| `secureboot-options` -> `secureboot/maintenance.py` (353; hard-wired `/usr/local/bin/python3.12`) | ours | port-helpers | C++, `pkgs/sysutils/boot-maintenance` (dnix hash/json, applefw, libarchive, openssl CLI); `secureboot-options` stays sh; the Python module stays only as the key-window verifier (build-time) and a test keeps its tables equal | in review |
| `apple-firmware` -> `scripts/import-apple-bcm4364-firmware.py` (397; in the ISO share) | ours | port-helpers | C++, `pkgs/sysutils/apple-firmware`; the Python copy stays only as the key-window verify tool (build-time) and a test keeps the pins equal | ported (#834) |
| `overlay/.../profiles/base.packages`: `python3`, `python312`, `py312-sqlite3` | base | port-helpers | deleted (manifest already marks Python optional); `tests/installer-profile.py` guards it | done in the base-packages PR |
| `system/farmd` (python daemon, `farmd-run`, `rc.d/farmd`, `farmd.service`) | ours | farmd-cpp agent | C++ (`system/farmd-cpp`) | done; the Python tree is removed |
| `pyzfs` (`zfs allow`, `holds`, `userspace`), `pkgs/misc/opensolaris` | base | port-helpers | keep out of `//:world` and every default root; no port | pending |
| gdb Python scripting | base | port-helpers | build without it; gdb is in no default root | n/a today |
| rc.d and periodic scripts | base | - | none use Python | done |

## Default ports

| Component | Class | Python use (UNVERIFIED, no ports tree) | Fix |
|---|---|---|---|
| `devel/git` (base roots) | base | optional contrib (`git-p4`) only | build without the Python option; core-ports agent |
| `sysutils/udiskie` (desktop) | desktop-3p | Python application (py-docopt, py-pygobject, py-yaml) | keep on desktop; it is the only automounter listed, so the justification is hardware convenience; revisit with a devd-based Lua automounter |
| `x11-wm/daemonarchy`, `x11-wm/omarchy` metaports | desktop-3p | 226 missing dependencies incl. py-pygobject | keep where a component needs it; drop py-* from the metaport list when none does |
| epiphany, aquamarine, hyprland, quickshell, aether, owe | desktop-3p | mostly build-time Python (meson helpers, gobject-introspection) | no run-time Python on the base image; no work to remove it from desktop |

## Build-time tooling (not rewritten)

Superseded for what the world build runs by the 2026-12-24 decision above; what remains:

`build/**` (except the ported tools above), `scripts/*.py` (release, package feed, farm, key windows), `secureboot/{build,bundle,sign-boot-tree,module-inventory}.py`, `tools/{boottrace,linuxabi}` (`tools/retained-draft` and `native/*.py` no longer exist), `tests/*.py`, `pkgs/**/gen_*.py` (`drivers/gen_kmod.py`, `toolchain/clang/gen_bazel.py`) and vendored upstream test or doc scripts. Whether these may stay Python on builders is a separate operator decision.

## Order of work

1. Port the pkg-independent helpers (`install-trace-sampler`, `login-trace`, `secureboot` maintenance, apple firmware importer) with their existing tests, keep the Python until each passes the same tests, then remove it in the same series.
2. `parallel-fetch` and `pkg-events` are not ported; dnix replaces them.
3. `base.packages` Python lines are already gone.
