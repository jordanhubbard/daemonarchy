# Python removal from the default image and installer

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; complete when every `ours` row reads `ported` and no `base` row remains, verified by `check_targets.py --ports-tree` and a base-image install with no Python installed
- **Related:** [default closure](default-closure.md), [farm service](farm-service.md), [native workspace](native-workspace.md)

## Verification note (2026-12-24)

Checked against `main`. The `overlay/` tree (the installer overlay, `overlay/usr/local/libexec/daemonarchy-installer/*`, `.../lib/daemonarchy-visual`, `.../profiles/base.packages`) was removed from `main` (#1131 and earlier ports), so the rows that name those paths record what was ported, not paths that exist: the installer is the C++ `pkgs/sysutils/daemonarchy-install/cc/` (the Python engine was removed in #912; only `distlib`, `ed25519`, `mkset`, `verify` remain under `daemonarchy_install/`), the UI is `//system/installer-ui`, `//system/platform-boot`, `//system/extensions` and `//system/visual`, and the guard test `tests/installer-profile.py` was removed with the overlay. `system/farmd` (Python) was removed (#905) and is `system/farmd-cpp`. The 1.7 `pkg` and `make` shims are C++ (`pkgs/sysutils/daemonarchy-pkg`, `system/farmd-cpp/make_shim.cpp`; the sh/jq worker, `tools/worker` and `overlay-1.7/usr/sbin/pkg` were retired in #1157). `pkgs/misc/opensolaris` does not exist; the pyzfs sources are `pkgs/kernel/core/contrib/openzfs/contrib/pyzfs`. `tools/retained-draft` and `native/*.py` were removed (#1131). The shipped-software language policy is C/C++ and Lua only.

## Rule (operator, 2026-12-21, narrowed the same day)

The no-Python rule applies only to code we author. Third-party ports and their build tooling may use Python (git needs no Python-free build; udiskie and the desktop ports keep theirs). Build-time importers, generators and tests under `build/` and `scripts/` are out of scope for removal (the fetch stage a world build runs, `build/fetch/source_ref*`, is not: it is C++ now, see the table) and are converted only when trivial. The shipped helpers of ours (the four in the order of work below) are being ported.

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
| `scripts/fleet/{farmd-deploy,farmd-tune,farmd-rc-install,farmd-monitor,farmd-fleet-service-install,safe-reboot,cache-relay,bazel-cache-server}.py` and `fleet_scripts_test.py`, `safe_reboot_test.py` (operator host tooling; operator 2026-12-24: Python is not a base build-time or runtime requirement) | ours | farm-ops agent | C++ `farmctl` subcommands (`fleet deploy\|tune\|rc-install\|monitor\|service`, `cache relay\|serve`, `safe-reboot`; `system/farmd-cpp/{fleet_ops,safe_reboot,cache_tools}.cpp`) with C++ tests | ported; the Python files and tests are removed; run against fakes only, not yet exercised on live workers; `farm.py`, `fanout.py`, `o13y-scrape.py`, `tests/farm.py` and `fleetlib.py` are converted separately (`fleetlib.py` goes with the last of them) |
| `build/fetch/{source_ref,unpack_upstream,go_modcache,tree_digest,test_lzip}.py` and `build/tests/test_source_ref.py` (run by every world build: the `source_refs` fetch of each reference component needed `python3` on PATH; operator 2026-12-24) | ours | py-removal-fetch | C++17 `srcref` (`build/fetch/srcref.{h,cc}`): validation, lzip, patch stage, tree digest, Go module-cache check, `import`; downloads and extraction stay Bazel's; compiled once at fetch time by `srcref_tool` with the host `c++`; tests `//build/fetch:srcref_test` | ported; the Python files are removed; see [monorepo-import-mechanics](monorepo-import-mechanics.md#fetching-reference-components-srcref-no-python). Compared tree for tree with the old Python on a sample of packages; not yet run on the FreeBSD farm (its BSD `patch` is the one the fetch uses there) |
| rc.d and periodic scripts | base | - | none use Python | done |
| `scripts/fleet/farm.py`, `fanout.py` (+ `fanout_test.py`), `o13y-scrape.py` (+ `o13y_scrape_test.py`), `tests/farm.py` (the build farm drivers; controller tooling, operator decision 2026-12-24: Python is not a base build-time or runtime requirement) | ours | py-removal-farm-drivers | C++17 in `farmctl` (`system/farmd-cpp`: `farm_driver.cpp`, `fanout.cpp`, `scrape.cpp`, `farm_exec.cpp`): `farmctl farm sync|targets|plan|run|stop`, `farmctl fanout`, `farmctl scrape`; tests `fanout_test`, `farm_driver_test`, `scrape_test`, `farm_env_test` | ported; the Python files and the `farm_py` Bazel target are removed. `farm` still calls `scripts/fleet/srcsync.py` through one marked adapter (`srcsync_adapter.cpp`, `python3`) until srcsync is converted; `fleetlib.py` is removed (nothing imported it). Not yet run against the live farm |
| `tools/{portgen,linuxabi,boottrace}`, `scripts/{installer-e2e,extension-bundle,extension_tooling,seal-games,version,bazel-test-inputs}`, the 1.6.x release scripts, `scripts/fleet/prototypes` (operator 2026-12-24) | ours | py-removal-tools-scripts | C++ (`//tools/portgen`, `//tools/linuxabi:linuxabi-audit`, `//tools/boottrace:{stick,decode-boottrace}`, `//tools/installer-e2e`, `//system/extensions:extension-bundle`), Lua (`scripts/version.lua`, `scripts/bazel-test-inputs.lua`); `prepare-release`, `fill-release`, `verify-release-assets`, `release-current`, `release-check-1.4`, `media-layout`, `boottrace-loop`, `qemu-*-test` retired (kept on `release/1.6.2`, `release/1.6.3`) | ported / retired; Python and its tests removed. Left: `scripts/peer-{serve,fetch,discover}.py` (imported by `build/dist/dist.py`, `build/tests`, `tests/*.py`), `import-apple-bcm4364-firmware.py` (imported by `secureboot/*.py`, `tests/apple-firmware-offline.py`, key-window scripts), `installer-e2e` `mkset`/`sign` (`daemonarchy_install/e2e_sets.py`, until `build/dist/dist.py` and `build/closure/mkdist.py` are converted), `scripts/fleet/srcsync*.py` (separate agent). Not run: FreeBSD/root paths of installer-e2e, hwtrace image scripts end to end |

## Default ports

| Component | Class | Python use (UNVERIFIED, no ports tree) | Fix |
|---|---|---|---|
| `devel/git` (base roots) | base | optional contrib (`git-p4`) only | build without the Python option; core-ports agent |
| `sysutils/udiskie` (desktop) | desktop-3p | Python application (py-docopt, py-pygobject, py-yaml) | keep on desktop; it is the only automounter listed, so the justification is hardware convenience; revisit with a devd-based Lua automounter |
| `x11-wm/daemonarchy`, `x11-wm/omarchy` metaports | desktop-3p | 226 missing dependencies incl. py-pygobject | keep where a component needs it; drop py-* from the metaport list when none does |
| epiphany, aquamarine, hyprland, quickshell, aether, owe | desktop-3p | mostly build-time Python (meson helpers, gobject-introspection) | no run-time Python on the base image; no work to remove it from desktop |

## Build-time tooling (not rewritten)

`build/**` (except the fetch stage, now `srcref`), `scripts/*.py` (release, package feed, key windows; the farm drivers are now C++ in `farmctl`), `secureboot/{build,bundle,sign-boot-tree,module-inventory}.py`; (`tools/{boottrace,linuxabi,portgen}` are now C++; `tools/retained-draft` and `native/*.py` no longer exist), `tests/*.py`, `pkgs/**/gen_*.py` (`drivers/gen_kmod.py`, `toolchain/clang/gen_bazel.py`) and vendored upstream test or doc scripts. Whether these may stay Python on builders is a separate operator decision.

## Order of work

1. Port the pkg-independent helpers (`install-trace-sampler`, `login-trace`, `secureboot` maintenance, apple firmware importer) with their existing tests, keep the Python until each passes the same tests, then remove it in the same series.
2. `parallel-fetch` and `pkg-events` are not ported; dnix replaces them.
3. `base.packages` Python lines are already gone.
