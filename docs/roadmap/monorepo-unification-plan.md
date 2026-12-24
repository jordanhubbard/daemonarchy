# Monorepo unification plan: merging `src` and `ports` into `daemonarchy` (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending. Phase 0 plan and decisions are recorded; Phase 1 unified Bazel + Nix build core (`//build/...`) is in progress. No 1.7 release image has been built from the monorepo yet.
- **Method:** inspection of `daemonarchy`, `daemonarchy-src`, `daemonarchy-ports`, `daemonarchy-desktop`, `omarchy-freebsd` and `omarchy` on 2026-12-20, combined with the operator's 1.7 kernel, Linux ABI, Docker, Bazel, Nix and remote-signing decisions.

## Operator decisions (confirmed 2026-12-20)

1. **Unified root prefix:** 1.7 packages unify under `/usr` inside their `/nix/store` projections (with compatibility symlinks where POSIX or legacy tooling requires `/bin/sh`, `/usr/bin/env`, or `/usr/local` lookups), eliminating the FreeBSD base-vs-local prefix split.
2. **Companion repositories:** `daemonarchy-desktop` and `omarchy-freebsd` fold directly into `daemonarchy` (`//system/desktop` and `//pkgs/desktop` (as built: `pkgs/<category>/<name>`, see the layout note below)). `omarchy` (upstream Linux fork on branch `quattro`) remains an external pinned fetch dependency under `//build/fetch`.
3. **Target architectures:** 1.7 targets `amd64` and `aarch64` only. Non-targeted FreeBSD architectures (`i386`, `armv7`, `powerpc`, `riscv`, etc.) are not imported.
4. **Package migration scope:** Import the curated closure first (core system, toolchains, Nix 2.37+, Linux ABI compat, Docker, hardware drivers, desktop) and migrate the remaining verified converted packages on top of the same unified `nix_pkg` pipeline, with an on-demand importer for future upstream packages.
5. **Git history and 1.6.x continuity:** `daemonarchy-src` (~2.9 GB) and `daemonarchy-ports` (~2.7 GB) are imported as clean provenance-tracked snapshots rather than merging 30 years of upstream FreeBSD history into `daemonarchy`. Their `release/1.6.x` branches and all published tags remain untouched and authoritative for 1.6 maintenance; their `main` branches are archived at Phase 5 cutover.
6. **Super-source in-tree components and NixOS-style language lockfiles (confirmed 2026-12-20; see [super-source architecture](monorepo-supersource-architecture.md)):** Real C/C++/system/desktop/data third-party components (`671` in the converted set plus required manifest roots) live unpacked and pre-patched directly in-tree (`pkgs/<category>/<name>` (originally planned as `pkgs/<domain>/<name>` or `third_party/<name>`; `third_party` is not a category since 2026-12-21), never hidden behind `git submodule` indirection or opaque `@ports_hub` tarball+patch wrappers) and emit `PkgOutputInfo` under `/usr`. Language-ecosystem library wrappers (`py-*`, `p5-*`, `rubygem-*`, per-crate and per-Go-module ports — `2,255` of `2,949` converted ports) are pruned from `pkgs/` and resolved directly from digest-pinned lockfiles planned under `build/deps/{python,perl,ruby,rust,go}/` plus native-extension overrides under `build/deps/overrides/` (neither directory exists yet; `build/deps/` holds only `measure_wrappers.py`; unverified whether the lockfile layout will keep these names). The legacy `port_build` / `PortInfo` / `nix_port` (`/usr/local`) pipeline is retired rather than bridged with `src_port` adapters.

## Why the `src` vs. `ports` boundary ends in 1.7

The 1.7 release drops FreeBSD ABI, ports and `pkg` compatibility while retaining and heavily modifying the FreeBSD kernel for full Linux ABI compatibility (`cgroup2` over `racct`/`rctl`, Linuxulator container syscalls, native Docker) and a Linux kernel device driver loader interface (VideoCore, DRM/GPU, Wi-Fi). Keeping `src` and `ports` in separate repositories and separate Bazel modules creates four structural defects:

- **Duplicate packaging pipelines:** `daemonarchy-src` (`nix_install` -> `world.nix`) and `daemonarchy-ports` (`nix_port` -> `ports.nix`) duplicate ELF scanning, staging, manifest generation and index synthesis, requiring `scripts/gen-pkg-names.py` (since removed, #1157) to reconcile name collisions.
- **Duplicate vendored third-party libraries:** `src/contrib/` (LLVM/Clang, OpenSSL, expat, sqlite3, zlib, xz, libarchive) duplicates packages already built in ports, splitting SONAME ownership.
- **Split kernel/driver/container coupling:** Drivers split between `src/sys/modules/` and `ports/*-kmod`, while Docker, Nix, and Linux-compat runtimes straddle base and ports. With an actively evolving kernel ABI and Linux driver KBI, kernel, drivers, runtime libraries, and tests must change atomically in one commit and share one ABI fingerprint.
- **Split Literate AI governance:** Separate `literate.project.json` manifests make full-OS Component coverage (`COMP-001`, Goal G8) and unified release receipts (`LITAI-152`) unnecessarily fragmented.

## Architectural model: one modular package system

Every software unit in Daemonarchy 1.7 is a **Daemonarchy Package**: built by Bazel, staged into `/nix/store` by one `nix_pkg` rule, indexed into one `packages.nix` closure graph by `nix_system_index`, and owned by one Literate AI Component.

Packages differ only along two orthogonal axes:

1. **Source provenance (build rule choice, not directory privilege):**
   - *In-tree source (`//pkgs/kernel`, `//pkgs/drivers-*`, `//pkgs/boot`, `//boot`, `//system`, `//pkgs/*`, `//third_party/*`; originally planned as `//kernel`, `//drivers`):* both first-party Daemonarchy/FreeBSD code and third-party C/C++/system/desktop components live unpacked and pre-patched directly in-tree (provenance recorded in `build/fetch/provenance/`), built with native fine-grained Bazel rules (`cc_binary`, `cc_library`, `cc_pkg`, `kernel_image`, `kmod`, `kmod_linux`) or hermetic `upstream_build` over in-tree `srcs` targeting `/usr` and emitting `PkgOutputInfo` (see [super-source architecture](monorepo-supersource-architecture.md)).
   - *Digest-pinned language-ecosystem lockfiles (planned `//build/deps/{python,perl,ruby,rust,go}` + `//build/deps/overrides`, not yet created):* pure and C-extension libraries from PyPI, CPAN, RubyGems, Cargo, and Go modules are fetched hermetically by SHA-256 digest from lockfiles rather than carried as per-module wrapper directories in `pkgs/`.
2. **Dependency strata (bootstrap and ABI layering):**
   - *Stratum 0 — Bootstrap & Hermetic Toolchains (`//build/toolchain`, `//build/sysroot`; the planned `//bootstrap` does not exist):* pinned Stage-0 seed -> self-hosted `clang`/`lld`, hermetic sysroot headers, and static store-path Nix builder shell (removing host `/rescue/sh` and `PLIST_PYTHON`; `/rescue` is a runtime path of the build host, not a repository path).
   - *Stratum 1 — Kernel, Linux ABI, Driver KBI & Boot (`//kernel`, `//drivers`, `//boot`):*
     - `//pkgs/kernel/core`: FreeBSD-derived core kernel (`kern.racct.enable=1` by default, jails, ZFS, MAC Framework).
     - `//pkgs/kernel/linuxabi`: full Linux ABI (`cgroup2` with `cpu`/`memory`/`pids` first, `linprocfs`/`linsysfs`, `clone3` cgroup flags, container syscalls).
     - `//pkgs/kernel/linuxdrv`: versioned Linux kernel driver loader & KBI contract (`//pkgs/kernel/linuxdrv:kbi`, exporting `KernelKbiInfo` with headers, symbol list and deterministic `kbi.digest`).
     - `//pkgs/drivers-<class>/*` (planned as `//drivers/{native,linux}`): all native and Linux-ABI kernel drivers built against the exact `//kernel` KBI targets of the same commit, stamping `kbi_requires` into their Nix packages so incompatible kernel/driver pairs are rejected at install and upgrade time.
     - `//boot`: the new minimal UEFI loader for `amd64` and `arm64` (no BIOS) and unsigned Secure Boot bundle assembly (keys strictly off build hosts per `SIGN-001`).
   - *Stratum 2 — Core Runtime & OS Services (`//pkgs/core`, `//pkgs/linux-compat`, `//system`):* `libc`, `rtld`, core libraries, Linux compat libraries, Nix 2.37+ (`amd64` + `aarch64`), jail integration (`NIX-002`), native Docker (`DOCKER-001`), mDNS P2P cache service (`CACHE-001`), installer, init/service supervisor, and user-facing `make`/`pkg` shims.
   - *Stratum 3 — Domain-Modular Packages (`//pkgs/<domain>/<name>`):* deduplicated libraries, toolchains, storage, networking, security (including deferred optional 5BSD modules once kernel ABI settles), containers, desktop, system utilities and apps.
   - *Stratum 4 — Composable Profiles & Unsigned Images (`//profiles`, `//images`, `//release`):* declarative OS profiles (`rescue`, `base`, `worker`, `docker-host`, `desktop`, board overlays) assembled into unsigned reproducible ISOs, disk images and Nix sets, signed only at the final remote-signing release step.

## Multi-language ecosystems as governed graph nodes (Rust/Cargo, Go, Python/uv, Swift)

In traditional UNIX distributions, admitting Rust or modern scripting/compiled languages into the OS tree is blocked by networked package managers (`cargo`, `pip`/`uv`, `go mod`), diamond version conflicts in a single `/usr/local`, repeated compilation of transitive dependencies, hidden vendored C libraries, and supply-chain opacity. In the 1.7 monorepo, every language ecosystem is modeled as a governed graph-solving problem over Bazel, Nix and Literate AI:

- **Offline, digest-pinned fine-grained Bazel targets:** Lockfiles (`Cargo.lock`, `go.sum`, `uv.lock`) are planned under `build/deps/{rust,go,python,swift}/` (not yet created) and translate into individual SHA-256-verified Bazel targets fetched via `//build/fetch`. Shared crates and modules compile once across the entire monorepo and are reused across every package and fleet worker through the shared Bazel cache.
- **Multi-version coexistence where safe, single-version C ABI where required:** Bazel compiles multiple crate/module versions in the same graph (`syn@1.x` alongside `syn@2.x`) and Nix isolates runtime closures under `/nix/store/<hash>-<name>-<version>`. Core C ABI shared libraries (`libc`, `openssl`, `zlib`, `sqlite3`, `mesa`) remain single-version canonical targets enforced by `duplicate-soname` refusal in `//build/nix:index.py`; FFI bridges (`*-sys`, `cgo`, `cffi`) link directly against those canonical `cc_library` targets instead of bundling duplicate C code.
- **Enforced dependency strata (`stratum` policy in `//build/nix:index.py`):** Every package declares one ordered stratum (`bootstrap` < `kernel` < `core` < `system` < `app`):
  - *Upward dependency refusal:* a package at stratum `S` may only depend on packages at stratum `<= S` (for example, `kernel` and `core` cannot pull in `system` or `app` packages).
  - *External ecosystem boundary:* external ecosystem dependencies (`cargo`, `gomod`, `pypi`, `npm`, `swift`) are refused in `bootstrap`, `kernel` and `core` strata; kernel/driver Rust (if used under `//pkgs/kernel/linuxdrv` or `//drivers/linux`) is restricted to audited in-tree `no_std`/`core`/`alloc` units. `system` packages use unified workspace lockfiles reviewed under Literate AI Components; `app` packages get full multi-version Bazel + Nix graph solving.
- **Static-link SBOM provenance for Literate AI:** Because ELF `DT_NEEDED` scanning cannot see statically linked crates or Go modules, `PkgOutputInfo` and `meta.json` record transitive `compiled_deps` (`<ecosystem>:<name>@<version>[:<license>[:<sha256>]]`), and `//build/nix:index.py` emits a reverse-dependency SBOM graph (`compiled_deps_index`) and `multi_version_deps` audit in `packages.report.json`.
- **Compiler bootstrapping:** Languages with stage-N self-hosting chains (`rustc`, Go, Swift 6.2) use pinned, SHA-256-verified Stage-0 seeds under the pinned seeds in `MODULE.bazel` (planned as `//bootstrap/toolchains/<lang>`) for `amd64` and `aarch64`, keeping source-bootstrap rebuilds cached in the shared store rather than on every developer edit.

## Target monorepo layout

As built on `main` (verified 2026-12-24): the layout below is the original plan and is **not** what landed. The kernel, drivers and boot are not top-level roots. They are `pkgs/kernel/{core,linuxabi,linuxdrv}`, `pkgs/drivers-<class>/<name>` and `pkgs/boot/<name>` (the one-level taxonomy, see [monorepo-taxonomy.md](monorepo-taxonomy.md)); the `boot/` directory at the root holds the new minimal loader sources. `//system` holds `extensions`, `farmd-cpp`, `gpu-report`, `installer-ui`, `platform-boot` and `visual`. There is no `images/`, `bootstrap/`, `build/cache/`, `system/{jails,containers,cache,desktop,shims}` or `pkgs/{dev,libs,sys,apps,desktop,containers,storage}` (the shims are `pkgs/core/shims`; the pre-taxonomy domains were replaced by ports categories). `third_party/` still holds a few libraries; `overlay/` was retired from `main` with the other 1.6-only trees (#1131).

```text
daemonarchy/
├── MODULE.bazel                 # Single Bzlmod root (Bazel 9.3.3)
├── BUILD.bazel                  # Top-level aliases & exports
├── literate.project.json        # Single Literate AI 1.5.2 project manifest
├── build/
│   ├── rules/                   # PkgOutputInfo, KernelKbiInfo, cc_pkg, file_pkg, kmod, kmod_linux, upstream_build
│   ├── nix/                     # Unified nix_pkg + nix_system_index (packages.nix, pkg-names.tsv, report.json)
│   ├── toolchain/               # Hermetic C/C++/ASM/language toolchains (amd64 + aarch64)
│   ├── sysroot/                 # Hermetic sysroot headers + ABI fingerprint
│   ├── cache/                   # Shared Bazel + Nix cache helpers (NFS, HTTP/S3 object store, ABI key)
│   ├── fetch/                   # Digest-verified distfile fetcher & freebsd-path-map.json
│   └── tests/                   # Unit & integration tests for the unified build/Nix/KBI pipeline
├── kernel/                      # core/, linuxabi/, linuxdrv/, include/, conf/
├── drivers/                     # native/, linux/
├── boot/                        # Loaders & unsigned verified-boot bundle assembly
├── system/                      # installer/, init/, jails/, containers/, cache/, desktop/, shims/, overlay/
├── pkgs/                        # core/, linux-compat/, dev/, libs/, net/, storage/, security/, containers/, desktop/, sys/, apps/
├── profiles/                    # rescue, base, worker, docker-host, desktop, hardware board overlays
├── images/                      # Reproducible unsigned ISO, raw disk, VM and Nix-set builders
├── tests/                       # Repository, ATF/Kyua, Linux ABI, Docker and QEMU acceptance suites
├── components/                  # Literate AI domain Component contracts & acceptance specs
├── fleet/                       # Worker profiles & orchestration config
├── release/                     # Release manifests & remote-signing handoff (keys external)
├── verification/                # Retained evidence, checkpoints and receipts
├── docs/                        # Documentation & roadmaps
└── .claude/skills/              # Agentic workflows
```

## Phased migration plan and exit gates

### Phase 0 — Decisions, 1.6 isolation and work record (completed)
- Record `MONO-001` in [active-work.md](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy) and confirm operator decisions above.
- Keep `release/1.6.x` maintenance isolated on the legacy split repositories (`daemonarchy-src`, `daemonarchy-ports`, `daemonarchy-desktop`, `omarchy-freebsd`).

### Phase 1 — Monorepo build and packaging core (`//build/...`, in progress)
- Consolidate `MODULE.bazel` with `rules_cc`, `platforms`, `bazel_skylib`, `rules_shell` and FreeBSD `x86_64`/`aarch64` C toolchains.
- Implement unified `PkgOutputInfo` + `KernelKbiInfo` providers (`//build/rules`), unified `nix_pkg` + `nix_system_index` (`//build/nix`), unified `upstream_build`, `kmod`/`kmod_linux`, `//build/fetch`, and `//build/cache` ABI helpers.
- Prove a working vertical slice in `//build/tests/` and `//pkgs/core/shims/` covering in-tree C binary + shared library + upstream build + Linux driver KBI contract + unified `packages.nix` & `pkg-names.tsv` generation, while keeping all existing `//tests/...` targets green.
- **Exit gate:** `bazel test //build/...` passes with ELF `DT_NEEDED`/`DT_SONAME`/RUNPATH validation, KBI mismatch refusal, duplicate SONAME refusal, and real-mode manifest checks; `litai project validate` and doc checks pass.

### Phase 2 — Kernel, Linux ABI, driver KBI and boot import
- Snapshot-import `daemonarchy-src/sys` into `//pkgs/kernel/core` (planned as `//kernel/`), stripping Makefiles and non-`amd64`/`aarch64` architectures and recording path provenance in `build/fetch/freebsd-path-map.json` and `build/fetch/provenance/` (deviation decided by the operator 2026-12-20: `.literate/repository-lineage.json` holds Literate AI project identities computed by `litai reparent`, so the importer does not write it; see [import mechanics](monorepo-import-mechanics.md)). `stand/` is not imported (operator, 2026-12-20): `//boot` is a new minimal EFI loader written in C, see [BOOT-001](active-work.md#boot-001-replace-stand-with-a-minimal-efi-loader-that-boots-nix-generations-amd64-and-arm64) and [the boot path scoping](boot-path-replacement.md).
- Separate `//pkgs/kernel/linuxabi` and `//pkgs/kernel/linuxdrv`, exporting real `kbi_headers` and `kbi.symbols`.
- Move native kernel modules and formerly-ported `*-kmod` drivers into `//pkgs/drivers-<class>/` (planned as `//drivers/{native,linux}/`).
- **Exit gate:** Reproducible unsigned kernel + driver + boot Nix packages build on `amd64` and `aarch64` and boot in QEMU via `bazel test`.

### Phase 3 — Core system and deduplicated package migration
- Wave 1: Migrate core libraries and utilities (`libc`, `rtld`, `libm`, `libutil`, `libcasper`, `libnv`, `libelf`, `libkvm`, `libmd`, `libufs`, `libgeom`, `libxo`, core CLI) and deduplicate `contrib/` (LLVM, OpenSSL, expat, sqlite3, zlib, xz, libarchive).
- Wave 2: Self-host `python`, `cmake`, `meson`, `ninja`, `perl`, `m4`, `rust`, `go`, `gmake` (isolated inside `upstream_build` only), static `sh`, and Nix 2.37+ on both `amd64` and `aarch64`; make `--//build/sysroot:hermetic_link` and `--//build/sysroot:native_cc` default; remove `PLIST_PYTHON` and host `/rescue/sh`.
- Wave 3: Migrate Linux userland compat, Docker/containerd, `daemonarchy-desktop`, `omarchy-freebsd`, pinned `omarchy` external fetch, and the remaining verified ports closure into `//pkgs/<category>/`.
- **Exit gate:** Single `//pkgs:all.nix` resolves with zero unresolved `DT_NEEDED` sonames on `amd64` and `aarch64`, with fleet-cached incremental rebuild timing recorded (`BUILD-002`).

### Phase 4 — Profiles, unsigned images, installer and runtime integration
- Build declarative `//profiles/` and reproducible unsigned `//images/` targets in Bazel, replacing legacy release sets.
- Wire `//pkgs/sysutils/daemonarchy-install` (Nix backend only for 1.7), the jail, container and cache services (`NIX-002`, `DOCKER-001`, `CACHE-001`; the planned `//system/{jails,containers,cache}` directories do not exist, the cache service is in farmd, `system/farmd-cpp`), and `//pkgs/core/shims`.
- **Exit gate:** End-to-end QEMU install on `amd64` and `aarch64` from a Bazel-built ISO with P2P cache substitution, `nix-store --verify`, native `docker run` enforcing `cgroup2` limits, and loading a Linux-driver-loader (`pkgs/kernel/linuxdrv`) module.

### Phase 5 — Literate AI unification and legacy repository archival
- Register the domain Component catalog under `components/` and enforce zero unowned tracked files via `//tests:ownership_check`.
- Run `litai rebuild --from-accepted-source` on the monorepo Bazel+Nix retained build plan and capture native receipts.
- Update `AGENTS.md`, `SKILL.md`, `PROJECT.md`, `ROADMAP.md`, `HACKING.md`, and `.claude/skills/*`; archive `main` on the legacy split repositories while preserving `release/1.6.x` and all published tags.
- **Exit gate:** `litai project validate` and `litai verify` pass on the monorepo with native `amd64` and `aarch64` receipts and zero references to sibling repositories in 1.7 builds.
