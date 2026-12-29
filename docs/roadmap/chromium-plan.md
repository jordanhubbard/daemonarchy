# Chromium for the desktop profile: dependency and build plan

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** green amd64 build on msibsd 2026-12-29 (farm task 1798519718-f7221055, 23,215 s), `chrome --version` printed `Chromium 154.0.8037.57` from the staged tree (see Build status, 2026-12-29)

Status: imported and building (2026-12-24). `//pkgs/www/chromium:chromium` is a reference component (`pkgs/www/chromium/`: `SOURCE.json`, the port's 1657 patches in `patches/`, one `upstream_build` recipe); the build runs on msibsd as a `bazel-big` task and is not yet green (see Build status). Roots: `port:www/chromium` in `profiles/desktop.manifest.json`
(amd64 only, "no aarch64 package", default true).

## Source

- Port version 154.0.8037.57 (`www/chromium` in the pre-monorepo `daemonarchy-ports` repository, 1661 files under `files/`, ports patches included).
- Distfile `chromium-154.0.8037.57-linux.tar.xz`, 1.93 GB (sha256 pinned in the port's `distinfo`), plus a 16 MB PGO profdata
  tarball, pulseaudio 16.1 (headers only), the TypeScript 7 vendor tarball and 408 Rust crates (`Makefile.crates`).
- Too large to commit. Import as a reference component (`source_ref`, like webkit and qt), the crates as a `cargo_vendor`
  reference as for tensaku. Port patches go in `pkgs/www/chromium/patches/`.

## Build shape

One `upstream_build` target running `gn gen` then `ninja chrome` (and `chromedriver` is not wanted). Port options to keep:
`use_system_{harfbuzz,libffi,libjpeg}`, `enable_rust=true`, system clang (LLVM from `//pkgs/toolchain`), Rust from
`//pkgs/lang/rust`. Ninja runs inside the single Bazel action, so the Bazel cache only reuses the whole result; there is no
per-object reuse. Splitting it would need a Bazel-native GN/Ninja import, which is out of scope for this root.

## Dependencies

Already in the monorepo as natives (checked 2026-12-24 by directory name under `pkgs/*/`; `gtk3` is `pkgs/x11-toolkits/gtk30`, and `libpci` is `pkgs/devel/libpciaccess` or unverified): icu, freetype2 (port uses bundled freetype), harfbuzz, cairo, libdrm, png, webp, dav1d,
libffi, libevent, jsoncpp, re2, nspr, nss, libgcrypt, libsecret, expat, fontconfig, wayland, libxkbcommon, libxml2, libxslt,
gtk3, gdk-pixbuf, glib, at-spi2-core, dbus, libepoll-shim, libpci, flac, esbuild, nasm, xcb-proto, mesa, rust, llvm,
and the epiphany/webkit closure (gtk, gcr, libsecret and others).

To import natively before Chromium (each a small autotools/meson/cmake recipe, no Qt):

| Port | Notes |
|---|---|
| audio/opus, audio/speex | autotools |
| devel/dbus-glib | autotools, needs glib introspection stage |
| graphics/libexif | autotools |
| multimedia/openh264 | meson, needs nasm |
| print/harfbuzz-icu | second output of harfbuzz with `-Dicu=enabled` |
| x11/libxshmfence | autotools |
| accessibility/speech-dispatcher | autotools, optional (port links `libspeechd`); can be built with `use_speechd=false` instead |
| multimedia/libva, multimedia/v4l_compat | headers, libva needs libdrm and wayland |
| misc/usbids | data file |
| x11 (xcomposite xcursor xdamage xfixes xi xrandr xrender xscrnsaver xtst) | check which already exist under `pkgs/x11`; the rest are tiny autotools |

Host tools Chromium needs on builders (add to `fleet/config.json` packages, as for webkit): node (present), python modules
Jinja2, ply and html5lib, bindgen (`rust-bindgen-cli`), flock, perl, bison, gperf (present), `tsc` (typescript-go) and
a Qt 5 buildtools set (used only for the Qt5 UI shim; set `use_qt5=false` (the port's gn argument; also drop `moc_qt5_path`) and drop `qt5-core` and `qt5-widgets`;
the port enables the Qt5 UI integration, the desktop profile does not need it; still to be verified with a `gn gen`).

## Build time and resources

Estimates from published FreeBSD package builds; the measurements from the first farm builds are under Build status.

- About 45,000 ninja actions for `chrome` at 154, plus Rust crates (bindgen and a small amount of `rustc`).
- 24-CPU amd64 (msibsd): roughly 5 to 7 hours cold with `-j24`. 16-CPU macdaemon: roughly 8 to 10 hours.
- Disk: about 35 GB of build tree, 8 GB of result. Memory: 2 GB per link job; the link of `chrome` needs about 12 GB.
- Farm limits: `wall_seconds` is capped at 28800 (8 h) on the nodes and `mem_bytes` at 4 GiB per task by default; both need a
  raised limit for this task (operator decision), and the 1 MiB stdout cap means all ninja output goes to a file.

## What to take from the shared cache

The shared Bazel cache (bazel-remote on ubumeh, partitioned per ABI) helps only for inputs that are separate Bazel actions:
LLVM, Rust, ICU, node, Mesa and the GTK/Wayland closure above. Chromium's own build is one action, so a cache hit exists only
for a repeat with identical inputs. On a cold build the plan is to take all dependency roots from the cache and build only
Chromium on the farm. The cache wrapper (`bz` with `abi-id`, planned as `build/cache/`) is not in the monorepo (there is no `build/cache` directory; see [shared-caches](shared-caches.md)); it lives in the 1.6-era
`daemonarchy-src` scripts, and macdaemon cannot resolve `ubumeh` today (tested with a plain connect). Until both are fixed,
dependency roots build from source on the first run.

## Order of work

1. Small native deps from the table above (one PR each group, amd64 gate).
2. Host tool additions to `fleet/config.json`.
3. Chromium reference component, patches and `upstream_build` recipe; first build on msibsd with raised limits.
4. aarch64 stays out of scope (no aarch64 package in the manifest).

## Farm kind for the build (applied 2026-12-22)

Unverified from this repository: the `bazel-big` kind is host configuration of msibsd's farmd and is not in `system/farmd-cpp/etc` or `fleet/`.

msibsd's farmd now has a second kind, `bazel-big`, identical to `bazel` except for its limits: maximum wall 86400 s, memory
24 GiB, disk 64 GiB, CPU 2592000 s; default (what a submit gets without `resources`) wall 43200 s, memory 16 GiB, disk 48 GiB.
Other kinds keep the node-wide 8 h, 4 GiB and 32 GiB maximums. Submit Chromium with `task submit bazel-big ...`. Only msibsd
has the kind; other workers do not.

## Build status (2026-12-24)

The recipe is one action: unpack the patched tree, bootstrap `gn`, `gn gen`, vendored rollup native module and esbuild npm wrapper, `ninja -k 0 chrome`,
then install `usr/share/chromium/chrome` (and `usr/bin/chrome`, a two-line wrapper) and require `chrome --version` to print 154.0.8037.57. The installed
name is `chrome`, as in the FreeBSD port (`/usr/local/bin/chrome`); the profiles name the port origin only (`port:www/chromium`), no profile or system
file refers to a binary name.

Problems found and fixed by farm runs on msibsd (24 CPUs, 31 GiB), each a `bazel-big` task with dependencies from the shared cache:

- the recipe unpacked the rollup archive instead of the Chromium one (`*/archive.tar.gz` matched both): `sed: build/linux/strip_binary.gni: No such file`;
- the system esbuild is 0.28.2, the tree ships a Linux 0.25.1 binary and the npm wrapper claimed 0.28.1: the wrapper is stamped with the system binary's version and the tree's binary is replaced by a link to it;
- dawn/tint generate sources with `go run`: `//pkgs/lang/go` is a tool root now (modules are fetched from the Go proxy into a private cache; vendoring them like the rollup crates is open);
- `DEP_ROOT_DIRS` is colon separated and was used as one word, so only the last dependency's headers reached the compiler (nspr, evdev `linux/input.h`): every root's `include` (and `include/nspr`, `include/nss`) is passed;
- `linux/videodev2.h` for video capture: new `//pkgs/multimedia/v4l_compat` (the headers of v4l-utils 1.23.0 `contrib/freebsd`, as in the port multimedia/v4l_compat).

Ninja parallelism is derived from the host (the lesser of the CPU count and physical memory / 3 GiB, 10 on msibsd) unless `JOBS` is set; install steps no longer
ignore failures. About 55,000 ninja actions: the first 20,000 took under two hours at `JOBS=10` while the machine was shared; the rest is slower (V8, Blink).
The result of the full build is recorded in the pull request that merges this change.

## Build status (2026-12-29): green on amd64

`//pkgs/www/chromium:chromium` built on msibsd as a `bazel-big` task (farm task 1798519718-f7221055, 23,215 s, 7 ninja jobs, memory limit 20 GiB). The recipe's own check ran
the staged `usr/share/chromium/chrome --version` and printed `Chromium 154.0.8037.57`; the same command run from the stage afterwards printed the same line. The stage is 259 MB
(`usr/bin/chrome` wrapper, `usr/share/chromium/chrome` 455 MB, paks, locales). aarch64 is not built (the manifest entry is amd64 only).

Fixes found by the later farm runs: `//pkgs/devel/bison` (make regenerated aclocal.m4 and doc/bison.info because the source copy gives every file one timestamp: #1264); the esbuild
package archive matched the Chromium archive selector; `linux/const.h` for `v4l_compat` (v4l2-controls.h includes it; Linux v5.17-rc1 uapi, as the port); `-lGL` and `-lpci` on the link line.

Tools. Monorepo packages: Go, bindgen (`//pkgs/devel/rust-bindgen-cli`), typescript-go, esbuild (#1238, #1239, #1240; rustfmt #1241). Named host-tool dependencies of the worker
(policy 2026-12-28, [build environment policy](build-environment-policy-20261228.md); the recipe asserts the versions at the start and fails with a clear message): LLVM 22.1.8
(`llvm22`, clang22, lld22, libclang), node 24 or 26, rust and cargo and rustfmt 1.9x, gperf, nasm, and the libraries `libGL` (libglvnd) and `libpci`. They are in `fleet/config.json`.
