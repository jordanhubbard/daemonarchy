# How `daemonarchy-src` and `daemonarchy-ports` are imported into the monorepo (MONO-001)

- **Status:** active
- **Scope / notes:** the importer, the path map and the first slices (`bin/echo`, `sysroot`, `nix`, `s4-usr`) are implemented; choices below are decided by the operator (2026-12-20), including the super-source + lockfile update in [monorepo-supersource-architecture.md](monorepo-supersource-architecture.md)
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; slice 1 evidence is in [Slice 1](#slice-1-bin-echo-and-the-world-staging-rules)
- **Pinned inputs:** `daemonarchy-src` main at `13cef3b59364324b34bcc7911f1516cf907898df` (after #376), `daemonarchy-ports` main at `314d4f1c0322c011fcac10b1c2966f851f479f37`
- **Method:** full scans of shallow checkouts of both repositories on an amd64 FreeBSD builder, the member classification of this directory, and a real import of one slice built on amd64 and aarch64. Numbers below were measured, not estimated, unless a line says so.

> **Tooling retired (2026-12-24, [python-removal](python-removal.md)):** the importer and its generators (`monoimport.py`, `genpathmap.py`, `gentaxonomy.py`, `rename_taxonomy.py`, `regroup_drivers.py`, `audit_supersource.py`, `gen_man_layout.py`) and their tests were deleted: the monorepo import is finished (the last slices landed on 2026-12-23, #1113 to #1129, and the 1.6-only trees left `main` in #1131). What they produced is committed and stays (`freebsd-path-map.json`, `taxonomy-map.tsv`, `slices/`, `provenance/`, `ports_index.json`, `origins.bzl`, `pkgs/INDEX`). They remain in git history, last at `611080faad`. Commands in this document that name them describe how the import was done; they do not run on `main`. A new slice, if one is ever needed, is a hand-written change.

**Verification note (2026-12-24).** This is the record of the import as designed and run on 2026-12-20 to 2026-12-21; its counts and the "Not done" list are not refreshed. Checked against `main`:

- Old-tree paths (`bin/echo`, `lib/libc`, `sys/modules`, `contrib/...`, `crypto/...`, `usr.bin/...`, `stand/`, `nix/`, `bazel/`, `share/`, `etc/`) are paths in the pre-monorepo `daemonarchy-src` and `daemonarchy-ports` trees, not paths in this repository. `bazel/ports.list`, `bazel/ports_index.json` and `nix/` are now `build/ports/ports.list`, `build/ports/ports_index.json` and `build/nix/world/`.
- The `pkgs/<domain>` mapping (`pkgs/dev`, `libs`, `storage`, `sys`, `desktop`, `containers`, `apps`) and the destinations `drivers/native`, `drivers/linux`, `system/overlay/etc` and `tests/ports` were replaced by the one-level taxonomy `pkgs/<category>/<name>` ([taxonomy](monorepo-taxonomy.md), applied 2026-12-21; kernel modules are `pkgs/drivers-<class>/<module>`, 2026-12-23). `etc/` is `pkgs/core/etc`; there is no `system/overlay/` or `tests/ports/`. `pkgs/core/echo` is still `pkgs/core/echo`; `pkgs/libc/libc`, `pkgs/kernel/core`, `pkgs/boot/efi/*` and `pkgs/toolchain/*` exist as written.
- `third_party/libecc` no longer exists (libecc was left behind with `crypto/libecc`, see the krb5 slice); `third_party/` holds only `bearssl`, `libder`, `openresolv`, `pjdfstest`.
- `nix/check-nix.sh` and `nix/gen-components.py` were never imported; their replacements are `nixtool check` (`build/tools/check.cc`) and `nixtool gen-components` (`build/tools/check.cc`) (the old `build/check_nix.py` path in this text is `nixtool check` (`build/tools/check.cc`)). `build/cache/*` does not exist. The `mk2bazel` ports generator is not in this repository.
- `tests/nix-install.sh` and the other installer tests were removed from `main` with the 1.6-only trees (#1131) and the Python installer engine (#912).
- The `build/deps/{python,perl,ruby}` lockfile layout named in the super-source note below has not been created.
- The path-map slices live in `build/fetch/slices/*.json`; `monoimport.py`, `genpathmap.py` and their tests (`build/tests/test_monoimport.py`, `test_genpathmap.py`) exist.

This note implements the decisions of the [unification plan](monorepo-unification-plan.md) (snapshot import, no history, unified `/usr`, amd64 and aarch64 only) and honours the operator's later decision that obsolete components are not imported. It does not change them.

## The shape of the import

```text
daemonarchy-src checkout ─┐                                   ┌─ build/fetch/provenance/<repo>/<slice>.tsv
daemonarchy-ports checkout ┼─ monoimport.py ─ path map ─ slice ┼─ the monorepo tree (importer output only)
build/fetch/freebsd-path-map.json ┘                           └─ "imports" in the path map (repo, slice, commit, files)
```

- `build/fetch/genpathmap.py` produces `build/fetch/freebsd-path-map.json` from the member classification TSV and the ports list. The table is data and its generator is the record of the policy; a policy change is a change to the generator and a regenerated table.
- `build/fetch/monoimport.py` (Python 3, standard library only) has four commands: `import` (copy, rewrite, record), `scan` (measure what a whole-tree import would do without writing), `map` (where does this old path go) and `stagecmp` (compare two staged file lists modulo the map).
- A **slice** (`build/fetch/slices/<name>.json`) names the source prefixes to import, source prefixes to skip, calls to drop and the world member lists to filter. A slice is how the 99,000 files of src are landed in reviewable pieces; the path map is the same for all of them.
- The importer **never overwrites a file it does not own** (a path that no `provenance/*/*.tsv` lists). Hand-written files such as `build/sysroot/BUILD.bazel` are changed by hand-written commits; `--force` exists and is not used.
- It is **deterministic and re-runnable**: files are processed in sorted order, nothing depends on time or host, a file is rewritten only when its content differs, and a file the previous run of the same slice wrote and the new source no longer has is removed. Re-importing a newer commit therefore produces the diff of the upstream change plus nothing else. The tests assert this (a second run writes 0 files, one changed source file writes 1, a deleted source file removes 1).

## Path mapping

### Rules

The map is an ordered set of directory-prefix rules, the **longest `from_prefix` wins**, always at a directory boundary (`lib/libc/` never matches `lib/libcrypt/`). Exclusions are checked first and win over rules. A path no rule covers is *unmapped*: it is reported and not imported. The whole src tree currently has **0 unmapped files**.

| Layer | What it holds | Count |
|---|---|---|
| Package rules | one per classified world package: `usr.bin/foo/` to `<target>/foo/` where `<target>` is the classification's `pkgs/<domain>` and the legacy install directory (`bin`, `sbin`, `usr.bin`, `usr.sbin`, `libexec`, `lib`, `secure/lib`, `cddl/usr.bin`...) is dropped | 1,131 src |
| Structural defaults | what no package covers: `sys/` to `pkgs/kernel/core/` (with `sys/compat/linux` to `pkgs/kernel/linuxabi`, `sys/compat/linuxkpi` to `pkgs/kernel/linuxdrv`, `sys/modules` to `drivers/native`), `contrib/` and `crypto/` to `third_party/`, `include/` to `pkgs/sysutils/include/`, `share/` to `pkgs/core/share/`, `etc/` to `system/overlay/etc/`, `tests/` to `tests/freebsd/`, `tools/` to `tests/freebsd-tools/`, `sysroot/`, `toolchain/`, `build/` and `config/` to `build/...`, `nix/` to `build/nix/world/`, `licenses/` to `licenses/freebsd/` | 22 defaults and 19 legacy-directory fallbacks (`bin/` to `pkgs/core/` and so on, for what no package rule covers) |
| Port rules | one per converted port origin (`bazel/ports.list`, minus `ports-mgmt`), plus `bazel/` to `build/ports/`, `nix/` to `build/nix/ports/` and `tests/` to `tests/ports/` | 2,967 |
| Exclusions | whole directories left behind (below) | 87 |
| File excludes | by glob: BSD make files (src outside third-party code, and every port's `Makefile`) and the non-target architecture directories (below) | 24 |

Nested packages keep their relative layout (`lib/libc/tests` to `pkgs/libc/libc/tests`, `lib/libcasper/services/cap_dns` to `pkgs/devel/libcasper/services/cap_dns`), so package-relative labels and paths inside a package never change. Only references that cross a package boundary are rewritten. `genpathmap.py` stops with an error when two source packages would land on the same directory; with the classification as it is, none do (16 basenames repeat, all as `tests` or under different parents).

Two choices were made by the operator on 2026-12-20 (they are not in the plan):

1. **`third_party/`** is a new top-level directory for the vendored upstream snapshots of `contrib/` and `crypto/` (LLVM, OpenSSL, OpenSSH, libarchive, sqlite3, libecc, krb5, ...). The plan's layout has no home for them and says they are eventually fetched by digest through `//build/fetch`. Until each one is, it has to live somewhere in the tree; `third_party/<name>` keeps the upstream's own layout so a security patch translates by path. `sys/contrib` stays under `pkgs/kernel/core/contrib` with the kernel.
2. **Tests stay with their package** (`pkgs/libc/libc/tests`), not in `//tests`, which is where finding 8 of the member analysis would put them. The classification TSV already gives them their package's target, and moving a nested package would rewrite its relative references. Moving them later is a mechanical second pass.

### Ports origins

> Superseded (2026-12-21): the domain table below is the original design. Ports origins now map to `pkgs/<ports category>/<port>` with no domain layer (see the [taxonomy](monorepo-taxonomy.md)); the table is kept as the record of what the first slices used.

`category/port` maps to `pkgs/<domain>/<port>`; a name that collides across categories gets `-<category>` appended (the generator reports it; none collide today). The domain per category:

| Domain | Categories |
|---|---|
| `pkgs/dev` | devel, lang, java, benchmarks |
| `pkgs/libs` | archivers, converters, math, textproc |
| `pkgs/net` | net, net-mgmt, net-p2p, dns, mail, ftp, irc, news, comms |
| `pkgs/storage` | databases, filesystems |
| `pkgs/security` | security |
| `pkgs/sys` | sysutils, shells |
| `pkgs/desktop` | x11, x11-*, graphics, audio, multimedia, print, deskutils, accessibility |
| `pkgs/containers` | virtualization |
| `pkgs/linux-compat` | emulators, and any `linux-*` / `linux_base-*` origin |
| `pkgs/apps` | everything else, including the language-specific categories (arabic, chinese, french, ...), games, www, editors, science, misc, cad, finance |
| `drivers/linux` | `graphics/*-kmod` (kernel modules are drivers, not packages) |
| not imported | `ports-mgmt` (1.7 drops pkg and ports management) |

The category defaults are the operator-accepted starting point (2026-12-20); mixed categories are refined as they are met and each refinement is recorded here. Known mixed: `textproc` and `databases` hold both libraries and applications, `emulators` holds `qemu` next to `linux_base`. Per-origin overrides are a list in `genpathmap.py` (`PORT_OVERRIDES`). Refinements so far: none.

Only the **2,967 converted ports** (`bazel/ports.list`) are imported: 11,749 files, 37 MB with the `bazel/` and `nix/` directories (their Makefiles are excluded: 37,087 files in all). The other 176,000 files (588 MB) of the ports tree are the unconverted ports and their Makefiles; per decision 4 of the plan they come in on demand through the importer, one origin at a time, when the port is converted. A port directory brings `BUILD.bazel`, `distinfo`, `pkg-plist`, `pkg-descr` and `files/`; its `Makefile` is not imported (see make files below), so the generated header of the port's `BUILD.bazel` ("Do not edit; edit the Makefile") has to change to "imported from daemonarchy-ports" in the same slice; the importer does not do that yet.

> **Super-source & lockfile update (operator, 2026-12-20 — authoritative):** Per [monorepo-supersource-architecture.md](monorepo-supersource-architecture.md) and [`monorepo-supersource-manifest.tsv`](monorepo-supersource-manifest.tsv), **stop importing language-module port wrappers (`py-*`, `p5-*`, `rubygem-*` — 2,255 of the 2,949 current entries in `ports_index.json`) into `pkgs/`**; those resolve via digest-pinned lockfiles under `build/deps/{python,perl,ruby}/` and overrides under `build/deps/overrides/`. The **671 native C/C++/system/desktop/data origins** (`unpack_super_source`) unpack their pre-patched upstream source directly in-tree under `pkgs/<domain>/<name>` (no `git submodule` indirection, no `@ports_hub` tarball + `files/patch-*` queue) and emit `PkgOutputInfo` under unified `/usr`. The **23 Cargo/Go leaf applications** (`leaf_app_lockfile`) keep `pkgs/<domain>/<app>` and resolve transitive crates/modules via `Cargo.lock` / `go.sum`. `build/ports/` (`PortInfo`, `/usr/local`) and `build/nix/ports/` (`ports.nix`) are transitional scaffolding scheduled for removal once the already-landed port slices convert.

### What is not imported (exclusions, with measured size)

| Exclusion | Files | MB |
|---|---|---|
| non-target architectures (`i386`, `arm`, `armv7`, `powerpc*`, `riscv` as a directory name anywhere) | 5,997 | 44.7 |
| BSD make files outside third-party code (`Makefile`, `Makefile.*`, `*.mk`, `Makefile.depend*`) | 5,881 | 4.0 |
| Heimdal (`kerberos5/`, `crypto/heimdal`) | 2,473 | 20.5 |
| ntp (`contrib/ntp`, `usr.sbin/ntp`: a leaf service, from the port) | 1,547 | 27.6 |
| wpa (`contrib/wpa`, `usr.sbin/wpa`: from the port) | 956 | 19.4 |
| `stand/` | 777 | 4.5 |
| sendmail (`contrib/sendmail` and `lib/libsm*`) | 634 | 6.1 |
| unbound (`contrib/unbound`: from the port) | 373 | 11.7 |
| `packages/` | 288 | 0.2 |
| analysis drop candidates (`pkg`, ppp, ypldap, the ipf family, `libexec/tftpd`...) | 270 | 2.2 |
| root files and directories the monorepo has its own copy of (`AGENTS.md`, `MODULE.bazel`, `docs/`, `.github/`...) | 136 | 1.7 |
| `release/`, `targets/`, `rescue/`, `usr.sbin/bsdinstall`, tcp_wrappers, telnet, `usr.bin/tftp`, `lib/libtelnet` | 361 | 1.4 |
| **Total excluded of 118,992** | **19,693** | **144** |

Two exclusions go beyond the operator's original list; the operator accepted them on 2026-12-20: `usr.sbin/ntp`, `usr.sbin/wpa` (and `contrib/unbound`) follow their `contrib/` source because the dedupe decision makes them leaf services from ports, and `usr.bin/tftp` and the `libsm*`/`libtelnet` libraries are built from, or only used by, components that are left behind. The scan found them as the targets of 1,000-odd references from imported files; see [references to left-behind code](#references-to-left-behind-code).

The architecture rule matches a directory component. It removes `lib/libc/i386`, `sys/i386`, `sys/arm`, `sys/powerpc`, `sys/riscv`, the 32-bit device trees under `sys/contrib/device-tree/src/{arm,powerpc,riscv}` and the same in `contrib/`. It does not touch `arm64`, `aarch64`, `amd64`, `x86` or LLVM's upper-case `ARM`/`PowerPC`/`RISCV` target directories, which the in-tree LLVM keeps building for cross targets until the operator says otherwise.

### Size of the import

Measured on the checkouts (tracked files only):

| | Files | Working tree |
|---|---|---|
| `daemonarchy-src`, all | 118,992 | 1,552 MB |
| `daemonarchy-src`, imported by the full map | 99,299 | 1,409 MB |
| `daemonarchy-ports`, all | 187,937 | 625 MB |
| `daemonarchy-ports`, converted ports and its build directories | 11,749 | 37 MB |

By destination, the src side is `pkgs/kernel/core` 503 MB, `pkgs/toolchain/llvm-project` 295 MB, `pkgs/core/share` 80 MB, `third_party/libecc` 74 MB, `tests/freebsd-tools` 68 MB, `pkgs/security/openssl-src` 53 MB, `pkgs/core` 53 MB. (The "about 2.9 GB" and "about 2.7 GB" of the plan are the GitHub sizes of the repositories with their history; a depth-1 clone of src has a 366 MB pack, of ports 138 MB, which is the size to expect for the snapshot.)

## Provenance

Every import records, per file, **source repository, source commit, original path, git blob id and the SHA-256 of what was written**:

- `build/fetch/provenance/<repo>/<slice>.tsv`, one row per written file: `new_path  old_path  git_blob  sha256  mode`, with the repository and commit in the header. The blob id is the id in the source repository, so a file's upstream history is `git log -- <old_path>` there, and it stays valid after the source repositories are archived.
- the `imports` array of the path map: `{repo, slice, commit, files}`, one entry per slice, replaced on re-import.
- the commit message of every importer commit names the source commits (the PR bodies of the import PRs repeat them).

**`.literate/repository-lineage.json` is not written by the importer.** The plan says provenance goes there, but that file's nodes are Literate AI project identities (`urn:literate-ai:schema:v1:repository-lineage-node`, exact revisions, content identities of whole projects, with a 128-node limit) that `litai reparent` computes and validates; an importer writing them by hand would produce nodes that do not verify. The src and ports repositories enter the lineage as parents of the monorepo through litai, at the cutover (phase 5); the per-file provenance above is what litai does not carry. This is a deviation from the plan, **decided by the operator on 2026-12-20**: provenance lives in `build/fetch/provenance` and the path map only.

## Fetching reference components: `srcref` (no Python)

A reference component (`pkgs/<category>/<name>/` with `SOURCE.json`, `patches/`, no upstream source) is fetched by the `source_refs` module
extension (`build/fetch/source_ref.bzl`). The fetch stage is Python-free (operator, 2026-12-24: Python is not a base build-time or runtime
requirement); `source_ref.py`, `tree_digest.py`, `go_modcache.py`, `unpack_upstream.py` and `test_lzip.py` are gone and `build/fetch/srcref.{h,cc}`
(C++17, standard library and POSIX only) replaced them:

| Step | Who |
|---|---|
| download by sha256, mirrors tried in order, Go proxy downloads, archive extraction (tar.gz, xz, bz2, zst, zip) | Bazel: `rctx.download`, `rctx.extract` |
| `SOURCE.json` validation (`srcref check`): a missing commit, sha256, name, urls or result_digest is a hard error, so a malformed `SOURCE.json` never builds | `srcref` |
| archive sniffing (`magic`) and lzip decoding (`unlz`; Python's `lzma` module is not needed) | `srcref` |
| the patch stage (`finish`): `patch -s -pN` for `patches` then this architecture's `arch_patches`, `delete`, removal of the `.orig` backups patch made, `result_digest` check (`SOURCE_REF_ARCH` or the host selects the digest of a per-architecture map) | `srcref`, which runs the host `patch` |
| tree digest (`digest`), identical to the old `tree_digest.py` including its code-point file ordering, the symlink-to-directory quirk of `os.walk`, and the executable bit | `srcref` |
| Go module cache (`gomod`): go.mod and zip hashes checked against `go.sum` h1 hashes (own zip reader and inflate) | Bazel downloads, `srcref` verifies |
| `cargo_vendor`, `zig_deps`, `extra_archives`, `bazel_archive` | Starlark in `source_ref.bzl`, as before (`tar` for the last two) |
| `import` (was `unpack_upstream.py`, including `--from-file` and `--normalize`): unpack a tarball in tree, apply patches, drop upstream Bazel files, write `SOURCE.json` (byte-identical JSON formatting) and the provenance file | `srcref import`; run `bazel run //build/fetch:srcref -- import ...` or set `SRCREF` for `tools/portgen`; the tarball is unpacked with the host `tar`, a missing `--from-file` downloads with `curl` |

**Bootstrap.** A repository rule cannot use a `cc_binary`, because no toolchain is resolved at fetch time. `srcref_tool` (also in `source_ref.bzl`)
therefore compiles the three `srcref` sources once with the host C++ compiler (`c++`, then `clang++`, `g++`; `CXX` overrides) into
`@srcref_tool//:srcref`, which every `source_ref` repository runs. A host with only the FreeBSD base needs nothing else for a fetch: `c++` (clang), `patch`
and `tar` are base utilities, and `git` only for a `git` kind (none is in use). No prebuilt binary is checked in and none is downloaded. The same
sources are `//build/fetch:srcref` (a normal `cc_binary` for the exec platform) and are tested by `//build/fetch:srcref_test`
(validation, digest, ordering, patch stage, lzip, zip and Go hashes, JSON writer, import).

Not carried over: the kind `command` (its `build/fetch/commands` directory does not exist and no `SOURCE.json` uses it; validation still names it and the
fetch fails with a message), and the old standalone `source_ref.py fetch` (it downloaded with urllib; downloads are now Bazel's).

## Rewriting labels and path literals

### What the BUILD files contain

Measured over every `BUILD.bazel`, `*.bzl` and `MODULE.bazel` of src (3,257 files, 2,378 `load("//...")` statements) and ports (3,150 files, 3,014 loads). Counts are string literals.

| Kind | src literals (files) | ports literals (files) | Handled by |
|---|---|---|---|
| absolute label `//pkg:name`, `//pkg` | 26,631 (3,198) | 8,541 (3,046) | label rewrite |
| labels inside longer strings (`$(location //x:y)`, genrule commands) | 52 (35) | 3 (2) | label rewrite, embedded form |
| external label `@repo//...` | 1,361 (1,188) | 3,368 (3,039) | left alone, except repository names that encode a path (below) |
| package-relative label `":x"` | 765 (197) | 101 (32) | never changes: packages move whole |
| root-relative path (`"contrib/expat/lib/expat.h"`, `"sys/contrib/openzfs"`) | 3,416 (155) | 5,948 (3,010) | path rewrite where it is root-relative; in ports almost all are package-relative `plist` paths and stay |
| `-I`, `-isystem`, `-iquote`, `-L` with a root-relative directory | 1,773 (511) | | include-flag rewrite, always root-relative |
| path embedded in a longer string | 493 (89) | 7 (4) | path rewrite (mostly prose, see below) |

By construct: `glob(` 750 calls in 8 files (mostly `build/` and `sys/`, package-relative: unchanged), `exports_files(` 1,238 in 4 files, `genrule(` 424 in 17 files, `$(location|execpath|rootpath)` 604 in 16 files, `includes = [` 161, `-I.` / `-I$(GENDIR)` / `-I$(BINDIR)` 247, `Label(` 5, `repository_ctx` 29 in 3 files (`sys/modules/systree.bzl`, `sys/conf/ksrc.bzl`, `sysroot/repo.bzl`), `/usr/src` or `/usr/obj` in strings 404 in 5 files (install paths in the world rules, not source paths: unchanged), `package_group` 0, `visibility` with a package label 2.

### What the importer rewrites

A scan of the whole src tree with the generated map (11 seconds), counting only files that would be imported:

| Rewrite | Count |
|---|---|
| labels mapped to the new package (`//lib/libc:libc.so.7` to `//pkgs/libc/libc:libc.so.7`) | 22,606 |
| `-I`/`-isystem`/`-L` directories mapped | 1,175 |
| other root-relative paths mapped (existence-checked, below) | 1,510 |
| paths that look root-relative but exist relative to the package, so were kept | 760 |
| references to left-behind packages (excluded); the prune step removed some in 22 files | 560 |
| references to unmapped paths | 4 |

The rules, all in `monoimport.py` and all mechanical:

1. Only string literals outside comments and outside triple-quoted docstrings are touched.
2. A whole-string label `//pkg:name` has its package mapped by the path map. A label inside a longer string (`$(location //x:y)`) likewise. `//conditions:*`, `//visibility:*` and `@repo//` labels are left alone.
3. A path in an `-I`, `-isystem`, `-iquote` or `-L` flag, or after `$(GENDIR)/` or `$(BINDIR)/`, starts at the repository root by definition and is mapped.
4. Any other string token starting with a top-level directory of the source (`contrib/...`, `sys/...`, `lib/...`) is ambiguous: `srcs = ["lib/x.c"]` inside `bin/foo` is a file of the package. The importer checks the **source tree**: if the path exists relative to the BUILD file's directory it is package-relative and kept (760 cases), else if it exists at the root it is root-relative and mapped.
5. Calls to rules the monorepo replaces are dropped with their `load` symbols (`drop_calls` in the slice). Slice 1 drops `nix_package` and `fs_image`, because the legacy `nix/` directory is not imported yet; when it is (`build/nix/world/`), its labels are rewritten by rule 2 and nothing needs dropping.
6. A dependency on an excluded package, when it is a list element on a line of its own, is removed with its line (`prune_excluded_labels`); one that is not is rewritten to `//:pruned-excluded-dependency`, which fails loudly, and counted. The 13 such cases in src are reported by every scan.
7. The member lists of `build/world_members.bzl` are filtered to the packages the slice imported and mapped: slice 1 keeps 1 of 3,125 members.

### What a string scan cannot see (hand-written commits)

These are classes of path knowledge the importer does not guess, found by the scan:

- **Repository rules that build paths from components**: `ws.get_child("sys", "sys", "param.h")` in `sysroot/repo.bzl` (and `COPYRIGHT`, `share/examples/etc/bsd-style-copyright`), plus the 3,919 source paths in `sysroot/manifest.txt`, `ksrc.bzl` and `systree.bzl`. The manifest is a data file; a `tsv-path-column` transform (map column 2 or 3 of a table) is the mechanical answer and is the first thing the hermetic-sysroot slice adds to the importer. The `.bzl` repo rules are edited by hand in that slice.
- **Logic over package names**: `world.bzl` compares `pkg == "sys"` and `pkg.startswith("sys/modules/")`. The second is a path literal and was mapped to `drivers/native/`; the first is a bare name and was not. Slice 1 does not stage kernel members, so this is left for the kernel slice, which edits `world.bzl` by hand.
- **Names derived from a path**: every converted port refers to its distfile as `@ports_hub//:sysutils_filemon_src` (3,016 references). Correction of the earlier claim that these are rewritten: the hub key is derived from the *origin* (`category/port` with `/-.+` replaced by `_`), not from a path, so the references stay as they are and the hub keeps working. What does depend on the new path is the ports index: the importer's `json_index` transform adds `pkg` (the monorepo package) to each entry of `bazel/ports_index.json` and maps its label fields, and writes `build/ports/origins.bzl` (`ORIGIN_PKG`, origin to package) for the nix macros, whose data tables (`nix/tables*`, the `labels_only` slice option) keep origin names. `extensions.bzl` and `nix_port.bzl` use `pkg` / `ORIGIN_PKG` (hand-written edits).
- **MODULE.bazel**: `use_repo_rule(...)` of `ksys`, `systree`, `freebsd_sysroot` with `//sys/conf:ksrc.bzl` etc. The root `MODULE.bazel` is hand-written and takes those lines in the slice that needs them, with the labels from `map`.
- **Generated files** (`nix/comp_*.bzl`, ports `BUILD.bazel` generated by `mk2bazel`): imported as they are, with labels rewritten; not regenerated.
- **Prose**: comments and docstrings still say `bin/ls`. Left; not worth a transform.

### References to left-behind code

Of the 560 references from imported files to excluded packages, almost all are in the legacy `nix/` component lists (which name every member) and in `build/` member lists, both filtered or regenerated per slice. The real code dependencies are few: `libwrap` used by `inetd`, `rpcbind`, `bsnmpd` and `opensm` (14), `libexec/tftpd` (3), the ipf tools and `ypldap` pointing at themselves, and `contrib/ntp`/`contrib/wpa` from the leaf packages that are themselves excluded. They need a decision per consumer (drop the optional feature, or keep tcp_wrappers); the importer reports them and does not choose.

## Moving the build infrastructure

| From (src or ports) | To | Notes |
|---|---|---|
| `build/world.bzl`, `build/lib.bzl`, `build/world_members.bzl`, `build/BUILD.bazel` | `build/` (same names) | slice 1. `BUILD.bazel` of src's root, which instantiates `//:world`, is replaced by a hand-written target in the monorepo root `BUILD.bazel` (it only differs by the member lists). |
| `build/atf_test.bzl`, `ltest.bzl`, `snmp.bzl`, `check-world.sh`, `build/cache/*` | `build/` (same names) | with the slices that use them |
| `sysroot/` | `build/sysroot/` | **conflicts** with the hand-written `build/sysroot/{BUILD.bazel,abi.bzl}`, a smaller port of the same idea (`hermetic` default off, an ABI fingerprint over the KBI targets). The hermetic-sysroot slice replaces it with a hand-written commit that merges `abi_fingerprint` into the imported package; the importer will refuse until then. |
| `toolchain/` | `build/toolchain/` | same: the hand-written `cc_toolchain_config.bzl` says "ported from daemonarchy-src" and lacks `native_cc`, `gen_include` and the installed-subdirectory include paths. Replaced in the same slice. |
| `nix/` (`defs.bzl`, `components.bzl`, `comp_*.bzl`, `install-world.sh`...) | `build/nix/world/` | per-package `nix_package` calls keep working through label rewriting until the unified `nix_pkg` generates them from the package targets. |
| ports `bazel/` (`ports.bzl`, `fetch.bzl`, `extensions.bzl`, `driver`, `recipes`, `golock`, `toolchain.bzl`) | `build/ports/` | the `port` rule is transitional; `upstream_build` replaces it as ports convert |
| ports `nix/` (`nix_port.bzl`, `nixindex.py`, `tables`) | `build/nix/ports/` | |
| `.bazelrc`, `.bazelversion`, `MODULE.bazel`, root `BUILD.bazel`, `AGENTS.md`, docs | not imported | the monorepo has its own; hand-written changes |

## Equivalence check

The claim to prove for every slice: **the files `//:world` stages after the import are the files it staged before, modulo the path map, on amd64 and aarch64.**

1. **Before**: in the source repository at the pinned commit, `bazel build //:world` (or a `//<slice>:world` `obj_stage` with the same members for a slice), and list the staged tree as `sha256<TAB>path` (`find`, `sha256 -q`).
2. **After**: in the monorepo, `bazel build //:world`, same listing.
3. `monoimport.py stagecmp --map build/fetch/freebsd-path-map.json --repo daemonarchy-src --require-same-content BEFORE AFTER`. It maps the package part of every `usr/src/<machine>/<package>/<file>` path of BEFORE by the longest package prefix that maps, then reports files missing after, files extra after, files whose path could not be mapped and files with the same path and a different hash. It exits 0 only when the sets are equal and, with `--require-same-content`, the hashes too.

The build is configured the same on both sides: `--//sysroot:hermetic=false --//sysroot:hermetic_link=false` before (the hermetic sysroot is not imported yet), the monorepo default after.

For ports and for Nix: the unit is the package's `install.list`/plist. Before, `bazel build` of the port's `nix_port` target in daemonarchy-ports yields a plist and an install list; after, the `nix_pkg` of the imported port yields `install.list`. The two file lists are compared modulo the unified `/usr` prefix mapping (`/usr/local/` to `/usr/`), with `stagecmp` run per package on listings of `sha256<TAB>path`; paths are the same, only the prefix differs. That mapping is a table in the ports slices, not part of this one.

A full `//:world` comparison is run once per slice that adds members, and once for the whole import before any PR removes a component from the lists derived from 1.6. Each side builds once; the source side's cache entries cannot serve the monorepo side because labels and paths are part of the action keys.

## Large files and the push

**Largest files** (tracked, among the imported ones): `third_party/libecc/src/wycheproof_tests/libecc_wycheproof_tests.h` 49.4 MB, `pkgs/kernel/core/contrib/openzfs/tests/.../zpool_create/draidcfg.gz` 21.7 MB, `pkgs/kernel/core/dev/qlnx/qlnxe/reg_addr.h` 16.9 MB, `third_party/libecc/src/examples/sig/rsa/rsa_pkcs1_tests.h` 16.2 MB, `tests/freebsd-tools/tools/locale/etc/final-maps/map.UTF-8` 12.9 MB, `pkgs/toolchain/llvm-project/libc/src/__support/ryu_long_double_constants.h` 12.5 MB, `pkgs/kernel/core/dev/qlxgbe/ql_fw.c` 11.0 MB, `pkgs/core/share/colldef/zh_CN.GB18030.src` 10.2 MB, `pkgs/misc/sqlite3/sqlite3.c` 9.6 MB, `pkgs/devel/libsamplerate-src/high_qual_coeffs.h` 9.2 MB. In the ports tree the largest is `x11-themes/flat-remix-icon-themes/pkg-plist` at 23.4 MB (unconverted, not imported).

**Nothing reaches GitHub's 100 MB limit; the largest file is 49.4 MB**, just under the 50 MB warning. No file needs Git LFS and none needs a digest fetch for size reasons. The libecc Wycheproof vectors (65 MB in two test headers) and the OpenZFS test data are the candidates to move to `//build/fetch` with SHA-256 digests if the operator wants the repository smaller, since they are only inputs of upstream test suites; that is a choice, not a necessity, and the importer does not do it.

**Push plan.** The snapshot is about 1.4 GB of working tree in about 100,000 files; src's depth-1 pack is 366 MB, so expect a pack in the 350 to 400 MB range for src and under 20 MB for ports, below GitHub's roughly 2 GB push limit but too large and too many files for one request:

- The GitHub git-data API cannot take it: one blob per request (99,000 calls), a tree of 99,000 entries per directory level, and no resume. It is only suitable for the small hand-written commits.
- **Clone-based pushes**: the importer runs on a builder against a local clone of the monorepo, one slice per commit, and the commits are pushed with plain `git push` of a branch. The builders have no push credentials (and must not); the branch is fetched from the builder by an operator-side machine that has them (`git fetch builder:path branch`, or a `git bundle` over ssh) and pushed from there. Each push stays under about 150 MB by cutting the import into slices of one `third_party/<name>`, one `drivers/native` group, one `pkgs/kernel/core` subdirectory at a time (LLVM 295 MB raw is a push of its own, `pkgs/kernel/core` is five or six).
- Each slice is its own PR to `release/1.7.x` with the importer's commit separate from the hand-written commit that wires it in. GitHub shows only the first 3,000 files of a PR diff; reviewers review the importer (tests, the map, the scan numbers) and the hand-written commit, and spot-check the output with `monoimport.py map` and the provenance table, not by reading 38,000 kernel files.
- Order of slices (each leaves `//:world` building and the equality check green): 1 `bin/echo` and the staging rules (done); 2 the hermetic sysroot, the toolchain and `include/` with the manifest transform; 3 `lib/libc` and its dependencies, then the rest of `lib/` and `bin/`, `sbin/`; 4 `usr.bin/`, `usr.sbin/`, `libexec/`; 5 `third_party/` per upstream; 6 `pkgs/kernel/core`, `drivers/native`; 7 `tests/`; 8 the converted ports by domain.

## Slice 1: `bin/echo` and the `//:world` staging rules

The smallest slice that exercises every mechanism: a source package with a root-relative label, a dropped call, a make file exclusion, the member list filter, provenance and a build whose output is compared. It does not bring a toolchain: the monorepo's existing hand-written C toolchain (host headers and libraries) builds it, and the baseline is built the same way (`--//sysroot:hermetic=false --//sysroot:hermetic_link=false`), so what is compared is what the import changed.

Imported (importer output): `pkgs/core/echo/{BUILD.bazel,echo.c,echo.1}` (from `bin/echo`; its `tests/` is skipped by the slice, its `Makefile` excluded, `nix_package` and `fs_image` dropped), `build/{BUILD.bazel,world.bzl,lib.bzl}`, `build/world_members.bzl` filtered to `//pkgs/core/echo:echo`, and the provenance table. Hand-written: the `//:world` target in the root `BUILD.bazel`, the test target and this note.

Result, amd64 (FreeBSD 16.0-CURRENT, 24 CPUs) and aarch64 (FreeBSD VM):

```text
$ monoimport.py stagecmp --map build/fetch/freebsd-path-map.json --repo daemonarchy-src --require-same-content BEFORE AFTER      # amd64
before: 1 files, after: 1 files
missing after import: 0, extra after import: 0, unmapped before-paths: 0
same path, different content hash: 0
FILE SETS EQUAL modulo the path map

  87cab0352bbf08ebf427900095daa8fa587584510a9d75a649f5e52ddcbe1be5  world/usr/src/amd64.amd64/bin/echo/echo          (src)
  87cab0352bbf08ebf427900095daa8fa587584510a9d75a649f5e52ddcbe1be5  world/usr/src/amd64.amd64/pkgs/core/echo/echo    (monorepo)

  a04975ad479cff379b675f783fc4c6600b9cb40ca402be90fdbb8ae23137d14e  world/usr/src/arm64.aarch64/bin/echo/echo        (src)
  a04975ad479cff379b675f783fc4c6600b9cb40ca402be90fdbb8ae23137d14e  world/usr/src/arm64.aarch64/pkgs/core/echo/echo  (monorepo)
```

The staged binaries are byte-identical on both CPUs. A file list of one file is a weak test of set equality; what the slice proves is that the mapping, the rewriting, the filtered member list and the `obj_stage` rule work end to end, and that the staged path is the mapped path. Set equality over thousands of files is what slices 3 and 4 add.

## Slice 2: the hermetic sysroot, the toolchain and what they load

Imported (importer output, slices `sysroot`, `libc`, `sysroot-deps`): `sysroot/` and `toolchain/` to `build/sysroot` and `build/toolchain`; `include/`; the packages whose generators make the sysroot's generated headers (`usr.bin/rpcgen`, `lib/libmagic`, `lib/ncurses/tinfo`, `contrib/file`, `contrib/ncurses`, `crypto/krb5`, `krb5/{include,lib/*,util/*}`); the **3,848 header sources named by `sysroot/manifest.txt`**, selected from the table itself (`tsv_paths` in the slice) and the table's source column rewritten (`rewrite_tsv`); `lib/libc` (the sysroot BUILD file loads `lib/libc/libc.bzl`, so the package has to exist; it is the whole package without its tests, which load `build/ltest.bzl` and `lib/libc++`); the `.bzl` files the sysroot packages load (`krb5/mit.bzl`, `lib/libz`). 8,900 files in all.

Hand-written, in separate commits: the hand-written `build/sysroot/BUILD.bazel` and `build/toolchain/*` (smaller ports of the same files) are removed in favour of the originals; the ABI fingerprint moves to `//build/abi` (its two uses in `build/tests` follow); `build/sysroot/repo.bzl` builds three paths from components (`ws.get_child("sys", "sys", "param.h")`, `COPYRIGHT`, the copyright template) that no string scan sees, edited to the mapped paths; `MODULE.bazel` declares `freebsd_sysroot` with the mapped `extras`; `.bazelrc` sets `--//build/sysroot:hermetic_link=false` until `lib/libc` is built hermetically (the imported default is on).

Findings that changed the importer while doing this slice (each has a test):

1. **Collisions across slices.** Stripping legacy install directories made `bin/tests`, `lib/tests`, ... all land on `pkgs/core/tests`, and `krb5/BUILD.bazel` landed on the same file as `krb5/lib/krb5/BUILD.bazel`; the second import silently overwrote the first. The importer now refuses a destination another source path already owns, `scan` reports destination collisions over the whole tree (none left), `krb5` keeps its layout and the per-directory `tests` directories go to `tests/freebsd/legacy/<dir>`.
2. **Strings with escapes.** A genrule command containing `\"` was skipped whole, leaving `$(location //lib/libmagic:config.h)` pointing at the old label while `srcs` was mapped. Labels and paths are now rewritten in such strings; the match characters cannot contain a backslash.
3. **The manifest names headers of non-target architectures and of left-behind components** (`sys/arm/include`, `sys/i386/include`, `lib/msun/arm`, sendmail's `libmilter`, `tcpd.h`: 57 rows). The rows are dropped; the sysroot stages 16 headers fewer on amd64 and 44 fewer on arm64.
4. **`@freebsd_sysroot//:tree/<path>`** labels embed a source path; they are mapped.
5. Slices that import part of what a later slice imports share files: removal of a file no longer produced is skipped when another slice's provenance lists it.

Result, `bazel build //:world` with hermetic headers on in both trees (`-nostdinc` in the compile action of both; the sysroot's generators, `rpcgen` among them, were built by the imported toolchain, 74 actions on amd64, 71 on aarch64):

```text
amd64:   87cab0352bbf08ebf427900095daa8fa587584510a9d75a649f5e52ddcbe1be5  bin/echo/echo (src) == pkgs/core/echo/echo (monorepo)
aarch64: a04975ad479cff379b675f783fc4c6600b9cb40ca402be90fdbb8ae23137d14e  bin/echo/echo (src) == pkgs/core/echo/echo (monorepo)
stagecmp: FILE SETS EQUAL modulo the path map (both CPUs)
```

The stronger check for this slice is the staged include tree. Comparing the `freebsd_sysroot` repository of the source tree and of the monorepo, file by file with SHA-256: amd64 3,742 files in the source, 3,726 in the monorepo; arm64 3,750 and 3,706; **no file of the monorepo's tree differs from or is missing in the source's, and the only files missing are the dropped rows** (finding 3). The listings of both CPUs are in `verification/mono-import/sysroot-*`.

Not exercised: `--//build/sysroot:hermetic_link` (needs `lib/libc` and `lib/csu` built here, slice 3), `--//build/sysroot:native_cc` (needs the in-tree clang and lld, which are in the `usr.bin/clang` and `lib/clang` slice): both labels exist and dangle until then.

### The 13 references to left-behind packages, decided per consumer

| Consumer | References | Decision |
|---|---|---|
| `nix/comp_{bin,hand,lib,libexec,sbin,stand,usr_bin,usr_sbin}.bzl` (legacy Nix component lists, nine files) | rmail, boot1/loader, libmilter and libwrap, sendmail tools and tcpd and tftpd, ipf, stand, telnet and vacation, bsdinstall and ntp and wpa and pkg and ppp and sendmail | Not edited by hand. They are lists of labels like the world members; the `nix/` slice filters them with the member-list filter (`filter_member_lists`, extended to the `comp_*.bzl` lists), so labels of excluded packages disappear. |
| `secure/usr.sbin/sshd`, `secure/libexec/sshd-session`, `usr.sbin/ypserv` | `lib/libwrap` (tcp_wrappers) | The dependency and its `-DLIBWRAP` define are removed in the hand-written commit of the slice that imports them. `hosts.allow` is no longer honoured by sshd and ypserv; `sshd_config` `AllowUsers`/`Match` and the packet filter are the access controls. (`inetd`, `rpcbind`, `bsnmpd` and `opensm` list it as a plain dependency and are pruned by the importer.) |
| `share/sendmail` | `contrib/sendmail` | Excluded with sendmail. |
| `usr.sbin/efibootmgr`, `lib/libefivar`, `usr.sbin/efivar` | `stand/efi/include`, `stand/efi/libefi` | These userland EFI variable tools stay. The two directories they compile from are the exception to the `stand/` exclusion (the map's `except` list) and go to `pkgs/boot/efi/{include,libefi}`; the loader itself is not imported (BOOT-001). |

## Slice nix and the world wiring (glue for every slice)

Importer output (slice `nix`): `nix/` of daemonarchy-src goes to `build/nix/world` (the path map's existing rule; the unified `nix_pkg` and `nix_system_index` stay in `build/nix`). `nix/check-nix.sh` and `nix/gen-components.py` are not imported: the first is replaced below, the second reads Makefiles of the old tree. The 14 `comp_*.bzl` lists are filtered by the importer, not edited: a new slice key `filter_component_lists` (`monoimport.filter_component_text`, tested) keeps a component entry only when every label it names is an imported package, maps the labels, and keeps the entry's `dir` as written, because `dir` is the component's identity (pname `bin-cat`) and must not move with the layout. Counts at the pinned commit with slices echo, sysroot and the two slice-3 closures imported: 35 entries kept, 55 dropped because their package is left behind (excluded by the path map), 1,136 dropped because the package is not imported yet. The slice is idempotent: **run it again after another slice lands** and the entries of the newly imported packages appear.

Hand-written, separate commits:

- `build/gen_world_members.lua` writes `build/world_members.bzl` from `bazel query` over `//...` (kinds `cc_binary`, `kmod_rule`, `kernel_build`, minus `build/world_exclusions.txt`; the CPU split comes from `target_compatible_with`). It holds no package path, so it follows whatever layout the tree has; no `make -V`. While packages of the tree do not load (slices still landing) it refuses to write and exits 2, because the result would drop their members.
- `build/gen_world_members.lua --check` runs it with `--check`: exit 1 when a native target is neither a member nor named, with a reason, in `build/world_exclusions.txt` (a slice landed a package nobody wired), or a member no longer exists; exit 2 when it matches only the packages that load. The exclusion list holds the old build-time generator patterns, rewritten to the mapped labels.
- `build/world.bzl` (obj_stage) stages by the member's own package path as before (`<name>/usr/src/<machine>/<package>/<file>`; slice 1's stage comparison maps it back); the kernel packages (`pkgs/kernel/core`) and the module prefixes (`drivers/native/`, `drivers/linux/`) became attributes with those defaults instead of the old `sys` and `sys/modules` strings in code. `build/world.bzl` and `build/BUILD.bazel` are hand-owned from here and were removed from the `echo` slice (selection and provenance), so a re-import does not overwrite them.
- `nixtool check` (`build/tools/check.cc`) replaces `check-nix.sh`: every package that owns world members must have a component in `build/nix/world/comp_*.bzl`, looking the package up under the directory it was imported from.

Measured on amd64 (FreeBSD builder, Bazel 9.3.3, fresh output root), main at `0427336e` plus this change: `bazel build //:world` stages `world/usr/src/amd64.amd64/pkgs/core/echo/echo` with SHA-256 `87cab035...e5` (identical to slice 1); `//build/nix/world:bin_echo` builds; `build/gen_world_members.lua --check` reports 33 native targets in packages that already load and are not in `//:world` (flua, libc.so.7, the MIT krb5 libraries, libz, libmagic, rpcgen and others: other slices landed them but `world_members.bzl` still lists only echo) and 17 packages that do not load yet (third_party and `pkgs/kernel/core` parts whose `.bzl` or dependencies are not imported). Regenerating the lists now would add members whose dependencies are missing and break `//:world`, so the list is left alone until the tree loads; the check says so. `build/check_nix.py` exits 0 for the one listed member; `nix/check-nix.sh` exited 1 on the old main (sys/modules, tools and clang directories without a component) and that gap list returns when the kernel and tools slices are in.

The component identity that makes cache and Nix keys independent of the layout is proposed, not implemented, in [component-identity-namespace.md](component-identity-namespace.md).

## Slice 3: third-party, support and `lib/`

Part A (#688, #689) imported the `third_party/` closure (16,244 files) and the support closure (`sys`, `include`, `tools`, `krb5`, `secure`). Part B imports all of `lib/` (4,680 selected files, 2,846 written beyond earlier slices), the helper rules the imported packages load (`s3-build`: `build/ltest.bzl`, `build/atf_test.bzl`, `cddl/zfs.bzl`, `secure/ssh.bzl`, libcrypto and kernel `.bzl` files) and the package files for them. World members are no longer filtered by the importer: `build/gen_world_members.lua` generates `build/world_members.bzl` from `bazel query` (run with `--allow-partial` while later slices are landing) and `build/world_exclusions.txt` names the members whose slices have not landed.

### Importer fixes found by building the 749 members

Every one has a test in `build/tests/test_monoimport.py`.

- A re-run of a closure-list slice treated its own provenance as another slice's and skipped its files.
- A label cut by a format directive (`"//sys/%s/include:x"`) lost the slash after its package prefix.
- A flag naming a top directory alone (`-Isys`) was not mapped (needed two path components).
- `netbsd_dir = "..."` and `_NB + "..."` values are relative to `contrib/netbsd-tests`: paths are kept, labels inside are mapped.
- A quoted C `#include "../../sys/<arch>/include/minidump.h"` that climbs to a moved file is rewritten (provenance records the hash of the rewritten file and the blob of the original).
- A package-relative path that climbs out of the package (`includes = ["../../../contrib/libxo/libxo"]`) is rewritten to reach the moved place.
- `strip_include_prefix = "/sys"` is mapped to the new kernel directory (the importer rewrote labels but not this attribute).
- The arch exclusion no longer drops `sys/<arch>/include` (`lib/libkvm` reads every minidump format), compiler-rt's `builtins/i386` (shared by amd64) or `lib/libpmc/pmu-events/arch/arm64/arm` (a vendor directory, not the 32-bit arm port).

### Hand-written changes the importer cannot make

`pkgs/libc/libc/libc.bzl` tested the owner of a linker input by the old tree names (`//lib/`, `//secure/`, `//crypto/`); it tests `//pkgs/` and `//third_party/`. `pkgs/kernel/linuxabi/BUILD.bazel` gained the `hdrs` filegroup and a `compat_linux` library that presents the Linux ABI headers as `<compat/linux/...>`, and `pkgs/libc/libsysdecode/BUILD.bazel` uses it and stages the same layout for `mklinuxtables`. `pkgs/boot/efi/libefi` exports only `efichar.c` (the loader library stays behind with `stand/`). `.bazelrc` allows empty globs until the later slices land. With `lib/` in, the slice 4 block of `build/world_exclusions.txt` was deleted and slice 4's `pkgs/kernel/core/**/BUILD.bazel` files use `strip_include_prefix = "/kernel/core"`. `libifconfig`'s table generators run `flua` with a `SRCTOP` that holds `tools/lua/template.lua` (the old `tools/` is `tests/freebsd-tools/`). Nine slice 4 programs do not build yet and are excluded with their cause in `build/world_exclusions.txt`: `bhyve`, `bhyveload` and `opensm` (compile errors against the imported headers), `kdump` (needs the `compat_linux` include for `<amd64/linux/linux.h>`), `wlanstat` (`../../sys/net80211/...` climbs out of its package), `bsnmpd` (`tcpd.h`: tcp_wrappers is not part of 1.7), `fstyp` (`geli.c` needs `crypto/sha2` headers), and the `rijndael` test00 and `prtblknos` programs (sources not in the closure). `pkgs/archivers/c-blosc2` (a port from main) does not load; `check-world.sh` reports it.

### Equivalence

Built with `//:world` in the monorepo and `//echo_world:world` (same members, old labels) in the source tree, `--//sysroot:hermetic_link=false`, on both CPUs. File sets of the lib members are equal modulo the path map (amd64 753, aarch64 750); on the merged tree (1,501 members) every baseline file is present and 758 files have no baseline (slice 4 and kernel members, which the source tree builds under other labels). The binaries embed source paths (`__FILE__` in `assert`, `bazel-out/.../bin/<package>/<generated file>`), which are longer in the new layout, so strings and absolute addresses move and byte-identical hashes are not possible for most ELF files. `verification/mono-import/` has the listings, and the check `stagecmp` makes is extended for the remainder: for every pair whose hash differs, the section table (name, type, flags), the dynamic section, the dynamic symbols, the path-like strings after mapping and the disassembly of `.text` (with addresses, branch targets and rip-relative displacements neutralised) must be equal. The residual pairs are listed in the evidence.

### Nix components for every world member (2026-12-21)

- Slice `nix` was re-run against the taxonomy layout: `filter_component_lists` entries take `taxonomy_map` (`build/fetch/taxonomy-map.tsv`), so the component lists name `//pkgs/<category>/<name>` labels (the path map still yields the pre-rename component; `rename_taxonomy.translate_label` finishes it). 1,011 hand-kept components stay, 42 are left behind, 173 wait for their package.
- `nixtool gen-components` (`build/tools/check.cc`) writes `build/nix/world/comp_generated.bzl`: one component for every package that owns world members and has no hand-kept entry (958 at this writing, 946 of them kernel modules), the install layout taken from the rule kind found by `bazel query` (`kmod_rule` to `boot/modules`, `kernel_link` to `boot/kernel`, `cc_binary` to `usr/bin`, a shared object to `usr/lib`). A new Bazel component therefore needs no hand-written entry; a hand entry (man pages, links, renames) in another `comp_*.bzl` wins. `nixtool check` (`build/tools/check.cc`) fails when a member package has neither. `build/nix/world/BUILD.bazel` is hand-owned from here (dropped from slice `nix`).
- The jail sandbox needs the Nix 2.37 source build of the trial (`nix-freebsd-trial-20261217.md`, installed under the trial prefix with `LD_LIBRARY_PATH` of its `lib` and boost, and the `nixbld` build user): the stock `pkg` Nix 2.32.4 answers `sandboxing builds is not supported on this platform` for every derivation that is not already in the store. The earlier "jail builds" of bin_cat, chmod, ls, sh and env on the first host were store hits, not sandbox builds; the sandbox-less builds are marked as such in the evidence.

## Not done (as of slice 3, 2026-12-21; superseded)

The list below is the state when slice 3 landed. Slices 3 to 6 (`lib/`, `usr.bin`, `usr.sbin`, `libexec`, `third_party/`, kernel, LLVM, krb5, ports and Nix lists) have since landed; see [import status](monorepo-import-status.md) and the closure status for what is left.

- Slices 1 and 2 are imported. `usr.bin`, `usr.sbin`, `libexec`, the rest of `lib/`, `bin/` and `sbin/`, `third_party/`, the kernel, ports and Nix lists, and the full-`//:world` comparison are not.
- Nothing was linked against the staged libc, and nothing was built with the in-tree compiler (`hermetic_link` and `native_cc` stay off).
- Ports: the map exists, no port was imported; the `@ports_hub//:..._src` rewrite, the generated-header change and the `/usr/local` to `/usr` plist comparison are designed here and not implemented.
- The 13 unremovable references to left-behind packages and the real consumers of `libwrap`, `tftpd`, `ipf` need per-consumer decisions.
- The exclusions beyond the operator's original list (ntp, wpa, unbound, `libsm*`, `libtelnet`, `usr.bin/tftp`), the `third_party/` directory, tests staying with their package and the lineage deviation are decided (operator, 2026-12-20).
- AGENTS.md: changes land on `main` first and are cherry-picked with `-x` onto `release/1.7.x`.

## Slice 4: `usr.bin`, `usr.sbin`, `libexec` and `secure/{usr.bin,usr.sbin,libexec}`

Imported (importer output, slices `s4-usr` and `s4-support`, daemonarchy-src 13cef3b59364): 5,320 files of the packages (to `pkgs/<domain>/`), and 3,475 files of vendored contrib, crypto, kernel headers and the rule files the packages load (to `third_party/`, `pkgs/kernel/core/`, `build/`). `usr.bin/clang` is skipped (LLVM is a later slice), `contrib/llvm-project` is dropped from the closure. The support closure is `bazel query kind("source file", deps(...))` over the 600 members of these directories on the pinned commit (`build/fetch/slices/s4-support.files`), minus what slice 3 already imported, plus the BUILD file of every package in the closure, plus the packages the imported BUILD files name that no member pulls in (`contrib/libxo/{xohtml,xolint}`, `secure/ssh.bzl`, `secure/caroot`).

Path map (`genpathmap.py`, regenerated): in-tree copies are kept where no port is converted yet, so `tcpdump`, `ntp` and `wpa` (wpa_supplicant) stay, as do `contrib/{sqlite3,nvi,dma,tcsh}` and their packages; the ntp and wpa exclusions of the first slices are removed. Where a port is converted and wins, the in-tree copy is excluded: `usr.sbin/unbound`, `usr.sbin/wpa/hostapd{,_cli}`, `usr.bin/ftp` and `contrib/tnftp`, `usr.bin/wg`, `usr.sbin/smart` and `contrib/smart`.

Hand-written: `sshd`, `sshd-session`, `ypserv` lose `libwrap` and `-DLIBWRAP` / `-DTCP_WRAPPER` as decided. `inetd` and `rpcbind` carried `-DLIBWRAP` as well and would no longer link without `libwrap`, so the macro is removed there too (same decision, found by reading the pruned dependency).

**`//:world` is not extended in this PR.** The members of these directories link against `lib/` packages (`pkgs/libs/*`, `pkgs/core/lib*`) that slice 3B/3C import; until then `build/world_members.bzl` is left alone (`s4-usr.json` has no `filter_member_lists`), and a follow-up re-run adds the members. `//:world` and `//build/tests:monoimport_test` pass unchanged on amd64 (the test needs a `python3` on the test PATH on the build host: without it the known `exec: python3: not found` failure appears, an environment matter, not a regression).

Not done: the stagecmp equivalence for these packages on amd64 and aarch64 (nothing of the slice is staged yet), and any build of the imported packages. Missing `load` targets that later slices bring: `pkgs/kernel/core/conf:kernel.bzl`, `pkgs/toolchain/libc++:cxx.bzl`, `pkgs/devel/libarchive:prog.bzl`, `pkgs/security/libcrypto:libcrypto.bzl`, `pkgs/filesystems:zfs.bzl`.

## Slice s6-llvm: the LLVM toolchain (`usr.bin/clang`, `lib/clang`, `lib/libclang_rt`)

Imported (importer output, slice `s6-llvm`, daemonarchy-src 13cef3b59364): 452 files. The closure of the 40 program packages of `usr.bin/clang` (bugpoint, clang, clang-format, clang-scan-deps, llc, ld.lld, lldb, lldb-server, lli, 36 `llvm-*` tools and opt) was taken with `bazel query 'kind("source file", deps(//usr.bin/clang/... + //lib/clang/... + //lib/libclang_rt/...))'` on the source tree (16,762 files); 16,310 of them were already in the monorepo from slices 2 to 5, so what is new is the 40 package directories under `pkgs/toolchain/clang-dev`, `pkgs/toolchain/clang-dev/toolchain` and 399 LLVM sources (the `clang` driver, `clang-format`, `clang-scan-deps`, the cuda and openmp wrapper headers, a few compiler-rt and ASan files). **LLVM is not fetched by digest**: the in-tree closure is 13,500 files and was imported unpacked by slice 3 already, so the `SOURCE.json` reference form of the super-source architecture is not needed for it (the FreeBSD-specific files, `freebsd_cc_version.h`, the generated-source lists and every BUILD file are in tree).

Path map: slices 2 to 5 predate the taxonomy rename and the importer was mapping `lib/clang`, `lib/libclang_rt`, `lib/liblua`, `libexec/rtld-elf` and the unclassified part of `usr.bin/clang` to the old `pkgs/core/` domain. `genpathmap.py` now lists them in `LEGACY_FALLBACK_MOVED` (placed by the taxonomy map) and gives `usr.bin/clang/` the destination `pkgs/toolchain/clang-dev/` for what no package rule covers; the test checks the committed map against every provenance row of those directories.

`//:world` gains 39 members (every `usr.bin/clang` program, the `lldb` tools); no member is removed. `build/gen_world_members.lua --allow-partial` was needed on the builder because `pkgs/archivers/c-blosc2` does not load on main (a duplicated `//:pruned-excluded-dependency`), unrelated to this slice.

Equivalence (same 49 members built from `//usr.bin/clang`, `//lib/clang`, `//lib/libclang_rt` in the source tree and from their `pkgs/toolchain` labels in the monorepo, staged with `obj_stage`, both with hermetic headers and hermetic link, listings in `verification/mono-import/slice6-*`):

```text
stagecmp amd64:   before 49 files, after 49 files; missing 0, extra 0, unmapped 0; every hash differs
stagecmp aarch64: before 49 files, after 49 files; missing 0, extra 0, unmapped 0; every hash differs
```

Every binary embeds source paths (`__FILE__`, assertion strings, DWARF-free path tables), which are longer in the new layout, so no hash can be equal. For each pair the section table, dynamic section, dynamic symbols and the path-like strings (after mapping the old paths) and the disassembly of `.text` (branch targets, rip-relative, adrp/adr and ldr/str offsets masked) were compared:

```text
amd64:   49 of 49 pairs equal modulo embedded paths
aarch64: 49 of 49 pairs equal modulo embedded paths
```

Residual differences: the `.text` of an aarch64 object holds `adrp`/`ldr` pairs whose low 12 bits are the address of a string or GOT slot; when a section moves by a few bytes one layout has offset 0 (printed `[xN]`) and the other a non-zero offset (printed `[xN, #imm]`). The comparison treats the two as equal; instruction counts and mnemonics are equal in every pair.

Tests: `//build/tests:genpathmap_test`, `monoimport_test`, `taxonomy_test` and the rest of `//build/tests:all` pass on amd64 except `gen_world_members_test` (its runfiles lack `build/world_exclusions.txt`) and `unified_pipeline_test` (`python3` is not on the PATH of its Nix staging actions on the builder, exit 127); both failures are environmental and not in files this slice touches (not re-run on a pristine main). `build/gen_world_members.lua --check --check --bazel`: 2,515 members, complete.

## Slice krb5: the rest of krb5, `secure/lib/libcrypto` engines, modules and manual pages

Imported (importer output, slice `s6-krb5-secure`, daemonarchy-src 13cef3b59364): 931 files of `krb5/` (servers `krb5kdc`, `kadmind`, `kprop*`; clients `kinit`, `klist`, `kadmin`, `ktutil`, `kvno` and the rest; `kdb5_util`; the sample client and server programs; the audit, k5tls, db2, otp, pkinit, spake and test plugins; `libkdb5`, `libkadm5srv_mit`, `libkrad`, `libverto`), `secure/lib/libcrypto` engines, `legacy` module and man pages, `secure/tests`, and the 39 files of `crypto/openssl` and `tests/` that their targets read. Kerberos is an optional component: nothing here is added to a default set or a profile manifest.

Left behind, recorded as path-map exclusions: `kerberos5/` and `crypto/heimdal` (Heimdal; MIT krb5 is the one Kerberos), and `secure/lib/libpkgecc` with `crypto/libecc` (built only for pkg(8), which 1.7 drops). `crypto/openssh` and the rest of `crypto/openssl` (documentation, tests, demos, fuzzers) are not read by any target and stay out.

Equivalence, amd64: `bazel build` of the krb5, libcrypto, openssl-src and secure-test targets here, and of `//krb5/...`, `//secure/lib/libcrypto/...` and `//secure/tests/...` in daemonarchy-src with `--//sysroot:hermetic=false --//sysroot:hermetic_link=false`; the ELF outputs of both are listed as `sha256<TAB>path` (`verification/mono-import/slice-krb5-amd64-{before,after}.tsv`). `stagecmp --require-same-content`: 46 files each side, nothing missing or extra, 0 unmapped paths; 21 files have identical hashes, 25 differ, and `elfcmp.py` shows all 25 differ only in embedded source paths (sections, dynamic section, dynamic symbols and strings equal after mapping, 0 other). The aarch64-only objects of libcrypto do not build on amd64, as before.

aarch64 (same targets, built on an aarch64 VM, no remote cache; `verification/mono-import/slice-krb5-aarch64-*`): 45 ELF files each side, none missing or extra, 0 unmapped paths, every hash different. `elfcmp.py` (raw output in `slice-krb5-aarch64-elfcmp.txt`) finds 38 files that differ only in embedded paths and 7 it reports as `code` differences: `libkrb5`, `libgssapi_krb5`, `libcom_err`, `libcrypto`, `krb5kdc`, `kdb5_util`, `db2`. For those 7 the `.text` disassemblies (`objdump -d`, same tool both sides) have equal instruction counts. With all numeric operands masked, `libcom_err` is identical and the others differ at 4, 2, 45, 20, 2 and 3 instructions (`slice-krb5-aarch64-code-diff-sites.txt` lists every distinct pair): `adrp`+`add` against `nop`+`adr`, and `ldr`/`str` with a zero against a non-zero offset. Instructions whose unmasked text differs are all branches, `adrp`/`add`, loads and stores, plus one `nop` (`slice-krb5-aarch64-code-diff-mnemonics.txt`). That is consistent with a shifted layout. To test it, both trees were rebuilt on one aarch64 node with `--copt=-ffile-prefix-map` rules that give every source and generated-file path the same canonical string on both sides (arguments in `slice-krb5-aarch64-equalpath/srcargs.txt` and `monoargs.txt`). This comparison did not use `elfcmp.py`; every number below comes from the tool named, and raw output is under `verification/mono-import/slice-krb5-aarch64-equalpath/`. `objdump -d` of `.text` (`cls.py`, `imm.py`): 0 masked and 0 unmasked differing instructions in all 7 files (`objdump-*.txt`). `sha256` after `strip --strip-all` on a copy: each of the 7 pairs is identical (`sha256-stripped.txt`). `sha256` and size of the unstripped files: all 7 differ, by 400 to 704 bytes (`sha256-unstripped.txt`). `readelf -SW` and `readelf -sW` (`sec-diff-*.txt`, `sym-diff-*.txt`): the only difference is `.symtab`/`.strtab`, where the src build has 15 more local `$d` mapping symbols (26 more for `krb5kdc` and `kdb5_util`) with absolute section index (`dsym-counts.txt`). Cause, found by relinking: the compiled objects are byte-identical on both sides, and the link command lines differ only in paths and in `--sysroot=.../build/sysroot/libs`, which the monorepo link passes (hermetic link) and the src side does not, because it was built with `--//sysroot:hermetic_link=false` to use the host libraries. Re-running the monorepo `libcom_err` link command with that `--sysroot` reproduces the monorepo file byte for byte, and without it reproduces the src file byte for byte (`relink-experiment.txt`). So the extra symbols depend on which libraries the link reads (host or hermetic sysroot); which input object contributes them was not identified. Neither link line has a strip or discard flag. Neither side is wrong: it is the hermetic versus host link input, and the stripped output is identical. The 7 differences are therefore layout effects of path length, shown by an equal-path rebuild, and the only residual is the hermetic-link symbol table.

## Recipe lessons for `upstream_build` imports

- **cmake ignores `CPPFLAGS`.** `build/rules/dep_env.sh` puts the dependency include and library paths in `CPPFLAGS` and `LDFLAGS`, which autotools and meson read but cmake does not. A cmake recipe that needs a header from a dependency root (for example `linux/input.h` from `devel/evdev-proto`) passes `-DCMAKE_C_FLAGS="${CPPFLAGS:-}" -DCMAKE_CXX_FLAGS="${CPPFLAGS:-}"`; `CMAKE_PREFIX_PATH` already covers `find_package`.
- **A tool root gives a tool only its `bin`.** `TOOL_ROOTS` adds `<root>/usr/bin` to `PATH`; the tool's own shared libraries are not on `LD_LIBRARY_PATH`. A build tool that links a library (`hyprwayland-scanner` needs `libpugixml`) needs that library's package listed in `deps`, even though the build does not link it.
- **Dependencies contribute direct roots only.** List the transitive roots a `.pc` file `Requires` (for example `glib`, `freetype`, `fontconfig` behind `cairo` or `pango`).
- **Base zlib has no `zlib.pc`.** `freetype2.pc` and `libpng.pc` require it, so pkg-config based detection quietly turns features off; write a stub `zlib.pc` in the recipe before configuring.
- **Remove libtool `.la` files** from staged roots; their absolute `libdir=/usr/lib` breaks dependents.
- **Nested `.gitignore` files** inside an unpacked source tree hide files from git; use `git add -f` and check `git status --short --ignored pkgs`.

### Jail builds are hermetic

Every jail `nix-build` of a component passes `--option substituters ""` (with `--option sandbox true --option build-users-group nixbld`).
The build then asks no binary cache for anything. In the 2026-12-21 amd64 run three components failed only because a
cache.nixos.org lookup timed out; the same derivations built with the substituters off. The `nix-build` kind of farmd
(`system/farmd-cpp/etc/kind.nix-build.example.json`) and the bazel-nix-package skill carry the option.
