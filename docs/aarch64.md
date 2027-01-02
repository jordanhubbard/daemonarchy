# aarch64

Daemonarchy supports aarch64 alongside amd64. Both architectures come from one source tree and one
Bazel workspace, and both use the same installer, package model and generations. This page describes
what is supported on aarch64, how the images differ from amd64, and what the desktop on aarch64 includes.
For building and the farm, see the [building chapter](handbook/building.md) and the
[farm chapter](handbook/farm.md).

## Supported platforms

| Platform | Image | Notes |
| --- | --- | --- |
| Generic arm64 UEFI machines and servers | `installer_image_arm64_base`, `installer_image_arm64_desktop` | Boots UEFI only. Also the image for QEMU `virt` under EDK2. |
| Raspberry Pi 4, Pi 400 and CM4 | `installer_image_arm64_pi4_base`, `installer_image_arm64_pi4_desktop` | Carries the board's first-stage firmware on the EFI partition. |
| Raspberry Pi 5 | `installer_image_arm64_pi5_base`, `installer_image_arm64_pi5_desktop` | Its own image, because the two boards' firmware cannot share one EFI partition (see below). |
| Apple silicon Mac | (a virtual machine host) | Runs aarch64 guests under QEMU with HVF, or under UTM. Apple silicon is not a bare-metal target: there is no FreeBSD boot or GPU path for Apple SoCs. |

The targets are declared in `release/arm64.bzl` and built as Bazel targets in `//release`. The Raspberry Pi
images pin their board's firmware in `MODULE.bazel` (`@rpi4_uefi`, `@rpi5_uefi`), and the build checks each
pinned SHA-256 before it uses the file.

## What differs from amd64

| | amd64 | aarch64 |
|---|---|---|
| ABI | `FreeBSD:16:amd64` | `FreeBSD:16:aarch64` |
| Boot | UEFI and BIOS | UEFI only. The installer keeps the `p4` partition so that partition indices match, and leaves it empty. |
| Removable-media loader | `EFI/BOOT/BOOTX64.EFI` | `EFI/BOOT/BOOTAA64.EFI` |
| Graphics | DRM/KMS drivers, firmware, NVIDIA | Raspberry Pi: the VideoCore kernel modules. QEMU: virtio-gpu. No amd64 KMS or NVIDIA drivers. |
| Secure Boot | offered | not offered |
| Broadcom Wi-Fi driver | `if_brcmfmac` (Apple T2 MacBook) | not present |
| Intel VAAPI and Intel GPU firmware | present | not present |
| Default browser | Chromium | Epiphany |

Debug-capable network drivers are present in the arm64 kernel: `vmx`, `vtnet`, `em`, `ix`, `re`, `bge` and `mlx5en`.
These cover the common VMware and QEMU guests.

## The desktop on aarch64

The aarch64 desktop is the amd64 desktop without the components that cannot be built or run on aarch64, plus a default
browser that is available for the architecture. Each omission has a reason and a consequence.

| Not on aarch64 | Why | Consequence |
| --- | --- | --- |
| Chromium | no aarch64 package | Epiphany is the default browser (below) |
| aether | its Vite frontend needs npm bindings that have no FreeBSD arm64 build | the theme editor is unavailable; switching themes still works |
| mise | `BROKEN_aarch64` | developer toolchains come from the package manager; the first-run user setup skips the mise steps |
| edk2@bhyve | amd64 only | none on a guest |
| amdgpu, radeon, i915, NVIDIA | amd64 only | no desktop GPU driver on aarch64 PCs, beyond the Raspberry Pi and virtio-gpu paths below |

**Default browser: Epiphany (GNOME Web).** The aarch64 package set carries Epiphany, Falkon, qutebrowser, Badwolf and NetSurf,
and no Chromium, Firefox or Chromium-family browser. Epiphany is the choice because WebKitGTK is already in the closure:
it adds five packages (`epiphany`, `webkit2-gtk_60`, `libavif`, `libyuv`, `woff2`; 37 MiB), against six packages and 83 MiB
for Falkon. The installer selects Epiphany on aarch64 where it selects Chromium on amd64.

Web-app launchers that are built for Chromium (`chromium --app`) do not run on aarch64. Making the compatibility layer's
browser choice follow the installed browser is a separate change in `omarchy-freebsd`.

## Raspberry Pi 4 and Pi 400, CM4

The Pi 4 EEPROM bootloader needs its first-stage files on the medium's FAT partition, and with only `EFI/BOOT/BOOTAA64.EFI`
it stops with "Firmware not found". The Pi 4 image's EFI partition therefore carries the pftf Raspberry Pi 4 UEFI release
(v1.53, pinned as `@rpi4_uefi`): `start4.elf`, `fixup4.dat` and `config.txt`, which load `RPI_EFI.fd` as the armstub, plus the
BCM2711 device trees, overlays and licence files. The UEFI firmware then starts the image's own loader.

Do not use firmware copied from a used stick. pftf keeps its UEFI variables inside `RPI_EFI.fd`, including boot entries that
name the board's MAC address and the stick's serial number.

When the installer runs on a Pi 4 (SMBIOS product `Raspberry Pi 4 Model B`, or the Pi 400 and CM4 names), it:

1. admits the staged firmware payload before it writes any partition, and refuses a payload for another board;
2. copies the payload to the fresh target EFI partition after the generic loaders, and reads every file back, so the installed
   disk boots on its own.

A shared (dual-boot) EFI partition on a Pi is refused before any disk change. Other aarch64 machines ignore the payload. No EEPROM
setting is changed.

**Boot order.** The Pi UEFI keeps its variables in `RPI_EFI.fd` on the medium it started from, and it refuses variable writes from
the running system. So the installer registers no UEFI boot entry on a Pi: an entry would point at the installer stick, not the SD
card. Instead, the installed loader runs a hook that waits briefly for a present USB stick and chains to the stick's installer if one
is there. Any key during the wait boots the installed system, and with no stick the SD card boots without a wait. Remove the stick after
installing to boot the SD card. `daemonarchy_usb_first="NO"` in `/boot/loader.conf` turns the hook off.

The default boot order of the Pi UEFI firmware puts network boot, HTTP and the UEFI Shell before USB. On a fresh variable store,
choose the USB disk in the firmware Boot Manager (Esc at the Raspberry Pi logo).

## Raspberry Pi 5

The Pi 5 has its own image, `daemonarchy-rpi5-VERSION-aarch64.iso.xz`. Its live root, kernel, packages and installer are those of the
aarch64 installer image; only the EFI partition differs.

**Firmware.** The Pi 5 firmware is [worproject/rpi5-uefi](https://github.com/worproject/rpi5-uefi) release v0.3, pinned as
`@rpi5_uefi`. It is a TF-A and EDK2 port under BSD-2-Clause-Patent. Its three files go on the EFI partition under their upstream names:
`RPI_EFI.fd` and `bcm2712-rpi-5-b.dtb`, unmodified, and `config.txt`, which sets `armstub=RPI_EFI.fd` and the device tree address, and a
32 bpp framebuffer. The staged `config.txt` sets `force_turbo=0`, so a Pi 5 booting from USB does not hold its CPU at maximum clock. The
upstream project is archived. It was tested on early boards with the BCM2712 C1 stepping. D0 boards may need a newer EEPROM, and upstream
reports that a newer EEPROM can break graphical output in UEFI.

**Why a second image.** One EFI partition cannot serve both boards. The EDK2 Raspberry Pi platform code writes the UEFI variable store back into
the file named `RPI_EFI.FD` on the boot volume, at a fixed offset of the firmware image, on every boot. A Pi 5 firmware renamed beside the Pi 4
files would write its store into the Pi 4's firmware volume and never keep its own settings. So the Pi 4 image carries only the Pi 4 files, and
the Pi 5 image carries only the Pi 5 files. As with the Pi 4, do not use firmware copied from a used stick.

When the installer runs on a Pi 5 (SMBIOS product `Raspberry Pi 5 Model B`), it admits the Pi 5 payload before any partition write and copies
the three files to the target EFI partition, as for the Pi 4. It refuses a payload for the other board before any disk change. The Pi 500 and
CM5 report an unknown model to this firmware, and get no firmware copy.

**Networking.** The onboard Ethernet and Wi-Fi sit behind the RP1 southbridge, which FreeBSD has no driver for. Use a USB Ethernet adapter.

## Graphics

- **Raspberry Pi 4 and Pi 5.** No GPU acceleration: the desktop renders on the CPU into the firmware's framebuffer. The VideoCore work
  so far, and what remains, is in [VideoCore on the Pi 5](#videocore-on-the-pi-5) below.
- **QEMU with virtio-gpu.** The `drm-612-kmod` port builds the VirtIO GPU stack on aarch64. The installer writes a loader line that
  preloads `virtio_gpu_drm`, so the DRM driver attaches before the console driver at boot. The graphics service attaches the device again
  before SDDM starts. Rendering is in software (Mesa's llvmpipe). Hardware 3D (VirGL) is not supported.

The Aquamarine compositor renders with `kms_swrast` when no 3D is available. That path creates dumb buffers on the render node, so the
aarch64 build of `drm-612-kmod` allows render clients to use the three dumb-buffer ioctls (`MODE_CREATE_DUMB`, `MODE_MAP_DUMB` and
`MODE_DESTROY_DUMB`). A render client can already allocate and map GEM objects, and a dumb buffer exposes nothing more: it still cannot
become DRM master or set a mode. The amd64 module is unchanged.

## VideoCore on the Pi 5

**State (2027-01-02): no acceleration; nothing here has run on a Pi.**

**The binary-module path does not drive hardware.** `//pkgs/drivers-gpu/rpi-videocore-linux` packages the Raspberry Pi kernel's `v3d.ko`
and `vc4.ko`, and `//pkgs/kernel/linuxdrv` relocates them; `rpi_videocore_binary_test` runs their init and probe functions in a user
process against register blocks that are ordinary memory. The kernel providers behind that test are placeholders: of the DRM symbols, the
GEM, GPU scheduler, sync object, DMA fence and KMS functions return zero without doing anything; clocks, resets and power are no-ops;
`devm_ioremap` returns allocated memory instead of the device; there is no `mmap` on the DRM device; and no kernel code synthesises a
platform device. Loading these modules on a Pi would not render, and can be expected to panic. Do not load them.

**How the Pi 5 presents the GPU.** The rpi5-uefi v0.3 firmware boots FreeBSD with ACPI tables, which have no VideoCore node, and no
device tree. Switching the firmware to device-tree mode is not needed to reach the GPU (its addresses are fixed) and is not proposed:
USB, which the installer medium and the keyboard use, works today through ACPI, and has never been run in device-tree mode here. The
values below are from `bcm2712-rpi-5-b.dtb` of Raspberry Pi Linux 6.12.96 (the D0 board's file agrees). The older DTB inside the
rpi5-uefi release lacks the SMS region.

| V3D 7.1 on BCM2712 | Value |
|---|---|
| hub, core 0, SMS registers | `0x1002000000` (16 KiB), `0x1002008000` (24 KiB), `0x1002030800` (0x700) |
| interrupts | SPI 250 and 249 (GIC INTID 282 and 281) |
| clock | firmware clock 5, through the mailbox at `0x107c013880` |
| power domain and reset | `bcm2712-pm` at `0x107d200000`, domain 1, reset 0 |

**What runs on the Pi now: a reachability check.** From the installer medium's shell (Ctrl-C at the first dialog), run

```
daemonarchy-gpu-report
```

It logs each step to `/var/log/daemonarchy-gpu.log` and to `GPULOG.TXT` on the stick's EFI partition, which any computer can read:
board, firmware mode, framebuffer driver, `/dev/dri` nodes, renderer, the power manager's graphics register, the firmware's answer
about the V3D clock, and the V3D identification registers. Nothing at boot touches the GPU, so the machine always boots as before. The
register read is the one step that could stop the machine. It is taken only when the firmware reports the clock on; the log says so
before the read, and a later run skips the step if the read never returned.

**What acceleration takes.** A `v3d` driver on the in-tree `drm.ko`, which already carries the DRM core, GEM shmem helper, GPU
scheduler and sync objects that `v3d` uses, with a FreeBSD attach that builds the device from the table above, then Mesa's `v3d` driver
through `kmsro` with `efifb_drm` for display. Linux `v3d` is licensed GPL-2.0+, and the loader specification rules out compiling GPL
driver sources, so this needs the operator's decision. The other route, completing the binary interface, means implementing the Linux
6.12 DRM core's binary ABI behind some 270 symbols. `vc4` (native display) is later work either way.

## Building the images

The aarch64 images are Bazel targets in `//release`, built on an aarch64 worker or through the farm (see the [building chapter](handbook/building.md)
and the [farm chapter](handbook/farm.md)). The build uses the aarch64 kernel, base, loader and package set of the same source revision as amd64.
Each image target names the board it carries, and each board image needs its own firmware pin. Image artifacts are recorded with their exact
identities, separately from amd64.

The generic image is the one to use for QEMU and for UEFI servers. A Raspberry Pi needs its own board's image.

## Testing

- **QEMU with HVF on an Apple silicon Mac.** `qemu-system-aarch64` with `-machine virt,gic-version=max -accel hvf -cpu host`, the
  AArch64 EDK2 firmware as `-bios`, 4 CPUs, 6 GiB of memory, a 40 GB disk, a virtio network device and a virtio GPU. The installer
  fetches packages over the network, so a full install takes on the order of ten minutes on a 12-core host. UTM runs the same QEMU.
- **QEMU with TCG elsewhere.** The same machine model without HVF. It is much slower, and it is suitable for the loader and installer
  checks, not for timing.
- **The installer** checks the selected signed package feed, the installed defaults and the graphical login, and reports each check.
  Its output records the result of every check.

Install and boot tests run in a separate virtual machine, never in the build worker, so that a failed test cannot disturb build state.

The `tests/` checks for the image layout and the architecture selection run on any host. The Raspberry Pi firmware staging is tested with the
firmware ZIPs staged from the pinned files.

![The Daemonarchy SDDM greeter in a QEMU aarch64 guest](images/aarch64-qemu-sddm-greeter.png)

![The Daemonarchy desktop after login in a QEMU aarch64 guest](images/aarch64-qemu-omarchy-session.png)

## Limitations

- The Raspberry Pi 4 and Pi 5 paths are built and staged from pinned firmware, and their payloads are admitted and verified by the installer.
  Display output on Raspberry Pi hardware is not qualified by these paths alone; it needs the board's own desktop check.
- There is no hardware 3D in a virtual machine: the virtio-gpu path is software rendering.
- Chromium, aether and mise are absent on aarch64, as described above.
- Secure Boot is not offered on aarch64.
- An Apple silicon Mac is a host for virtual machines only. A VMware guest on such a Mac has only the EFI framebuffer, because FreeBSD has no
  driver for the guest GPU, so the desktop does not run there.
- The NVIDIA RTX Spark laptop is not supported by the current aarch64 image: the kernel stops while it starts the secondary CPUs. See the
  [application note](application-note-rtx-spark.md) for the observations.