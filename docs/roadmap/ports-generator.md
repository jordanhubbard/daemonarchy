# Ports generator: native super-source packages from ports (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** `//tools/portgen:portgen_test` (C++; the 9 checks of the former Python test plus shlex, modifier and JSON checks; the C++ generator was diffed against the former Python one on `plan`, `show` for 2913 ports and `gen` for 374 ports, byte-identical); the generated packages built on the FreeBSD amd64 worker `msibsd` through farmd (`bazel build --config=freebsd --remote_cache=...`), 131 packages when written (2026-12-21), every one building on amd64. As of 2026-12-24 the tree holds 130 generated packages (their `BUILD.bazel` carry the generator header); #1140 regenerated them and reports their Nix packages building on 130/130 aarch64 and 129/130 amd64 targets (not re-run here). See [aarch64-followups.md](aarch64-followups.md)
- **Method:** `tools/portgen` (C++17, `//tools/portgen`) reads a port's Makefile, distinfo and files/ (no make), fetches the distfile (upstream URL for GitHub, otherwise the FreeBSD distfile cache by file name; the SHA-256 must equal distinfo), has `srcref import` (`build/fetch/srcref.cc`) unpack and patch it, and writes `pkgs/<category>/<name>/{BUILD.bazel,SOURCE.json,src,patches}`
- **Related:** [super-source architecture](monorepo-supersource-architecture.md), [ports expansion plan](ports-expansion-plan.md), [import mechanics](monorepo-import-mechanics.md)

## Why

The super-source manifest names 671 native ports to unpack in tree. When this tool was written 64 were done as `upstream_build` packages, 364 existed only as
the transitional `port()` wrappers and 243 had no directory. Writing 600 recipes by hand is not realistic; most are one of four shapes.

## Use

```
bazel run //tools/portgen -- plan > plan.tsv            what is left, with the build system and why a port is manual
bazel run //tools/portgen -- show devel/capstone         what the generator read from one port
bazel run //tools/portgen -- gen audio/lame --deps       generate one package (and the unconverted dependencies it needs first)
bazel run //tools/portgen -- gen --force ORIGIN...       regenerate a package this tool generated before
```

`gen` replaces an old wrapper (and its distinfo and pkg-plist leftovers). The result is a first draft: the farm build decides. The flow that was used is
generate a batch, build it on a FreeBSD worker with `--keep_going`, read the failures, fix the generator when the cause is general and the package by hand when it is not.

## What it handles

- Build systems: `cmake`, `meson`, GNU configure (with `autoreconf`), and plain make, chosen from `USES`. Ports whose `USES` name a language ecosystem (python, perl, go, cargo, java, gnome, qt, kde, xorg, ...) are reported as manual, and so are ports with several source archives (`GH_TUPLE` submodules), `zip` sources, or a customised `WRKSRC`.
- Options: the arguments and patches of the options that are on by default (`OPTIONS_DEFAULT`): `*_CONFIGURE_ON`, `*_CONFIGURE_ENABLE`, `*_CMAKE_BOOL`, `*_MESON_TRUE`, `*_EXTRA_PATCHES`, and their `*_LIB_DEPENDS`.
- Hooks: `pre-`, `post-` and `do-` configure, build and install hooks, `post-extract`, `pre-patch` and `post-stage`, and the `-on` hooks of default options, are translated from make recipe lines into shell (INSTALL_PROGRAM, MKDIR, REINPLACE_CMD, GMAKE, the staging and prefix variables, `${RLN}`, `${PORTVERSION}`, `${PATCH_WRKSRC}`, `$$`, simple unrolled `.for` loops, `${FILESDIR}` (the port's `files/` is kept in the package)). `.if`/`.elif`/`.else`/`.endif` inside a hook are evaluated for what the generator knows (`defined()`, `empty()`, `${PORT_OPTIONS:MX}`, `==` and `!=` on known variables, `&&`, `||`); a condition on the architecture or on anything unknown, a hook that needs the distfile directory (`${DISTDIR}`), an unknown variable or an interpreter makes the port manual rather than wrong. `gen --ignore-hooks` carries the hooks that translate and notes the others in `BUILD.bazel`, for ports whose only untranslatable hooks concern flavors or documentation.
- Plain make: `HAS_CONFIGURE` runs the port's `./configure` with its `CONFIGURE_ARGS`; `MAKE_ENV` is exported to the make (a `DESTDIR` in it replaces ours).
- Sources: `WRKSRC_SUBDIR` is entered (the port's patches are re-based into it), a signature next to the archive (`.asc`) and a `:group` tag are not extra distfiles, and `PATCHFILES` are fetched from `PATCH_SITES` and applied before the port's own patches.
- Dependencies: a dependency becomes a `deps` entry only when it is already a native package (an old `port()` wrapper cannot be a dependency of a native package, nor the reverse); the dependencies of those are named too, because `dep_env.sh` reads only the roots it is given. What is not converted yet is listed in a comment.
- The tree: upstream's nested `.gitignore` and `.gitattributes` files are removed (they hid a generated `configure` and a `config/` directory from the commit), file names Bazel cannot take (non-ASCII) are dropped, and symlinks that loop or point at directories are dropped and recreated by the recipe; all are recorded in SOURCE.json.
- The environment: `/usr` is the prefix and nothing may install under `/usr/local`; base libraries (zlib, zstd, lzma, OpenSSL) get small pkg-config files because the private pkg-config directory hides the host's.

## State

As of 2026-12-21 (the generator was extended by #1139 and #1140, and the generated count is 130 on 2026-12-24):

Of the 671 ports in scope: 64 were native when the tool was written, the generator has converted 131 (all building on amd64), and 477 are left; of those the generator can take 213 as it is and 247 are manual (mostly Python, Perl, GNOME, Java, Qt and X11 ports, ports with several distfiles, and ports whose hooks or dependencies need hand work: lame, rtmidi, samurai, chromaprint, tradcpp, libthai and ykpers failed their first build and were put back as wrappers).

As of 2026-12-27 the hook/conditional slice added 43 native packages (#1211, #1212, #1215 and the libimobiledevice follow-up; each with its Nix package on amd64, aarch64 trails): lame, rtmidi, samurai, chromaprint, tradcpp, libthai (with libdatrie) and the other ports whose hooks, patch files or `WRKSRC_SUBDIR` the generator now reads. Hand edits after the first farm run are noted at the top of each `BUILD.bazel` (lame keeps static libraries, rtmidi has no JACK, libopenmpt no openmpt123, sz3 uses its bundled zstd, rdate and tradcpp are compiled directly because their Makefiles need the BSD make). Still manual in this slice: ports whose hooks need the distfile directory (`${DISTDIR}`: the Noto and other font ports, tnt, m17n-db, nuttcp), `do-extract` hooks (unlzx, tcpshow), zip sources (openmsx, font-ipa), top-level conditionals around whole hooks (fftw3 flavors, libinotify, skk-jisyo), ports that need several source archives, and libplist (its dependents, such as the cargo port dorst, name `//pkgs/devel/libplist:pkg`, which a native package does not have).

On 2026-12-27 (`plan` against the ports checkout, after the batches below landed): of the 671 ports in scope, 226 are left: 40 the generator reports as `ok`, 169 manual, 12 without a Makefile in the ports tree and 5 without a distinfo. Since the figures above the manual count fell from 248 to 169 through other work, and the batches of #1217, #1218, #1219 and the last batch PR added 95 generated packages (built with `--keep_going` on the amd64 farm worker, 186 of 188 targets; aarch64 not run). The 40 that are still `ok` are the ports whose first build failed or that wait for a dependency that is not converted (boost-libs, proj, hdf5, gnutls, rapidjson, libmicrohttpd, ...): lame, chromaprint, rtmidi, libthai, samurai, tradcpp, ykpers are no longer in the plan list because they are converted by other work, and the failures of this round are alembic, libcdr01, libgeotiff, libzmf, cryptominisat, mppp, libmspub01, libpagemaker, coordgenlibs, maeparser, libqxp, librevenge, liblrdf, assimp, mailutils, gpgme (dependencies), fasm, ufs_copy, sex, frei0r, intellij-fsnotifier, libspf2, hulgalugha, vm-bhyve-devel, proxychains-ng, csstidy, amigafonts, dmidecode, asr-manpages, clpbar, libdnet, gnupg1, neon, svgalib, xtensor, sshguard (hand work).

What the farm showed about base-make ports (all fixed in the generator): the rule exports its source list as `SRCS`, which a BSD makefile reads as its own; `install -o root -g wheel` needs the build user; makefiles that hard-code `/usr/local` or install into directories the port's mtree made; `-std=gnu17` in `CFLAGS` breaks makefiles that compile C++ with it.

## Open

- aarch64 builds of the generated packages: reported by #1140 (130/130 Nix packages), not re-verified for this page (x86 first).
- Option states other than the defaults, hooks with conditionals, and ports with several distfiles.
- The generated packages are not yet wired into the base and desktop closures; `//build/closure:check_targets` states which default entries still lack a target.

### Python and Perl slice (2026-12-27)

Of the 57 manual ports whose USES name python or perl5, 46 were converted by hand or with `portgen gen --system` (all building on amd64): `pkgs/lang/perl542` (Perl 5.42.3, relocatable `@INC`) is the interpreter for the Perl script packages, the in-tree `python312` for the Python ones. Left as wrappers: automake (ten wrappers use it as a tool), intltool (needs XML::Parser, a Perl module with no package), hyperscan (boost 1.75 and ragel), mujs (downloads Unicode data at build time), openpgm (WRKSRC subdirectory, patches relative to it), ninja, subversion, shared-mime-info, blueprint-compiler, gettext-tools, signond, dune-common and dune-geometry (depend on the vc wrapper), libwpg03 (depends on wrappers).
