# The 1.7 installer medium (amd64 UEFI)

- **Status:** active
- **Scope / notes:** the first 1.7 installer image: unsigned, amd64 UEFI, the `base` manifest baked in, the 1.7 kernel, and a loader, runtime linker and tools all built from monorepo sources (no 1.6.x component or fetch is left). Not a release artifact. The `desktop` image is not built (see Gaps).
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd) (installer media for x86 test machines)
- **Completion / archival evidence:** the receipts below. Evidence is marked **run** (a command was run) or **read** (source read).

## What it is

`bazel build --config=freebsd-amd64 //release:installer_image_amd64_base` writes `installer_image_amd64_base.img` (a raw GPT image: `dd` it to a USB stick)
and `installer_image_amd64_base.manifest.json` (SHA-256 of the image, both partitions, the loader and the file system specification). Nothing is signed.
`installer_image_amd64_desktop` is defined the same way and builds exactly as far as the `desktop` set does (today the same content as `base`, see Gaps).

| Part | What | How |
| --- | --- | --- |
| ESP (FAT32, `EFISYS`, 100 MiB) | `EFI/BOOT/BOOTX64.EFI` (BOOTAA64.EFI for `arch = "aarch64"`) | `makefs -t msdos` |
| Root (UFS2, GPT label `DAROOT`, 3 GiB: the farm task limit is a 4 GiB file) | the live installer system: every package of the set laid out with real modes and owners, the set as the installer's source directory (`usr/local/share/daemonarchy-installer/dist`, with the catalog and manifest in `.../manifests`), `/boot` of the loader, the live-session files | `//release:mkroot` writes an mtree specification and a staging tree of hard links from the set's store; `makefs -F` reads both; nothing needs root |
| Kernel | `boot/kernel/kernel`, `//pkgs/kernel/core:kernel_amd64` | `//release:kernel_install`, a package of the set |
| ZFS | `boot/modules/zfs.ko` (`opensolaris.ko` is a //:world member) | `//pkgs/filesystems/zfs-kmod:zfs`, `//release:zfs_kmod_install` |
| Loader | `boot/loader.efi` (also `EFI/BOOT/BOOTX64.EFI`), `boot/lua/*.lua`, `boot/defaults/loader.conf`, `boot/device.hints` | `//pkgs/boot/stand` (the amd64 UEFI Lua loader: libsa, liblua, libefi, ZFS, GELI, UFS, FAT; imported from the `stand/` tree of daemonarchy-src and built natively, no make), world components `stand/efi/loader`, `stand/lua`, `stand/defaults`; the brand and the verified-boot hook come from `//secureboot`; the hints from `//pkgs/kernel/core:amd64/conf/GENERIC.hints` (`//release:kernel_install`) |
| Runtime linker, install(1), geom | `libexec/ld-elf.so.1`, `usr/bin/install`, `lib/geom/geom_{part,label}.so`, `sbin/{gpart,glabel}` | `//pkgs/libc/rtld-elf:ld-elf.so.1`, `//pkgs/sysutils/xinstall:install`, `//pkgs/filesystems/geom/{part,label}`, links of `sbin/geom`; world components `libexec/rtld-elf`, `usr.bin/xinstall`, `lib/geom/{part,label}`, `sbin/geom` |
| Image tools | `makefs`, `mkimg`, `pwd_mkdb` | `//pkgs/filesystems/makefs:makefs`, `//pkgs/filesystems/mkimg:mkimg`, `//pkgs/sysutils/pwd_mkdb:pwd_mkdb`, run in the exec configuration by `installer_image`; `/etc/termcap` is a link in `//pkgs/core/etc:etc_system_install` |

`media.bzl` is one rule with an `arch` parameter (`amd64`, `aarch64`); the aarch64 inputs (the arm64 loader, runtime linker, kernel and the sets) are not wired yet.

The installer is the existing `daemonarchy-install` (INSTALL-001), reused as it is, with one option: `interactive --allow-unsigned-dev` accepts an unsigned development set and
its unsigned manifest, and records both in the answers the install job reads (the plan says "DEVELOPMENT INSTALL"). The live session
(`release/live/live-session`, started by getty from `/etc/ttys`) runs `daemonarchy-install interactive --medium / --source <the set on the medium> --allow-unsigned-dev`. There is no
base/desktop selection screen: one manifest is baked into the medium and the catalog has one entry.

## What was missing, found by booting

| Gap | State |
| --- | --- |
| No `zfs.ko` target (`gen_kmod.py` reports sys/modules/zfs unsupported; GENERIC has no ZFS) | added `//pkgs/filesystems/zfs-kmod:zfs` (amd64). The OpenZFS in the tree is newer than `sys/modules/zfs/Makefile`: `vdev_anyraid.c` and `spl_atomic.c` are in `module/Makefile.bsd` only (without them `zfs.ko` fails to load: `symbol vdev_anyraid_ops undefined`) |
| The kernel is in no set (the installer refuses a set without `boot/kernel/kernel`) | `//release:kernel_install` in the `base` and `desktop` sets (amd64) |
| `build/nix/world/incompat.bzl` named renamed targets, so `base_set` did not analyze on amd64 | refreshed (45 components) |
| No loader (`stand/` is not imported; `boot/` is stage 1a) | **fixed**: `//pkgs/boot/stand` builds the amd64 UEFI Lua loader natively from the imported `stand/` sources (`//pkgs/boot/stand/efi/loader:loader.efi`); the stage 1a loader in `boot/` remains the BOOT-001 replacement |
| No runtime linker: `//pkgs/libc/rtld-elf` builds headers only, so `/libexec/ld-elf.so.1` is in no package (`init` dies: "ELF interpreter /libexec/ld-elf.so.1 not found") | **fixed**: `//pkgs/libc/rtld-elf:ld-elf.so.1` is built (`-Wl,-z,defs`, no libc, the libc and system call objects rtld needs compiled from source) and installed by the `libexec/rtld-elf` component. Components whose binary was missing ("PROG has no member" in `comp_*.bzl`): `install` and `makefs` now have one; `elfcopy` is `//pkgs/toolchain/elfcopy`; `host` and `mtree` are not needed by the image |
| `install(1)` missing (rc scripts call it) | **fixed**: `//pkgs/sysutils/xinstall:install` in the `usr.bin/xinstall` component |
| `geom` has no class libraries (`gpart create`: "Unknown command") and the world has no `gpart` link | **fixed**: `//pkgs/filesystems/geom/{part,label}` build `geom_part.so` and `geom_label.so` (components `lib/geom/part`, `lib/geom/label`); `sbin/geom` installs the `gpart` and `glabel` links. The other classes (`eli`, `mirror`, `stripe`, ...) have no BUILD file yet |
| No `/etc/gettytab`, `login.conf`, `pam.d`, `nsswitch.conf`, rc.d scripts (`root`, `fsck`, `netif`, `sysctl`, ...), `ttys`, `hosts`; login/getty/PAM had programs and no configuration | **fixed in the world**: `//pkgs/core/etc:etc_system_install` (in the sets) installs them from the files already in the tree (the rc.d groups, gettytab, ttys, login.conf, the PAM services, nsswitch.conf, protocols, syslog, devd, sysctl, dhclient, ...) plus `hosts`, `host.conf`, a minimal `sshd_config` (the OpenSSH import has none) and `rc.conf.d/sshd`. The account databases are made by the installer (`pwd_mkdb`, `pw -R`) |
| `/bin/freebsd-version` is in no package (rc.d/os-release failed) | `bin/freebsd-version` component installs the script target |
| GEOM names the disk `diskid/DISK-...` and then makes no `/dev/gpt/*`, so the installed fstab (`/dev/gpt/daemonarchy-efi`, `-swap`) fails and fsck aborts the boot | `kern.geom.label.disk_ident.enable="0"` in both loader.conf files |
| The live root (makefs) is not clean and rc.d/fsck aborts the boot | the live medium replaces rc.d/fsck with a no-op (`release/live/fsck`); the installed system keeps the stock one |
| `init` does not open a terminal for a program of its own | `/etc/ttys` runs `getty live` with a gettytab entry whose login program is the session |
| farmd refuses the install job when the kind's `mem_bytes` (4 GiB) exceeds the machine's RAM, or the default disk limit exceeds the live root | the medium ships an `etc/farmd/farmd.json` with the disk limits sized to the medium; the machine needs more than 4 GiB of RAM (the target has 7 GiB) |
| A root without `/dev` cannot mount devfs | `//release:skeleton_install` (a `.keep` under `dev/`); nix_install makes no empty directories |

## Receipts

Final image, 2026-12-27: a cold build on `amd64-msibsd` of `//release:installer_image_amd64_base` at commit `2df1737e0931` (main `cb82e6c6c1`, which has the monorepo toolchain of #1204), in a fresh Bazel output root with `--noremote_accept_cached`: 82,069 actions, every compile action run, so the kernel, `zfs.ko`, `opensolaris.ko` and every other module are the freshly built ones. `build/world_members.bzl` is the output of `build/gen_world_members.lua`.

No 1.6.2 input: `bazel query 'deps(//release:installer_image_amd64_base)'` names no `daemonarchy_1_6_2_*`, `boot16`, `bootstrap16` or `loader16` target, and the provenance list (`.provenance.tsv`, every file of the root and the package it comes from) names the package of each file in `/boot`, `/sbin`, `/libexec` and `/lib`: loader `stand-efi-loader`, `ld-elf.so.1` `libexec-rtld-elf`, `gpart` `sbin-geom`, `geom_*.so` `lib-geom-*`, kernel `pkgs-kernel-core-kernel`, `zfs.ko` `zfs-kmod`, `opensolaris.ko` `pkgs-filesystems-opensolaris`.

QEMU/OVMF, TCG, 6 GiB, image on NVMe, a blank 24 GiB NVMe target, the same scripted install on both: `-cpu Nehalem` on QEMU 8.2.2 (sparky) and `-cpu Haswell` on QEMU 10.2.1 (ubumeh). (`-cpu max` under TCG with the earlier build faulted early in `zfs_sha256_transform_avx2`.) Both: the monorepo loader loads the kernel, `opensolaris.ko` and `zfs.ko`; `daemonarchy-install` completes (2037 store paths, "installed base-amd64 on nda1", exit 0); the installed disk boots alone; login works as `tester` and as root on the console and `tester` over ssh (port forward); `uname -a`, `id`, `ping 10.0.2.2` work; `/etc/termcap` is a link and `/boot/loader.efi`, `/libexec/ld-elf.so.1` are the built files.

Image: `daemonarchy-1.7-installer-base-amd64-unsigned-monorepo.img`, 3,326,117,376 bytes, SHA-256 `49d7a2fce79b8c9b0711a8052fb527b14ff25eb08b225f9eb9c30a82a510a983`. The root is 3 GiB because a farmd task cannot write a file over 4 GiB.

## Known not to work, or not verified

- **Desktop**: the `desktop` manifest roots (hyprland, quickshell, omarchy, ...) are `upstream_build` targets with no `nix_pkg`, and `dist_set` takes only `nix_install` packages, so `desktop_set` has the same content as `base_set` (what [the 2026-12-22 note](nix-installer.md) already said). A desktop image needs a Nix package for each of the 137 packages of the closure of the desktop roots.
- **Hardware**: nothing was booted on real hardware or from a USB stick (the first QEMU runs read the image as a USB mass-storage device and the kernel's READ(10) of 1 MiB at one LBA failed repeatedly in QEMU's xhci; the image was then read as NVMe). The Ryzen 5425U iGPU (amdgpu, needs the linuxdrv DRM modules), Wi-Fi and the NIC are untested; the live installer uses the UEFI framebuffer (`efifb`) console, serial and USB keyboard only.
- **Secure Boot** must be off (nothing is signed).
- sshd allows password logins (and root by key only) on a system whose first account has a password: a development default. Nothing was tested on real hardware.
- The kernel is the GENERIC kernel with WITNESS and INVARIANTS (slow); `kernel.debug` and `kernel.full` (170 MB) are installed beside it by a world component.
- No file of the image derives from a 1.6.2 asset: the base image fetch is gone from `MODULE.bazel`, and the loader, runtime linker, `install`, the geom class libraries, `makefs`, `mkimg` and `pwd_mkdb` are built from monorepo sources (the image's provenance list, `installer_image_amd64_base.provenance.tsv`, names the package every file comes from). The toolchain, the sysroot and the build host's shell tools are the build environment, not image content, and are outside this document (see the release provenance audit).
