# Optional /usr/src and /usr/ports views of the monorepo (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** `tools/mkviews/mkviews_test.sh` (end-to-end checks of C++ `mkviews`, `.daemonarchy-view` mapping, `--as`, unified C++ `make` shim execution in component, port and intermediate directories, refusal and atomic swap, plus real-monorepo link resolution), `//system/farmd-cpp:make_shim_test`, and the FreeBSD host run recorded below.
- **Method:** `tools/mkviews/mkviews.cc` (`//tools/mkviews:mkviews`, shipped at `/usr/libexec/daemonarchy/mkviews`) reads import provenance (`build/fetch/provenance/daemonarchy-{src,ports}/*.tsv`), native port origins (`SOURCE.json`, `BUILD.bazel`) and `build/fetch/taxonomy-map.tsv`, creates symlink trees directly via `std::filesystem`, and writes `.daemonarchy-view` mappings consumed by `/usr/bin/make` (`system/farmd-cpp/make_shim.cpp`).
- **Related:** [make and pkg shims](../make-pkg-shims.md), [taxonomy](monorepo-taxonomy.md), [import mechanics](monorepo-import-mechanics.md), [unification plan](monorepo-unification-plan.md)

## Directive (operator, 2026-12-23)

`/usr/src` and `/usr/ports` are **not required** in upcoming 1.7. The monorepo (`/opt/daemonarchy`) is the single, stand-alone source of truth. Both `/usr/src` and `/usr/ports` are optional **views** of it to help FreeBSD users through the transition from the historical layouts without cluttering `/opt/daemonarchy` with compatibility files or maintaining a second build system.

## Architecture (single C++ implementation, zero duplicate Makefiles)

- **Monorepo location:** `/opt/daemonarchy` in its own ZFS dataset (`<pool>/opt/daemonarchy`), created when the user selects "Install daemonarchy sources" in `daemonarchy-install` ([installer](nix-installer.md)).
- **In-process C++ view builder (`mkviews`):** `tools/mkviews/mkviews.cc` builds `/usr/src` and `/usr/ports` directly in C++17 (`fs::create_directories`, `fs::create_symlink`, atomic `fs::rename` swap) with zero shell-script generation and zero Lua/Python runtime dependency. `tools/mkviews/mkviews.sh` is a tiny launcher kept as the stable entry point for `daemonarchy-install` and unbuilt git checkouts.
- **Single target mapping engine (`system/farmd-cpp/make_shim.cpp`):**
  - Each view root carries `.daemonarchy-view` (`format=daemonarchy-view/1`, `kind=src|ports`, `monorepo=/opt/daemonarchy`, and sorted `<view_rel>\t<monorepo_pkg>` rows).
  - `/usr/bin/make` walks up from `cwd`, reads `.daemonarchy-view` (or `MODULE.bazel` when run directly inside `/opt/daemonarchy`), resolves root, leaf component (`/usr/src/bin/ls`, `/usr/ports/ftp/curl`), intermediate category (`/usr/src/bin`, `/usr/ports/ftp`), or split-file directories, and runs the corresponding Bazel command on `/opt/daemonarchy` via `farmd`.
  - Component and root directories in the views carry only a 6-line delegation `Makefile` that forwards explicit `/usr/bin/bmake` calls to `/usr/bin/make`, eliminating parallel Bazel flag or target logic.
- **Resolved 1.7 monorepo targets:**
  - `buildkernel` / `installkernel` / `kernel` resolve to `//pkgs/kernel/core:kernel`.
  - `install` in `/usr/src/<comp>` resolves to `//build/nix/world:<comp>`; in `/usr/ports/<cat>/<port>` it inspects `BUILD.bazel` to select `upstream_build` (`:<name>` / `<name>.stage`) or `port` (`:pkg` / `pkg.root`).
  - Workspaces whose `.bazelrc` sets `common --symlink_prefix=/` automatically stage build links under `/opt/daemonarchy/_build/bazel-` unless `MAKEOBJDIRPREFIX` overrides it.

## Shown on a FreeBSD host (2026-12-23, `msibsd`)

`zroot/opt/daemonarchy` mounted at `/opt/daemonarchy` (a clone of the monorepo, 3.6 GB); legacy `zroot/usr/src` and `zroot/usr/ports` datasets destroyed; `/usr/src` (12,220 links) and `/usr/ports` (2,973 links) built by `mkviews` with zero dangling links.

## Remaining open item

Packing `/opt/daemonarchy` as a signed `DIST-001` source set on release media (`daemonarchy-install` already supports unpacking a signed `source_set`, falling back to `git clone` for unsigned developer installs).
