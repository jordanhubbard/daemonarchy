# Hermetic builds: a worker cannot change what it builds

A build must depend on its declared inputs and nothing else. A worker that has stray files (an old installworld's headers, a
`/usr/local` full of ports, a `CPLUS_INCLUDE_PATH` in its login environment) must produce the same package as a clean one.

The case that showed the gap: `//pkgs/graphics/hyprgraphics:hyprgraphics` (cmake) failed only on `amd64-freebsd`:

    /usr/include/c++/v1/csetjmp:42:8: error: "If libc++ starts defining <setjmp.h>, the __has_include check should move to libc++'s <setjmp.h>"

That host had 154 files in `/usr/include/c++/v1` that the monorepo's copy of libc++ does not have (`setjmp.h`, `limits.h`, `stdint.h`,
`locale.h`, the `__pstl` and `__tuple_dir` trees, ...), left by an installworld from 2023. `msibsd` had none and built it.

## What each kind of action reads

| Action | Compiler | Headers | Libraries | Tools |
|---|---|---|---|---|
| `cc_*` rules (`//build/toolchain`) | the worker's `/usr/bin/cc`, or the clang of this tree with `--//build/sysroot:native_cc` | hermetic: `-nostdinc` plus `@freebsd_sysroot` (libc++, compiler, base headers) and `//build/sysroot:overlay` | `--sysroot=//build/sysroot:libs` (crt, libc, libm, libc++, ...) | the worker's `/usr/bin/ar`, `nm`, `strip` |
| `upstream_build` (cmake, meson, autotools, make, cargo, go, custom) | **was** whatever `cc` the recipe's PATH found (`/usr/bin/cc`); now `hermetic-cc` | **was** the worker's `/usr/include` and `/usr/local/include`; now as `cc_*` | `--sysroot=//build/sysroot:libs` plus deps; the worker's `/usr/lib` and `/usr/local/lib` are refused | the worker's `/usr/local/bin` (cmake, ninja, gmake, python, perl, pkgconf) and `/usr/bin` |
| `genrule` with `/usr/bin/cpp`, `yacc`, `lex`, `rpcgen` | the worker's | `//build/sysroot:include` via `SYSROOT_PRELUDE` (`-nostdinc`) where they preprocess headers | n/a | the worker's `/usr/bin` |
| `nix_pkg` (`build/nix`) | none | none | none | `//build/tools:nixtool`, built by the tree |
| kernel and modules | `cc_*` toolchain | as `cc_*` | none | the worker's `/usr/bin/ld`, `objcopy` in a few genrules |

## What changed

`upstream_build` (build/rules/pkg.bzl) runs the recipe with a compiler driver of this tree, `hermetic-cc`
(`system/hermetic-cpp`). `hermetic-cc env` makes a private directory with `cc`, `c++`, `gcc`, `g++`, `clang`, `clang++`, `cpp`,
`c99` and `c89` links to itself, puts it first in `PATH`, sets `CC`, `CXX` and `CPP`, and gives cmake a toolchain file that
ignores `/usr/local`, `/opt`, `/usr/X11R6` and `/usr/pkg` as system prefixes. Every compile then runs the real compiler with:

- `-nostdinc -nostdinc++`, `-isystem` libc++, the compiler's headers, the sysroot's base headers, the overlay (the flags of
  `build/toolchain/cc_toolchain_config.bzl`), all declared inputs of the action;
- `-Qunused-arguments --no-default-config` (no `clang.cfg` of the worker);
- no `-I`, `-isystem`, `-idirafter`, `-iquote`, `-L`, `-B`, `-rpath`, `-Wl,-rpath`, `--sysroot` or `-include` that names the worker's
  `/usr/local`, `/usr/include`, `/usr/lib`, `/lib`, `/opt`, ... (what was removed goes to `DA_HCC_LOG`, never to stderr, because
  configure scripts treat stderr output as a failed check);
- a library or object operand on the worker (`/usr/local/lib/libpng.so`) is refused: the package must declare it in `deps`;
- `CPATH`, `C_INCLUDE_PATH`, `CPLUS_INCLUDE_PATH`, `LIBRARY_PATH`, `COMPILER_PATH`, `SDKROOT` and the `CCC_*` variables removed from
  the compiler's environment (clang reads them even under `-nostdinc`).

There is no opt-out and no fallback: libraries come from `//build/sysroot:libs` (`--sysroot`) and the package's `deps`, never the worker's `/usr/lib`; a package that needs libz, libutil, libmagic, libssl, ... lists the package that provides it.

FreeBSD's `processwrapper-sandbox` does not isolate the file system, so a sandbox mount restriction (hiding `/usr/local`) is not
available; the compiler driver is what keeps the worker out.

## Verified on amd64-ubumeh-1

Strict mode, whole closure of `//pkgs/graphics/hyprgraphics:hyprgraphics` rebuilt from nothing (43 `upstream_build` packages) with
`hermetic-cc` and the sysroot link: success. The same target with `CPLUS_INCLUDE_PATH`, `CPATH` and `LIBRARY_PATH` pointing at a tree
whose `setjmp.h`, `limits.h`, `stdint.h` and `locale.h` are `#error`: success, and the staged files are byte-identical
(sha256 of the tree `6dadebc7...`). `//build/tests/hermetic_probe` makes the stale tree itself and builds; through a plain
`/usr/bin/c++` the same recipe fails with the stale header's `#error`.

Making the closure strict found undeclared dependencies that the worker's `/usr/lib` used to satisfy; they are declared now:
`//pkgs/devel/libz:root`, `libbz2:root` and `libmagic:root` (new), libssl/openssl and curl for cargo-c, and the base libraries
libutil, libkvm, libdevstat, libmemstat, libprocstat, libexecinfo, librt, libz and libelf in `//build/sysroot:libs`.
`upstream_build` now also passes the roots of its dependencies' dependencies to `dep_env.sh` (`PC_ROOTS`, `.pc` files only), so a
`Requires: zlib` of freetype2.pc resolves.

Policy (2026-12-28, [build-environment-policy-20261228](roadmap/build-environment-policy-20261228.md)): the goal is to keep accidental worker pollution out of builds, not to remove every host tool. Base utilities and tools no package provides yet (perl, bison, gperf, aclocal) may come from the host, after the tool roots on PATH.

## Not yet isolated

- Tools: cmake, ninja, gmake, meson, python, perl, pkgconf, `install`, `sed` and `awk` come from the worker's `PATH`
  (`/usr/local/bin`, `/usr/bin`). A stale or different tool changes configure results. Staging them as `tools =` roots is the next step.
- The real compiler is the worker's `/usr/bin/cc`; `//build/sysroot:fingerprint` records it. `--//build/sysroot:native_cc` uses the
  clang built from this tree for `upstream_build` too.
- Genrules that call `/usr/bin/cpp`, `yacc`, `lex`, `rpcgen` and `cargo`, `go` and `npm` recipes that fetch or use the worker's toolchains.

## Checking a worker

    bazel test //system/hermetic-cpp:worker_check        # on the worker, or: farmctl fleet submit --worker NAME bazel TREE test ...
    bazel run //system/hermetic-cpp:hermetic_audit -- host --manifest build/sysroot/manifest.txt
    bazel run //system/hermetic-cpp:hermetic_audit -- probe --raw     # what the worker's own compiler reads, for comparison

`hermetic-audit probe` compiles a C and a C++ probe through the same rewrite with `-v -H` and `-###`, and fails if a header that was
opened, an include search directory or a linker search path is outside the declared inputs. `hermetic-audit host` lists the files of
the worker's `/usr/include/c++/v1` that the monorepo does not provide (stale installs). Exit status 0 is clean, 1 leaks, 2 unusable.
`worker_check` runs `host` only; it is `manual`, `exclusive` and never cached: it tests the machine it runs on.
