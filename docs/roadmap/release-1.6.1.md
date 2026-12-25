# 1.6.1: restart 1.6 from 1.5.1

> **1.7 supersedes this mechanism (2026-12-24):** 1.7 builds with Bazel and Nix on farmd workers; poudriere, `pkg(8)` and `make` are not used as build tools there. See [the 1.7 status on main](release-1.7.0.md#status-on-main-2026-12-24). The text below is the historical record of what was planned or done for this release.

- **Status:** completed
- **Owning queue item:** [REL161-001](active-work.md#x-rel161-001-release-161-with-no-functional-regression-against-151)
- **Completion / archival evidence:** published as `daemonarchy-1.6.1` on 2026-12-16 ([release notes](../release-1.6.1.md)); images, feeds and hardware results in `verification/1.6.1/` (`verification/1.6.1/parity.md`); parity in `release/parity-1.5.1.json`.

**Decision (operator, 2026-12-11).** 1.6 must improve on 1.5.1 in every respect,
with no functional regressions. 1.6.0 did not meet that and its images were
withdrawn. `daemonarchy-1.6.0` and `daemonarchy-1.6.0-rc1` stay as published tags,
marked pre-release, with only the boot bundle and certificates attached;
`daemonarchy-1.5.1` is `latest` again. 1.6.1 starts from the `daemonarchy-1.5.1`
tag and carries forward only boot-independent work.

## Why 1.6.0 was withdrawn

Found by the operator on physical hardware after publication:

- **MacBookPro16,1 ignores the amd64 stick** and falls back to the internal disk.
  Two 1.6 changes are candidates: the loader reserves 1792 MiB of contiguous memory
  before loading anything (`EFI_STAGING_SIZE=1792`, `secureboot/build.py`, c5c9b488),
  and the ESP shrank from 10 MiB FAT16 to 2 MiB FAT12 when amd64 moved from
  poudriere `hybridiso` to `make-efi-iso.sh` (f3069889).
- **Raspberry Pi 4 cannot boot the arm64 image.** It has no Pi firmware in the ESP.
  This was never a 1.5.1 feature; with test firmware added, the board then tries
  PXE first and hangs loading `/boot/mfsroot.uzip` under UEFI's 3 GiB RAM cap.

Reviewed against 1.5.1 in code:

- Every boot loads the ~1.75 GB packed root into RAM (`mfsroot_load`), creating an
  unmeasured RAM minimum, slow firmware-driven boot and a 2 GiB BIOS loader window.
- The live desktop refuses to start without a network, a keyboard and a pointer,
  and a failed live session drops to a root shell instead of the text installer.
- The graphical installer no longer opens on its own.
- A fatal package-version check runs after the disk has been written.
- 22 of 36 release-gate families were removed (0aba2340, ea1481bb), including the
  image size, xz round-trip, GPU package and checkout-kernel identity checks; the
  physical hardware gate became conditional and was waived on release day.

## What 1.6.1 keeps from 1.5.1

The boot media architecture, unchanged: poudriere `hybridiso` on amd64 with its
10 MiB FAT16 ESP, the root read in place from the medium, and the stock loader
without a large staging reservation. The 1.5.1 build-time checks are all present on this branch.

## Carried forward (boot-independent only)

Ported file by file from 60647a5c, never by reverting 1.6 history:
the FreeBSD 16-CURRENT selection (src `6cbe1e6`, OSVERSION 1600032) and ports
`be19f4dc` with Omarchy 4.6.0 through the already signed
`*-1.6.0-rc1-consolekit-r1` feeds; the ConsoleKit2 seat fixes; NVIDIA 620 and the
new GPU IDs; installer improvements (disk refresh, live-medium exclusion, tracing,
translations, CUDA menu); rescue-console timeouts. Each port is recorded in its
commit with the 1.6 commit it came from; anything uncertain is held back.

## Retired in 1.6.1

**The live desktop and the graphical installer (operator decision, 2026-12-11).**
1.6 tied the live desktop to loading the whole system into RAM, which does not fit
on real hardware; the graphical installer ran only inside that session. The loader
no longer offers "Try Daemonarchy", the medium boots straight into the text
installer, and the medium no longer carries Hyprland, seatd, D-Bus, Mesa, foot,
GTK 3, sudo or the `live` account. `live-power` stays: the text installer uses it
to power off without the stick. `tests/live-image-runtime.sh` now fails if any
retired payload is on the medium, and `tests/loader-live-menu.lua` checks that the
menu offers no live entry. The installed desktop is unchanged.

## Deferred to 1.7

- Enforced verified boot of a RAM root. It needs a design that does not load the
  whole root through firmware.
- For the Pi 4: the full 8 GiB (`RamLimitTo3GB=0`, which also changes the
  firmware's DMA tables) and a boot order that prefers USB baked into the firmware
  variables. Pi 5 USB boot moved into 1.6.1 (below).

## Raspberry Pi 4 USB boot restored (operator request, 2026-12-11)

Not a 1.5.1 capability, so not a parity item. The physical Pi 4 booted
Daemonarchy from USB to the live desktop in 2026-11/12 with the pftf UEFI v1.53
firmware in a 16 MiB FAT16 ESP, ACPI mode and the default 3 GiB limit; 1.6.0 and
the first 1.6.1 builds dropped that firmware. The aarch64 ESP now carries the
same 16 files from the pinned upstream release ZIP (`PLATFORM_BOOT_FIRMWARE`,
required by `build-iso.sh` for aarch64) and the installer copies them to the
target ESP on a Pi. The root is read in place, so the 3 GiB limit no longer
blocks the boot. `master-release.sh verify` requires the Pi files on the aarch64
ESP (`media-layout.py --require-pi4-esp`, not waivable). Details:
[aarch64.md](../aarch64.md#raspberry-pi-4-boot-firmware). The operator
booted the physical Pi 4 from the aarch64 candidate built at `b325ae6c` (ISO
SHA-256 `1a99cf40…`) to the installer and started an installation on
2026-12-11. An installed boot is still needed before the release notes claim
Pi 4 support, and the release images must be rebuilt for the `daemonarchy`
package, so that result does not carry over to them.

## Raspberry Pi 5 USB boot (operator request, 2026-12-11)

Not a 1.5.1 capability, so not a parity item, and unconfirmed on hardware: no Pi
5 has booted any Daemonarchy image. 1.6.1 adds a separate aarch64 image,
`daemonarchy-rpi5-1.6.1-aarch64.iso.xz`, whose ESP carries the
[rpi5-uefi](https://github.com/worproject/rpi5-uefi) v0.3 files (TF-A + EDK2,
BSD-2-Clause-Patent; the project is unmaintained) under their upstream names
beside the image's loader; the live root is that of the aarch64 installer image.
`build-iso.sh` builds it with `PLATFORM_BOARD=pi5` and the pinned
`RPi5_UEFI_Release_v0.3.zip` (`PLATFORM_BOOT_FIRMWARE`, SHA-256 `2337df31…`).
The installer copies those files to the target ESP on SMBIOS product
`Raspberry Pi 5 Model B` and refuses the other board's payload.
`master-release.sh verify` with `PLATFORM_BOARD=pi5` requires them, byte for byte
and without Pi 4 files (`media-layout.py --require-pi5-esp`, not waivable,
against the 1.5.1 aarch64 baseline), and the release records list the image
(`"boards": ["rpi5"]`). Details:
[aarch64.md](../aarch64.md#raspberry-pi-5-image).

A single ESP for both boards was the first design and is not possible: both
UEFIs write their variable store into the file named `RPI_EFI.FD` on every boot,
so a renamed Pi 5 firmware would overwrite 128 KiB inside the Pi 4's
hardware-proven `RPI_EFI.fd` and lose its own settings. Expected limits, from
public reports: USB, console, NVMe and SD work under FreeBSD; the RP1 Ethernet
and Wi-Fi do not, so the install uses the stick's offline repository or a USB
Ethernet adapter. Upstream tested only C1-stepping boards; D0 boards may need
care. A physical Pi 5 boot of the exact image to the installer, and an installed
boot, are needed before the release notes claim Pi 5 support.

## Gates that block a 1.6.1 release

1. **Media layout against 1.5.1** (`scripts/media-layout.py`, run by
   `master-release.sh verify`): no boot path may disappear, no ESP may shrink or move
   to a smaller FAT type, and no ESP file may be lost. Baselines are in
   `release/media-baseline/`; a waiver must name the field and give a reason.
   It refuses the withdrawn 1.6.0 amd64 image (`tests/media-layout.py`). For
   aarch64 it also requires the Raspberry Pi 4 firmware ESP, and for the Pi 5
   image the pinned Raspberry Pi 5 firmware ESP.
2. **The 1.5.1 build checks**, present on this branch: image size, xz round-trip,
   GPU packages, checkout-kernel identity, checkout feed ABI and closure feed.
3. **Feature parity with 1.5.1** (`scripts/feature-parity.py`, the
   `master-release.sh parity` step): every capability in
   `release/parity-1.5.1.json` needs a committed result for the exact 1.6.1
   images or an operator waiver with a reason. "Untested" is refused, and a
   hardware waiver must cite an operator decision. Only the retired live desktop
   and graphical installer are waived today.
4. **Physical boot, blocking:** the exact release images boot on the
   MacBookPro16,1 and the MSI Raider 18 HX (both installed with 1.5.1) at least
   to the installer, captured with the boottrace stick tooling. "Untested" cannot
   waive hardware that worked in the previous release.

## Version

1.6.1. The 1.6.0 tag and its remaining assets are not reused or changed.
