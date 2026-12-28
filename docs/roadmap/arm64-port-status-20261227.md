# arm64 port of 1.7: baseline of a real Raspberry Pi 5 and the gap to the monorepo

- **Status:** active (survey and progress; amd64 1.7.0 stays first, aarch64 trails and never blocks it)
- **Scope / notes:** what a working Raspberry Pi 5 runs today (the 1.6.x-era kernel), what the monorepo builds for aarch64, and what is missing for an arm64 base installer image that boots a Pi 5. Evidence is marked **run** (a command was run, on 2026-12-27) or **read** (source read). Nothing here is a result on 1.7 hardware.
- **Related:** [installer-media.md](installer-media.md), [installer-port-inventory-20261227.md](installer-port-inventory-20261227.md), [linux-driver-loader-spec.md](linux-driver-loader-spec.md), [aarch64.md](../aarch64.md) (1.6.x)

## 1. Baseline: `rpi5bsd.local` (read-only survey, **run**)

| Item | Value |
| --- | --- |
| Board / CPU | Raspberry Pi 5, Cortex-A76 r4p1, 4 CPUs, 8 GiB (`hw.physmem` 8540086272) |
| Firmware | UEFI from the rpi5-uefi (worproject edk2) build, **ACPI** mode: `acpi.oem="RPIFDN"`, `acpi.revision=2`, XSDT, SMBIOS 3.3, `efi-version="2.70"`. `console="efi"`, `loader.efi=1`, `efi_max_resolution="1x1"` |
| ESP (`/boot/efi`, FAT, 256 MiB, on the SD card) | `RPI_EFI.fd`, `bcm2712-rpi-5-b.dtb`, `config.txt` (`armstub=RPI_EFI.fd`, `device_tree_address=0x1f0000`, `device_tree_end=0x210000`, `framebuffer_depth=32`, `disable_overscan=1`, `usb_max_current_enable=1`, `force_turbo=0`), `EFI/BOOT/BOOTAA64.EFI` and `EFI/FreeBSD/loader.efi` (both 1389068 bytes: the same loader) |
| Storage | 29 GiB SD card `mmcsd0` through `sdhci_acpi0` (GPT: `freebsd-boot` 512K, `efi` 260M, swap 4G, `freebsd-zfs` 25G, pool `zroot`, BE `default`). No NVMe attached |
| Kernel | `FreeBSD 16.0-CURRENT #0 6cbe1e6a7156: Wed Dec 2 2026`, `arm64.aarch64/sys/GENERIC`, 19966096 bytes, built by the native arm builder. A **debug** kernel: `WITNESS`, `INVARIANTS`, `DEADLKRES`, `DDB`, `KDB`, `USB_DEBUG`, `IEEE80211_DEBUG` are in `kern.conftxt`. Options include `FDT` (compiled in, unused at run time), `EFIRT`, `COMPAT_LINUXKPI`, `NUMA`, `VIMAGE`, `INTRNG`, `MAC`, `AUDIT`, `LINUX_BOOT_ABI`, every `SOC_*` of GENERIC including `SOC_BRCM_BCM2837/2838` (there is no `SOC_BRCM_BCM2712` option) |
| Device tree | **none used**: `devinfo` shows `nexus0 > acpi0 > {cpu0-3, pcib0, xhci0, xhci1, sdhci_acpi0/1, uart0 (PL011), gic0, generic_timer0, psci0, pmu0, apei0}`. The DTB on the ESP is only for the firmware (the Pi's start-up stub reads it), the kernel never sees an FDT |
| PCIe | `pcib0` (ACPI ECAM) and one bridge `BCM2712 PCIe Bridge` (14e4:2712); `pci1` behind it is **empty**: the RP1 south bridge is not exposed in this firmware configuration |
| USB | `xhci0`, `xhci1` (generic ACPI xHCI, 1.1); the wired network is a USB Ethernet adapter `axe0`/`ue0` (the onboard Ethernet is on RP1, so it does not exist here) |
| Display / GPU | `efifb_drm.ko` + `drm.ko` + `linuxkpi_video.ko` + `dmabuf.ko` + `lindebugfs.ko` loaded; `hw.efifb_drm.enable=1`. **No `/dev/dri/*`, no `vc4`/`v3d`**, no hardware 3D; VideoCore is not driven. `/dev/drm` has the numeric nodes only. Packages: `drm-612-kmod` (amdgpu etc.), no VideoCore driver |
| Loaded modules | `snd_uaudio`, `zfs`, `fdescfs`, `linprocfs`, `linux_common`, `if_axe`, `mac_ntpd`, `efifb_drm`, `drm`, `linuxkpi_video`, `dmabuf`, `lindebugfs`, `hms`, `hidmap` |
| Loader config | `/boot/loader.conf`: `zfs_load`, `autoboot_delay=10`, `loader_logo=none`, `loader_brand=daemonarchy`, `kern.vty=vt`, `kern.geom.label.gptid.enable=1`, `snd_uaudio_load=YES`, `hw.efifb_drm.enable=1`; `module_path=/boot/kernel;/boot/modules;/boot/firmware;/boot/dtb;/boot/dtb/overlays`; `/boot/dtb` has the vendor trees of GENERIC but no `broadcom` tree; no `/boot/linuxdrv`, no `/nix` (it is a 1.6.x system) |
| Firmware files | `/boot/firmware`: Wi-Fi (`iwlwifi-*`, `iwm*`, `rtw88`, `rtw89`, `ath10k/11k/12k`, `mediatek`), no VideoCore or Bluetooth firmware; `loader.conf.d` has the `iwlwifi`/`rtw*` load stubs |
| CPU / memory at boot | `Starting CPU 1..3 (PSCI)`, 7965 MB available; `armv8crypto`, `cryptosoft`, `efirtc0`, `smbios0` attached |

The 1.6.x Pi 5 image (`PLATFORM_BOARD=pi5`) is therefore: stock rpi5-uefi firmware on the ESP, FreeBSD loader as `BOOTAA64.EFI`, ACPI boot, EFI framebuffer for the display, ZFS root. That is the behaviour 1.7 has to match first, and it is the target of the boot test.

## 2. What the monorepo has for aarch64 (read)

| Piece | State |
| --- | --- |
| Kernel | `//pkgs/kernel/core:kernel_arm64` (`kernel_build(arch = "arm64")`, plan `conf/kplan_arm64.bzl`, checked by `//pkgs/kernel/core:kplan_check_arm64`). Config files are the FreeBSD `arm64/conf/GENERIC` family under `pkgs/kernel/core/arm64/conf`, including `std.broadcom`. Built by the monorepo toolchain (#1204) on the farm; **never run on the Pi** |
| BCM2712 support | Source for FDT-mode Pi 5: `arm64/broadcom/bcm2712_{pcie,pcie_hw,mip,pinctrl,dma_*}.c`, `bcmstb_reset.c`, `dev/sdhci/sdhci_fdt_bcm2712.c`, wired in `conf/files.arm64` as `optional fdt ...`; DTS `bcm2712-rpi-5-b.dts` under `pkgs/kernel/core/contrib/device-tree`. All of it is **FDT-only**; the Pi in section 1 boots ACPI and attaches none of it |
| Modules | arm64 kmods built through `ksrc.bzl` like amd64. `zfs.ko` target `//pkgs/filesystems/zfs-kmod:zfs` is declared for amd64 in `release/BUILD.bazel` (`system = "x86_64-freebsd"`) |
| Loader | **absent.** `//pkgs/boot/stand` is amd64 only: `inc_amd64` has `target_compatible_with = x86_64`; `efi/loader/arch/` has `amd64` only; `libsa/` has `amd64` only; `libefi` has no `time_arm64.c`; `loader.efi` is `efi-app-x86_64`. The sources to import exist in `daemonarchy-src` (`stand/efi/loader/arch/arm64/{start.S,exec.c,arm64.ldscript}`, `libefi/time_arm64.c`, `stand/libarm64`) |
| Runtime linker | **absent on aarch64.** `pkgs/libc/rtld-elf/aarch64/{reloc.c,rtld_machdep.h,rtld_start.S}` are imported but `BUILD.bazel` has `config_setting(amd64)` only, amd64 copts (`-mno-sse`...) and `amd64/*` sources, all `target_compatible_with = x86_64`; the libc and libsys objects (`amd64/gen/_setjmp.S`...) are amd64 paths |
| Installer image rule | `release/media.bzl` has `arch = "aarch64"` (`BOOTAA64.EFI`, catalog arch). `release/BUILD.bazel` defines only `installer_image_amd64_{base,desktop}`; the `loader` is `//pkgs/boot/stand/efi/loader:loader.efi`; the live-file lists, `nix_install` packages (`system = "x86_64-freebsd"`) and `loader_conf_install` are amd64 |
| Distribution set | `build/nix/world:base_set` selects `ABI freebsd16.0-aarch64`, but on aarch64 the kernel, `zfs.ko`, `loader.conf` and skeleton packages are deliberately absent (`[]` in the `select`), `INCOMPATIBLE["aarch64"]` is empty ("until its build is run"), `build/world_members.bzl` has a separate `WORLD_MEMBERS_AARCH64`. The installer refuses a set without `boot/kernel/kernel` |
| Installer (`daemonarchy-install`) | arch-aware: catalog and manifests accept `amd64`/`aarch64`; `plan.cc` writes `EFI/BOOT/BOOTAA64.EFI`; the plan test `testdata/plan/arm` (profile `base-arm`) shows the whole arm plan: GPT with a 1 GiB ESP, a ZFS pool on the disk, boot entry file for BOOT-001, loader copy to `EFI/BOOT/BOOTAA64.EFI` and `efibootmgr -c`. Disk names assumed `nda0` (NVMe) in the test; an SD card is `mmcsd0` and USB `da0` (the preflight reads the live disk list, not tested on those names). **Nothing in the plan stages Pi 5 firmware** (`RPI_EFI.fd`, `config.txt`, the DTB) on the ESP,; whether the Pi 5 firmware keeps UEFI boot variables across power cycles is not known (unverified): the `EFI/BOOT/BOOTAA64.EFI` fallback path is what the Pi in section 1 boots |
| GPU on Pi 4/5 | linuxdrv device emulation (#1165): `//pkgs/kernel/linuxdrv` (loader, KBI providers `linuxdrv_{core,platform_of,drm,rpi_fw}`), SHA-256-pinned Raspberry Pi OS `vc4.ko`/`v3d.ko`/`drm_*_helper.ko` from a fetched `.deb` (`//pkgs/drivers-gpu/rpi-videocore-linux`; the documented prebuilt exception). The spec says "bare-metal Pi 4 and Pi 5 display/3D qualification remain open"; tests were user-space AArch64 relocation and execution tests |

## 3. Gap list, honest

Ordered by what blocks a booting Pi 5 first.

1. **No arm64 loader** (build rules, arch sources, PE conversion `efi-app-aarch64`, `machine` headers from `sys/arm64/include`). Blocks every arm64 image. Work: importing 3 arch files + `time_arm64.c`, adapting `BUILD.bazel`/`libsa.bzl`/`libefi.bzl`/`stand.bzl`/`loader.bzl` (the amd64 specific lists become per-arch), checking `load_elf64`/`reloc_elf64` arm64 relocations, boot-trace files (`boottrace_*`) for arm64. Verified by: loader.efi under QEMU/AAVMF.
2. **No arm64 runtime linker** (`ld-elf.so.1`): `init` dies without it. Work: per-arch copts, sources (`aarch64/reloc.c`, `rtld_start.S`), libc objects (`aarch64/gen/_setjmp.S`...), libsys `cerror`, an `-mgeneral-regs-only`-class flag set instead of the x86 SIMD flags.
3. **The arm64 set is not a bootable set**: kernel, `zfs.ko`, loader.conf and skeleton are not in the aarch64 set; `nix_install` packages say `x86_64-freebsd`; `INCOMPATIBLE["aarch64"]` has not been computed; the arm64 `GENERIC.hints` is not installed by any package.
4. **No `installer_image_arm64_*` target and no live files for arm** (the live `loader.conf`, `rc.conf` and `ttys` have not been read for arm console needs; on the Pi in section 1 the loader console is `efi` and `uart0` is a PL011).
5. **Pi 5 boots by ACPI, the monorepo kernel's Pi 5 support is FDT-only.** Either the image targets the same ACPI firmware as 1.6.x (the right first target: it is what the operator's Pi runs; display via EFI framebuffer, USB, SD, no RP1 Ethernet) or the firmware must be switched to DT mode so that `bcm2712_pcie`/`sdhci_fdt_bcm2712` attach (a firmware setting, needs the DTB the kernel then reads: the loader must pass `fdt` and the kernel needs the `dtb/` of the Pi 5). GENERIC contains neither `SOC_BRCM_BCM2712` nor a loader DTB selection; the plan is to boot ACPI first and treat DT as a follow-up.
6. **GPU under ACPI:** `vc4`/`v3d` expect `platform_driver` devices from OF nodes (`linuxdrv_platform_of`). In ACPI mode there are none, so linuxdrv cannot probe VideoCore on the Pi 5 as booted today; the display stays the EFI framebuffer (`efifb_drm`), exactly as on 1.6.x. A VideoCore result needs the DT-mode boot of item 5 and the Pi's mailbox/clock/power-domain nodes; not claimed anywhere.
7. **Pi 5 firmware on the ESP** (`RPI_EFI.fd`, `config.txt`, `bcm2712-rpi-5-b.dtb`, upstream names): a fetched, redistributable-flag-respecting input of the image (the 1.6.x `rpi5-uefi` v0.3 asset). The image rule and the installer both need a step to place it on the ESP of the medium and of the installed disk, otherwise the SD/USB does not boot on a clean Pi. The Pi in section 1 has the files and keeps them.
8. **Installer details on a Pi:** target disk may be SD (`mmcsd0`, slow and 29 GiB), USB (`da0`) or NVMe (`nda0`); a 1 GiB ESP and a swap-less ZFS plan fit a 32 GiB card but the "ESP 1 GiB" default eats a small card; whether `efibootmgr` entries persist on this firmware is unverified (the Pi in section 1 boots `EFI/BOOT/BOOTAA64.EFI`); ZFS ARC sizing on an 8 GiB machine is untested.
9. **Debug kernel:** the baseline is a `WITNESS`/`INVARIANTS` debug kernel. The release kernel configs are being changed by another agent; this port builds `GENERIC` as it is and does not touch the configs.
10. **Wi-Fi/Ethernet/sound on the Pi:** no RP1 under ACPI, so wired network is USB (`axe`, `muge`, `smsc`) and Wi-Fi is on USB or PCIe add-ons; `snd_uaudio` is what the Pi uses today. These are slice C/D concerns; arm adds nothing except that the USB network drivers must be in the arm kernel/module set.

## 4. Plan and how it is verified

| Step | Deliverable | State on 2026-12-28 |
| --- | --- | --- |
| A | this document | PR open |
| B | arm64 loader (`loader.efi`, PE for ARM64) and `ld-elf.so.1` from monorepo sources, built on an arm farm worker | **done, run** (change `review/arm64-boot`): loader boots under AAVMF; rtld runs real FreeBSD arm64 binaries on the worker |
| C | aarch64 set with kernel, `zfs.ko`, loader.conf, skeleton; `installer_image_arm64_base` | **done, run**: 3326117376 bytes, built on `arm64-cxw` |
| D | the image booted under QEMU `virt` + AAVMF on sparky (KVM works: `/dev/kvm` has an ACL for the user) through the scripted install | **done, run**: `acceptance --arch aarch64 arm-blank` PASS (install, restart, login, `aarch64`, `zroot` online, Daemonarchy first in BootOrder) |
| E | Pi 5 boot environment for the operator | prepared, **not run** (see section 6) |

Gap list status: items 1 (loader), 2 (rtld), 3 (set), 4 (image target) of section 3 are closed in the change above; items 5 to 10 are open. Item 5/6: the QEMU test boots by ACPI like the Pi; nothing has been run in FDT mode, and VideoCore is untested.

## 5. Not done by the survey

This part of the document is the survey: no device was written, the Pi was not modified (read-only ssh commands: `uname`, `sysctl`, `kldstat`, `kenv`, `devinfo`, `dmesg`, `gpart show`, `pciconf`, `bectl list`, `ls`).

## 6. Pi 5 boot test: what the operator has to do (nothing here has been run on the Pi)

The monorepo arm64 kernel and loader booted under QEMU `virt` on a Cortex-X925/A725 host (ACPI, GICv3, virtio and NVMe). The Pi differs in what the QEMU run cannot show: the rpi5-uefi firmware (ACPI, `RPIFDN`), the SD controller (`sdhci_acpi`), the xHCI USB controllers, the EFI framebuffer, the PCIe bridge. The test therefore boots the stick and compares with the baseline of section 1; it does not install.

1. **Stick.** The arm64 image is `installer_image_arm64_base.img` (sha256 in its manifest). Writing it to the stick on sparky (`/dev/sdb`) is the operator's or the coordinator's action after the image is confirmed; nothing in this port writes a USB device.
2. **Do not touch the Pi's SD card.** Leave the SD card in: its ESP carries the firmware (`RPI_EFI.fd`, `config.txt`, the DTB) that starts UEFI, and the stick needs no Pi firmware of its own for this test. Plug the stick into a USB 3 port.
3. Power on, press Esc at the firmware logo, choose "Boot Manager" and the USB entry (the stick: an `EFI USB Device` that holds `\EFI\BOOT\BOOTAA64.EFI`). A one-time choice from the menu changes no boot order; the firmware may add a boot variable for the stick, as every UEFI machine does.
4. **Look at**: the loader banner `FreeBSD/arm64 EFI loader, Revision 3.1` and `Load Path: \EFI\BOOT\BOOTAA64.EFI`; the kernel's `acpi0: <RPIFDN RPI5>`, `gic0`, `generic_timer0`, `psci0`, `xhci0/xhci1`, `sdhci_acpi0` and `mmcsd0` lines; `Trying to mount root from ufs:/dev/gpt/DAROOT` (the stick needs `kern.cam.boot_delay=10000`, which the live `loader.conf` sets: if it times out, that value is the first thing to raise); the live session's first dialog "Using Daemonarchy Base" on HDMI and on the serial console. On the live session press Ctrl-C for a shell and run, to compare with section 1: `uname -a; sysctl hw.model hw.ncpu hw.physmem; kldstat; devinfo | head -80; dmesg | grep -iE 'efifb|vt|drm|pcib|nvme|sdhci|xhci|uart'; gpart show -p; pciconf -lv`.
5. **Do not answer the installer's disk question with the SD card** (`mmcsd0`): cancel at the disk menu. A test install needs a spare disk on the Pi (USB or NVMe) that the operator names; that has not been prepared.
6. Record: where it stopped if it did (the last line on screen or on the serial line, 115200 8N1 on the UART header), and the `dmesg` of a successful boot.

Expected differences from 1.6.x: the monorepo kernel is the same arm64 `GENERIC` with the same options (a textual comparison of the `options`, `device` and `makeoptions` lines of the baseline `kern.conftxt` against the configuration files of `pkgs/kernel/core/arm64/conf` found only the debug options, which the baseline carries from `std.debug`, and the `MODULES_EXTRA` spelling), the display is the EFI framebuffer, and there is no VideoCore driver (items 5 and 6 of the gap list).
