# Build environment policy: what comes from the monorepo, what from the host (2026-12-28)

- **Status:** active
- **Scope / notes:** operator decision of 2026-12-28, relaxing the full-hermeticity direction of the 2026-12-26 provenance audit — the tools, libraries and headers a package build may take from the worker, and what we check. Supersedes the "every tool from the monorepo" reading of [release-provenance-audit-20261226](release-provenance-audit-20261226.md) finding 1 and of [hermetic-build-tools](hermetic-build-tools.md); the history in both stays.
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** PR #1209 (hermetic-cc, [hermetic-build-tools](hermetic-build-tools.md)), the kernel exec trace in [release-toolchain-stage0-20261227](release-toolchain-stage0-20261227.md).

## Decision

Making every host tool a monorepo package was the wrong target: it costs a package for `cp`, `sed` and `perl` and buys little. What matters is that the **product** is built from our sources with our libraries, and that a worker's accidental state cannot change it.

## Must come from monorepo packages

- **Build tools that decide the result:** cmake, meson, ninja, gmake, pkgconf, patchelf, python (the interpreter of meson), and the autotools of the recipes that regenerate configure scripts (`upstream_build`, #1225).
- **Libraries and headers that end up in the product** or that a package links: the in-tree libc, libc++, base libraries (`//build/sysroot:libs_upstream`), and every dependency a recipe declares in `deps`. A package that needs libz, openssl or tiff lists it; the worker's copy is not used.
- **The kernel and kernel modules, and everything `cc_*` builds,** with the compiler, linker and tools built from the tree (#1204), after stage 0.

## May come from the host

- **Base utilities:** sh, cp, cat, ls, awk, sed, grep, tar, install, sort, find and the like, from `/bin` and `/usr/bin`.
- **Other ubiquitous or very large tools** that no package provides yet, last on PATH: perl, bison, gperf, aclocal. A recipe that needs one appends `/usr/local/bin` to PATH itself, with a comment; that is a recorded gap, not a goal.
- **The stage-0 compiler** (the worker's `/usr/bin/cc`) that builds clang, lld and the sysroot libraries once, and the worker's kernel headers where stage 0 reads them.
- **Bazel's own genrule shell.**

## What we guard against

Accidental pollution, which was a real bug: `amd64-freebsd` failed `hyprgraphics` because 154 stale files from a 2023 installworld sat in `/usr/include/c++/v1`, and its `/usr/local` held about 3,000 library entries. `hermetic-cc` (the compiler driver of every `upstream_build`) therefore compiles with `-nostdinc -nostdinc++` and the monorepo's headers, links with `--sysroot` and `-rpath-link` into the monorepo's libraries, drops `-I`, `-L` and `-rpath` that name `/usr/local`, `/usr/include`, `/usr/lib` and similar, scrubs `CPATH`, `CPLUS_INCLUDE_PATH` and the clang config, and makes cmake ignore `/usr/local`. A library named by absolute worker path is named for the sysroot linker or refused. The tool-roots prologue of `upstream_build` (#1225) puts the monorepo build tools first on PATH and fails if cmake, meson, ninja, gmake, pkgconf, python or patchelf resolves outside a tool root.

## Verification we do

- **Exec trace of the kernel build** (ktrace of the kernel, kmods and sample `cc_*` and genrule targets): no exec of the worker's `cc`, `ld`, `ar`, `objcopy`, `cpp` outside stage 0 (see the stage-0 note).
- **`//system/hermetic-cpp:worker_check`** on each worker: the worker's `/usr/include/c++/v1` against the monorepo's sysroot manifest, and `hermetic-audit probe` for a compile through the same rewrite. `//build/tests/hermetic_probe` builds with a stale libc++ tree and a poisoned environment and must succeed.
- **The release closure (the desktop manifest roots) builds on amd64 on the farm** with the above.

## Known gaps (recorded, not chased)

- The tools listed under "may come from the host" for the packages that need them (gm4, libuuid, libxkbcommon, basu, hyphen, snowballstemmer in the 2026-12-28 scan).
- About 730 `upstream_build` packages beyond the release closure were not scanned under strict isolation; some will name a worker library or tool that the scan of 2026-12-26 on amd64 (475 packages, 4 failures left) did not cover.
- aarch64 was not built or scanned.
- Genrules that call `/usr/bin` tools directly (cpp, yacc, lex, rpcgen outside the #1204 set) and Bazel's genrule shell.

## Future direction

If strict isolation is wanted, the route is a container, not more per-tool packages: FreeBSD jails (a clean base tree per action), a FreeBSD-native container approach, or Nix packages that carry their own dependency handling. That is a design for later; nothing here builds toward it except the explicit dependency lists.
