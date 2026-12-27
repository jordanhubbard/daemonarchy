# The 1.7 installer medium (amd64 UEFI)

- **Status:** active
- **Scope / notes:** the first 1.7 installer image: unsigned, amd64 UEFI, the `base` manifest baked in, the 1.7 kernel, the 1.6.2 loader (see Gaps). Not a release artifact. The `desktop` image is not built (see Gaps).
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd) (installer media for x86 test machines)
- **Completion / archival evidence:** the receipts below. Evidence is marked **run** (a command was run) or **read** (source read).

## What it is

`bazel build --config=freebsd-amd64 //release:installer_image_amd64_base` writes `installer_image_amd64_base.img` (a raw GPT image: `dd` it to a USB stick)
and `installer_image_amd64_base.manifest.json` (SHA-256 of the image, both partitions, the loader and the file system specification). Nothing is signed.
`installer_image_amd64_desktop` is defined the same way and builds exactly as far as the `desktop` set does (today the same content as `base`, see Gaps).

| Part | What | How |
| --- | --- | --- |
| ESP (FAT32, `EFISYS`, 100 MiB) | `EFI/BOOT/BOOTX64.EFI` (BOOTAA64.EFI for `arch = "aarch64"`) | `makefs -t msdos` |
| Root (UFS2, GPT label `DAROOT`, 4 GiB) | the live installer system: every package of the set laid out with real modes and owners, the set as the installer's source directory (`usr/local/share/daemonarchy-installer/dist`, with the catalog and manifest in `.../manifests`), `/boot` of the loader, the live-session files | `//release:mkroot` writes an mtree specification and a staging tree of hard links from the set's store; `makefs -F` reads both; nothing needs root |
| Kernel | `boot/kernel/kernel`, `//pkgs/kernel/core:kernel_amd64` | `//release:kernel_install`, a package of the set |
| ZFS | `boot/modules/zfs.ko` (`opensolaris.ko` is a //:world member) | `//pkgs/filesystems/zfs-kmod:zfs`, `//release:zfs_kmod_install` |
| Loader, runtime linker, tools | 1.6.2 `loader.efi`, `/boot/lua`, `/boot/defaults`, `ld-elf.so.1`, `install`, `lib/geom/geom_{part,label}.so` | `//release:boot16` extracts them from the 1.6.2 base image (`@daemonarchy_1_6_2_base_amd64_iso`, pinned by SHA-256); `bootstrap16_install` and `loader16_install` make them packages of the sets |

`media.bzl` is one rule with an `arch` parameter (`amd64`, `aarch64`); the aarch64 inputs (the 1.6.2 aarch64 base image, the arm64 kernel and the sets) are not wired yet.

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
| No loader (`stand/` is not imported; `boot/` is stage 1a) | **not solved**: the 1.6.2 loader and its Lua files are used, as `INTERIM_LOADER_SOURCE` already says |
| No runtime linker: `//pkgs/libc/rtld-elf` builds headers only, so `/libexec/ld-elf.so.1` is in no package (`init` dies: "ELF interpreter /libexec/ld-elf.so.1 not found") | **not solved**: the 1.6.2 binary is used. Components whose binary is missing ("PROG has no member" in `comp_*.bzl`): `ld-elf.so.1`, `install`, `elfcopy`, `host`, `makefs`, `mtree` |
| `install(1)` missing (rc scripts call it) | 1.6.2 binary |
| `geom` has no class libraries (`gpart create`: "Unknown command") and the world has no `gpart` link | 1.6.2 `geom_part.so`, `geom_label.so`; link `sbin/gpart` |
| No `/etc/gettytab`, `login.conf`, `passwd`/`pwd.db`/`spwd.db`; rc.d lacks `root`, `fsck`, `mountcritlocal`, `sysctl`, `netif`; the root stays read-only and lo0 down | the medium adds a gettytab with autologin into the session, a `pwd_mkdb` of the set's `master.passwd`, and an rc.d `liveroot` (rw remount, lo0). The installed system gets none of these |
| `init` does not open a terminal for a program of its own | `/etc/ttys` runs `getty live` with a gettytab entry whose login program is the session |
| farmd refuses the install job when the kind's `mem_bytes` (4 GiB) exceeds the machine's RAM, or the default disk limit exceeds the live root | the medium ships an `etc/farmd/farmd.json` with the disk limits sized to the medium; the machine needs more than 4 GiB of RAM (the target has 7 GiB) |
| A root without `/dev` cannot mount devfs | `//release:skeleton_install` (a `.keep` under `dev/`); nix_install makes no empty directories |

## Receipts (2026-12-26, QEMU 10.2, OVMF, TCG: the host's `/dev/kvm` was not accessible)

All **run**, from one build of `//release:installer_image_amd64_base` on `amd64-ubumeh-1` (FreeBSD 16.0-CURRENT), the image on an NVMe device, a blank 24 GiB NVMe disk as target.

1. OVMF starts `EFI/BOOT/BOOTX64.EFI`; the loader reads `/boot/lua`, loads `kernel`, `opensolaris.ko` and `zfs.ko`; the 1.7 kernel (`FreeBSD 16.0-CURRENT GENERIC`, WITNESS on) boots, finds the NVMe disks and mounts `ufs:/dev/gpt/DAROOT`.
2. `init` and `/etc/rc` run; getty starts the session; `daemonarchy-install interactive` lists the disks, shows "Daemonarchy Base 1.7.0" and asks its questions on the serial console.
3. With the answers fed by a script, the installer submitted its install as a farmd job and completed all 38 steps: GPT, ZFS pool `zroot`, unpack of 2030 store paths (996 MB), layout, generation 1, boot entry, loader, accounts, verify, export. `daemonarchy-install` exited 0: "installed base-amd64 on nda1".
4. The installed disk boots in OVMF: the 1.6.2 loader finds `zfs:zroot/ROOT/default`, loads the 1.7 kernel and `zfs.ko`, mounts the ZFS root, runs `init` and `/etc/rc` and prints a `login:` prompt (garbled on the serial line: no gettytab). Nobody can log in: the installed system has no PAM configuration or `login.conf`.

Image from the receipts: `installer_image_amd64_base.img`, 4,399,859,200 bytes, SHA-256 `c8c74ddf796158b309f2478a33aab6bbc9967e7723c408892ccea3486b27ea99` (not rebuilt independently, so reproducibility is not shown; `makefs -T 0` and `mkimg -y` are used for it).

## Known not to work, or not verified

- **Desktop**: the `desktop` manifest roots (hyprland, quickshell, omarchy, ...) are `upstream_build` targets with no `nix_pkg`, and `dist_set` takes only `nix_install` packages, so `desktop_set` has the same content as `base_set` (what [the 2026-12-22 note](nix-installer.md) already said). A desktop image needs a Nix package for each of the 137 packages of the closure of the desktop roots.
- **Hardware**: nothing was booted on real hardware or from a USB stick (the first QEMU runs read the image as a USB mass-storage device and the kernel's READ(10) of 1 MiB at one LBA failed repeatedly in QEMU's xhci; the image was then read as NVMe). The Ryzen 5425U iGPU (amdgpu, needs the linuxdrv DRM modules), Wi-Fi and the NIC are untested; the live installer uses the UEFI framebuffer (`efifb`) console, serial and USB keyboard only.
- **Secure Boot** must be off (nothing is signed).
- The installed system gets none of the live medium's fixes (gettytab, passwd database, rc.d scripts, `login.conf`, PAM configuration); it is a base system, not a usable one.
- The kernel is the GENERIC kernel with WITNESS and INVARIANTS (slow); `kernel.debug` and `kernel.full` (170 MB) are installed beside it by a world component.
- Both the live system and the installed system carry the 1.6.2 `ld-elf.so.1`, `install`, `geom_*.so`, loader and Lua files; the 1.6 loader reads the ZFS pool itself.
