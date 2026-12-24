# Monorepo import status: FreeBSD base directories and //:world

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; this is an audit of 2026-12-21 and is refreshed by re-running the method below until every row reads `imported` or `left behind`
- **Related:** [import mechanics](monorepo-import-mechanics.md), [taxonomy](monorepo-taxonomy.md), [required closure](monorepo-closure.md), [world member classification](monorepo-world-member-classification.tsv)

Historical snapshot, as of 2026-12-21 (the `sys/modules` section 2026-12-22): the counts and "not imported" rows below are not refreshed. Checked 2026-12-24: `pkgs/drivers/<module>` was regrouped into `pkgs/drivers-<class>/<module>` (and `filesystems`, `security`, `net`, `linux-compat`, `sysutils`) on 2026-12-23 (see [taxonomy](monorepo-taxonomy.md)); `share/etc` data packages and `contrib/spleen`, `contrib/tzdata` (`pkgs/misc/spleen`, `pkgs/misc/tzdata`) and `contrib/pjdfstest` (`third_party/pjdfstest`) are now imported; there is no `//images`; the installer overlay (`overlay/`, `native/`) was removed from `main` (#1131). Old-path names such as `contrib/...`, `sys/modules`, `share/...`, `etc/...` and `tools/...` in this document are paths in the pinned `daemonarchy-src` tree, not in the monorepo.

## Method

Static reading only (no `make`). A top-level directory of the pinned `daemonarchy-src` commit is *imported* when its files are
listed in `build/fetch/provenance/daemonarchy-src/*.tsv` (old path column). It is *wired* when the native targets the member
classification lists for it appear in `//:world` (`build/world_members.bzl`) after mapping the old label through
`build/fetch/freebsd-path-map.json` (`PathMap.map`). A label that maps to nothing is *left behind* (an exclusion of the path map)
and a label that maps but is in neither `world_members.bzl` nor `build/world_exclusions.txt` is *not wired*. Counts are
classification rows (native targets), not files.

## Result by top-level directory

| Directory | Imported files | World members / classified | Status | Owner |
|---|---|---|---|---|
| `bin` | 1,087 | 41 of 42 | imported and wired; `rmail` left behind (sendmail) | done |
| `sbin` | 1,152 | 91 of 96 | imported and wired; the five `ipf` tools left behind; `fstyp` is in `world_exclusions.txt` | sbin/bin/usr.sbin agent (`fstyp`) |
| `libexec` | 474 | 38 of 43 | imported (slice `s4-usr`) and wired; `mail.local`, `smrsh`, `tcpd`, `tftpd` and `tftpd/tests` left behind on purpose (sendmail, tcp_wrappers). Nothing to import: audited, no change needed | done (this audit) |
| `lib` | 6,651 | 753 of 758 | imported and wired; `libmilter`, `libwrap` left behind; `libgssapi`, `libunbound`, `libcom_err` left behind (MIT krb5 and `pkgs/dns/unbound` provide them; `docs/roadmap/monorepo-dedupe-decisions.md`) | krb5/secure/crypto agent (`libcom_err`), ports libs agent |
| `usr.bin` | 2,722 | 299 of 347 | imported and wired except `clang/*` (about 40 targets); `compile_et` left behind (MIT krb5 provides it);  `kdump` is in `world_exclusions.txt`; `ftp`, `wg`, `telnet`, `vacation`, `tftp` left behind or from ports | LLVM/clang agent, usr.bin follow-ups agent, krb5 agent (`compile_et`) |
| `usr.sbin` | 2,168 | 257 of 281 | imported and wired; `bsdinstall/*`, sendmail family, `ppp*`, `pkg`, `ypldap`, `tcpdchk`, `tcpdmatch`, `unbound/*` left behind; `bhyve`, `bhyveload` and `bsnmpd` are in `world_exclusions.txt` | the nine excluded programs agent; cddl + sbin/bin/usr.sbin agent |
| `secure` | 270 | 18 of 23 | imported; the openssl engines and `legacy` module (5 targets) are not wired | krb5/secure/crypto agent |
| `cddl` | 32 | 8 of 30 | partly wired; 8 `move` and 14 `dedupe-with-port` targets not wired | cddl + sbin/bin/usr.sbin agent |
| `krb5`, `kerberos5` | 24 | 7 of 40 (`krb5`); 46 (`kerberos5`) | MIT krb5 partly wired; Heimdal `kerberos5` and `crypto/heimdal` left behind by decision | krb5/secure/crypto agent |
| `sys` | 3,154 | 0 of 952 | kernel and modules are not in the `//:world` member lists yet; `sys/modules` is imported as `pkgs/drivers/<module>` (401 generated BUILD files using the `kmod()` macro; see the sys/modules section) | kernel agent (#755); drivers: ports agent |
| `contrib` | 20,310 | see the table below | 77 of the vendored upstreams imported; the rest below | see below |
| `crypto` | 4,119 | n/a | imported except `libecc` (Heimdal left behind) | krb5/secure/crypto agent |
| `include` | 195 | n/a | imported (headers, consumed by the sysroot) | done |
| `share` | 3,600 | 31 `data_install` members | imported (slice `s6-share-etc`) as data packages under `pkgs/core/share/<dir>`; the source tree already had Bazel for it (the earlier audit looked at the monorepo). `share/mk` (optional, Bazel replaces the mk files), `share/sendmail` (no MTA by default), `share/examples/ipfilter` and the tests are not imported; every kept directory has a `data_install` target in `pkgs/core/data` (man, mandoc.db, doc, examples, syscons, vt, tabset, snmp, zoneinfo included), see [data packages](monorepo-data-packages.md) | share/etc agent |
| `etc` | 30 | 1 `data_install` member | imported (slice `s6-share-etc`) to `pkgs/core/etc`; `etc/sendmail` and `etc/mail` are optional (no MTA by default) | share/etc agent |
| `tools` | 4 | 0 of 218 | **not imported**: 4,016 files, no `BUILD.bazel`; all 218 classified targets are `test-only`; `tools/diag/prtblknos` is in `world_exclusions.txt` | unowned: test-only tier |
| `tests` | 2 | 0 of 280 | **not imported**: 250 files, no `BUILD.bazel`; all 280 classified targets are `test-only`; tests of imported packages travel with their package (`pkgs/*/tests`) | unowned: test-only tier |
| `release` | 0 | n/a | left behind: the 1.6 release set builds; 1.7 has `//release` and `//images` | none (decision) |
| `stand`, `rescue`, `packages`, `targets` | 14 (stand) | 27 (`stand`) | left behind: no i386/BIOS loaders, ZFS boot environments replace `rescue`, no pkg(8), no legacy target list | none (decision) |
| `toolchain`, `sysroot`, `build`, `config`, `nix` | 63 | n/a | imported (slices `sysroot`, `s3-build`, `nix`) | done |

## contrib items not imported

The ones that look unimported by old path but have their own package under a different path map rule (`bearssl` to
`pkgs/boot/libbearssl` (also `third_party/bearssl`), `libder` to `pkgs/devel/libder`, `openresolv` to `pkgs/net/resolvconf`, `wireguard-tools` to
`pkgs/net/wireguard-tools`, `com_err` was left behind for MIT krb5's, so there is no `libcom_err` package) are not listed.

| Directory | Status | Owner |
|---|---|---|
| `contrib/llvm-project` | imported only as far as the LLVM slice lands | LLVM/clang agent |
| `contrib/bionic-x86_64-string` | not imported; no package in the tree references it | unowned |
| `contrib/pjdfstest` | not imported; test-only (file system conformance suite) | unowned, test-only tier |
| `contrib/pnglite`, `contrib/spleen`, `contrib/terminus` | not imported; no package in the tree references them (console and boot fonts) | unowned, with `share` |
| `contrib/pnpinfo` | not imported; `//third_party/pnpinfo:pnpinfo` is named in `world_exclusions.txt` | none |
| `contrib/tzdata` | not imported; consumed by `share/zoneinfo`, which is not imported | unowned, with `share` |
| `contrib/sendmail`, `contrib/tcp_wrappers`, `contrib/telnet`, `contrib/ipfilter`, `contrib/tnftp`, `contrib/unbound`, `contrib/smart`, `crypto/heimdal` | left behind on purpose | none (decision) |

## What is left, and why it is not a mechanical slice

`libexec` needed no import: slice `s4-usr` selected it with `usr.bin` and `usr.sbin`, and every program the classification lists
is either a world member or left behind on purpose. The remaining directories that are not owned by another agent
(`share`, `etc`, `tools`, `tests`, and the small `contrib` items above) have **no Bazel build in the source tree**. The
importer copies and rewrites files; it cannot produce packages from BSD make data. Each needs a decision before an import:

1. `share/{man,misc,i18n,zoneinfo,termcap,skel,dict,snmp,syscons,vt,...}` and `etc/`: system data. Proposal: a data package per
   directory (`pkg_files` into the world staging tree, no compile except `localedef` for `share/i18n` and `zic` for
   `share/zoneinfo`, which are already imported programs). Needs the operator's decision on whether the man pages are
   shipped in the base image and on which `etc` files the installer owns (the `system/` tree is the installer's).
2. `tools` and `tests`: the classification marks all 497 targets `test-only`. Proposal: do not import them into `//pkgs`; import
   selected suites under `tests/freebsd*` when the package they test is wired, as the `tests` rows of the provenance already do.
3. `contrib/pjdfstest`, `spleen`, `terminus`, `pnglite`, `bionic-x86_64-string`: no consumer in the monorepo; import with the first
   consumer (fonts with the console font package, `pjdfstest` with the file system tests).

## Optional components (operator, 2026-12-21)

- **`share/mk`** (the `bsd.*.mk` files) is optional and not in the default set: Bazel rules replace them. No default package or rule loads a `.mk` file from it; the one default consumer of the package is `version_gen.awk`. It can be installed later through the app installation workflow.
- **MTA (sendmail)**: no MTA is installed by default. `share/sendmail`, `etc/sendmail`, `etc/mail`, `mailwrapper`, `mail.local` and `smrsh` are optional components.

### Default content that assumes an MTA

Found by reading the imported trees; not changed here (the files are imported byte for byte), for the closure work to decide:

- `pkgs/sysutils/rc/rc.conf` carries the `sendmail_*` defaults and `rc.d/sendmail` is in the rc package; `rc.d/virecover` calls sendmail.
- `pkgs/sysutils/periodic` (`daily/500.queuerun`) and periodic's output mailing to root assume a local mail delivery.
- `pkgs/core/etc/master.passwd` and `group` define `smmsp` and `mailnull`; `etc/mtree/BSD.root.dist` and `BSD.var.dist` create `/etc/mail` and the mail spool directories; `BSD.sendmail.dist` is imported but not installed.

## sys/modules (now `pkgs/drivers-<class>` and others), 2026-12-22

401 per-module BUILD files existed as `pkgs/drivers/<module>/BUILD.bazel` (moved to `pkgs/drivers-<class>/<module>` etc. on 2026-12-23; `pkgs/drivers/` now holds only `gen_kmod.py`, `gen_drm_kmod.py`, `kmod.bzl`, `systree.bzl` and `tests`), generated by `pkgs/drivers/gen_kmod.py` from each Makefile, static reading).
Status check: `bazel build --config=freebsd --keep_going //pkgs/drivers/...` on amd64 (at that date; the targets are now spread over the `drivers-*` categories) (msibsd, fresh output root): about 400 module targets build,
the one failure (`aout`) is left behind on purpose.

| Module | Status |
|---|---|
| `aout` | left behind on purpose (operator, 2026-12-22): a.out support is legacy and stays on 1.6.x only. `aout` now lives at `pkgs/sysutils/aout`. Its BUILD file is tagged `manual` so wildcard builds skip it; `build/world_exclusions.txt` already excludes it from `//:world`. (It also needs `vdso_ia32_offsets.h`, which `kernbuild_amd64` does not provide.) |
| `if_brcmfmac` | added by the ports agent (narqo/freebsd-brcmfmac 9adbe774, port patches applied); `:pkg` stamps the `//pkgs/kernel/core:kbi` digest. amd64 only |

The KBI target is `//pkgs/kernel/core:kbi` (`kbi_amd64`, `kbi_arm64`): the digest covers the global symbols of `kernel.full` and the generated kernel build directory.
Firmware: `wifi-firmware-kmod` (data, linux-firmware) and `gpu-firmware-kmod` (985 firmware modules, one per blob) are imported. aarch64 module builds are pending.

NVIDIA (operator decision 2026-12-22: the same as 1.6). `pkgs/drivers-gpu/nvidia-kmod` imports x11/nvidia-kmod 595.104.02 (amd64 only): `nvidia.ko`, `nvidia-modeset.ko` and the two GSP firmware modules, linked against the vendor's prebuilt `nv-kernel.o` and `nv-modeset-kernel.o`. The NVIDIA download is pinned by sha256 in `SOURCE.json`, fetched at build time and patched there with the port's patches; no proprietary file is committed. The licence text ships as `usr/share/licenses/nvidia-kmod/license.txt`. The port's LICENSE_PERMS (`dist-mirror pkg-mirror no-dist-sell no-pkg-sell auto-accept`, no RESTRICTED or NO_PACKAGE) are recorded as `license_perms` in the package metadata and in the index report as `no_sell` (and `no_redistribute` for `no-pkg-mirror` or `no-dist-mirror`): these packages may be mirrored and shipped free of charge but not sold, so any cache, release or installer step that sells or withholds must read those lists. The download has no click-through. `pkgs/drivers-gpu/nvidia-drm-612-kmod` imports graphics/nvidia-drm-612-kmod (nvidia-drm.ko, same pinned NVIDIA download and licence flags) against the pinned freebsd/drm-kmod 6.12.110 tree (`pkgs/drivers-gpu/drm-612-kmod`, which now also builds dmabuf, ttm, drm, radeon, amdgpu and i915 for amd64 with `gen_drm_kmod.py`, a static Makefile reader; aarch64 pending); the port's conftest probes run in the build action. The package does not yet depend on drm-612-kmod (drm.ko and the AMD, Intel and Radeon DRM drivers are not imported, and the loader spec plans to unify them under the Linux driver loader): until they are, nvidia-drm.ko cannot load. `pkgs/x11/nvidia-driver` imports x11/nvidia-driver 595.104.02 (the vendor's prebuilt 64-bit and 32-bit libraries, Xorg driver, GLX server module, tools, Vulkan/EGL/GLVND manifests, docs, licence) as a data package from the same pinned download under the unified /usr root, same `license_perms`; the port's file layout was reproduced from a real `make install` of the vendor Makefiles with the port's edits. rdeps: nvidia-kmod and libglvnd. Not yet built and therefore not in rdeps: graphics/egl-wayland, egl-x11, egl-wayland2 and xorg-server (or xlibre-server). `pkgs/x11/linux-nvidia-libs` imports x11/linux-nvidia-libs 595.104.02: the vendor's Linux `.run` is pinned by sha256 (`SOURCE.json` kind `file`, a new source_ref kind that keeps one pinned file in the tree) and unpacked in the build action; the port's install lists put the 64-bit libraries in `/compat/linux/usr/lib64`, the 32-bit ones in `/compat/linux/usr/lib`, with tools, manifests and the licence, same `license_perms`. Its Linux userland base `linux_base-rl9` is imported (see below) and is in rdeps with nvidia-kmod; the `xorglibs` and libglvnd parts of linux-rl9 are not built yet. drm-612-kmod is imported.

`pkgs/linux-compat/linux_base-rl9` imports emulators/linux_base-rl9 9.8 (Rocky Linux 9 base userland for the Linux ABI, amd64): 144 RPMs (x86_64, i686 libraries for 32-bit Linux programs, noarch data) pinned by sha256 in `SOURCE.json` (new source_ref kind `files`: a list of name, mirror urls and sha256, generated by `pkgs/linux-compat/gen_rpm_set.py` from the port's lists and distinfo), fetched at build time from the Rocky vault and never committed. The recipe follows the port: extract all RPMs, fold bin/lib/lib64/sbin into usr, extract filesystem last, remove what FreeBSD provides, brand the 64-bit loader, install under `/compat/linux`; links that point at run-time paths are in the `symlinks` attribute because Bazel rejects dangling links. The Linuxulator kernel side is `pkgs/kernel/linuxabi`. Other linux-rl9 ports (xorglibs, libglvnd, ...) are separate roots, not yet imported. aarch64 pending (the aarch64 RPM set).

Known fetch-stability issue (linux-rl9-libjxl): it is the one linux-rl9 RPM that comes from EPEL 9 rather than the Rocky vault, and EPEL drops superseded builds from `Everything`. `pkgs/linux-compat/linux-rl9-libjxl/SOURCE.json` pins `libjxl-0.7.2-2.el9.x86_64.rpm` by sha256 `feadf9606256e182301aef0c53fac0f7b240391766eb41a331d4d2e1cbe2e087` at `https://dl.fedoraproject.org/pub/epel/9/Everything/x86_64/Packages/l/libjxl-0.7.2-2.el9.x86_64.rpm`. If EPEL removes it, the build-time fetch fails; a maintainer should re-mirror that exact file (same sha256) and add the mirror URL to the `urls` list. It has not been mirrored anywhere. The Rocky vault files are stable.

nvidia-driver rdeps (complete): `pkgs/graphics/eglexternalplatform`, `egl-wayland`, `egl-x11` and `egl-wayland2` (NVIDIA, meson) and `pkgs/x11/xorg-server` 21.1.25 (xorg flavour with the port's FreeBSD patches; Xorg.wrap is setuid 4555 through the package modes) are imported as reference components, with libfontenc, libXfont2, libxkbfile, libxcvt, xkbcomp and xkeyboard-config (x.org tarballs). nvidia-driver lists egl-wayland, egl-x11, egl-wayland2, xorg-server, libglvnd and nvidia-kmod in rdeps. Differences from the port: xorg-server has no libunwind (only server backtraces) and no glamor (glamor needs libepoxy with GLX and the in-tree libepoxy is built without X11); revisit with libepoxy's X11 option. The xlibre-server flavour is not imported. mesa needed a fix first (#1101: meson picked the host's llvm-config22 instead of the in-tree LLVM 21.1.8).
glamor in xorg-server and Xwayland (open question): xorg-server is imported without glamor because glamor_glx.c includes `epoxy/glx.h` and the in-tree libepoxy (`pkgs/graphics/libepoxy`) is built with `-Dglx=no -Dx11=false`. Enabling glamor takes: libepoxy built with its X11 option (`-Dglx=yes -Dx11=true`, as the 1.6 port's default X11 option does; needs libX11 and the GL headers from libglvnd/mesa as dependencies), which changes libepoxy for every dependent and so rebuilds its GTK users (gtk30, gtk40, libadwaita and whatever else lists it), then `-Dglamor=true` in `pkgs/x11/xorg-server/BUILD.bazel`. Xwayland (`port:x11-servers/xwayland`, a root of the desktop manifest, not imported yet) needs checking against it: the 1.6 port depends on libepoxy and builds glamor by default, and without glamor Xwayland falls back to software (shm) rendering for X clients under Hyprland. If the desktop needs accelerated Xwayland, the libepoxy X11 option is a prerequisite of that import.
