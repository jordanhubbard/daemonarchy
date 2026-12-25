# Language-ecosystem wrappers: lockfiles instead of per-library ports

- **Status:** deferred
- **State note:** Design only. Nothing here is implemented, nothing is deleted and no importer changes. Section 5 lists what the operator must decide; everything in sections 3 to 5 is a proposal.
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal MONO-001
- **Completion / archival evidence:** none yet; design only.
- **Verification (2026-12-24):** still design only for the lockfile layout. `build/deps/` holds only `BUILD.bazel` and `measure_wrappers.py`: `README.md`, `lock.py`, `python/`, `rust/`, `go/`, `perl/`, `ruby/`, `overrides/` and `build/toolchain/langtools/` named below do not exist (`build/toolchain/` has `native.bzl`, `native_cc.sh`, `cc_toolchain_config.bzl`). Per-application Go lock files exist as `build/ports/golock/*.json` (375). Since this was written the 1,792 `py-*`, `p5-*`, `rubygem-*` wrapper directories were removed from `pkgs/` (2026-12-23, #1131, [taxonomy](monorepo-taxonomy.md)), so the pruning in migration step 3 happened without the lockfile mechanism, and five packages that depended on them are in `.bazelignore`. Section 6's question (unpack pre-patched sources in-tree) was decided on 2026-12-20 in [super-source architecture](monorepo-supersource-architecture.md). Port origins and `//pkgs/<domain>/<app>` in the text are `pkgs/<category>/<name>` today; `www/chromium`, `www/firefox`, `devel/llvm21` and `lang/rust` are ports origins (`lang/rust` is `pkgs/lang/rust`; `www/chromium` and `www/firefox` are not in the tree). The language policy for shipped software (C/C++ and Lua) does not change this design: lockfile-built applications are third-party.
- **Origin:** a design proposal pasted into the session and approved for write-up by the operator. Its numbers are checked in section 1.
- **Measurement script:** `build/deps/measure_wrappers.py` (tests: `build/tests/test_measure_wrappers.py`); recorded output: [language-ecosystem-lockfiles-measurements.txt](language-ecosystem-lockfiles-measurements.txt).
- **Related:** [monorepo-unification-plan.md](monorepo-unification-plan.md) (already says lockfiles live under `build/deps/` and external ecosystems are refused below the `system` stratum), [monorepo-closure.md](monorepo-closure.md), [component-identity-namespace.md](component-identity-namespace.md), [monorepo-import-mechanics.md](monorepo-import-mechanics.md).

> **Tooling retired (2026-12-24, [python-removal](python-removal.md)):** `closure.py` and `monoimport.py` were deleted (the report and the importer are retired; see [python-removal](python-removal.md)); they remain in git history, last at `611080faad`. `//build/closure:check_targets` is the default-entry check.

## Proposal in one paragraph

Do not carry a port per library for Python, Perl, Ruby, Rust and Go. A shipped application declares one lockfile (its own upstream one, or one generated and committed under `build/deps/`); Bazel fetches exactly the locked, hash-pinned sources, builds them offline, and Nix packages the application with its closure. The few real FreeBSD or OS patches live in a small central override table. Build-system tools (setuptools, flit, meson, a few Perl modules) come from one pinned toolchain bundle under `//build/toolchain`. Only shipped applications are packages under `//pkgs/<domain>/<app>`.

## 1. Measurements

Main at `f8005a7f`, tool run on Linux for the index and the tree, and on msibsd (FreeBSD amd64, `/usr/ports`) for the closure. Details in the recorded output.

### 1.1 Wrapper origins in `build/ports/ports_index.json`

| Ecosystem | Origins |
|---|---|
| Python (`py-*`) | 916 |
| Perl (`p5-*`) | 850 |
| Ruby (`rubygem-*`) | 486 |
| Go modules (a `golock` entry or a module-proxy distfile) | 16 |
| Rust crates (a crates.io distfile) | 7 |
| **Language wrappers** | **2,275 of 2,949 (77%)** |
| Everything else (native and applications) | 674 |

The paste said about 2,250 of 2,949 for py, p5 and rubygem; the measured figure for those three is 2,252, and 2,275 with crates and Go. The paste's numbers hold. Go and Rust are counted by distfile URL because their origins have no naming convention; `build/ports/golock` holds 375 files, only 16 of whose origins are in the index. I did not reconcile the two.

### 1.2 Imported `pkgs/<domain>/<name>` packages, by build type

2,256 imported packages use the `port()` rule. By `system`:

| Build type | Packages | Kind |
|---|---|---|
| `perl_mm` 651, `perl_build` 90 | 741 | Perl wrapper |
| `python_pep517` 592, `python_distutils` 146 | 738 | Python wrapper |
| `gem` | 357 | Ruby wrapper |
| `go` 18, `cargo` 4 | 22 | Go and Rust |
| `cmake` 118, `gnu_configure` 123, `recipe` 108, `meson` 25, `make` 20, `qmake` 3, `stage` 1 | 398 | native |

So **1,858 imported wrapper packages** (82%) against 398 native ones. "Well over a thousand" holds. Go and Rust packages are applications as often as libraries; they are counted here only by build type.

### 1.3 Patches on imported wrappers

222 imported wrappers carry patch files (`files/patch-*`; the paste said 225 language ports with patches, close enough that I did not chase the difference). The tool sorts them by what the patch changes; the sorting is a heuristic on the patch text, and the candidate list is printed so it can be checked.

| Class | Wrappers | What it means |
|---|---|---|
| `build-compat` | 78 | only packaging metadata: build-system `requires`, backend, `license` field spelling |
| `metadata-other` | 97 | only metadata files (`setup.py`, `Makefile.PL`, `Build.PL`, `pyproject.toml`) but not only the lines above; 12 of them mention an OS marker |
| `tests-only` | 8 | only test files |
| `source` | 39 | patches library or extension source |

145 wrappers have a `patch-pyproject.toml`; the commonest content is `license = "MIT"` to `license = {text = "MIT"}` and `requires = ["setuptools>=N"]` loosened or restated. These exist because the ports' setuptools or Python cannot read the upstream metadata. A lockfile that pins its own build toolchain (section 3.5) does not need them.

The paste counted 7 of 225 with genuine OS patches (gemserv TLS, py-pyserial, p5-Net-Pcap, p5-Crypt-SSLeay, py-gpg, py-passlib, py-pyopenssl) and 18 that only relax build-backend bounds. Checked:

- All seven are in the `source` class, so they exist as the paste says.
- The `source` class has **39** entries, not 7. I read the patches of five of the others (py-capstone, py-curio, p5-IO-Interface, and parts of py-gpg and py-passlib). py-capstone and p5-IO-Interface are real FreeBSD patches (library path, compiler flags). py-curio and py-passlib are Python 3.12 and bcrypt 5 compatibility fixes, which a different locked version may remove. py-gpg is port-system glue (use the selected Python, drop `swig` from the requires). The rest of the 39 I classified by file name only. `sys/gotop` is a Go application with FreeBSD sources and is not a wrapper.
- "18 that only relax bounds" does not match: 78 wrappers have a metadata-only patch of the kind above (`build-compat`), and 97 more touch only metadata files. The paste's 18 is a narrower reading; I could not reproduce it from the patch text.
- Conclusion: the central override table starts at about 10 to 40 entries, not 7, and the larger number includes interpreter-compatibility patches that are tied to a version and should expire.

### 1.4 What the base and desktop closures need

The closure is `build/closure/closure.py`'s: the roots of the `base` and `desktop` manifests (13 and 49 port roots). `measure_wrappers.py --ports-tree` follows each root's `*_DEPENDS` through the Makefiles. It is a text scan: variables are not expanded, so it misses dependencies named through variables and `USES=` implications, and the "any-line" pass counts dependencies that options and OS tests add. The "unconditional" pass counts only the plain `RUN_DEPENDS`, `BUILD_DEPENDS`, `LIB_DEPENDS` lines outside `.if` blocks. The truth is neither number; the unconditional one is the minimum the Makefiles state.

| | base | desktop |
|---|---|---|
| Port roots | 13 | 49 |
| Unconditional: runtime wrappers | **1** (py-sqlite3) | **7** (py-sqlite3, py-docopt, py-libevdev, py-pygobject, py-pyudev, py-pyyaml, py-six) |
| Unconditional: build-only wrappers | 6 (py-packaging, py-setuptools, py-wheel, py-docutils, py-pygments, p5-XML-Parser) | 44 (42 Python, p5-XML-Parser, rubygem-getoptlong) |
| Any-line: runtime wrappers | 126 (118 Python, 8 Perl) | 154 (133 Python, 21 Perl) |
| Any-line: build-only wrappers | 331 | 377 |

The first installer closure therefore needs, from the wrapper population, **py-sqlite3 and nothing else** at run time. `py-sqlite3` is the `_sqlite3` module that FreeBSD splits out of Python; the proposal is to build it inside the `python3` package and remove the root from `profiles/base.manifest.json`. At build time the base needs six small tools, which belong in the toolchain bundle. The desktop needs six more run-time Python libraries, all named as dependencies of desktop roots (which roots was not traced), which a per-application lockfile covers. Of these, py-pygobject and py-libevdev are C extensions (section 3.6).

The thousands of other wrappers matter only if some shipped application's lockfile names them. They are not part of the 1.7 required closure.

## 2. Principles

1. Libraries are not packages. Applications are. A library appears in a lockfile of the application that uses it.
2. No version is chosen at build time and no network is touched at build time. A build reads a lockfile and a hash-pinned source mirror.
3. One place for OS patches: `build/deps/overrides/`. A patch that only adapts packaging metadata to an old build tool is not carried; the build toolchain is pinned instead.
4. C libraries stay canonical. A crate, gem or module that wraps a system library links the in-tree `cc_library`; it does not vendor a second copy.
5. The existing strata and the `duplicate-soname` refusal apply unchanged. External ecosystems stay refused in `bootstrap`, `kernel` and `core`.

## 3. Design

### 3.1 Layout

Extends the layout already in the unification plan (`build/deps/{rust,go,python,swift}/`).

```text
build/deps/
  README.md                       how to add or update a lock (one page)
  lock.py                         generate and check locks (needs network only when generating)
  python/   rust/   go/   perl/   ruby/
    locks/<lockset>/              one directory per application or shared lockset:
                                    uv.lock | Cargo.lock | go.sum+modules.json | cpanfile.snapshot | Gemfile.lock
                                    deps.json                           daemonarchy-deps-lock/1: the resolved set with sha256
    constraints.txt               optional: one version per package across the monorepo unless an app opts out
  overrides/<ecosystem>/<name>.json    the override table (3.4)
  overrides/<ecosystem>/<name>/*.patch the patches those entries name
build/toolchain/langtools/        the Stratum-0 build-tool bundle (3.5)
```

`deps.json` is the file the build reads. It lists every locked artifact as `{name, version, source url(s), sha256, license, ecosystem}`. The upstream lockfile is kept beside it unchanged so a human can diff against upstream. `lock.py --check` fails when `deps.json` and the upstream lockfile disagree, a hash is missing, a source is a VCS ref or a `file:` path, or an artifact has no license.

### 3.2 How a lockfile becomes Bazel targets and Nix outputs

1. **Fetch.** One repository rule per lockset reads `deps.json` and downloads each artifact through `//build/fetch` with its `sha256`. Source mirrors and the shared cache are keyed by hash, so a fetched artifact is layout independent. Source only: PyPI binary wheels, crates' prebuilt blobs and gem binaries are refused. A source distribution is built.
2. **Build.** One Bazel action per locked artifact, run offline in the sandbox, with the interpreter, the toolchain bundle and the artifact's already-built dependencies as the only inputs. Python builds a wheel from the sdist through the pinned backend (`pep517_build.py`, no `pip`, no isolation, no index). Perl runs the dist's `Makefile.PL` or `Build.PL` into a private lib directory. Ruby builds the gem. Cargo and Go compile through their offline vendor directory built from the lock.
3. **Compose.** Each application target (`py_app`, `perl_app`, `gem_app`, `cargo_app`, `go_app`; names are proposals) collects the per-artifact outputs and produces a `PkgOutputInfo`, then a `nix_pkg`. Its `meta.json` records `compiled_deps` as `<ecosystem>:<name>@<version>:<license>:<sha256>`, as the plan already specifies, so the SBOM and the reverse index see every locked artifact.
4. **Coexistence.** Interpreted ecosystems get one site directory per application made of symlinks to per-artifact store paths, so two applications may use different versions of the same library without a diamond. Statically linked ecosystems (Go, Rust) have no run-time sharing. Per-artifact outputs are identified by (ecosystem, name, version, source sha256, override digest, interpreter, ABI), not by repository path, which matches the identity proposal in [component-identity-namespace.md](component-identity-namespace.md).
5. **Two tiers for Rust and Go.** Tier A: one build action per application from the vendored lock (the way the existing `cargo` and `go` ports work, deterministic, no sharing between applications). Tier B: one Bazel target per crate or module so a crate compiled once is reused across applications through the shared cache. Proposal: Tier A first; Tier B only after the shared cache shows the cost.
6. **No network at build.** Only the fetch step touches the network, and only for hashes not already in the mirror. A build on a worker with an empty mirror and no network fails with the list of missing hashes; it never falls back.

### 3.3 Per-ecosystem resolution rules

| Ecosystem | Lock source | Hash source | Notes |
|---|---|---|---|
| Python | `uv.lock`; or `poetry.lock` or hash-pinned `requirements.txt` converted by `lock.py` | sdist sha256 in the lock | one default interpreter (3.12) with per-application exceptions; backends from the toolchain bundle |
| Rust | `Cargo.lock` | `checksum` field (crate sha256) | `*-sys` crates follow 3.6; `vendored` features off |
| Go | `go.sum` plus a generated `modules.json` | module-proxy file hashes (as `build/ports/golock` does today; `go.sum` h1 hashes are not file hashes) | `GOFLAGS=-mod=vendor`, `GOPROXY=off` |
| Perl | `cpanfile.snapshot` (Carton) | sha256 added by `lock.py` from CPAN `CHECKSUMS`; the snapshot has none | no culture of locks upstream; snapshots are ours |
| Ruby | `Gemfile.lock` | Bundler `CHECKSUMS` section where present, else added by `lock.py` | native extensions follow 3.6 |

If upstream ships a lock, it is used as the base. If not, `lock.py` resolves once, on a connected host, and the result is committed. `lock.py` is never run by a build.

### 3.4 Override table

One JSON file per package and ecosystem, `daemonarchy-dep-override/1`:

```json
{
  "format": "daemonarchy-dep-override/1",
  "ecosystem": "python",
  "name": "pyserial",
  "versions": ">=3.5,<4",
  "reason": "os",
  "summary": "discover /dev/cuaU* and /dev/ttyU* on FreeBSD",
  "patches": ["pyserial/0001-freebsd-port-discovery.patch"],
  "env": {},
  "system_libs": [],
  "drop_when": "upstream serial.tools.list_ports_posix handles FreeBSD",
  "origin": "ports:comms/py-pyserial"
}
```

`reason` is one of `os` (FreeBSD or Daemonarchy behaviour), `interpreter` (an unreleased fix for a Python or library version we ship; requires `drop_when`), `security`, or `system-lib` (link the canonical library). `build-compat` is not a valid reason: if the pinned toolchain cannot build upstream, the toolchain is wrong. The override digest (SHA-256 of the canonical JSON and the patch bytes) is part of the artifact identity in 3.2, so an override change rebuilds exactly the artifacts it touches. `lock.py --check` refuses an override whose `versions` match nothing in any lock, and one past its `drop_when` is listed by a report, not deleted.

### 3.5 Toolchain bundle

`//build/toolchain/langtools`, Stratum 0, one pinned set per interpreter version, hash-pinned and built before anything that uses it:

- Python: setuptools, wheel, packaging, flit-core, hatchling (with pathspec, trove-classifiers), hatch-vcs, setuptools-scm, poetry-core, pdm-backend, cython, meson-python, maturin (when a Rust toolchain is in the bundle), docutils and pygments (the base closure's build needs).
- Perl: ExtUtils::MakeMaker and Module::Build versions the interpreter does not carry, Locale::gettext, XML::Parser.
- Ruby: bundler, rake, getoptlong.
- Native: meson, ninja, pkgconf (already imported as native ports).

The unconditional measurement in 1.4 gives the minimum (six entries for base). The list above is the expected union and is a proposal; the bundle grows only when a lock fails to build, and a lock failing for want of a backend is a bundle bug.

### 3.6 C extensions and system libraries

The override table's `system_libs` and `env` map an ecosystem artifact onto the canonical in-tree libraries:

- Rust `*-sys` crates: `system_libs` names the `cc_library` targets and sets the crate's `pkg-config` or `*_DIR` variables; `openssl-sys`, `libz-sys`, `libssh2-sys` and similar run with their `vendored`/`static` features off. The `duplicate-soname` and ABI checks apply to the result.
- Python cffi and extension modules (`psycopg-c`, `pygobject`, `libevdev`, `pycairo`): built against the same targets; `system_libs` is mandatory for any sdist whose `setup.py` builds C and is not marked pure.
- Ruby native gems: `--use-system-libraries` style flags in `env` (for example nokogiri with libxml2).
- Perl XS (`Net::SSLeay`, `Crypt::SSLeay`): `system_libs` names OpenSSL; the Crypt-SSLeay and Net-Pcap patches become overrides with `reason: os`.

### 3.7 How a ported application declares its lockfile

In its `//pkgs/<domain>/<app>/BUILD.bazel`, for example for a Python application:

```python
py_app(
    name = "pkg",
    src = "@deps_python//udiskie:src",       # the application's own source, from its lock
    lock = "//build/deps/python/locks/udiskie:deps.json",
    interpreter = "3.12",
    entry_points = {"udiskie": "udiskie.cli:main"},
)
```

An application that ships its own lock in its source tree may point `lock` at a generated `deps.json` next to the unmodified upstream lockfile. An application with no lock needs `lock.py` run once. The macros emit the `nix_pkg`, the plist (from the build output, not a hand-kept `pkg-plist`) and the SBOM entry.

## 4. Migration plan

Nothing below is started.

1. **Pilots, one per ecosystem, no pruning.** Python: `sysutils/udiskie` (a desktop root; a Python application with C-extension dependencies; I did not trace which of the six desktop wrappers it needs). Rust: `net/gemserv` (carries a real TLS patch, so it exercises an override). Ruby: `textproc/rubygem-asciidoctor`. Perl: one Perl application chosen from the desktop closure. Pilot success is: build offline, same installed file list as the wrapper-based build, application runs; the SBOM lists the locked set.
2. **Bundle and `lock.py`** land with the pilots.
3. **Pruning, one reviewed PR per ecosystem.** A wrapper is removable when it is in no manifest root's closure, in no kept application's lockset, and not in the toolchain bundle. Computation: the converted dependency rows (`deps` in the `port()` rules) and `closure.py`. Wrappers still needed by a kept application are converted into lock entries first, never dropped. The 7 real-patch wrappers become overrides before their directories are removed.
4. **Manifests.** Manifests name applications, not wrappers; the only wrapper root today is `port:databases/py-sqlite3` in `profiles/base.manifest.json`. It is replaced by the `python3` package carrying `_sqlite3`; nothing else in `profiles/` changes.
5. **Importer and path map.** Add ecosystem exclusions to `build/fetch/freebsd-path-map.json` as origin globs with an `except` list (`*/py-*`, `*/p5-*`, `*/rubygem-*`, plus crate and module-only origins), and teach `monoimport.py` and `genpathmap.py` to honour them. Today `exclude` entries are path prefixes; this needs a new `exclude_origins` form. Until implemented, nothing changes.
6. **`ports_index.json` and `ORIGIN_PKG`.** `ORIGIN_PKG` is generated from the index by `monoimport.py`. `build/nix/ports/nix_port.bzl` currently skips a dependency row whose origin is not in `ORIGIN_PKG` (lines 118 and 126). Removing wrapper origins from the index would make that skip silent for any application still depending on one. Before any pruning, `nix_port.bzl` must fail on an unknown origin unless the origin is declared as locked or bundled. The proposal is to keep wrapper origins in the index with `"disposition": "lockfile"` and a new `ecosystem` field, drop them from `ORIGIN_PKG`, and generate the lock entries from those rows.
7. **What the ports agent (af642279b6cc6669d) must stop or change, if the operator approves:**
   - stop importing `py-*`, `p5-*`, `rubygem-*` and crate or module-only origins in new batches; keep native ports and applications;
   - do not delete anything already imported until step 3 is reviewed;
   - from now on record, per imported application, which wrappers it depends on (the `deps` rows already say), so step 3 has its input;
   - no change to `@ports_hub` or the hub keys.

## 5. Risks and open decisions (all proposals)

Risks:

- **Version drift from the ports.** A lock picks the versions it picks; FreeBSD's ports tracked security fixes for us. Mitigation: a scheduled report from `lock.py --check --outdated` and a policy for who updates locks.
- **Source-only builds.** Some Python packages ship only prebuilt wheels or need Rust or C toolchains to build from sdist. Those need bundle entries or an overrides entry; some may have no source build at all.
- **Perl has no lock convention.** We would be the first authors of snapshots; `lock.py` has to add hashes the snapshot lacks.
- **Hash for Go.** `go.sum` hashes are not file hashes; the per-file hashes come from a build host that has network, as `build/ports/golock` does today.
- **Users who expect `pkg install py-foo`.** Under this design there is no such package. See decision D1.
- **Override rot.** Interpreter-compat overrides expire when their `drop_when` happens; without the report they live forever.
- **Pruning needs the dependency rows to be complete.** They are as complete as the converter; unconverted ports' dependencies are only in their Makefiles.

Decisions needed from the operator:

- **D1.** Approve "libraries are not packages": the OS ships applications; a user who wants a Python library uses a venv or their own tools on the shipped interpreter. (Alternative: also ship a curated set of popular libraries as lock-built packages.)
- **D2.** Source-only builds (no PyPI binary wheels) for everything shipped.
- **D3.** Locks beside the application's `BUILD` file versus centrally under `build/deps/<eco>/locks/`. Recommendation: central, so one monorepo-wide `constraints.txt` can keep a single version per package by default.
- **D4.** Rust and Go: Tier A first (recommended) or Tier B from the start.
- **D5.** `build-compat` patches are never carried (the toolchain bundle is fixed instead).
- **D6.** One default interpreter per ecosystem (Python 3.12; the Perl and Ruby the base ships) with per-application exceptions.
- **D7.** Whether the pilots in section 4 are the right ones, and that no pruning happens before they pass.
- **D8.** Who owns lock updates (a scheduled agent, or per-application owners).

## 6. A separate, still open question: unpacking pre-patched native sources in-tree

The paste's other half proposes unpacking the pre-patched sources of the native ports into the tree instead of the current `@ports_hub` fetch-and-patch. It is not decided here and does not depend on sections 3 to 5. Facts for the decision:

- **Count.** 674 native and application origins in the index on main (the paste said about 684); 398 of them are imported as `pkgs/` packages.
- **Distfile size of the imported native ports.** 0.945 GB compressed in total (from the `SIZE` lines of their `distinfo`). The largest imported ones: hyperscan 146 MB, pdal 97 MB, draco 67 MB, vc 54 MB, taskflow 43 MB; none is over 150 MB. Unpacked sizes were not measured and are larger.
- **Ports that carry FreeBSD patches.** 148 of the 398 imported native ports have `files/patch-*` (283 patch files, 0.33 MB of patch text in total); their distfiles total 0.587 GB compressed.
- **Not imported yet, but in the required closure.** `www/chromium`: 2.55 GB of distfiles and 1,680 patch files in `/usr/ports`. Similar class: `lang/rust` 928 MB (12 patches), `www/firefox` 823 MB (37 patches), `devel/llvm21` 159 MB (12 patches), `x11-wm/hyprland` 56 MB. Chromium is in the first desktop closure by operator decision, and a tree with its sources unpacked cannot be pushed.
- **Repository limits.** The `daemonarchy-src` content alone is about 1.5 GB (the paste's figure; not re-measured here, the working clone is partial) and pushes are capped near 150 MB, so a bulk unpack would have to be split into many pushes and every future update of an unpacked port re-pays its size in history.

A narrower option, not chosen: unpack in-tree only the ports that carry real FreeBSD patches (148 imported today) or that someone wants to hack on, and leave the rest on fetch-and-patch; patch-only ports already keep the patches (0.33 MB) in-tree. The choice affects reviewability of the patches against the cost in repository size, and is the operator's.
