# Ports expansion plan: the next 100 native components (MONO-001)

- **Status:** active
- **Scope / notes:** ranked plan and batches for importing ports origins as native components; about 190 are native today against 35,290 ports origins in the ports tree
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; one pull request per batch, each marked "aarch64 pending" in [aarch64-followups.md](aarch64-followups.md)

## How the ranking is made

`build/closure/ports_rank.py --tree . --ports-tree PORTS --out rank.tsv` reads the ports tree's Makefiles without make: the `*_DEPENDS` lines give dependents and the `USES` words give buildability, and `closure.py`'s `port_state` says what is already imported, left behind or replaced. It ranks the 4,933 not-imported origins that something depends on, by:

1. **manifest reach**: how many of the 29 manifest roots (without `www/chromium`) reach the origin through unprefixed (default-option) dependency lines;
2. **dependents**: ports that name it in a `BUILD_DEPENDS` (build) or `LIB_DEPENDS`/`RUN_DEPENDS` (run) line, not counting modules of Python, Perl, Ruby, PHP and similar ecosystems (no Python ships);
3. **buildability**: `easy` when `USES` is only C/C++ build systems the native recipes cover (cmake, meson, gmake, autoreconf, libtool, pkgconfig); `eco` when it names a language ecosystem (python, perl5, go, cargo, java, gnome, qt, ...); `hard` for other `USES`. `eco` is often only a build-time script, so the pick below checks each.

A native component that names its origin (`origin = "archivers/liblz4"`) counts as imported. The Makefile reader over-approximates (option-dependent lines, conditional blocks) and under-reads port names that differ from the native name (`archivers/liblz4` is `pkgs/archivers/lz4`), so each pick was checked against `pkgs/` and the ports tree before it was listed, and a batch re-checks at import time.

## What was left out on purpose

- Already native under another name (`liblz4` as `lz4`, `ninja`), left behind or replaced: `devel/binutils` (elftoolchain), `sysutils/coreutils` (FreeBSD base), the pkg and ports-management origins.
- Python, Perl, Ruby, PHP and Lua-module origins, and ports that need the Python toolchain at run time (`py-*`, `p5-*`, `rubygem-*`, `audio/jack` (waf), `devel/doxygen`, `textproc/itstool`, `textproc/gtk-doc`). No Python ships (operator, 2026-12-21).
- Ports owned by other agents (the converted-index entries still `slice-not-landed`, 165 origins, such as `graphics/tiff`, `audio/libsndfile`, `databases/gdbm`).
- `www/chromium` (its own plan).

## Ranked picks, 100 origins in 7 batches

Order is batch order: the first batches are the most depended-on small libraries and the base and desktop dependencies; batch 7 holds the build dependencies (`devel/bazel9`, `java/openjdk21`) and the larger desktop service libraries. `m` is manifest reach, `b` build dependents, `r` run dependents, `use` the USES words that decide buildability.


### Batch 1: core libraries and small tools (16)

| origin | m | b | r | buildable |
|---|---|---|---|---|
| `archivers/lzo2` | 1 | 1 | 52 | easy |
| `archivers/zip` | 0 | 63 | 21 | easy |
| `graphics/giflib` | 11 | 0 | 57 | easy |
| `graphics/jbigkit` | 11 | 0 | 16 | easy |
| `math/mpfr` | 11 | 8 | 102 | hard |
| `math/mpc` | 11 | 0 | 40 | hard |
| `dns/libidn2` | 11 | 0 | 44 | hard |
| `security/libksba` | 11 | 0 | 2 | eco |
| `devel/npth` | 11 | 0 | 1 | hard |
| `devel/pcre` | 0 | 7 | 102 | hard |
| `devel/check` | 11 | 34 | 7 | easy |
| `lang/gawk` | 12 | 25 | 16 | easy |
| `textproc/gsed` | 4 | 92 | 20 | hard |
| `devel/protobuf-c` | 0 | 1 | 29 | easy |
| `databases/lmdb0` | 0 | 2 | 40 | easy |
| `devel/libunwind` | 12 | 3 | 85 | easy |

### Batch 2: documentation toolchain (docbook family) (11)

| origin | m | b | r | buildable |
|---|---|---|---|---|
| `textproc/docbook-xsl` | 11 | 126 | 10 | easy |
| `textproc/docbook-xml` | 11 | 38 | 9 | easy |
| `textproc/docbook-sgml` | 11 | 12 | 2 | easy |
| `textproc/docbook` | 11 | 0 | 3 | hard |
| `textproc/iso8879` | 11 | 3 | 3 | easy |
| `textproc/xmlcharent` | 11 | 1 | 1 | easy |
| `textproc/sdocbook-xml` | 11 | 0 | 2 | easy |
| `textproc/xmlto` | 3 | 30 | 0 | hard |
| `devel/swig` | 11 | 63 | 3 | easy |
| `misc/help2man` | 11 | 56 | 0 | eco |
| `devel/libpci` | 1 | 1 | 23 | easy |

### Batch 3: desktop and Hyprland support programs (16)

| origin | m | b | r | buildable |
|---|---|---|---|---|
| `x11/xauth` | 1 | 1 | 11 | easy |
| `x11/xrdb` | 1 | 3 | 9 | easy |
| `x11/xmessage` | 1 | 1 | 5 | easy |
| `x11/xsetroot` | 1 | 0 | 2 | easy |
| `x11/slurp` | 3 | 0 | 6 | eco |
| `x11/wtype` | 1 | 0 | 3 | easy |
| `x11-fonts/fcft` | 1 | 0 | 6 | easy |
| `x11/foot` | 1 | 0 | 3 | eco |
| `x11/xcur2png` | 3 | 0 | 2 | easy |
| `x11-themes/adwaita-icon-theme` | 2 | 1 | 9 | eco |
| `devel/xdg-utils` | 3 | 5 | 80 | easy |
| `devel/xdg-user-dirs` | 2 | 3 | 4 | eco |
| `deskutils/xdg-terminal-exec` | 2 | 0 | 1 | easy |
| `misc/pciids` | 1 | 1 | 3 | easy |
| `security/pinentry` | 11 | 0 | 3 | eco |
| `security/gnupg` | 11 | 14 | 38 | hard |

### Batch 4: graphics, audio and video libraries (16)

| origin | m | b | r | buildable |
|---|---|---|---|---|
| `multimedia/libva` | 12 | 13 | 35 | easy |
| `multimedia/libvpl` | 1 | 0 | 4 | hard |
| `graphics/libyuv` | 3 | 0 | 6 | easy |
| `graphics/openexr` | 2 | 2 | 48 | hard |
| `graphics/libmng` | 1 | 0 | 12 | hard |
| `graphics/djvulibre` | 2 | 0 | 13 | eco |
| `multimedia/libvpx` | 0 | 7 | 34 | eco |
| `multimedia/libtheora` | 0 | 0 | 39 | hard |
| `audio/libmad` | 0 | 0 | 35 | easy |
| `audio/opusfile` | 0 | 1 | 32 | easy |
| `audio/libao` | 0 | 0 | 34 | easy |
| `audio/liblo` | 0 | 0 | 34 | easy |
| `audio/sndio` | 0 | 3 | 61 | easy |
| `audio/portaudio` | 0 | 2 | 62 | hard |
| `audio/ladspa` | 0 | 27 | 14 | easy |
| `graphics/vulkan-loader` | 0 | 6 | 82 | eco |

### Batch 5: math, science and Boost (13)

| origin | m | b | r | buildable |
|---|---|---|---|---|
| `devel/boost-libs` | 4 | 200 | 267 | easy |
| `devel/boost-jam` | 4 | 4 | 2 | easy |
| `math/blas` | 0 | 1 | 50 | easy |
| `math/lapack` | 0 | 3 | 47 | eco |
| `math/openblas` | 11 | 4 | 107 | eco |
| `science/hdf5` | 0 | 1 | 91 | eco |
| `science/netcdf` | 0 | 1 | 32 | easy |
| `science/libaec` | 0 | 0 | 38 | easy |
| `math/metis` | 0 | 2 | 35 | easy |
| `devel/onetbb` | 11 | 3 | 61 | hard |
| `devel/hwloc2` | 11 | 0 | 30 | eco |
| `databases/memcached` | 11 | 1 | 5 | easy |
| `databases/libmemcached` | 11 | 1 | 16 | eco |

### Batch 6: network, print and system services (16)

| origin | m | b | r | buildable |
|---|---|---|---|---|
| `print/cups` | 0 | 7 | 77 | easy |
| `net/avahi-app` | 0 | 3 | 68 | eco |
| `net-mgmt/net-snmp` | 0 | 3 | 53 | eco |
| `databases/unixODBC` | 0 | 2 | 57 | easy |
| `net/libzmq4` | 0 | 2 | 27 | hard |
| `www/libmicrohttpd` | 0 | 1 | 27 | hard |
| `comms/hidapi` | 0 | 2 | 26 | easy |
| `devel/pcsc-lite` | 0 | 0 | 30 | eco |
| `ftp/wget` | 0 | 3 | 33 | eco |
| `net/socat` | 1 | 3 | 5 | easy |
| `sysutils/inotify-tools` | 2 | 0 | 3 | easy |
| `sysutils/setsid` | 2 | 0 | 3 | easy |
| `sysutils/flock` | 2 | 5 | 5 | easy |
| `devel/dbus-glib` | 1 | 2 | 77 | eco |
| `security/cyrus-sasl2` | 2 | 0 | 72 | eco |
| `security/cyrus-sasl2-gssapi` | 2 | 0 | 6 | hard |

### Batch 7: build dependencies and desktop services (16)

| origin | m | b | r | buildable |
|---|---|---|---|---|
| `devel/bazel9` | 0 | 2 | 0 | eco |
| `java/openjdk21` | - | - | - | closure build dep |
| `devel/cmake-core` | 11 | 30 | 3 | eco |
| `devel/meson` | 11 | 7 | 1 | eco |
| `devel/libgee` | 0 | 0 | 49 | eco |
| `devel/libgudev` | 3 | 1 | 24 | eco |
| `sysutils/upower` | 2 | 0 | 26 | eco |
| `net/geoclue` | 3 | 4 | 15 | eco |
| `security/gnome-keyring` | 2 | 0 | 11 | eco |
| `devel/libsoup` | 3 | 1 | 53 | eco |
| `deskutils/xdg-desktop-portal` | 3 | 2 | 14 | eco |
| `x11/xdg-desktop-portal-gtk` | 1 | 0 | 3 | eco |
| `x11/xdg-desktop-portal-hyprland` | 3 | 0 | 2 | eco |
| `devel/sdbus-cpp` | 3 | 0 | 4 | easy |
| `audio/pamixer` | 1 | 0 | 1 | easy |
| `print/libpaper` | 3 | 1 | 19 | easy |

Total 104 origins.

## Changes while importing

- Batch 1 imported 11 of 16: `dns/libidn2` waits for `devel/libunistring`, which is a converted `port()` rule (`:pkg`) that an `upstream_build` cannot depend on; it moves to the batch that converts libunistring natively. `lang/gawk` (the source is a `.tar.lz`; the fetcher has no lzip reader), `devel/libunwind` (three patches and an LLVM libunwind already in base) and `devel/protobuf-c` (needs `devel/protobuf` checked) moved to a later batch. `databases/lmdb0` and `devel/boost-libs` were already native under their origin and were counted twice by the first ranking.
  Resolved: `port_install` now also provides PkgOutputInfo (its tree re-rooted from usr/local to usr), so an `upstream_build` can depend on any converted port; the source fetcher reads `.tar.lz` (`source_ref.lzip_decompress`, standard library, `build/fetch/test_lzip.py`). `libidn2` and `gawk` follow in batch 2.

## Procedure per batch

1. Ask the farmd agent for an idle amd64 slot; use macdaemon with its own clone and output root, `--jobs` up to 8, as short farmd tasks. Not msibsd (Chromium) or amd64-freebsd (load).
2. For each origin: check `pkgs/` for an existing native name, then `SOURCE.json` (git, tarball, command or files; pinned digest), `patches/`, `BUILD.bazel` with `upstream_build` (`build_system`, `deps`, `rdeps`), and an entry in `build/fetch/source_refs.json`. Dependencies come from the port's `*_DEPENDS` lines, listed explicitly (only direct deps are visible to a recipe).
3. Gate: fresh output root, `bazel build --config=freebsd` of the batch on amd64, then GitGuardian, then merge (x86-first). aarch64 verification trails: one line per batch in `aarch64-followups.md`, drained on yowza and lyf through farmd as capacity allows.
4. An origin whose build fails for a reason that needs more than a small recipe change is dropped from the batch and listed here with the cause; the batch still merges with the rest.
5. After each batch: counts (imported, dropped, aarch64 pending) to the coordinator, and `closure.py` re-run when a manifest root changes state.

## Package analysis stays clean

`bazel build --nobuild //pkgs/...` loads every package. On main it reported 648 errors; it now reports 0 (macdaemon, fresh output root). Causes and fixes:

- `//third_party/{bearssl,libder,openresolv}` and a few contrib files (nvi catalog, blocklist helper, libcxx keep.cpp) were named by imported packages but not imported: `build/fetch/slices/third-party-gap.json`, `source-gap2.json`.
- Generated converted-port BUILD files held labels from before the taxonomy moves (`//pkgs/apps/...`); `build/closure/check_labels.py --fix` rewrites a moved package when exactly one directory has the name.
- A converted port (`port_build`) needs `PortInfo` from its deps, and a native component does not provide it; a port whose dependency ports were never converted (Python, Ruby and Perl module ports, which do not ship, plus a few C ports) is listed in `.bazelignore` with `check_labels.py --closure`. Remove a line when its dependencies land. A native-to-PortInfo adapter would let the C ones back in.
- Slave ports (gettext-runtime, gettext-tools, libltdl) pointed at a master port's `distinfo` that is not in the tree: each carries a copy.
- `check_labels.py` runs on pull requests (`.github/workflows/package-labels.yml`).
