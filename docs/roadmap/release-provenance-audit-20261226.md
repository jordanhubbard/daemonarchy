# Release provenance audit: are `base` and `desktop` built from monorepo sources on the farm? (2026-12-26)

- **Status:** active
- **Scope / notes:** read-only audit (nothing was built, no worker or USB stick was touched) of every component of `profiles/base.manifest.json` and `profiles/desktop.manifest.json`, for amd64 and aarch64, against the operator order that 1.7.0 ships only what was built from monorepo sources, on the farm, and not by the 1.6.x methods (make, poudriere, pkg) or from stand-in or prebuilt components.
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** the receipts below. **run** = a command was run, **read** = source read.
- **Audited commit:** `origin/main` 618f666e51 (#1201). The two release runs are at other commits (see Evidence).

## Status update, 2026-12-27 (added after the audit; the findings below are unchanged)

The audit below was made at `origin/main` 618f666e51 with farm data of 2026-12-26. `main` has moved (042c3a91b4 on 2026-12-28). Status of the four failing findings and of the open exceptions, from the merged PR descriptions and the tree (**read**; nothing here was re-run for this update):

**Fixed on `main` since the audit**

- **Finding 2, the 1.6.2 installer inputs: fixed for amd64** by #1206. loader, Lua, `ld-elf.so.1`, `install`, `geom_part.so`/`geom_label.so`, `makefs` are monorepo targets and the 1.6.2 base ISO fetch is gone from `MODULE.bazel` (`daemonarchy_1_6_2_base_amd64_iso` and `//release:boot16` no longer exist). Check 4 is historical. Still open: no aarch64 loader, runtime linker, kernel or image ([arm64 port status](arm64-port-status-20261227.md)).
- **Finding 1, toolchain, partly fixed.** #1204: `cc_*`, the kernel, `kmod_rule` and about 60 packages' genrules use tools built from the tree (clang, lld, ar, objcopy, ctfconvert, cpp, yacc, lex, rpcgen, awk, m4) instead of the worker's `/usr/bin`; a ktrace of the kernel and kmod rebuild showed no exec of the host cc, ld, ar, objcopy or cpp (amd64-msibsd). #1225: every `upstream_build` runs cmake, meson, ninja, gmake, pkgconf, patchelf and python from monorepo packages, with a guard that fails the action if a build tool resolves outside the tool roots; `fleet/config.json` no longer installs them on workers ([hermetic-build-tools.md](hermetic-build-tools.md)). aarch64 was not built for either.
- **Check 3 genrules (203 host `/usr/bin` calls): mostly fixed** by #1204 for the tools listed above. Remaining host execs per #1204: Bazel's genrule shell `/usr/local/bin/bash`, `/bin/sh`, and about 1,000 genrules using PATH `cp`/`sed`/`grep`.
- Check 1, `desktop` cache and commit exceptions: not changed by anything merged; see below.

**Open exceptions now**

1. **Stage 0 is a named exception** ([release-toolchain-stage0-20261227.md](release-toolchain-stage0-20261227.md)): the worker's cc builds clang, lld, libc and the sysroot libraries once.
2. **Hermetic compiler for `upstream_build`: not merged (still open on 2026-12-28).** #1209 (hermetic-cc, strict sysroot, worker audit) is open; until it lands `upstream_build` still sees the worker's `/usr/include`, `/usr/lib` and `/usr/local`, which is the cause of the hyprgraphics failure on `amd64-freebsd`. #1225 notes that its prologue and #1209's prelude conflict in `build/rules/pkg.bzl`.
3. **Prebuilt aether dist, Go and the other seeds, desktop manifest refs: not merged.** #1203 (aether from source, Go bootstrap, manifest refs, exceptions register) is still open on 2026-12-28 and carries no farm proof. Rust and Zig seeds, the NVIDIA and firmware blobs, the Raspberry Pi VideoCore modules, the Rocky RPMs and the two sibling-repo tarballs remain declared exceptions. chromium has no target until #1177 merges.
4. **Kernel configuration: fixed on `main`** by #1232 (bbcef3c8c4, 2026-12-28): the release kernel configs no longer carry WITNESS, INVARIANTS and the other debug options, a separate GENERIC-DEBUG exists, and kmod `opt_*.h` come from the kernel's own `kernel_gen`. (An earlier version of this update said the opposite; that was wrong.) The kernel link and `kplan` no longer use host `ld`, `objcopy` or `python3.12` per #1204 (`kplan.lua`).
5. **No farm run at the release commit.** Neither audited run covers `main`; #1204, #1206, #1225 and the `zfs.ko` and image targets have only the single-worker evidence in their PRs. The ledger still does not distinguish a worker execution from a remote cache hit.
6. **Sets (read of `build/nix/world/BUILD.bazel` at 042c3a91b4):** `base_set` and `desktop_set` are still produced by one `dist_set` loop over the same package list (they differ only in the manifest used for the report), and the manifest `port:` roots are not selected by it, so findings 3 and the port-root gap of Check 4 stand. Added to the sets' neighbours since the audit: the installer work (#1226 boot entry first and dialog UI, #1233 console muted from boot, #1234 and #1235 configurator screens, first-boot program and answers file) and reference tool packages (#1238 tsc, #1239 bindgen, #1240 esbuild, #1241 rustfmt); none of these changes the sets' composition as read.
7. **aarch64:** no image, kernel in no set, no loader or rtld.
8. Not changed: `//build/sysroot:native_cc` default and the worker's `/usr/bin` still used by any rule not covered by #1204 and #1225 (the 17 cargo, go and python recipes that set their own PATH, the legacy `port()` machinery).

## Policy update, 2026-12-28 (the findings and the verdict below are unchanged)

The operator relaxed the rule that produced finding 1 (the toolchain is the worker's) and part of open exception 8: base utilities and other ubiquitous or very large host tools, and the stage-0 compiler, may be the worker's. The claim "built from monorepo sources" is read as: sources from the tree or pinned upstream, build tools that decide the result and the libraries that ship from monorepo packages, and guards against accidental worker pollution; it is not "no host tool at all". Open exception 2 changed: #1209's hermetic-cc is the guard against `/usr/local` and stale libc++ headers. See [build-environment-policy-20261228](build-environment-policy-20261228.md). Findings 2 to 4 are not affected.

## Verdict

**1.7.0 cannot truthfully claim "built from monorepo sources on the farm" today.** Sources are mostly right (monorepo tree or sha256-pinned upstream), and the ledger shows the base closure built by farm tasks on workers. Four things fail the claim as worded:

1. **The toolchain is the worker's FreeBSD, not ours.** Every compile uses the host `/usr/bin/cc`; every `upstream_build` (180 targets, 21 of them in `base`) runs the host's `cmake`, `meson`, `ninja`, `gmake` and `pkgconf`, which the worker profile (`fleet/config.json`) installs with `pkg`.
2. **The installer image carries 1.6.2 binaries** (loader, Lua, `ld-elf.so.1`, `install`, geom libraries), made by the 1.6.x release process.
3. **`desktop` is not whole.** Five refs have no target (chromium, nvidia kmods, brcmfmac, hyprland-preview-share-picker) and the last run still had failures and pending nodes. `desktop_set` has the same content as `base_set`.
4. **No farm run covers the release commit.** One run is on a commit that is not on `main`, the other is two commits behind `main` and still in progress. The `zfs.ko` and image targets post-date both.

## Table

| Component class | amd64 | aarch64 | Verdict |
| --- | --- | --- | --- |
| Farm-built, ledger BUILT, at one commit: `base` closure | 4707/4707 at 045613e3a4 and at 23dd5f42f9 | 4523/4526 at 045613e3a4 (3 pending: clang-format, lldb, lldb-server); 4526/4526 at 23dd5f42f9 | EXCEPTION (not at the release commit; aarch64 pending) |
| Farm-built: `desktop` closure | 4851/4867 at 045613e3a4 (hyprgraphics FAILED, 15 more blocked or pending); 4867/4867 at 23dd5f42f9 | 4704/4735 at 045613e3a4; 4731/4735 at 23dd5f42f9 (aether FAILED) | FAIL |
| Desktop manifest refs with no target | 5 refs: `www/chromium`, `x11/hyprland-preview-share-picker`, `net/if_brcmfmac-kmod`, `x11/nvidia-kmod`, `graphics/nvidia-drm-612-kmod` | same 5 (the nvidia and brcmfmac refs are amd64 components) | FAIL |
| Source provenance: tree or hash-pinned upstream | 480 SOURCE.json, 460 sha256-pinned; exceptions below | same | EXCEPTION |
| Toolchain: C/C++ (`cc_*`, `kmod_rule`, kernel) | host `/usr/bin/cc`, `ar`, `nm`, `objdump`, `strip`; headers and libc from the monorepo sysroot (default) | same | EXCEPTION |
| Toolchain: `upstream_build` (180; 21 in `base`, 161 in `desktop` on amd64, 178 on aarch64) | host cmake/meson/ninja/gmake, host cc and `/usr/include` | same | FAIL |
| Toolchain: genrules (1274) | 203 call host `/usr/bin` tools (cpp, rpcgen, yacc, lex, uudecode, uuencode, cc, ld, awk, sed, tar, m4) | same | EXCEPTION |
| Kernel (`//pkgs/kernel/core`, GENERIC) | built from the tree by the farm; `kernel_link` runs host `ld`, `objcopy`, `size`; `kplan.py` runs host `python3.12` | `kernel_arm64` built by the farm; in no set | EXCEPTION (amd64), FAIL (aarch64: no image) |
| Kernel modules | 900/900 `kmod_rule` built by the farm; `zfs.ko` (`//pkgs/filesystems/zfs-kmod:zfs`) not in any run | no `zfs-kmod` for aarch64 | EXCEPTION |
| Installer image | 1.6.2 loader, Lua, `ld-elf.so.1`, `install`, geom libs | no image, no inputs wired | FAIL |
| Prebuilt binaries and blobs | see Check 2 | see Check 2 | EXCEPTION |
| Legacy methods (make, poudriere, pkg) inside builds | none in genrules or `upstream_build` recipes (only `pkg`-installed tools on workers) | same | PASS for recipes, FAIL for worker tools |

## Evidence

Run directories under `~/.local/share/farm-o13y/` (**run**, jq over `release.ledger.jsonl`):

| Run | Commit | On main | Workers | Result |
| --- | --- | --- | --- | --- |
| `release-20261225-1017` | 23dd5f42f9ce | no (branches `release-ledger`, `fleet-progress`) | amd64-macdaemon, amd64-freebsd, amd64-ubumeh-1, amd64-msibsd, arm64-lyf, arm64-cxw | complete, exit 1: 12981 built, 10 failed; resumed 4 times, every event at this commit |
| `release-20261226-confirm` | 045613e3a462 (#1199) | yes, 2 commits behind 618f666e51 | amd64-macdaemon, amd64-freebsd, amd64-msibsd, arm64-lyf, arm64-cxw | `complete: false`; `already_built: 0`, `resumed: false` |

- Every `node_built` event (30374 and 9555) has a `worker` and a `task`, none is local, none names a commit other than its run's. Nothing is carried over from an earlier commit inside a run.
- The closure per manifest and ABI was rebuilt from the manifests and the cached graphs in `~/.cache/farmctl/` (`graph-6ef9fa2e…` amd64, `graph-08872e73…` aarch64, matched to the run by node overlap). The root counts match the report exactly (base 2541 amd64, 2363 aarch64; desktop 2383 aarch64; desktop amd64 2557 against the reported 2556: `//pkgs/www/epiphany:epiphany` is a root I count and the run does not).
- Closure sizes: base 4707 amd64 / 4526 aarch64; desktop 4867 / 4735.
- Desktop failures and gaps in `045613e3a4` (**run**): amd64 `//pkgs/graphics/hyprgraphics:hyprgraphics` FAILED on `amd64-freebsd` (task 1798351394-f82f00cd), which blocks hyprland; pending quickshell, owe, owe-lockfeed, aether, udiskie. aarch64 pending: epiphany, aether, hyprland, owe, owe-lockfeed, quickshell, and the three clang-dev targets. In `23dd5f42f9` hyprgraphics was BUILT on `amd64-ubumeh-1` and `arm64-lyf`: the same target passes on one worker and fails on another, which is what a host dependence looks like.
- The kernel: `//pkgs/kernel/core:kernel` (CPU chosen by `select`) is a `//:world` member, built at both commits on both ABIs. The image uses the explicit `kernel_amd64`, which the farm built only at 23dd5f42f9 (workers amd64-freebsd, amd64-ubumeh-1), and never at 045613e3a4.

## Check 1: ledger and commit

- **PASS** for the claim "built by a farm task on a worker": all rows carry worker and task.
- **EXCEPTION** commits: 23dd5f42f9ce is not an ancestor of `main`. 045613e3a462 is on `main` but `main` is now 618f666e51; the two later PRs changed `pkgs/core/etc`, `libpam`, `devfs`, `libc`, `dhclient`, `login`, `devd`, `getty`, `newsyslog`, `services_mkdb`, `sysctl`, `daemonarchy-install/cc/cli.cc` (the installer is a base root), added `zfs-kmod`, and changed `MODULE.bazel`. Those targets have no ledger entry at the release commit.
- **EXCEPTION** what BUILT means: the chunks run Bazel with `--remote_cache=… --remote_upload_local_results` (`system/farmd-cpp/fanout.cpp`), so a target may be a remote cache hit of an action another worker (or an earlier commit with identical inputs) executed. The ledger does not record hits. The `fill` mode with `--noremote_accept_cached` exists in `farm_driver.cpp` but the release run does not use it.
- The `everything` manifest is not audited here.

## Check 2: source provenance

Tree-vendored sources (`"vendored": "src"`, 400 SOURCE.json) are in the monorepo. 455 SOURCE.json are `tarball` with a sha256; 113 of those come from `distcache.freebsd.org`, 147 from codeload.github.com. Exceptions, by kind:

**Prebuilt toolchain seeds (hash-pinned, official upstream binaries).** `MODULE.bazel` `http_file` for Go 1.26.12 (`go_bootstrap_*`), Rust 1.100.1 (`rust_*`, SOURCE.json says "SEED EXCEPTION") and Zig 0.16.0 (`zig_*`). In the desktop closure: `//pkgs/lang/go`, `//pkgs/lang/rust`, `cargo-c`; not in `base`.

**A 1.6.x release asset in the build graph.** `MODULE.bazel`: `daemonarchy_1_6_2_base_amd64_iso` is `https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-base-1.6.2-amd64.iso.xz` (sha256 4e9c211d…). Used only by `//release:boot16` (Check 4).

**Prebuilt binaries and blobs.**
| Item | Where | Note |
| --- | --- | --- |
| aether frontend dist | `pkgs/x11-themes/aether/SOURCE.json` `extra_archives`: `jordanhubbard/freebsd-ports` release `aether-4.30.0-frontend-dist` (sha256 5a051ea1…) | Vite output built on FreeBSD amd64 and uploaded to the legacy ports repo. arm64 cannot build it (rolldown, lightningcss, tailwind oxide have no binding). Replace with a source build, or move the asset to a monorepo-owned store with its build recorded |
| rpi VideoCore modules | `pkgs/drivers-gpu/rpi-videocore-linux/SOURCE.json`: Raspberry Pi OS `linux-image-6.12.96+rpt-rpi-v8` .deb (sha256 9d6046e8…) | vc4.ko, v3d.ko extracted byte for byte, by design ("Tier B"); in the aarch64 desktop closure |
| NVIDIA | `x11/nvidia-driver`, `x11/linux-nvidia-libs`, `drivers-gpu/nvidia-kmod`, `nvidia-drm-612-kmod`: `download.nvidia.com` 595.104.02, fetched at build time | vendor binaries by decision (operator 2026-12-23); sha256 pinned. The kmods are not built by any release run (dir mismatch below) |
| Wi-Fi and GPU firmware | `net/wifi-firmware-kmod` (linux-firmware 20260410), `graphics/gpu-firmware-kmod` (freebsd/drm-kmod-firmware 20260519), `sysutils/apple-firmware`, `core/share/firmwares/iwm` (`.fw` in `kernel/core/contrib/dev/iwm`) | firmware blobs; the two kmod BUILD files are generated by `gen_*_firmware.py` |
| Rocky Linux 9 RPMs | `pkgs/linux-compat/linux_base-rl9` and 19 `linux-rl9-*` (SOURCE.json `files`, a sha256 per RPM, urls under the dl.rockylinux.org vault) | prebuilt Linux userland; not in the base or desktop closure |
| cargo and Go module caches | 8 `cargo_vendor`, 2 `go_modcache` SOURCE.json (hyprland-preview-share-picker, herdr, librsvg2, cargo-c, aether, cliamp, ...) | crates and modules by lockfile hash, not vendored sources |

**Sibling-repo sources of the legacy group.** `pkgs/x11-wm/daemonarchy` is `codeload.github.com/jordanhubbard/daemonarchy-desktop/tar.gz/ec2a0082…` and `pkgs/x11-wm/omarchy-freebsd` is `…/omarchy-freebsd/tar.gz/3e8359b4…`. They are pinned by commit, but the desktop layer is not in the monorepo (AGENTS.md: new development belongs in the monorepo).

**Manifest refs that point at nothing.** `port:` refs resolve to `pkgs/<origin>`, but five directories moved or never existed: `www/chromium` (no target anywhere), `x11/hyprland-preview-share-picker` (now `pkgs/x11-wm/hyprland-preview-share-picker`), `net/if_brcmfmac-kmod` (now `pkgs/drivers-wireless/if_brcmfmac`), `x11/nvidia-kmod` and `graphics/nvidia-drm-612-kmod` (now `pkgs/drivers-gpu/…`). The release run reports them as `unbuilt_refs`. Also `x11-servers/xwayland` (component `cuda`, default off) has no directory.

**1.6.x references in BUILD/.bzl/SOURCE.json/MODULE.bazel.** Only the ISO above. Everything else is comments ("Imported from daemonarchy-ports", the SOURCE.json `origin` strings) and the FreeBSD pkg trust key `pkg.freebsd.org.2013102301` shipped by `//pkgs/core/share/keys`. `release/current.json` and `release/checkouts.json` (1.6.2 feeds) are data files used by tests, not by builds. No `poudriere`, `pkg` or `fetch` command appears in any genrule or `upstream_build` recipe (**run**, over 1274 genrule `cmd` and 180 `upstream_build` `cmd` from `bazel query --output=streamed_jsonproto`).

## Check 3: toolchain provenance

Reported from the rule definitions and `bazel query` on the union of the four closures (4981 labels, both ABIs and manifests; **run** on sparky, loading phase only).

Rule kinds: cc_binary 1620, genrule 1274, kmod_rule 949, cc_library 653, filegroup 182, upstream_build 180, alias 32, data_install 30, static_archive 13, daemonarchy_pkg 11, nix_pkg 10, pkg_root 6, kernel_kbi 6, kernel_* 8, other 8.

| Rule kind | Count | Compiler and tools actually used |
| --- | --- | --- |
| `cc_binary`, `cc_library`, `static_archive`, `kmod_rule` | 3235 | `build/toolchain/cc_toolchain_config.bzl`: `cc`/`ld`/`cpp` = `/usr/bin/cc`, `ar` `/usr/bin/ar`, `nm`, `objdump`, `strip` in `/usr/bin`. `--//build/sysroot:native_cc` defaults to False and the farm does not pass it, so the in-tree clang and lld (`//pkgs/toolchain/clang-dev`) are built but not used. Headers (`hermetic`) and libc, crt (`hermetic_link`) default to the monorepo sysroot |
| `kernel_gen`, `kernel_objs`, `kernel_link` | 6 | cc toolchain's compiler; `kernel_link` runs `/usr/bin/ld`, `/usr/bin/objcopy`, `/usr/bin/size`, `/bin/sh`; `kplan.py` runs `/usr/local/bin/python3.12`; `config`, `rpcgen`, `file2c`, `ctfmerge` are monorepo-built (`kernel.bzl`, `ksrc.bzl` `_TOOLS` lists the host tools it fingerprints) |
| `genrule` | 1274 | 607 name monorepo tools (localedef 181, clang-tblgen 135, llvm-tblgen 132, rpcgen 30, gensnmptree 25, ...); 203 call a host `/usr/bin` path: `cpp` 106, `rpcgen` 54, `yacc` 32, `lex` 26, `uudecode` 20, `uuencode` 7, `cc` 5, `awk` 3, `ld` 2, `sed`, `tar`, `m4`, `csh` 1 each; the rest rely on PATH `cp`, `sed`, `awk`, `grep`, `printf`, `mktemp` |
| `upstream_build` | 180 | `run_shell` with no toolchain. `dep_env.sh` puts monorepo tool roots first, then the host PATH. `cmake` is called by 54 recipes, `meson` 57, `ninja` 56, `make`/`gmake` 41, `/usr/local/bin` appears in 43, `/usr/lib` in 154, `/usr/include` in 8; `pkgs/devel` has no cmake or meson package, so these are the host's. Only 17 recipes list a monorepo `tools` entry (python312, gobject-introspection, wayland, rust, go, ...). Counts are lower bounds: recipes that source shared shell snippets are not expanded |

By build system: meson 57, cmake 53, autotools 38, custom 17, gnu_configure 12, make 2, b2 1. Base closure (21 `upstream_build`): cmake 7 (brotli, libblake3, libgit2, nlohmann-json, oniguruma, toml11, libcpuid), meson 1 (**nix**), make 1 (**git**), b2 1 (boost), gnu_configure 11 (**curl, bash, sudo, tmux, jq**, libevent, editline, libsodium, boehm-gc, lowdown, libnghttp2).

Host tools come from the worker, and the worker profile installs them with FreeBSD `pkg` (`fleet/config.json` `packages`: bazel9, cmake, ninja, meson, gmake, pkgconf, bison, flex, python312, ruby, node, npm, autoconf, automake, libtool, nasm, ...). So the farm's results depend on each worker's base system and pkg state: hyprgraphics failed only on `amd64-freebsd` because of a stale `/usr/include/c++/v1/setjmp.h` (another agent is fixing hermeticity; this is the size of the problem).

## Check 4: 1.6.2 stand-ins in the amd64 installer image

Source: `release/BUILD.bazel`, `release/media.bzl`, `docs/roadmap/installer-media.md` (**read**). `//release:boot16` unpacks the 1.6.2 base ISO (`xz`, `tar` of the build host) and everything below comes out of that one tar.

| 1.6.2-derived file | In the image as | Replace with | Builds today |
| --- | --- | --- | --- |
| `boot/loader.efi` | ESP `EFI/BOOT/BOOTX64.EFI`, live `/boot`, and the installer copies it to the installed ESP (`INTERIM_LOADER_SOURCE`, `plan.cc`) | a `stand/` loader built in the tree (BOOT-001); `pkgs/boot` has `libsecureboot`, `efi` headers and tools but no loader | no |
| `boot/lua/*.lua` (21 files in `loader16_install`, whole `boot/lua` in the live root) | `/boot/lua` | the loader's Lua, imported with `stand/`. `secureboot/brand-daemonarchy.lua` is the only one in the tree, and the image still takes the 1.6.2 copy | no |
| `boot/defaults/loader.conf`, `boot/device.hints`, `boot/loader.4th`, `boot/fonts`, `boot/images` | `/boot` | the same import | no |
| `libexec/ld-elf.so.1` | `rtld16` in `bootstrap16_install` | `//pkgs/libc/rtld-elf`: sources present (`rtld.c`, `reloc.c`, `rtld_start.S`, amd64 and aarch64), but the BUILD has only `rtld_headers`, `rtld_paths.h` and `rtld.1`. Needs an `rtld` target and wiring in `comp_libexec.bzl` ("PROG has no member") | no |
| `usr/bin/install` | `install16` | `//pkgs/sysutils/xinstall:install` | **yes**, built by the farm on both ABIs and a `//:world` member; the component in `comp_usr_bin.bzl` ("PROG ['xinstall'] has no member") installs only the man page. Wiring only |
| `lib/geom/geom_part.so`, `lib/geom/geom_label.so` | `geom_part16`, `geom_label16` | sources are in `pkgs/filesystems/geom/part` and `label` (`geom_part.c`, `geom_label.c`) with no BUILD file; the other geom classes are the same | no |
| `sbin/gpart` link | monorepo `symlinks` entry | a `gpart` component | link only |

Also not monorepo: the image rule runs the build host's `/usr/sbin/makefs`, `/usr/bin/mkimg`, `/usr/sbin/pwd_mkdb`, `/sbin/sha256`, `xz`, `tar`, `stat`. Targets exist for `mkimg`, `pwd_mkdb` (both built by the farm) and `makefs` (only `cd9660_headers`); the `host`, `elfcopy`, `mtree` components are also unwired. The installed live `rc.d/fsck` is replaced by a no-op (`release/live/fsck`). `build/nix/world:{base,desktop}_set` list only world components, farmd, shims, etc and the release installs; the **port roots (nix, git, bash, curl, sudo, tmux, jq, lua, ca_root_nss) are not in the set** although the manifest names them and farm-built `upstream_build` targets exist (`jq_nix` and `sudo_nix` exist, nothing selects them). `desktop_set` equals `base_set`. aarch64: `media.bzl` accepts `arch = "aarch64"` but no aarch64 1.6.2 input, kernel or set is wired, and the aarch64 set has no kernel.

The image from the receipts (`installer_image_amd64_base.img`, sha256 f6955ef1…) was built by one `bazel build` on `amd64-ubumeh-1` (**read**, installer-media.md), not by a farm release run, and its set, `kernel_amd64` and `zfs.ko` post-date the ledger of the confirm run (`zfs-kmod` and `release/` arrived in #1200).

## Check 5: kernel

- Built from the monorepo: `//pkgs/kernel/core:kernel_amd64` (`kernel_build(name = "kernel_amd64", arch = "amd64")`, `tags = ["manual"]`), config **GENERIC** (`kplan_amd64.bzl`: `ident 'GENERIC'`, machine amd64; `kplan_check_amd64` regenerates it from the in-tree `config(8)`). The sources are `@ksys` (the in-tree `pkgs/kernel/core`, with `linuxabi` and `linuxdrv` overlays). The booted kernel reported `FreeBSD 16.0-CURRENT GENERIC` with WITNESS and INVARIANTS on.
- Not hermetic: link and strip use host `/usr/bin/ld`, `objcopy`, `size`; `kplan.py` uses host `python3.12`; the compiler is the host `cc` (Check 3).
- Image path: `//release:kernel_file` copies `kernel_amd64/kernel`; `//release:kernel_install` puts it in the set. Farm evidence: `kernel_amd64` BUILT at 23dd5f42f9 (tasks 1798226591-add6225c, 1798242423-4f586e9b on amd64-freebsd and amd64-ubumeh-1, and two later); not at 045613e3a4; `kernel` (the `select` target) BUILT at both.
- Modules: `opensolaris.ko` is `//pkgs/filesystems/opensolaris:opensolaris`, a world member BUILT on both ABIs at both commits. `zfs.ko` is `//pkgs/filesystems/zfs-kmod:zfs`, amd64 only, a `kmod` with a hand-kept source list (the in-tree `sys/modules/zfs/Makefile` is stale); no ledger entry, because it arrived after both runs. All 900 `kmod_rule` labels in the amd64 closure are BUILT in both runs (949 across both ABIs).
- aarch64: `kernel_arm64` is BUILT by the farm on both runs, and is in no set or image.

## What must change before 1.7.0 can say it

1. **One farm run at the release commit** (after the changes below), `--resume` not used across commits, with a ledger that proves execution: run the final pass with `--noremote_accept_cached` (or record cache hits in the ledger) so BUILT means "executed on a worker".
2. **Make `//build/sysroot:native_cc` the default and have the farm pass it**, then switch the kernel link and kmods to the in-tree `ld.lld` and `llvm-objcopy`/`llvm-size`. Until then the claim has to say "compiled by the worker's FreeBSD clang against the monorepo sysroot". Owner: the hermeticity work already in flight.
3. **Give `upstream_build` a toolchain.** Add monorepo packages for `cmake`, `meson` and `samurai`/`ninja` (`pkgs/devel/ninja` and `gmake` exist), put them in `tools`, set `CC`, `CXX` and `-nostdinc`/sysroot flags from the toolchain, stop appending the host `PATH` in `dep_env.sh`, and drop the `pkg`-installed build tools from `fleet/config.json` as each lands. Base needs first: cmake (7 targets), meson (nix), make (git).
4. **Replace the 1.6.2 image inputs**: `rtld` target for `ld-elf.so.1`; wire `//pkgs/sysutils/xinstall:install`; BUILD targets for `geom_part.so` and `geom_label.so`; import `stand/` (loader.efi, Lua, defaults, hints) from `daemonarchy-src` into the tree; delete `daemonarchy_1_6_2_base_amd64_iso` from `MODULE.bazel`; use `//pkgs/filesystems/mkimg`, `makefs`, `pwd_mkdb` as tools of `installer_image`.
5. **Fix the desktop manifest**: point the five refs at the real packages (`pkgs/x11-wm/hyprland-preview-share-picker`, `pkgs/drivers-wireless/if_brcmfmac`, `pkgs/drivers-gpu/nvidia-kmod`, `nvidia-drm-612-kmod`) or move the directories; give chromium a target or remove it from the manifest; resolve hyprgraphics, quickshell, owe, udiskie, epiphany and aether on both ABIs.
6. **Put the manifest port roots into the sets** (`nix`, `git`, `bash`, `curl`, `sudo`, `tmux`, `jq`, `lua`, `ca_root_nss` as `nix_pkg`) and give `desktop_set` real desktop content; wire an aarch64 kernel and image.
7. **Replace or declare the remaining exceptions**: the aether frontend dist (build from the lockfile in the monorepo, or keep it as a recorded exception), Go, Rust and Zig seeds (declare as seed exceptions in the release notes, or bootstrap), the `daemonarchy-desktop` and `omarchy-freebsd` tarballs (import into the monorepo), firmware and NVIDIA blobs (declare), the Raspberry Pi VideoCore `.ko` files (declare).
8. **Replace host `/usr/bin` tools in genrules** with the monorepo ones that already exist: `//pkgs/toolchain/rpcgen`, `//pkgs/devel/lex`, `//pkgs/devel/yacc` or `//pkgs/lang/byacc`, `//pkgs/devel/m4`, `//pkgs/textproc/awk`, `//pkgs/core/sed`; add `uuencode` and `uudecode`.

## What could not be verified

- **Which compiler and headers each action really used.** The ledger records worker and task, not the command line; I did not read task logs and did not touch any worker. The toolchain facts come from the rule definitions, the default flag values and the farm's flags (`fanout.cpp`, `farm_driver.cpp`); an override in a farm config or worker `.bazelrc` would not be seen. `farmctl` is not on this host's PATH, so I did not run `--list-graph --abi-graph`.
- **Whether a BUILT node was executed or replayed from the shared cache** (`cache_url` in `farm-release-8.json`).
- **That the cached graphs are the ones the runs used.** They are matched by overlap with the ledger (4866/4866 amd64 labels built, 4704/4735 aarch64 by the confirm run); the graph is the run's own cquery or query output, but its key is a hash I could not invert.
- **Rule-kind and recipe counts** are static: one `bazel query` over the union of the four closures, not per ABI. `upstream_build` command counts are lower bounds.
- **Where the workers' `pkg` packages come from** (the FreeBSD repository or a Daemonarchy 1.6.x one): `fleet/config.json` only names them.
- The release driver was still running; the confirm run's numbers are a snapshot (`release.json` of the time of reading).
- During the audit the shared checkout on sparky was switched from `review/hermetic-builds` to `main`; I read `origin/main` 618f666e51 through a private worktree.
