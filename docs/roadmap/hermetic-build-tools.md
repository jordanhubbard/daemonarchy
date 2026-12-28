# Build tools of `upstream_build` are monorepo packages (2026-12-26)

- **Status:** active
- **Scope / notes:** operator order 2026-12-26: 1.7.0 amd64 is built entirely from monorepo sources on the farm. This note covers the tools an `upstream_build` recipe runs (cmake, meson, ninja, gmake, pkgconf, patchelf and the interpreter of meson). The compiler, sysroot and include paths are the work of `review/hermetic-builds` and are not repeated here.
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** the farm receipts below.

## What changed

| Tool | Package | Source (hash-pinned, vendored in `src/`) | Built with |
| --- | --- | --- | --- |
| gmake 4.4.1 | `//pkgs/devel/gmake:gmake` | gnu.org `make-4.4.1.tar.gz` | upstream `build.sh` (no make), the worker's compiler |
| cmake 3.31.12 | `//pkgs/devel/cmake:cmake` | Kitware release tarball | its own `bootstrap`, gmake; bundled libuv, libarchive, curl (no TLS), expat, zlib |
| ninja 1.13.2 | `//pkgs/devel/ninja:ninja` | ninja-build tag tarball | cmake (Unix Makefiles) and gmake, not `configure.py` (which needs python) |
| meson 1.12.1 | `//pkgs/devel/meson:meson` | mesonbuild release tarball | staged as shipped (`/usr/share/meson`, `/usr/bin/meson`) |
| pkgconf 3.0.9 | `//pkgs/devel/pkgconf:root` | the tree's `pkgconf-src` | the existing cc_binary, staged by `pkg_root` with the `pkg-config` link |
| patchelf 0.18.0 | `//pkgs/sysutils/patchelf:patchelf` (existing, now an `upstream_seed`) | tree | configure and gmake |
| autoconf 2.73, automake 1.20, libtool 2.6.2, GNU m4 1.4.21 | `//pkgs/devel/autoconf`, `automake`, `libtool`, `//pkgs/devel/gm4` | gnu.org release tarballs | configure and gmake; on `//pkgs/lang/perl542` (existing) |
| nasm 2.16.03 | `//pkgs/devel/nasm:nasm` (existing) | tree | tool of dav1d, jpeg-turbo, openh264, lame |
| python 3.12.16 | `//pkgs/lang/python312:python312` (existing) | tree | unchanged, now with gmake as a declared tool |

**Python.** Meson is a Python program; `python312` is the one interpreter a build tool needs, and it is the monorepo's own (hash-pinned upstream source, in-tree zlib and OpenSSL), not the worker's. cmake, ninja, gmake, pkgconf and patchelf need none. Nothing else in `BUILDTOOLS` is Python.

**Wiring (`build/rules/pkg.bzl`).**

- `upstream_build` has an implicit `_buildtools` attribute (`BUILDTOOLS`) built for the exec configuration, and `tools` is exec-configured too. Every recipe starts with a prologue that sets `PATH` to the declared tool roots, then `/usr/bin:/bin:/usr/sbin:/sbin`, and `LD_LIBRARY_PATH` to the tool roots' `lib`; the recipe's own `env` `PATH` no longer applies. `/usr/local/bin` is not on it.
- The prologue then fails the action unless `cmake meson ninja gmake pkgconf pkg-config python3 patchelf` each resolve under the action's tool roots. That check is the receipt in every action log.
- `upstream_seed` is the same rule without `_buildtools`, for the packages `BUILDTOOLS` is made of (a tool cannot be built by itself): gmake, cmake, ninja, meson, patchelf, python312.
- There is no worker-tool fallback. A recipe that needs more tools lists packages in `tools`; `AUTOTOOLS` (autoconf, automake, libtool, GNU m4, perl) is the set for recipes that run `autoreconf`, and the prologue points `AUTOCONF`, `AUTOM4TE`, `AUTOMAKE`, `ACLOCAL`, `LIBTOOLIZE`, `M4` and the autotools data directories at the tool root.
- 602 BUILD files lost `PATH="$PATH:/usr/local/bin"; export PATH` (426 lines), the `GM=/usr/local/bin/gmake` fallback (335) and the `PATH` entries of their `env` (180). Recipes of the language toolchains (cargo, go, python packages; 17 files) still set their own `PATH` with `/usr/local/bin`: they belong to review/hermetic-builds.

## Inventory of host tools used by the 707 `upstream_build` targets (192 cmake, 139 custom, 132 gnu_configure, 112 make, 78 meson, 57 autotools, 1 b2)

Counted over the cmd and env text of every `upstream_build` in `pkgs/` (a recipe that sources a shared snippet is not expanded, so these are lower bounds). 180 of them are in the base and desktop closures (audit [release-provenance-audit-20261226](release-provenance-audit-20261226.md)).

| Tool | Targets | Now |
| --- | --- | --- |
| gmake / make | 405 / 138 | monorepo `gmake` (`make` is mostly the word in prose, or the base system's `make` in recipes that call it for BSD-make projects) |
| patchelf | 372 | monorepo patchelf (before: the optional `command -v patchelf` silently skipped when the worker had none, leaving build-tree RPATHs) |
| cmake | 195 | monorepo cmake |
| meson | 86 | monorepo meson on monorepo python |
| ninja | 82 | monorepo ninja |
| python3 / python3.12 / python | 19 | monorepo python312 |
| pkg-config / pkgconf | 7 | monorepo pkgconf (also named `pkg-config`) |
| autoreconf (and autoconf, automake, aclocal, libtoolize, libtool, m4) | 20 | monorepo autoconf, automake, libtool, GNU m4 (`//pkgs/devel/gm4`) on monorepo perl (`//pkgs/lang/perl542`), `tools = AUTOTOOLS` |
| perl | 18 (the 20 autoreconf recipes, nasm, omarchy) | monorepo `perl542` for the autoreconf recipes; omarchy keeps its own PATH line (owned by `review/hermetic-builds`) |
| cargo, rustc | 8, 1 | **still the worker's**, owned by `review/hermetic-builds` (recipes set their own `/usr/local/bin` PATH) |
| go | 11 | same |
| gperf | libid3tag, iverilog, fontconfig (gperf itself builds without its perl-built docs) | monorepo `//pkgs/devel/gperf:gperf` as a tool |
| nasm | dav1d, jpeg-turbo, openh264, lame (meson and cmake find it themselves) | monorepo `//pkgs/devel/nasm:nasm` |
| ruby, rsync, msgfmt, git, gawk | 1 each | prose or run-time dependency in most (tobi-try's ruby is a run-time dependency); udiskie's msgfmt and hyprland-preview-share-picker's git are in recipes owned by `review/hermetic-builds` |
| base system: sh, cp, mv, rm, mkdir, sed, tr, install, tar, find, touch, sleep, mktemp, printf, chmod, ln, patch, strip, cc, c++ | 17 to 450 each | the worker's FreeBSD base, by design (POSIX utilities and the compiler, the latter owned by `review/hermetic-builds`) |

Not covered: the 1274 `genrule`s (203 call `/usr/bin` cpp, rpcgen, yacc, lex, uudecode ... per the audit) and the legacy `port()` machinery (`build/ports`, 47 cmake, 12 meson, 64 gnu_configure ports) which still runs the worker's cmake and meson; it is not part of any release manifest and is scheduled for removal.

## What a worker installs with `pkg` that a build could still pick up

`fleet/config.json` listed 35 packages. Removed here because the monorepo now provides them to every recipe: `cmake`, `ninja`, `meson`, `gmake`, `pkgconf`, `patchelf`. Still installed, and reachable by a recipe through `/usr/local/include`, `/usr/local/lib` or an absolute path unless the compiler isolation of `review/hermetic-builds` blocks them: `python312` (needed by Bazel tests and `private_bin`), `bash` (Bazel's `/bin/bash` link), `lua54`, `flock`, `tmux`, `bison`, `flex`, `gperf`, `autoconf`, `automake`, `libtool`, `nasm`, `ImageMagick7`, `librsvg2-rust`, `ruby`, `rubygem-getoptlong`, `node`, `npm`, `itstool`, `gettext-tools`, `py312-Jinja2`, `py312-mako`, `py312-ply`, `py312-pyyaml`, `py312-attrs`, `texinfo`, `cweb`, `asciidoc`, `gmp`. Their dependencies (libpng, libjpeg, glib and so on, pulled by ImageMagick7 and librsvg2-rust) sit in `/usr/local/lib` as well. The ones recipes call by name and that need a monorepo package next: autoconf, automake, libtool, GNU m4, perl (16 recipes), bison, flex, gperf, nasm, ruby, node, npm (check each before removing).

## Evidence

Farm run, worker `amd64-ubumeh-1` only (own Bazel output root, `--remote_cache` with uploads, no other worker touched), tree `f73b0c85866e` (this change's last commit), farmd task `1798428131-fb461810`, run (`bazel build --config=freebsd-amd64 --keep_going`, 2026-12-27):

```text
//pkgs/graphics/hyprgraphics  //pkgs/archivers/brotli (cmake)  //pkgs/converters/fribidi (meson)  //pkgs/devel/libevent (gnu_configure)
//pkgs/devel/cunit (autoreconf)  //pkgs/audio/libid3tag (gperf)  //pkgs/x11-fonts/fontconfig (meson, gperf)  //pkgs/multimedia/dav1d (meson, nasm)
//pkgs/graphics/jpeg-turbo (cmake, nasm)  //pkgs/devel/nasm (perl)  //pkgs/devel/gperf  //pkgs/devel/bison
INFO: Elapsed time: 7565.762s, Critical Path: 7462.20s
INFO: 21739 processes: 21620 remote cache hit, 50 internal, 69 processwrapper-sandbox.
INFO: Build completed successfully, 21739 total actions
```

hyprgraphics needs many other `upstream_build` packages on the way (glib, gobject-introspection, mesa on an LLVM built from the tree, cairo, pango, libjxl, libheif, dav1d and so on); the 69 executed actions include LLVM, mesa and their tools. Every `upstream_build` action ran with the prologue above: a host `cmake`, `meson`, `ninja`, `gmake`, `pkgconf`, `pkg-config`, `python3` or `patchelf` would have stopped it. Earlier runs of this branch on the same worker, with the failures each found, are why gperf builds without its docs (they need perl), `nasm`, `bison`, `perl542`, GNU m4, `py312-mako`, `py312-markupsafe`, `py312-packaging` and `libffi` for python's `_ctypes` are now tools or dependencies (mesa's generators import them): each was a worker package before, found only because the worker's `/usr/local/bin` was off `PATH`.

Not proved here: the compiler and the base utilities (`cc`, `sh`, `sed`, `tar`, `install`, `strip` ...) are still the worker's, and the 17 cargo/go/python recipes that set their own `/usr/local/bin` `PATH` were not rebuilt (`review/hermetic-builds`). The 707 `upstream_build` targets were not all built: 12 were, plus the tool packages and their dependencies (several hundred). Analysis of the 737 `upstream_build` and `upstream_seed` targets (query result) succeeds apart from 28 loading errors in ports unrelated to this change (`//pkgs/math/fftw3`, `libfmt`, `mbedtls3` ... a missing `:pkg` target),.
