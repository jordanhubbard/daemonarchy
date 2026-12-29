# 1.7.0 prebuilt artifacts and dangling references: status, replacements and the named exceptions (2026-12-26)

- **Status:** active
- **Scope / notes:** the fetched prebuilt artifacts and dangling references named by the [release provenance audit](release-provenance-audit-20261226.md) (PR #1202): what was replaced, what was found not to be an exception, and what remains with the exact cost of removing it. Operator order of 2026-12-26: 1.7.0 amd64 is built entirely from monorepo sources on the farm.
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** the receipts below. **run** = a farm build or command was run, **read** = source read.

## Summary

| # | Item | Result |
| --- | --- | --- |
| 1 | aether frontend dist (prebuilt release asset in `jordanhubbard/freebsd-ports`) | replaced: the frontend is built from the lock file; rolldown, tailwind oxide and lightningcss are built from hash-pinned source (below) |
| 2 | Raspberry Pi `vc4.ko`, `v3d.ko` from a Raspberry Pi OS `.deb` | not replaced; the source is identified and hash-pinned here, the build is a kbuild port (below) |
| 3 | 1.6.2 base ISO (`daemonarchy_1_6_2_base_amd64_iso`) | removed on `main` by #1206 (amd64); this change had named it as still needed, which is no longer true (below) |
| 4 | `daemonarchy-desktop` and `omarchy-freebsd` tarballs | not an exception: both are already in the tree (below) |
| 5 | Go, Rust and Zig seeds | Go: amd64 now bootstraps from source (`//pkgs/lang/go-bootstrap`), aarch64 keeps the seed; Rust and Zig stay as hash-pinned seeds; cost of removal below |
| 6 | Five desktop manifest refs with no target | fixed: four point at the real targets, chromium is removed with a reason (below) |
| 7 | Vendor blobs | listed below as the only legitimate named exceptions |

## 1. aether frontend: built from source

The 4.30.0 frontend (Svelte 5, Vite 8) used to be a `frontend/dist` built once on FreeBSD amd64 and published as a GitHub release asset of the legacy ports repository (`SOURCE.json` `extra_archives`), because rolldown (Vite 8's bundler), tailwind oxide and lightningcss ship no FreeBSD arm64 binding. Even on amd64 the dist had been made with the npm registry's prebuilt `freebsd-x64` bindings.

Now:

- `//pkgs/devel/rolldown-binding` (rolldown 1.2.7, `rolldown_binding`), `//pkgs/devel/tailwindcss-oxide` (tailwindcss 4.2.4, `tailwind-oxide`), `//pkgs/devel/lightningcss-node` (1.32.0) and `//pkgs/devel/lightningcss-node-vite` (1.33.0, the copy Vite 8 nests in `node_modules/vite`) are `node_native_rust` components (`build/rules/node_native.bzl`): a hash-pinned upstream tarball from GitHub (`SOURCE.json`), every crate of its `Cargo.lock` fetched by the lock file's own checksum (`cargo_vendor`), built with `//pkgs/lang/rust` as a `cdylib` and installed as `usr/share/node-native/<name>/<file>.node`. No prebuilt binding is fetched.
- `SOURCE.json` of aether has a new `npm_lock` key (`build/fetch/source_ref.bzl`): every non-optional package of `frontend/package-lock.json` is fetched from its `resolved` URL by the lock file's `integrity` (sha512) and unpacked to `npm/node_modules/...`. Optional packages are the per-platform prebuilt binaries and are never fetched.
- The aether recipe copies the four bindings where the packages' own loaders look (`@rolldown/binding-freebsd-<arch>`, `@tailwindcss/oxide-freebsd-<arch>`, `lightningcss-freebsd-<arch>`, and the nested copy under `vite/node_modules`), runs `vite build`, and embeds the result with `go:embed` as before. The same recipe builds on both ABIs.
- `extra_archives` and the release asset are gone from `SOURCE.json`.

Still not from source here: **node** itself. The Vite run uses the worker's `/usr/local/bin/node` (installed by `pkg`, `fleet/config.json`), like the other host build tools; there is no node package in `pkgs/`. A node (V8) build from source is a separate component and belongs with the host build tools work. The npm packages are JavaScript source from the registry by integrity; they are not binaries.

## 2. Raspberry Pi vc4/v3d modules

`//pkgs/drivers-gpu/rpi-videocore-linux` extracts `vc4.ko`, `v3d.ko`, `drm_shmem_helper.ko` and `drm_dma_helper.ko` byte for byte from the `linux-image-6.12.96+rpt-rpi-v8` `.deb` (the "Tier B" boundary of the [Linux driver loader specification](linux-driver-loader-spec.md)).

The source of exactly those binaries is the Raspberry Pi OS source package, which is in the same archive and can be pinned by hash:

| File (`https://archive.raspberrypi.com/debian/pool/main/l/linux/`) | sha256 |
| --- | --- |
| `linux_6.12.96.orig.tar.xz` (vanilla 6.12.96) | `7d2e1b5d5ab36b3a01856e71782dad2a54e634fb2b37c0a42998def3bbf957c1` |
| `linux_6.12.96-1+rpt1.debian.tar.xz` (67-patch quilt series, `rpi.patch`, config fragments) | `bcef4fe6f240c828b9966ffc57881e71f7f7b8c345100fa3d904140cd5180ff2` |

(from `linux_6.12.96-1+rpt1.dsc`). Building the four modules from it is a Linux kbuild build (`ARCH=arm64 LLVM=1`, the `rpi-v8` config layered from `debian/config`), run on the FreeBSD worker, with `modpost` and the other host programs compiled with the host compiler, and then checked against the loader tests (`rpi_videocore_binary_test`, relocation of the 2,394 and 8,256 relocations, `vermagic` `6.12.96+rpt-rpi-v8`). That is **not done** in this change; see the cost under "What remains".

## 3. The 1.6.2 base ISO

Removed by #1206 (amd64): the loader, `boot/lua`, `ld-elf.so.1`, `install` and the geom modules are monorepo targets, and neither `daemonarchy_1_6_2_base_amd64_iso` nor `//release:boot16` exists any more (**read**, `grep` over `MODULE.bazel` and every BUILD file on `main`). An earlier version of this note named the ISO as an exception with one consumer; that was true before #1206 and is not now. Not covered: aarch64 has no loader, runtime linker or image yet ([arm64-port-status-20261227](arm64-port-status-20261227.md)).

## 4. Sibling-repo sources

`pkgs/x11-wm/daemonarchy` (`jordanhubbard/daemonarchy-desktop` ec2a0082) and `pkgs/x11-wm/omarchy-freebsd` (`jordanhubbard/omarchy-freebsd` 3e8359b4) are **already vendored**: `SOURCE.json` has `"vendored": "src"`, the tree is under `src/` (18 and 81 files), the BUILD files read `glob(["src/**"])`, they are not in `build/fetch/source_refs.json`, and nothing fetches the tarball at build time. `srcref digest` of each `src/` equals the `result_digest` of its `SOURCE.json` (**run**: `370690dc...` and `3bb7218d...`). The audit read the `url` field as a fetch; it is provenance. No change needed. The retained `url` and commit say where the import came from.

## 5. Go, Rust and Zig seeds

These are the three hash-pinned binary seeds in `MODULE.bazel`. They are not in the base closure; they are in the desktop closure through `lang/go` (aether, cliamp, lazydocker), `lang/rust` (hyprland-preview-share-picker, librsvg2, cargo-c, usage, tensaku, tzupdate, herdr, ttfx and the three native bindings above) and `lang/zig` (herdr).

| Seed | What it is | Source bootstrap | Cost |
| --- | --- | --- | --- |
| Go 1.26.12 binary (`go_bootstrap_*`) | seed for building Go 1.27.5 from source with `make.bash` (`//pkgs/lang/go`) | **implemented for amd64**: `//pkgs/lang/go-bootstrap` builds Go 1.4 (C, host cc) and then 1.17.13, 1.20.14, 1.22.12 and 1.24.13 in turn (hash-pinned official source tarballs in `MODULE.bazel`); `//pkgs/lang/go` uses it as a tool on amd64. The amd64 seed is deleted. **aarch64 keeps the seed**: Go 1.4 has no arm64 port, and the supported route is a cross-built bootstrap tree, which needs an amd64-built artifact as an input of an arm64 action; the farm builds each ABI on its own workers |
| Rust 1.100.1 (`rust_*`) | `rustc`, `cargo`, `rust-std` for the build of every Rust package | `mrustc` can build Rust 1.74 from C++; rustc 1.100 then needs each intermediate stable (about 25 releases, each a full LLVM plus rustc build) | not practical: tens of CPU-hours per release step per ABI. The stage0 of the official 1.100.1 is itself a downloaded binary of 1.99 |
| Zig 0.16.0 (`zig_*`) | the compiler for herdr | `zig-bootstrap` builds LLVM and the compiler from C sources, but its stage 1 is `zig1.wasm`, a checked-in binary interpreted through `wasm2c`; a full removal does not exist | one LLVM build per ABI and still a `zig1.wasm` blob |

Decision recorded here: Go has a source chain (amd64 only, implemented); Rust and Zig stay as the minimal hash-pinned seeds and named exceptions in the 1.7.0 notes unless the operator wants the multi-day Rust chain. The `make.bash` steps use the monorepo `//pkgs/shells/bash` (a declared tool) and the worker's `cc` (stage 0, [release-toolchain-stage0-20261227](release-toolchain-stage0-20261227.md)); no `/usr/local/bin` is on `PATH`. Each remaining seed is an `http_file` with a SHA-256 and a URL under the project's own domain (go.dev, static.rust-lang.org, ziglang.org).

## 6. Desktop manifest refs

`profiles/desktop.manifest.json` named five origins with no `pkgs/<origin>` directory. Now:

| Old ref | Now |
| --- | --- |
| `port:x11/hyprland-preview-share-picker` | `bazel://pkgs/x11-wm/hyprland-preview-share-picker:hyprland-preview-share-picker` |
| `port:net/if_brcmfmac-kmod` | `bazel://pkgs/drivers-wireless/if_brcmfmac:pkg` |
| `port:x11/nvidia-kmod` | `bazel://pkgs/drivers-gpu/nvidia-kmod:nvidia-kmod` |
| `port:graphics/nvidia-drm-612-kmod` | `bazel://pkgs/drivers-gpu/nvidia-drm-612-kmod:nvidia-drm-612-kmod` |
| `port:www/chromium` (amd64) | removed: `//pkgs/www/chromium` exists only on the open branch of #1177 (chromium 154) and #1177 is not merged until a farm build is green and `chrome --version` prints 154.0.8037.57. The ref goes back with the merge of #1177 as `bazel://pkgs/www/chromium:chromium` |

`port:x11-servers/xwayland` (component `cuda`, default off) has no directory either and is left as it is; it is not a default.

## 7. Vendor blobs: the only legitimate named exceptions

These cannot be built from source and are the only prebuilt content 1.7.0 may name as an exception. Each is pinned by SHA-256 and fetched at build time, never committed.

| Item | Where | Licence and redistribution |
| --- | --- | --- |
| NVIDIA FreeBSD driver 595.104.02 (userland, `nvidia.ko`, `nvidia-modeset.ko`, GSP firmware) | `//pkgs/x11/nvidia-driver`, `//pkgs/drivers-gpu/nvidia-kmod`, `//pkgs/drivers-gpu/nvidia-drm-612-kmod` (the DRM glue is built from the tree, the NVIDIA objects are the vendor's) | "License For Customer Use of NVIDIA Software": `dist-mirror pkg-mirror no-dist-sell no-pkg-sell auto-accept` (free redistribution, no sale); text shipped under `usr/share/licenses/` |
| NVIDIA Linux userland libraries 595.104.02 (`.run`) | `//pkgs/x11/linux-nvidia-libs` | the same licence and permission words |
| Wi-Fi firmware (linux-firmware 20260410) | `//pkgs/net/wifi-firmware-kmod` | redistributable firmware; licences per driver in `WHENCE` |
| GPU firmware (freebsd/drm-kmod-firmware 20260519) | `//pkgs/graphics/gpu-firmware-kmod` | per-driver firmware licences (`LICENSE.radeon`, `LICENSE.i915`; amdgpu needs no acknowledgement) |
| Intel iwm firmware | `//pkgs/core/share/firmwares/iwm` (`.fw` files in `pkgs/kernel/core/contrib/dev/iwm`) | redistributable firmware blobs, in the tree |
| Apple firmware | `//pkgs/sysutils/apple-firmware` | not shipped: a C++ tool that extracts the firmware from the user's own macOS install |
| Rocky Linux 9 RPMs | `//pkgs/linux-compat/linux_base-rl9`, `linux-rl9-*` | prebuilt Linux userland for the Linux ABI layer, a sha256 per RPM; not in the base or desktop closure |

`build/tools/mkdist.cc` and the installer apply the permission words: a package with `no-pkg-mirror` or `no-dist-mirror` is withheld from a release set unless `--include-restricted` is given, and `no-*-sell` packages are marked in the release metadata.

## What remains

1. **Raspberry Pi modules from source (item 2).** Pin the two files above as a `files` `SOURCE.json`, apply the Debian series, layer the `rpi-v8` config, and build `drm_shmem_helper`, `drm_dma_helper`, `v3d` and `vc4` with kbuild (`LLVM=1`, `ARCH=arm64`) on the worker; supply `Module.symvers` or accept `KBUILD_MODPOST_WARN`; compile the kbuild host programs for FreeBSD (a `byteswap.h` shim, `elf.h` is present); then run the existing loader tests against the result and replace `debkmods` and the `.deb` pin. Estimate: one to two days with farm iterations, because the kernel's host tools were never built on FreeBSD here.
2. **node from source.** The aether frontend build uses the worker's node.
3. **Go on aarch64.** Needs a cross-ABI artifact (see the table).
4. **Re-add chromium to the manifest** with the merge of #1177.

## Farm evidence (amd64, 2026-12-29)

Worker `amd64-ubumeh-1`, tree = this branch with #1268, `--config=freebsd-amd64 --config=fleet`, own output root.

- `//pkgs/lang/go` (task 1798456586-531510f8): `go-bootstrap` built Go 1.4, 1.17.13, 1.20.14, 1.22.12 and 1.24.13 in turn (`go version go1.24.13 freebsd/amd64`), then Go 1.27.5 built from it. Go 1.4 needed two changes on FreeBSD 16: the `SYSCALL` instruction instead of `INT $0x80`, and ASLR off for the 1.4 to 1.24 steps.
- `//pkgs/devel/rolldown-binding`, `tailwindcss-oxide`, `lightningcss-node`, `lightningcss-node-vite` (task 1798463624-48725476): succeeded.
- `//pkgs/x11-themes/aether` (task 1798541771-7536af16): succeeded; the frontend is built by Vite on the four bindings and the npm lock packages, with no prebuilt asset.
- Not proved: aarch64 (the Go seed stays), and `node`, which remains the worker's `/usr/local/bin/node`.
- Fixes found by running it: recipes that found `perl`, `bison`, `nasm` or `gperf` on the worker's PATH, sources that touched their own inputs (python312, bash, setuptools, pyyaml; this blocked cache upload), archives with non-UTF-8 names (Go, boost), npm tarballs whose top directory is not `package/`, and a 4 GiB task disk quota.
