# Daemonarchy 1.6.1 release notes

Status: historical (1.6.1 release record)

Daemonarchy 1.6.1 follows 1.5.1. It puts the desktop on the Raspberry Pi 4 and Raspberry Pi 5, moves to
Omarchy 4.6 on a newer FreeBSD 16-CURRENT, brings CUDA back on current NVIDIA cards, and refuses fake
"high-capacity" disks before it writes to them. Every capability of 1.5.1 has a recorded result for the
exact 1.6.1 images or an operator decision, so it does not regress from 1.5.1. Published December 16, 2026. The
[GitHub release](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.6.1)
is the authority for the final images, asset hashes and publication state.

1.6.1 replaces 1.6.0, whose images were withdrawn a day after publication because they regressed
against 1.5.1 on real hardware (see [Why there is no 1.6.0](#why-there-is-no-160)). Its tag stays as a
pre-release; nothing from it is reused.

## Highlights

- **Raspberry Pi 4 and Raspberry Pi 5 install and run the desktop.** These are the first physical arm64
  machines Daemonarchy supports. The Pi 4 uses the `daemonarchy-1.6.1-aarch64` image, which carries the
  Pi 4 UEFI firmware in its boot partition. The Pi 5 has its own `daemonarchy-rpi5-1.6.1-aarch64` image,
  with the rpi5-uefi firmware. The installer copies the right firmware to the target, so the installed
  disk boots on its own. On both boards the desktop runs on the UEFI framebuffer with CPU rendering,
  and Omarchy uses its lighter look (no blur or animations) from the first login. Without that, a Pi 4
  in a case overheated and shut down.
  Write the image to a USB stick, boot it with no SD card in the slot, and install to a USB disk or
  card. See [Raspberry Pi](#raspberry-pi-4-and-5) below for what works and what does not.
- **No regressions from 1.5.1, enforced by the build.** Two new release gates stop the 1.6.0 kind of
  failure from shipping again:
  - `scripts/media-layout.py` compares every image's partition table, El Torito catalogue and EFI
    partitions with 1.5.1's and refuses a lost boot path, a smaller EFI partition, a smaller FAT type
    or a missing boot file.
  - `scripts/feature-parity.py` refuses publication until each of the 29 capabilities 1.5.1 shipped has
    a result for the exact 1.6.1 images or an operator decision
    ([parity record](../release/parity-1.5.1.json), evidence (`verification/1.6.1/parity.md`)). For 1.6.1, 14 capabilities have
    recorded results and the rest are covered by named operator decisions with their evidence.
- **Omarchy 4.6 on a newer FreeBSD.** The base system moves to FreeBSD 16.0-CURRENT
  `6cbe1e6` (OSVERSION `1600032`, from `1600029`). The desktop moves to Omarchy 4.6.0, Hyprland 0.57.2
  and Aquamarine 0.16.0 (from 4.0.4, 0.56.2 and 0.15.1). Omarchy now shows the Daemonarchy mark in its
  startup splash, logo and about screens. The installer pins the exact Hyprland and Aquamarine
  archives on the image before any disk is written, so a newer or older compositor pair can no
  longer end up installed.
- **CUDA and Cudalab work on current NVIDIA cards.** NVIDIA's driver moves to 620.73.04 (from
  595.104.02), with 12 more supported GPU IDs. The installer's CUDA option installs CUDA 13.5 to match
  it. Cudalab builds at installation and runs on the GPU, checked on an RTX 5080. Two failures are
  fixed: a version check left over from 595 refused to run CUDA setup at all, and a successful setup
  was then reported as "CUDA and cudalab could not be installed". The second was already present in
  1.5.1.
- **Fake-capacity disks are refused before the install.** A whole-disk install now writes and reads
  back a 1 MiB marker at 16 points across the disk, including the last whole MiB. If any marker does
  not come back, it stops with a plain explanation. A "125 GB" SD card that held about 30 GB used to
  fail two hours into the package download with ZFS checksum errors.
- **The MacBook Wi-Fi firmware download works when no cable is plugged in.** The installer now sets up
  the network before it offers firmware sources. The roughly 750 MiB Apple recovery image download is
  its own step, with progress and a one-hour limit. Before, it ran hidden behind a 15-minute spinner
  and, with no cable, failed at once.
- **The installer is simpler.** The medium boots straight into the text installer. The live desktop
  and the graphical installer are retired (below), so the stick no longer carries Hyprland, Mesa or
  a live account.

## What you download

| File | Size (bytes) | SHA-256 of the file | For |
| --- | ---: | --- | --- |
| `daemonarchy-1.6.1-amd64.iso.xz` | 1,248,538,080 | `5ee3fafa98e9e3bc927fc607f5e122ef4a98767cf6378ca4df5a9dc7c997a7a2` | x86-64 PCs and Intel Macs, UEFI or legacy BIOS |
| `daemonarchy-1.6.1-aarch64.iso.xz` | 643,745,136 | `aa0fc1b5bc688dd54758cf67d1b7f92d4603a3262cd7f7c5e5b8b297cefe7ab1` | Raspberry Pi 4, and arm64 UEFI machines and virtual machines |
| `daemonarchy-rpi5-1.6.1-aarch64.iso.xz` | 639,776,104 | `45f323ae9013d7ad4c610cbc2a4f0d53088d5cb5c00cfd3cab402b0e26bb40eb` | Raspberry Pi 5 only |
| `daemonarchy-hwtrace-1.6.1-amd64.img.xz` | 20,245,872 | `a757a3e4b9769fd79ea8a5a7f34c0979fd1f7feb034e19d62864f2ba22bb9fb6` | bring-up trace stick, amd64 |
| `daemonarchy-hwtrace-1.6.1-aarch64.img.xz` | 15,247,148 | `3fcf1e5c2d4118ed8168b706b14081ecc137f2747c89562b2bb99a2370acfcf8` | bring-up trace stick, arm64 |

- A `.sha256` file for each image, which covers the compressed file you download.
- The signed Secure Boot bundle `daemonarchy-1.6.1-boot.txz` (10,547,444 bytes, SHA-256
  `655e6d7553abecaf29415c9a761b5ef22d738f08d89ad4b66b665b2c95706a6b`) with its detached `.sig`, and
  the public certificate as `daemonarchy-1.6.1.pem` and `daemonarchy-1.6.1.der` (amd64 only). The
  certificate is unchanged from 1.5.1, so a machine that enrolled it keeps working.
- The trace images are not installers. Each carries its installer image's own kernel and loader and no
  keys; see [the trace image](boottrace.md).

Decompress an image while writing it:
`xz -dc daemonarchy-1.6.1-amd64.iso.xz | sudo dd of=/dev/<usb-device> bs=1M conv=fsync`.

The base is FreeBSD 16.0-CURRENT, OSVERSION `1600032`, built from daemonarchy-src `6cbe1e6`. The
ports are daemonarchy-ports `233fbf92`, and the installer commit is `2b746dea`. The signed
application feeds are `packages-16-amd64-1.6.1-r4` and `packages-16-aarch64-1.6.1-r4`. The optional
source and ports checkouts are `checkouts-16-amd64-1.6.1-r4` and `checkouts-16-aarch64-1.6.1-r4`. The
installer's games come from `extensions-16-amd64-1.6.1` and `extensions-16-aarch64-1.6.1`.

## Hardware results

The operator installed each machine below from a USB stick. The installed system was then checked over
the installer's approved remote-debug connection. These were release candidates. On 2026-12-16 the operator
decided they validate the release images without another physical run, because the release images
differ from them only as listed (record (`verification/1.6.1/hardware.md`)).

| Machine | Candidate installed | Result | Since then, in the release image |
| --- | --- | --- | --- |
| MSI Raider 18 HX (RTX 5080) | amd64 r7 | Desktop on NVIDIA 620.73.04. CUDA 13.5 installed, and Cudalab built and ran on the GPU. | Capacity-check log fix, fix for the false "could not be installed" report, Omarchy 4.6.0_5 |
| MacBookPro16,1 (Radeon Pro 5500M) | amd64 r8 | Desktop on `amdgpu` with full effects. BCM4364 Wi-Fi firmware installed and `wlan0` up. | Omarchy 4.6.0_5 |
| Raspberry Pi 4 Model B | aarch64 r5 | Installed disk boots to the desktop. Onboard Ethernet works. The overheating fix was applied and checked on this system. | Omarchy 4.6.0_5 (that fix) |
| Raspberry Pi 5 Model B | rpi5 r3 | Installed disk boots to the desktop with the lighter look, with the CPU idle. | Capacity-check log fix, CUDA report fix, Omarchy 4.6.0_5 |


Wi-Fi and the Hyprland desktop are still not guaranteed on any particular machine: Wi-Fi depends on the
chipset and its firmware, and the desktop on the GPU driver.

## Raspberry Pi 4 and 5

**What works:** booting the stick from USB, the text installer, installing to a USB disk or SD card,
the installed system booting on its own, USB keyboard and mouse, USB Ethernet adapters, and the
desktop with CPU rendering. The Pi 4's onboard Ethernet (`genet0`) works.

**What does not, yet:**

- **No GPU acceleration.** FreeBSD has no driver for the Pis' VideoCore GPUs, and the Pi UEFI
  firmware runs in ACPI mode, where the graphics hardware is not described. The desktop draws through
  the framebuffer the firmware leaves behind, with Mesa's llvmpipe on the CPU. It is usable for
  terminals, the browser and ordinary applications, not for video or games. Omarchy's lighter look
  is chosen automatically. You can turn animations back on by creating
  `~/.local/state/omarchy/toggles/animations-without-gpu`, but expect the CPU and temperature to rise.
- **Pi 5 onboard Ethernet and Wi-Fi do not work.** They are behind the RP1 chip, which FreeBSD does
  not support. Use a USB Ethernet adapter.
- **Pi 4 memory is capped at 3 GiB** by the firmware's default (`RamLimitTo3GB`). Lifting it is
  planned for 1.7.
- **Firmware.** The Pi 4 image carries the [pftf RPi4 UEFI](https://github.com/pftf/RPi4) v1.53
  release. The Pi 5 image carries [rpi5-uefi](https://github.com/worproject/rpi5-uefi) v0.3. That
  project is unmaintained and was tested upstream on C1-stepping boards only. Daemonarchy sets its
  `force_turbo` to 0 so that the CPU does not stay at its maximum clock. Both are unmodified otherwise.
  A Pi 5 booting from USB may warn about its power supply; use the official 27 W supply.
- **Boot order.** Boot with no SD card inserted, or select the USB stick in the firmware's boot
  manager (Esc at the Raspberry Pi logo). The Pi 4 tries the network first and then USB.
- **Each board needs its own image.** Both firmwares rewrite a file named `RPI_EFI.FD` in the boot
  partition on every boot, so one partition cannot carry both. The installer checks the board's
  SMBIOS name and refuses the other board's firmware before it touches a disk.

## All changes since 1.5.1

### Hardware

- Raspberry Pi 4 USB boot: the aarch64 image's EFI partition is now 16 MiB FAT16 and carries the 16
  pftf RPi4 UEFI v1.53 files beside the loader. They come byte for byte from the pinned upstream ZIP
  (`PLATFORM_BOOT_FIRMWARE`), and the build refuses an aarch64 image without them.
- Raspberry Pi 5: a separate `daemonarchy-rpi5-VERSION-aarch64` image with the rpi5-uefi v0.3
  `config.txt`, `bcm2712-rpi-5-b.dtb` and `RPI_EFI.fd`. Apart from the firmware, its root is the
  aarch64 installer image's.
- The installer copies the board's firmware to the new EFI partition on a Pi. It refuses a shared EFI
  partition on a Pi, and refuses the other board's firmware.
- Raspberry Pi graphics: with no PCI display device and a Pi 4 or Pi 5 SMBIOS name, the installer
  selects `efifb_drm` with software rendering, sets `hw.efifb_drm.enable`, exports
  `LIBGL_ALWAYS_SOFTWARE` and publishes the full-redraw marker the shell reads. Before, the graphics
  service stayed on the console with "No supported desktop graphics driver".
- Omarchy takes its lighter look from the first configuration load when the graphics service reports
  the firmware framebuffer. Before, the shell started with animations on and then redrew
  continuously. On a Pi 4 that held Hyprland at about 250% CPU, and the board shut itself down at
  85.7 °C. With the fix, Hyprland is idle at the desktop and the same board settled at 55–60 °C.
- NVIDIA 620.73.04 (`nvidia-driver`, `linux-nvidia-libs`, `nvidia-drm-612-kmod`) with the generated
  GPU table: 12 new device IDs, and no 1.5.1 row removed.
- The MacBookPro16,1 firmware screen comes after the network check and downloads with visible
  progress, as described above.

### Installer

- Counterfeit-disk check before a whole-disk install, as described above. The disk's old partition
  table is cleared first, so the check no longer makes the kernel log "the primary GPT table is corrupt"
  dozens of times.
- The hostname is asked for again with Omarchy 4.6's setup form, which offers a generated name as the
  default. Omarchy 4.6 dropped its hostname prompt, so the installer stopped at
  `omarchy_prompt_hostname: command not found`.
- The Omarchy setup form's prompts are translated: its catalogues and language defaults are on the
  image.
- The installer refuses the boot stick as an installation target at the final check as well as in the
  disk list.
- The install trace starts before the configuration and feed checks. It records the target disk's
  fingerprint, the new partition's UUID, the base set digests, the installed package versions and the
  installer's final status.
- Ctrl-C, SIGTERM and SIGHUP stop the installer reliably, and the progress screen limits how much it
  writes to the terminal each second.
- CUDA setup keeps the desktop package's own menu and only adds or removes its own Cudalab entry.
- Approved remote debugging keeps working when the live system's state storage fills: an active grant
  keeps a small reserve, and an expired lease ends the processes it started.
- The rescue menu's "retry the desktop" gives up after 15 seconds if the login manager hangs, and
  returns to the menu.
- The GPU report runs with the ports' default Python 3.12, which the live medium has.

### Desktop and packages

- Omarchy 4.6.0 (`x11-wm/omarchy` 4.6.0_5), Hyprland 0.57.2, Aquamarine 0.16.0 and ConsoleKit2 seat
  fixes (2.0.0_6).
- Daemonarchy's mark and branding in place of Omarchy's: the startup splash, `logo.svg` and the
  branding Omarchy shows.
- Omarchy finds the compositor's DRM device on FreeBSD.
- Source checkouts: the installer's catalogue names src `6cbe1e6` and ports `be19f4dc`. Checkout
  packages may carry a port revision, and setting up a checkout changes ownership only where it
  differs.

### Release engineering

- The media-layout and feature-parity gates described in the highlights, with baselines in
  `release/media-baseline/`.
- `master-release.sh` builds and checks the Pi 5 image separately (`PLATFORM_BOARD=pi5`), and builds
  the arm64 trace image from the Pi 4 image.
- Boot bundle checks admit the FreeBSD 16-CURRENT `6cbe1e6` source the bundle is built from.

### Removed

- **The live desktop and the graphical installer (operator decision, 2026-12-11).** 1.6.0 made the
  live desktop load the whole system into RAM. That made the boot slow and gave it an unmeasured
  memory minimum, and on a Raspberry Pi 4 it could not boot at all. The graphical installer ran only
  inside that session. The loader no longer offers "Try Daemonarchy". The medium boots into the text
  installer, which installs the same desktop. The medium no longer carries Hyprland, seatd, D-Bus,
  Mesa, foot, GTK 3, sudo or the `live` account, and a release test fails if any of them returns.

## Why there is no 1.6.0

1.6.0 was published on December 11, 2026, and its images were withdrawn the same day:

- the MacBookPro16,1 ignored the amd64 stick;
- the Raspberry Pi 4 could not boot the arm64 image;
- every boot loaded a 1.75 GB root into RAM;
- 22 of 36 release-gate families had been removed.

1.6.1 started again from the `daemonarchy-1.5.1` tag. It keeps 1.5.1's boot media unchanged:
poudriere `hybridiso` with a 10 MiB FAT16 EFI partition on amd64, and a root read in place from the
stick. Work that does not depend on the boot path was carried over file by file, and each commit names
the 1.6 commit it came from. The full account is in the
[1.6.1 plan](roadmap/release-1.6.1.md).

## Known issues

- **Package scripts report errors during the install.** `pkg` runs package install scripts against
  the new system from the installer, and between 14 and 34 of them report failures (for example
  creating the `cyrus` group, Perl and DocBook catalogue updates). They do not stop the install or
  the desktop. 1.5.1 and 1.6.0 behaved the same way.
- **The Extensions choice before the install does nothing.** The configurator starts the extensions
  helper through `python3`, which the medium does not have (it has `python3.12`), so the pre-install
  Extensions step returns silently. The Extensions menu on the install screen, while packages
  download, works and lists all five extensions. 1.5.1 behaves the same way. A fix is planned for the next 1.6 maintenance release.
- **The backup GPT header on the USB stick is zero.** Tools such as `gpart` and `fdisk` report the
  stick's backup partition table as missing or corrupt. Booting is not affected. The same is true of
  1.5.1's images.
- **No GPU acceleration on the Raspberry Pis** (above).
- **The NVIDIA RTX Spark laptop is untested with 1.6.1.** 1.6.1's kernel includes the bounded
  secondary-CPU start ([daemonarchy-src #53](https://github.com/jordanhubbard/daemonarchy-src/pull/53)),
  but no Spark has booted a 1.6.1 image. Its support stays deferred
  ([application note](application-note-rtx-spark.md)).

## What is not done

1.6.1 claims only what has evidence. These remain open:

| Item | Status |
| --- | --- |
| Enforced verified boot of a RAM root | Deferred to 1.7: it needs a design that does not load the whole root through firmware. |
| Pi 4 full memory and a USB-first boot order in the firmware | Deferred to 1.7. |
| NVIDIA RTX Spark (aarch64) | Untested on 1.6.1; deferred. |
| NETUP-001/002/003 | Upgrading the base, kernel, boot files and trust over the network is not implemented. A new base still arrives with a new image. |
| HW-004 | T2 Touch ID needs a Mac with enrolled fingers. |
| BUILD-001 and the other framework-executed goals | Still need native execution under Literate AI. |

## Upgrading

Application packages update with `pkg upgrade` from the signed 1.6.1 feed. The base system, kernel and
boot files change only with a new image. 1.6.1's base is a newer FreeBSD 16-CURRENT (OSVERSION 1600032)
than 1.5.1's, and its packages are built for that base. Moving an installed 1.5.1 system to the 1.6.1
feed has not been tested and is not supported: reinstall from the 1.6.1 image.
