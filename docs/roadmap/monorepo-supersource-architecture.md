# Super-source tree and NixOS-style lockfiles: retiring the `src` vs. `ports` pipeline split (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending. Primary-source audit tool (`build/fetch/audit_supersource.py`) and the full 2,949-port classification table ([`monorepo-supersource-manifest.tsv`](monorepo-supersource-manifest.tsv)) are committed; pruning of language-module port wrappers, lockfile generation under `build/deps/`, and unpacked super-source migration under unified `/usr` are in progress.
- **Method:** direct inspection of `daemonarchy` (`main` at `f8005a7ff`), `build/ports/ports_index.json` (2,949 converted ports), `build/fetch/freebsd-path-map.json`, `build/rules/pkg.bzl`, `build/ports/{ports.bzl,driver/port_build.sh,extensions.bzl}`, `build/nix/{defs.bzl,index.py}`, `daemonarchy-ports` (`eaf559d3b5` full git tree of `files/patch-*` and port metadata), and Nixpkgs' lockfile builders (`importCargoLock`, `buildGoModule`, `bundlerEnv`, `uv2nix`/`pyproject.nix`) on 2026-12-20.

> **Tooling retired (2026-12-24, [python-removal](python-removal.md)):** `audit_supersource.py`, `monoimport.py` and `genpathmap.py` were deleted (the audit's output `monorepo-supersource-manifest.tsv` is committed; the import is finished); they remain in git history, last at `611080faad`. Commands in this document that name them are history.

## Verification note (2026-12-24)

This is a design record of 2026-12-20; its counts are not refreshed. Corrections found by checking it against `main`:

- `pkgs/<domain>/<name>` throughout means `pkgs/<category>/<name>` since the taxonomy rename (#752, [taxonomy](monorepo-taxonomy.md)); the `py-*`, `p5-*`, `rubygem-*` wrappers were removed on 2026-12-23 (#1131) and `pkgs/dev`, `pkgs/libs`, `pkgs/sys`, `pkgs/apps` no longer exist (for example SQLite is `//pkgs/misc/sqlite3`, not `//pkgs/misc/sqlite3`).
- `build/rules/defs.bzl` does not exist: the rules are `build/rules/{pkg,providers,kbi,sbom,pkg_root}.bzl` (`upstream_build` is in `pkg.bzl`) and `nix_system_index` is in `build/nix/defs.bzl`. `kmod` is in `pkgs/drivers/kmod.bzl`; `//drivers/{native,linux}` does not exist (modules are `pkgs/drivers-<class>/<name>`).
- `build/ports/driver/port_build.py` is `build/ports/driver/port_build.sh` (the `port_build` / `PortInfo` pipeline still exists under `build/ports` and `build/nix/ports`; it has not been retired yet).
- `build/deps/{python,perl,ruby,rust,go}` and `build/deps/overrides/` have not been created; `build/deps/` holds `measure_wrappers.py`. The Go lockfiles that exist are the 375 per-app `build/ports/golock/*.json` files. `build/fetch/commands/` does not exist and `supersource_sync.py` does not exist (both unverified as still planned); `scripts/fold-tree.sh` was never created.
- `daemonarchy-ports` full-tree and `daemonarchy-ports` commit references are to the pre-monorepo repository.

## Operator decisions (confirmed 2026-12-20)

1. **Eliminate the `src` vs. `ports` build, provider and prefix split completely:** Every component shipped by Daemonarchy 1.7 is a first-class monorepo package emitting `PkgOutputInfo` (and `CcInfo` where headers/shared libraries are exported), installing under unified `/usr` inside `/nix/store`, and indexing into one unified `packages.nix` graph via `nix_pkg` + `nix_system_index`. The legacy ports compatibility layer (`port_build` / `PortInfo` / `nix_port` -> `ports.nix` with hardcoded `PREFIX=/usr/local`, runtime `tar -xf` + `patch` + `REINPLACE`, and proposed `src_port.bzl` shims) is retired rather than bridged.
2. **Unpacked, pre-patched in-tree super-source (no opaque tarball+patch wrappers, no GitHub submodules):** Real C/C++/system/desktop/data third-party components (`671` in the current converted set, plus unconverted manifest roots as they land) live unpacked with FreeBSD/Daemonarchy patches pre-applied directly in the repository (`pkgs/<domain>/<name>`). Component source is **not** hidden behind `git submodule` indirection: `rg`, IDE navigation, security auditing, kernel/userland co-evolution, and agentic refactoring operate across one uniform tree. Contributors who want a smaller local working copy may use optional local `git sparse-checkout` ("fold") without changing repository authority.
3. **NixOS-style lockfile resolution for language ecosystems (pruning 76.5% of converted ports):** Following Nixpkgs' evolution away from FreeBSD-style per-module wrapper directories (`python-packages.nix`, `perl-packages.nix`) toward lockfile-driven graph builders (`importCargoLock`, `buildGoModule`, `bundlerEnv`, `uv2nix`/`pyproject.nix`), Daemonarchy does **not** carry individual `pkgs/<domain>/py-*`, `p5-*`, `rubygem-*`, `rust-*`, or Go library wrapper packages. Transitive language libraries resolve directly from digest-pinned lockfiles under `build/deps/{python,perl,ruby,rust,go}/`, while the tiny minority requiring C/XS/FFI bindings or OS patches (`54` of `2,255`, or `2.4%`) declare minimal overrides under `build/deps/overrides/<ecosystem>/<name>/`.

---

## Why the transitional `port_build` / `PortInfo` layer fails `MONO-001`

Importing `daemonarchy-ports` `BUILD.bazel` wrappers verbatim into `pkgs/<domain>/<name>` preserved the FreeBSD `src` vs. `ports` wall under new directory names and created four concrete defects already visible on `main`:

1. **Three parallel packaging and Nix pipelines:**
   - `build/nix/world/` (`nix_install` -> `world.nix`) for legacy `src` components;
   - `build/ports/` + `build/nix/ports/` (`port` -> `PortInfo` -> `nix_port` -> `ports.nix`) for legacy ports; and
   - `build/rules/` + `build/nix/` (`daemonarchy_pkg` / `cc_pkg` / `upstream_build` -> `PkgOutputInfo` -> `nix_pkg` -> `packages.nix`) for native 1.7 packages.
2. **The `PortInfo` vs. `CcInfo` / `PkgOutputInfo` provider wall:** A `port(...)` target requires every dependency in `deps` and `tools` to return `PortInfo` (`usr/local/...` staging tree). When "source wins over ports" excluded duplicate ports (`archivers/zstd`, `archivers/liblz4`, `archivers/libarchive`, `textproc/libyaml`, `converters/libiconv`), remaining `port(...)` consumers broke with `//:pruned-excluded-dependency` (for example `pkgs/mail/dovecot/BUILD.bazel`), while `devel/libevent`, `textproc/expat2`, and `devel/pkgconf` had to be kept duplicated in `ports` solely because `dns/unbound` and port builds could not consume `pkgs/net/libevent`, `pkgs/textproc/expat`, or `pkgs/devel/pkgconf`. Wrapping `src` targets in fake `/usr/local` `PortInfo` trees (`src_port.bzl`) moves the symptom instead of removing the boundary.
3. **Hardcoded `/usr/local` drift against `MONO-001` Decision 1:** `build/ports/driver/port_build.sh` hardcodes `PREFIX=/usr/local`, `-DCMAKE_INSTALL_PREFIX=/usr/local`, `--prefix=/usr/local`, `-I/usr/local/include`, and `-L/usr/local/lib`, contradicting the 1.7 unified `/usr` layout.
4. **Opaque compressed tarballs + runtime `patch`/`sed` + language-wrapper bloat:** Keeping `@ports_hub//:..._src` tarballs plus `files/patch-*` hides third-party C/C++ code from `rg`, static analysis, and cross-tree refactoring, while `76.5%` of the converted ports tree consists of mechanical `py-*`, `p5-*`, and `rubygem-*` wrappers around upstream tarballs that already belong in ecosystem lockfiles.

---

## Measured classification of all 2,949 converted ports

Running `python3 build/fetch/audit_supersource.py` against `build/ports/ports_index.json` (2,949 entries on `main`), `build/fetch/freebsd-path-map.json`, and the `daemonarchy-ports` git tree (`eaf559d3b5`) classifies every port along two axes — **language ecosystem** and **actual `files/patch-*` / extra-file content** — writing [`monorepo-supersource-manifest.tsv`](monorepo-supersource-manifest.tsv):

| Disposition | Count | Share | Breakdown by ecosystem & patch class | Action in `daemonarchy` |
|---|---:|---:|---|---|
| `prune_to_lockfile` | **2,201** | 74.6% | `879` PyPI (`py-*`), `840` CPAN (`p5-*`), `482` RubyGems (`rubygem-*`): `1,958` completely unpatched + `243` patching only `pyproject.toml` / `setup.py` / `Makefile.PL` / `*.gemspec` version bounds or test configs | **Do not import into `pkgs/`.** Resolve directly from digest-pinned lockfiles under `build/deps/{python,perl,ruby}/` (with automatic version-pin relaxation equivalent to Nixpkgs' `pythonRelaxDepsHook`). |
| `lockfile_with_override` | **54** | 1.8% | `40` PyPI, `10` CPAN, `4` RubyGems carrying real C/C++/XS/FFI or FreeBSD OS patches (e.g. `py-cryptography`, `py-psutil`, `py-numpy`, `p5-Compress-Raw-Zlib`, `rubygem-ffi`) | **Do not keep `pkgs/<domain>/{py,p5,rubygem}-*` wrappers.** Resolve version/digest via `build/deps/{python,perl,ruby}/` and place the small patch + canonical `cc_library` FFI link in `build/deps/overrides/{pypi,cpan,rubygems}/<name>/`. |
| `leaf_app_lockfile` | **23** | 0.8% | `7` Cargo apps (`bat`, `fd`, `git-delta`, `hyperfine`, `ripgrep`, `stylua`, `zoxide`) + `16` Go apps (`fzf`, `gh`, `git-lfs`, `glow`, `gojq`, `gum`, `lazygit`, `nfpm`, `rclone`, `scc`, `shfmt`, `yq`, ...) | **Keep `//pkgs/<domain>/<app>`** emitting `PkgOutputInfo` under `/usr` (plus `compiled_deps` SBOM metadata); resolve all transitive crates and Go modules from `Cargo.lock` / `go.sum` with **zero** per-crate or per-module wrapper directories. |
| `unpack_super_source` | **671** | 22.8% | `430` unpatched + `241` patched native C/C++/CMake/Meson/Autotools/desktop/font/data components | **Unpack and pre-patch directly in-tree** under `pkgs/<domain>/<name>` , building via native Bazel rules (`cc_library`/`cc_binary`/`cc_pkg`) or in-tree `upstream_build` targeting `/usr` and emitting `PkgOutputInfo`. |
| **Total** | **2,949** | **100.0%** | | **2,255 wrapper directories eliminated; 694 real OS/app/library packages retained** |

---

## Architecture: two uniform mechanisms instead of a `ports` subsystem

### 1. In-tree super-source for native C/C++, system, driver, and desktop components

Every component in `unpack_super_source` (and every newly onboarded C/C++/desktop/driver root from `profiles/{base,desktop}.manifest.json`, such as `nix`, `curl`, `git`, `tmux`, `sudo`, `bash`, `hyprland`, `aquamarine`, `quickshell`, `wayland`, `mesa`, and `//pkgs/drivers-<class>/*`) follows the same rules as `pkgs/core/*` and `third_party/*`:

- **Visible, pre-patched source tree:** Upstream source is unpacked into `pkgs/<domain>/<name>/` with FreeBSD/Daemonarchy patches already applied to the working files. No `files/patch-*` queue or `REINPLACE_CMD` shell script runs at build time.
- **Provenance and clean upstream upgrades:** `build/fetch/provenance/upstream/<domain>_<name>.json` records `{upstream_url, version, tarball_sha256, license, imported_patches}` alongside a pristine upstream base ref or vendor manifest so upgrading to a new upstream release is a standard three-way merge (`git merge-file` / `supersource_sync.py`) rather than regenerating patch offsets by hand.
- **One build/staging contract (`PkgOutputInfo` under `/usr`):**
  - Core and performance-critical C/C++ libraries and binaries use fine-grained `cc_library` / `cc_binary` + `cc_pkg` rules so headers and shared libraries export native `CcInfo` directly to every dependent in the monorepo.
  - Complex upstream CMake, Meson, or Autotools components that have not yet been decomposed into `cc_library` units use `upstream_build` (`//build/rules:pkg.bzl`) directly over their **in-tree unpacked `srcs`**, configured with `--prefix=/usr` / `-DCMAKE_INSTALL_PREFIX=/usr` and consuming dependencies via `PkgOutputInfo` + `CcInfo` — never `/usr/local` and never `PortInfo`.
- **Single-SONAME enforcement:** Every shared library SONAME exists once in the monorepo (`//build/nix:index.py` `duplicate-soname` refusal). Former port packages link directly against `//pkgs/archivers/zstd`, `//pkgs/security/openssl-src`, `//pkgs/textproc/expat`, `//pkgs/net/libevent`, `//pkgs/misc/sqlite3`, and `//pkgs/devel/pkgconf`.

### 1a. One namespace: `third_party/` is not a category (operator decision 2026-12-21)

With the `src`/`ports` split erased, every component is a package in the single `pkgs/<domain>/<name>` namespace; "third party" is provenance, recorded in metadata, not a directory. New components never go under `third_party/`. Existing `third_party/<name>` directories move to `pkgs/<domain>/<name>` by a mechanical rename (labels and provenance updated in one PR per batch); until moved they are ordinary packages and carry no special rules.

### 1b. Reference components: fetch + patch driven by metadata (very large or non-git sources)

Components too large to unpack (chromium, firefox, rust, openjdk, nvidia, llvm ports) live in the same `pkgs/<domain>/<name>/` directory as a **reference component**: no upstream source in git, only a `SOURCE.json` metadata file, the in-tree patch set (`patches/`) and the BUILD rules. `SOURCE.json` fields:

- `kind`: `git`, `tarball`, or `command`.
- `git`: `url` (any GitHub or other git URL), `commit` (full hash, required), optional `submodules` policy.
- `tarball`: `url`, `sha256` (required).
- `command`: the name of a fetch command (an in-tree executable (planned under `build/fetch/commands/`, not yet created), or a package in the build closure) plus its arguments and the `sha256` or tree hash of the result. It encapsulates `git clone`, `svn`, `hg`, authenticated downloads or any other shell operation for sources not reachable over git or HTTP; it runs hermetically with network allowed only during fetch.
- `patches`: ordered list of patch files applied after fetch, and `tools` versions needed to reproduce.
- `result_digest`: digest of the fetched-plus-patched tree, so any worker reproduces identical bytes or fails.

Fetching is a Bazel repository rule driven only by `SOURCE.json` (no per-component logic), cached by digest in the shared cache; a missing digest or commit is a hard error. Unpacked components may carry the same `SOURCE.json` to record origin, upstream version and patch lineage, so reference and unpacked components differ only in whether the tree is vendored.

### 2. NixOS-style lockfiles + declarative overrides for language ecosystems

Language libraries are dependency-graph nodes, not OS packages:

```text
build/deps/
├── python/
│   ├── uv.lock                      # Digest-pinned PyPI closure for system/tooling/app environments
│   └── BUILD.bazel                  # Fine-grained wheel/sdist targets + relax-deps normalization
├── perl/
│   ├── cpanfile.snapshot            # Digest-pinned CPAN closure (build tools & system scripts)
│   └── BUILD.bazel
├── ruby/
│   ├── Gemfile.lock                 # Digest-pinned RubyGems closure
│   └── BUILD.bazel
├── rust/
│   ├── Cargo.lock                   # Shared workspace Cargo lock (or per-leaf-app Cargo.lock)
│   └── BUILD.bazel
├── go/
│   ├── go.sum                       # Digest-pinned Go module graph
│   └── BUILD.bazel
└── overrides/
    ├── pypi/<pkg>/                  # Only the ~40 PyPI packages needing C/FFI links or OS patches
    ├── cpan/<pkg>/                  # Only the ~10 CPAN XS packages needing C links or OS patches
    ├── rubygems/<pkg>/              # Only the ~4 native RubyGems needing C links or OS patches
    └── crates/<crate>/              # *-sys crates wired to canonical in-tree cc_library targets
```

- **Zero wrapper churn:** Adding or updating a pure Python, Perl, Ruby, Rust, or Go library edits a lockfile and regenerates digest-pinned Bazel repository targets — zero `pkgs/<domain>/py-*` directories, zero `pkg-plist` files, and zero `Makefile` conversions.
- **Canonical C ABI linkage for native extensions:** Overrides in `build/deps/overrides/` wire C/XS/FFI extensions (`cryptography` -> `//pkgs/security/openssl-src`, `py-zstandard` -> `//pkgs/archivers/zstd`, `py-sqlite3` -> `//pkgs/misc/sqlite3`, `p5-Compress-Raw-Zlib` -> `//pkgs/devel/libz`, `*-sys` crates -> in-tree `cc_library` targets) so native extensions never vendor duplicate C libraries or look in `/usr/local`.
- **Stratum enforcement preserved:** As defined in [`monorepo-unification-plan.md`](monorepo-unification-plan.md), `bootstrap`, `kernel`, and `core` strata refuse external language ecosystems (`pypi`, `cpan`, `rubygems`, `cargo`, `gomod`); `system` and `app` strata consume governed lockfile closures and stamp `compiled_deps` into `PkgOutputInfo` for static-link SBOM traceability.

---

## Alignment checklist for all active `MONO-001` workstreams

Every agent and contributor working on `MONO-001` should align immediately with these rules:

1. **Ports / package import workstream (`monoimport.py`, `genpathmap.py`, `pkgs/*`):**
   - **Stop importing `prune_to_lockfile` and `lockfile_with_override` origins (`py-*`, `p5-*`, `rubygem-*` — 2,255 origins in `monorepo-supersource-manifest.tsv`) into `pkgs/`.** Exclude them in `genpathmap.py` in favour of `build/deps/` + `build/deps/overrides/`.
   - **Remove already-imported wrapper directories** in `pkgs/` once any consumer is wired to `build/deps/` (or immediately if unreferenced by `profiles/{base,desktop}.manifest.json` and `//:world`).
   - **Unpack `unpack_super_source` components in-tree under `/usr`:** When bringing in a native component (either from the 671 converted native origins or the 48 unconverted manifest roots in [`monorepo-closure.md`](monorepo-closure.md)), unpack and pre-patch its upstream source in-tree, record SHA-256 provenance in `build/fetch/provenance/`, and emit `PkgOutputInfo` under `/usr` (via `cc_pkg` or in-tree `upstream_build`). Do **not** add new `port(...)` / `PortInfo` / `@ports_hub` tarball targets.
2. **Core libraries & dedupe workstream (`pkgs/core`, `pkgs/devel`, `third_party`):**
   - **Do not build `src_port.bzl` (`PortInfo` `/usr/local` wrappers around `src` targets).** Expose clean `CcInfo` + `PkgOutputInfo` targets from `pkgs/core/*`, `pkgs/devel/*`, and `third_party/*` under `/usr`. Consumers such as `dovecot` and `unbound` migrate off `port(...)` to consume `CcInfo` / `PkgOutputInfo` directly, deleting `//:pruned-excluded-dependency` and retiring the duplicate `devel/libevent`, `textproc/expat2`, and `devel/pkgconf` port copies.
3. **Nix & distribution-closure workstream (`build/nix`, `build/closure`, `profiles/*.manifest.json`):**
   - **Converge on one Nix index (`//build/nix:nix_pkg` + `nix_system_index` -> `packages.nix`):** `build/nix/ports/` (`ports.nix`) is retired as the remaining imported `port(...)` targets convert to `PkgOutputInfo`; `build/nix/world/` (`world.nix`) converges into `nix_pkg` once `//:world` slices finish landing.
   - **Treat `port:<origin>` in `profiles/*.manifest.json` and `build/closure/closure.py` as a logical origin alias:** A manifest root like `port:sysutils/nix`, `port:ftp/curl`, or `port:devel/git` identifies the required software unit and resolves to its canonical `//pkgs/<domain>/<name>` (or `//pkgs/drivers-<class>/<name>`) `PkgOutputInfo` target under `/usr` — **never** a requirement to use `port_build` or `/usr/local`.
4. **Repository hygiene & developer ergonomics:**
   - Never add `git submodule` entries for component sources.
   - If optional local tree folding is added later for large leaf domains (`pkgs/desktop/*`, `pkgs/toolchain/llvm-project`), implement it strictly as an opt-in helper around `git sparse-checkout` (a helper such as `scripts/fold-tree.sh`, which does not exist yet, or the make shim) while keeping CI, `closure.py`, and repository authority over the single unified git tree.

### Dependency environment helper for `upstream_build` recipes

`build/rules/dep_env.sh` is sourced by a recipe (`. build/rules/dep_env.sh`, with `DEP_ROOTS`/`TOOL_ROOTS`/`PREFIX` as `upstream_build` sets them). It points `PKG_CONFIG_PATH`/`PKG_CONFIG_LIBDIR` at a private copy of the dependencies' `.pc` files with `prefix`, `libdir` and `includedir` rewritten to the absolute root, sets `CMAKE_PREFIX_PATH`, appends `-I`/`-L` to `CPPFLAGS`/`LDFLAGS`, puts the tool roots first on `PATH` and the dependency libraries on `LD_LIBRARY_PATH` for generators. Nothing under `/usr/local` or the host's pkg-config database is read. With empty roots it changes nothing, so existing recipes are unaffected. Tests: `build/tests/test_dep_env.py`.

In-tree C libraries (zlib, zstd, sqlite3, libarchive, expat, openssl) are cc targets, not staged trees, so `upstream_build` could not take them as dependencies. `build/rules/pkg_root.bzl` (`pkg_root`) stages one as a `PkgOutputInfo` root under `/usr`: `include/` (hdrs, with `hdr_strip` removed), `lib/` (shared objects with their `lib<x>.so` development link, static archives), `bin/`, and generated `libdata/pkgconfig/*.pc` with `prefix=/usr`, which `dep_env.sh` rewrites to the dependency root. The roots are the `:root` targets next to each library (`//pkgs/devel/libz:root`, `libzstd`, `libsqlite3`, `libarchive`, `libexpat`, `//pkgs/security/openssl:root`); the private SONAMEs the tree builds (`libprivatezstd`, `libprivatesqlite3`, `libbsdxml`) are what the .pc files name. CMake config files are not generated. Test: `build/tests/test_pkg_root.py` (`PKG_ROOTS` = built roots).
