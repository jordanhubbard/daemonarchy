# Daemonarchy

![The Daemonarchy desktop: fastfetch, btop, boot environments and home snapshots, with the System > FreeBSD menu open](docs/images/desktop.png)

Daemonarchy is the [Omarchy](https://omarchy.org) desktop on FreeBSD: DHH's opinionated Hyprland desktop, ported to FreeBSD and installed the way the Omarchy ISO installs it on Arch. The name is a homage: Omarchy's *-archy*, ruled by the BSD daemon.

You write an image to a USB stick, boot it, answer the questions Omarchy's own installer asks (keyboard, account, hostname, time zone) plus the few that are FreeBSD's own (network, disk), and once the packages have downloaded you are looking at a tiled Wayland desktop with a real FreeBSD underneath it: ZFS, boot environments, jails, bhyve, DTrace, `pkg`. Daemonarchy is not affiliated with Omarchy; the Omarchy software itself comes, unchanged apart from FreeBSD compatibility, from the `x11-wm/omarchy` port.

Each release is built from a FreeBSD 16.0-CURRENT snapshot. CURRENT moves daily, so an image is tied to the snapshot it was built from.

## Which page do I need?

| I want to... | Read |
|---|---|
| Install it and use it | This page, then the [getting-started guide](docs/getting-started.md), which walks through the first hour on the desktop |
| Know what is the same as FreeBSD and what is different | [Is it still FreeBSD?](#is-it-still-freebsd) below |
| Change it, build an image, build one port, build FreeBSD "the Daemonarchy way", or cut a release | [HACKING.md](HACKING.md) |
| Know what the project is aiming at | [PROJECT.md](PROJECT.md), the [active work queue](docs/roadmap/active-work.md) and the [architecture](docs/architecture/design-traceability.md) |
| Know what changed in each release | [CHANGELOG.md](CHANGELOG.md) |

## New in 1.6.1

The most significant improvements since 1.5.1 (the [release notes](docs/release-1.6.1.md) have all of them):

- **Raspberry Pi 4 and Raspberry Pi 5.** Daemonarchy installs and runs its desktop on both boards: the first
  physical arm64 machines it supports. Each board has its own image, carrying its UEFI firmware, and the
  installed disk boots on its own. The desktop draws on the CPU, since FreeBSD has no Raspberry Pi GPU
  driver, so Omarchy uses its lighter look there automatically.
- **No regressions from 1.5.1, enforced.** A release is refused if an image loses a boot path or boot file
  that 1.5.1 had, or if any of the 29 capabilities 1.5.1 shipped lacks a result for the new images. 1.6.0,
  which regressed on real hardware, was withdrawn and replaced by 1.6.1.
- **Omarchy 4.6 on a newer FreeBSD 16-CURRENT,** with Hyprland 0.57.2 and Daemonarchy's own branding inside
  Omarchy.
- **CUDA on current NVIDIA cards.** NVIDIA 620.73.04 with 12 more GPU IDs, and the installer's CUDA option
  installs CUDA 13.5 and builds Cudalab, checked on an RTX 5080.
- **Counterfeit disks are refused** before a whole-disk install, instead of failing hours in.
- **MacBook Wi-Fi firmware downloads without a cable,** with progress.
- **A simpler stick.** It boots straight into the text installer. The live desktop and the graphical
  installer are retired.

## Download

The latest stable release is **[Daemonarchy 1.6.2](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.6.2-r3)**, published December 18, 2026, on FreeBSD 16.0-CURRENT, OSVERSION `1600032`. It has desktop images for x86-64 (BIOS or UEFI), the Raspberry Pi 4 and arm64 UEFI machines, and the Raspberry Pi 5, and new `daemonarchy-base` images (developer tools, no desktop) for x86-64 and arm64. 1.6.2 follows 1.6.1 and changes little in the desktop. Its tag is `daemonarchy-1.6.2-r3`; the earlier `daemonarchy-1.6.2` and `-r2` pre-releases hold only superseded base images.

- [x86-64 ISO, xz-compressed](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-1.6.2-amd64.iso.xz): 1,574,225,996 bytes. Its [checksum](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-1.6.2-amd64.iso.xz.sha256) of the compressed file: `146c6d96c229e4a2c6d153f5d78d29f6b460513c525b8f135c0bbf84c94a8734`.
- [Raspberry Pi 4 and arm64 ISO, xz-compressed](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-1.6.2-aarch64.iso.xz): 964,774,976 bytes, UEFI only. Its [checksum](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-1.6.2-aarch64.iso.xz.sha256) of the compressed file: `ac3d1f163ab11ab78be93710b1b87305262d057350f813841d9d3fc7d9acdb4b`.
- [Raspberry Pi 5 ISO, xz-compressed](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-rpi5-1.6.2-aarch64.iso.xz): 960,834,824 bytes, for the Pi 5 only. Its [checksum](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-rpi5-1.6.2-aarch64.iso.xz.sha256) of the compressed file: `cdcc1ab19de82b5190479b4a2cf95f3ce40cedcf59478907c69c227755f8db82`.
- [x86-64 base ISO (no desktop), xz-compressed](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-base-1.6.2-amd64.iso.xz): 820,321,760 bytes, with `sudo`, `git`, `bazel9` and other developer tools. Its [checksum](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-base-1.6.2-amd64.iso.xz.sha256) of the compressed file: `4e9c211d897a036cbddaacca3b2542181055000fb2dad1e5c2fcb1aeb9a6c0a0`.
- [arm64 base ISO (no desktop), xz-compressed](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-base-1.6.2-aarch64.iso.xz): 750,378,644 bytes, UEFI only. Its [checksum](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-base-1.6.2-aarch64.iso.xz.sha256) of the compressed file: `98f98ea00203e69543bdbb661cbc0978c0380495262f7b4a4022b0e075cdadb8`.
- [amd64 hardware bring-up trace image, xz-compressed](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-hwtrace-1.6.2-amd64.img.xz): 20,243,508 bytes, for machines that fail early in kernel start ([how to use it](docs/boottrace.md)); its [checksum](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-hwtrace-1.6.2-amd64.img.xz.sha256) of the compressed file is `026d9d9a411896cfd7ec2ab68bb17484851d06894a1ab6904c8bae0e75e3e1ef`.
- [arm64 hardware bring-up trace image, xz-compressed](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-hwtrace-1.6.2-aarch64.img.xz): 15,248,264 bytes; its [checksum](https://github.com/jordanhubbard/daemonarchy/releases/download/daemonarchy-1.6.2-r3/daemonarchy-hwtrace-1.6.2-aarch64.img.xz.sha256) of the compressed file is `2485d09590ce4e2743276b95f2182c86608af78ea853bb92b003e7ac3f521de2`.
- The release also carries the signed Secure Boot bundle (`daemonarchy-1.6.2-boot.txz` and its `.sig`, amd64 only) and the public certificate in PEM and DER form, unchanged from 1.6.1.
- Read the [1.6.2 release notes](docs/release-1.6.2.md) and their limits before installing: no physical hardware run was made for 1.6.2, so 1.6.1's hardware results carry over. Wi-Fi and Hyprland are not guaranteed on any particular machine.

## From download to desktop

You need a 64-bit x86 PC (UEFI or legacy BIOS), a Raspberry Pi 4 or a Raspberry Pi 5 (see [below](#raspberry-pi-4-and-5)), a USB stick of 4 GB or more (the image is 3.5 GB once decompressed, and writing it erases the stick), a disk or free region of 40 GB or more, and a network connection during the install, because the desktop's roughly 1,200 packages are downloaded then rather than carried on the stick. The [getting-started guide](docs/getting-started.md) has the long version with pictures; this is the short one.

1. **Check the download** (optional, quick). Put the `.iso.xz` and its `.sha256` in one folder and run `sha256sum -c daemonarchy-*.iso.xz.sha256` on Linux, `shasum -a 256 -c daemonarchy-*.iso.xz.sha256` on macOS, or `Get-FileHash` in PowerShell and compare by eye. The checksum covers the compressed file you downloaded. If it says `OK`, the bytes are the ones in the release.
2. **Write it to the stick.** The image is copied byte for byte, so dragging the file onto the stick does nothing useful. [balenaEtcher](https://etcher.balena.io) flashes the `.iso.xz` directly. With `dd`, find the stick first (`lsblk` on Linux, `diskutil list` on macOS) and be sure of the device name, because `dd` overwrites whatever you point it at: `xz -dc daemonarchy-1.6.2-amd64.iso.xz | sudo dd of=/dev/sdX bs=1M status=progress conv=fsync` on Linux (on macOS use `bs=1m` and the `/dev/rdiskN` name that `diskutil list` shows).
3. **Boot from it.** Press your machine's boot-menu key at power-on (often F12, F11, F10 or Esc; hold Option on a Mac) and pick the stick. Turn Secure Boot off, or [enroll the project's certificate](docs/secure-boot.md) to keep it on; factory keys alone reject the project's loader. The image shows a short FreeBSD loader menu; let the countdown run to start the installer. Nothing is written to a disk until you confirm the installation.
4. **Answer the questions.** Keyboard, your name and password, a computer name, a time zone; then the network (a plugged-in cable is usually already up; otherwise choose Join Wi-Fi) and the storage choice. Nothing is written to a disk until you confirm the summary. **Whole-disk mode erases the selected disk**; partition mode replaces only the GPT partition you select, and free-space mode uses existing free space. The installer does not shrink another system's filesystems, so make room from that system first.
5. **Wait for the success screen.** The installer lays out an EFI partition, swap and a ZFS pool (encrypted if you asked), extracts the base system, then installs the desktop with `pkg`. While it works you can play one of the four arcade games from its Extensions menu. Do not restart until it says it finished: an unexpected reboot is not a completion signal, and if something stops, the [rescue menu](docs/rescue-console.md) keeps the log.
6. **Log in.** Type your password at the login screen (an encrypted install logs straight in after you unlock the disk at boot). The first login takes a few seconds longer while your desktop is set up. **Super** (the Windows or Command key) plus **Space** opens the menu; **Super + K** lists every shortcut.

The installer can also run without a keyboard from an answers file on a second drive; see the [installer reference](docs/installer-reference.md#unattended-installs).

### Raspberry Pi 4 and 5

Use `daemonarchy-1.6.1-aarch64` for a Raspberry Pi 4 and `daemonarchy-rpi5-1.6.1-aarch64` for a Raspberry Pi 5. They are not interchangeable: each carries its board's UEFI firmware, and the installer refuses the other board's. Write the image to a USB stick, take the SD card out (or choose the stick in the firmware's boot manager), and boot. Install to a USB disk or an SD card; the installer copies the firmware to it, so it boots on its own afterwards.

What to expect: the desktop works, drawn on the CPU because FreeBSD has no driver for the Pis' VideoCore GPU. It is fine for terminals, the browser and everyday programs, and not for video or games; Omarchy turns its animations and blur off there by itself. The Pi 4's own Ethernet works. The Pi 5's Ethernet and Wi-Fi do not (FreeBSD does not support its RP1 chip yet), so use a USB Ethernet adapter. The Pi 4 sees 3 GiB of memory. The [release notes](docs/release-1.6.1.md#raspberry-pi-4-and-5) list the details, and [aarch64](docs/aarch64.md) has the full record.

Other arm64 machines: the `daemonarchy-1.6.1-aarch64` image also boots and installs in UEFI virtual machines (QEMU). The NVIDIA RTX Spark laptop has not been tried with 1.6.1 ([application note](docs/application-note-rtx-spark.md)). There is no Secure Boot bundle for arm64 and no Apple silicon install target. If you try other arm64 hardware, please [open an issue](https://github.com/jordanhubbard/daemonarchy/issues) with the machine, the image checksum and what happened.

## Is it still FreeBSD?

Yes. If you know FreeBSD you already know most of this system, and if you do not, everything you learn about it from the [FreeBSD Handbook](https://docs.freebsd.org/en/books/handbook/) applies. This section is the map of where Daemonarchy stops being stock FreeBSD.

### What is the same

- **The kernel and the base system.** Both are FreeBSD 16.0-CURRENT, built from [daemonarchy-src](https://github.com/jordanhubbard/daemonarchy-src), a fork that tracks upstream FreeBSD and keeps its source layout and build system. The installer unpacks the release's `base.txz`, `kernel.txz` and `lib32.txz`, the same kind of tarball sets FreeBSD publishes. The fork carries Daemonarchy's own changes on its integration branch (for example hardware fixes and boot diagnostics), the way any vendor tree would.
- **ZFS and the loader.** The system boots from a ZFS pool laid out the way `bsdinstall` lays one out, with the FreeBSD loader and its boot menu, and optional GELI encryption. `bectl` manages boot environments exactly as it does anywhere else.
- **`rc`, `sysrc` and `service`.** The installer enables D-Bus, seatd and the login manager through `/etc/rc.conf` like any FreeBSD service. Nothing replaces init or `rc`.
- **`pkg` and the ports.** Software is `pkg install`; the ports tree is FreeBSD's, kept in a fork ([daemonarchy-ports](https://github.com/jordanhubbard/daemonarchy-ports)) that also carries the Omarchy ports and is resubmitted upstream. Most packages on your system are FreeBSD's own, as built by pkg.FreeBSD.org.
- **Jails, bhyve, DTrace, pf and the rest** are FreeBSD's. Daemonarchy puts front ends for jails, virtual machines, boot environments, home snapshots and DTrace views in the menu under **System > FreeBSD**.
- **Optional `/usr/src` and `/usr/ports`.** The installer offers both as ordinary Git checkouts of the two forks. In them, FreeBSD's usual commands (`make buildworld`, `make buildkernel`, `make` in a port directory) are the same commands; see [HACKING.md](HACKING.md) for what Daemonarchy adds around them and what to be careful about.

### What is different

- **The installer.** Daemonarchy does not use `bsdinstall`. Its own installer asks Omarchy's questions, checks the network before it touches a disk, lays out the disk, installs, verifies the result and keeps a rescue console for when something goes wrong.
- **The desktop is preinstalled and preconfigured.** You get Hyprland, a shell bar, themes, the Omarchy menu and key bindings, SDDM, PipeWire, a FreeBSD Wi-Fi and Bluetooth panel and a curated application set, instead of a prompt.
- **Where packages come from, and who signs them.** FreeBSD's packages come from pkg.FreeBSD.org, carried in each release's signed closure snapshot so a package that disappears or moves upstream on the wrong day cannot break an install or an installed system's upgrade. The Omarchy ports and a few fixed packages come from Daemonarchy's own signed repository, published as GitHub release assets; the installer adds its public key at `/usr/local/etc/pkg/keys/daemonarchy.pub`. Installed systems keep the closure snapshot configured and disable the moving official repositories; see [Updates](#updates). The GPU and Wi-Fi kernel modules are built against the exact kernel of the image and stay on the image's own repository, `Daemonarchy-ISO`.
- **Updates are applications, not the base.** `pkg upgrade` (and the menu's Update, which first saves a boot environment) upgrades applications. There is no network upgrade of the base system, kernel, boot files or trust anchors yet, and no `pkgbase` feed is published; a new snapshot or kernel arrives as a new image. [The upgrade model](HACKING.md#the-upgrade-model-today) says exactly what works.
- **Secure Boot (x86-64).** The loader and kernel are signed with a project certificate you enroll by hand, with the module packages locked to a signed inventory. Stock FreeBSD does not do this.
- **Linux-only applications are withheld** until their exact versions pass Linuxulator qualification ([policy](docs/freebsd-application-policy.md)). Chromium is installed by default.
- **Diagnostics for hard hardware.** A [remote debug mode](docs/remote-agent-debug.md) in the installer, a [console rescue menu](docs/rescue-console.md) and a separate [hardware bring-up trace image](docs/boottrace.md) (`daemonarchy-hwtrace-<version>-<arch>.img`, which records each kernel start-up step in UEFI NVRAM) exist because the project is brought up on machines that do not always boot.
- **Releases are numbered on their own.** Daemonarchy uses semantic versioning independent of FreeBSD's and Omarchy's numbers, and each release is pinned to one CURRENT snapshot with its own source and ports commits.

## What FreeBSD adds

Daemonarchy is the Omarchy desktop with FreeBSD underneath, and it puts FreeBSD's strengths in the Omarchy menu under **System > FreeBSD**:

- **Boot environments.** The system lives on ZFS, and every Omarchy update first saves a boot environment: a bootable copy of the whole system. Roll back to any of them from the menu or the boot loader.
- **Restore files.** Hourly and daily ZFS snapshots of home directories, kept for a day and a week; open one in the file manager and copy back what you lost.
- **Jails.** Lightweight FreeBSD containers, each with its own FreeBSD system and packages.
- **Virtual machines.** Run Linux, Windows, or the BSDs with bhyve, FreeBSD's hypervisor.
- **Trace the system.** Live views of what the system is doing, through DTrace.
- **Hack on Daemonarchy.** Fetch the sources and run the desktop from your own checkout of Omarchy; see [HACKING.md](HACKING.md).

![Hourly snapshots of a home directory in Files, a live DTrace view of system calls, the ZFS pool, and the sound panel](docs/images/freebsd.png)

Omarchy's panels work on FreeBSD too. Wi-Fi runs through FreeBSD's `wpa_supplicant`, sound through PipeWire, and Bluetooth keyboards and mice through FreeBSD's own Bluetooth stack:

![The network panel: Ethernet status, DNS, and nearby Wi-Fi networks (names blurred)](docs/images/network.png)

Install software from FreeBSD's package collection through OctoPkg (**Install > Packages**) or `pkg`. Chromium is installed by default. Linux-only applications and automatic agent downloads are withheld until their exact versions pass native Linuxulator qualification; see the [application policy](docs/freebsd-application-policy.md).

## Do I need Literate AI?

No. [Literate AI](https://github.com/jordanhubbard/literate-ai) (`litai`) is a separate project, a release-engineering tool the maintainers use to check Daemonarchy's design contracts and to record evidence about what was built and tested. It is not on the image, not in the package feeds, and nothing you do as a user (installing, updating, running the desktop, using `pkg`) calls it. Developers can build, test and release Daemonarchy without it too, with less checking; [HACKING.md](HACKING.md#literate-ai-what-it-is-and-whether-you-need-it) says what it does, where to install it and what is rough about it today.

## What the image contains

- A small FreeBSD system (from the snapshot) that logs root in on the first console and starts the text installer. There is no live desktop: it was retired in 1.6.1.
- The installer: `configurator` asks the questions, `install` installs, `dashboard` shows its progress, `launch` ties them together.
- The snapshot's `base.txz`, `kernel.txz` and `lib32.txz`, which become the installed system. The 32-bit compatibility libraries also satisfy native package dependencies such as LLVM/Mesa.
- A package repository with what pkg.FreeBSD.org does not publish: the Omarchy ports from the release's ports fork ([daemonarchy-ports](https://github.com/jordanhubbard/daemonarchy-ports) `233fbf92` for 1.6.1), and the GPU and Wi-Fi kernel modules (`drm-612-kmod`, `gpu-firmware-*-kmod`, `wifi-firmware-*-kmod`) built for the snapshot kernel.

Other desktop dependencies are downloaded during installation. Compatible official packages come from pkg.FreeBSD.org; the release's versioned feed also supplies ordinary dependencies rebuilt for its newer ports/base selection. Network access is required. Keeping those downloads off the ISO keeps each release asset below GitHub's 2 GiB limit; a complete offline desktop payload would exceed that budget.

## Updates

The upgrade model, stated plainly: [what `pkg upgrade` does and does not do, and when an ISO is still needed](HACKING.md#the-upgrade-model-today). Developers who want to publish their own installer and feeds: [Forking Daemonarchy](HACKING.md#forking-daemonarchy).

Application packages update with `pkg upgrade` (which Omarchy's update runs). This does not update the FreeBSD base/kernel or make kernel modules compatible with another snapshot. The installer configures the release's signed closure snapshot as `Daemonarchy-Mirror-*` repositories in `/usr/local/etc/pkg/repos/Daemonarchy-Mirror.conf` and disables the moving official repositories (`FreeBSD-ports`, `FreeBSD-ports-kmods`, `FreeBSD-base`) in `/usr/local/etc/pkg/repos/FreeBSD.conf`, so `pkg upgrade` stays on the ABI-matched snapshot instead of taking newer builds from `latest`. Daemonarchy's own packages (the Omarchy ports and the patched Quickshell) come from a signed repository published as the assets of the [`packages-16-amd64`](https://github.com/jordanhubbard/daemonarchy/releases/tag/packages-16-amd64) release. The installer adds its key as `/usr/local/etc/pkg/keys/daemonarchy.pub`, so fixes reach you without a new ISO. The image's own packages stay on the disk as a fallback repository, `Daemonarchy-ISO`, since the GPU and Wi-Fi modules built for its kernel are only there.

To opt into official FreeBSD packages (for packages outside the release snapshot, or if you accept the drift risk), delete `/usr/local/etc/pkg/repos/FreeBSD.conf` or set those repositories to `enabled: yes`, then run `pkg upgrade`; keep kernel-bound packages and drivers on matching releases.

A system installed from an image dated 2026-10-02 or earlier has only the on-disk repository. To move it to the online one, run as root:

```
mkdir -p /usr/local/etc/pkg/keys
fetch -o /usr/local/etc/pkg/keys/daemonarchy.pub https://raw.githubusercontent.com/jordanhubbard/daemonarchy/main/overlay/usr/local/share/daemonarchy-installer/daemonarchy.pub
cat >/usr/local/etc/pkg/repos/Daemonarchy.conf <<'EOF'
Daemonarchy: {
  url: "https://github.com/jordanhubbard/daemonarchy/releases/download/packages-16-amd64",
  signature_type: "pubkey",
  pubkey: "/usr/local/etc/pkg/keys/daemonarchy.pub",
  priority: 10,
  enabled: yes
}
Daemonarchy-ISO: {
  url: "file:///var/db/daemonarchy/repo",
  signature_type: "none",
  priority: 5,
  enabled: yes
}
EOF
pkg upgrade
```

## 1.6.1 release

1.6.2 is the current stable release. Its [notes](docs/release-1.6.2.md) and the [plan](docs/roadmap/release-1.6.2.md) say what was done and what was not; 1.6.1 was the stable release from December 16, 2026 and its [notes](docs/release-1.6.1.md) still apply to the desktop; the highlights are [above](#new-in-161). It was restarted from 1.5.1 after the 1.6.0 images were withdrawn, and a release gate now checks every 1.5.1 capability against the new images ([evidence](verification/1.6.1/parity.md)).

## Earlier releases

<!-- release-sync: history -->
1.5.1 was the stable release from November 7, 2026 until 1.6.1. Its base was source `cb38d64` with ports at
`8e28793a`; its [notes](docs/release-1.5.1.md) cover a failure screen for failed installations, a steadier install
screen, a 10-second boot menu and the arm64 virtio-net fix.
1.6.0 was published on December 11, 2026 and its images were withdrawn the same day, before 1.6.1; its tag remains
a pre-release.
1.5.0 was the stable release from November 4, 2026 until 1.5.1. Its base was source `303b364` with ports at
`e84b4c4c`; its [notes](docs/release-1.5.0.md) cover Windows programs and Steam, the graphical package manager and
sandboxed installer extensions.
1.4.1 was the stable release from October 31, 2026 until 1.5.0. Its base was source `303b364` with ports at
`dd277aff`; its [notes](docs/release-1.4.1.md) cover a parallel package fetch from signed Daemonarchy feeds, an
install trace, an installer built on a visual SDK with four arcade games as extensions, cudalab as a virtual
app, remote debugger leases and a watchdog, and an arm64 image for community validation.
1.4.0 was the stable release from October 29, 2026 until 1.4.1. Its base was
source `06e5befc` with ports at `b7857842`.
1.3.1 was the stable release from October 25, 2026 until 1.4.0. Its base was
source `d63d77f4` with ports at `b7857842`.
<!-- /release-sync -->

Moving an older installation to the 1.6.1 application feed requires a
coordinated base, kernel and driver upgrade; changing the package URL alone is
insufficient. Reinstall from the 1.6.1 image instead. Physical GPU, firmware, radio and retained-OS qualification
remains explicitly recorded rather than inferred from VM tests.

## Hacking on it

If you want to change the installer, fix a port, build FreeBSD from source "the Daemonarchy way", build your own image or test one, start with [HACKING.md](HACKING.md). It begins with a side-by-side of what you would type on a plain FreeBSD machine (`make buildworld installworld` in `/usr/src`, `make all install` in `/usr/ports/<category>/<port>`) and what you type for Daemonarchy, then covers the machines and tools you need, the repositories to check out, the build and test loops, and releasing. On a running Daemonarchy desktop, **System > FreeBSD > Hack on Daemonarchy** fetches the sources for you.

## Source

Daemonarchy is built from these repositories:

- **[jordanhubbard/daemonarchy](https://github.com/jordanhubbard/daemonarchy)** (this one): the installer image, its build and test scripts, and these docs.
- **[jordanhubbard/daemonarchy-desktop](https://github.com/jordanhubbard/daemonarchy-desktop)**: Daemonarchy's artwork and login theme, and the System > FreeBSD tools. The ports pin its commit; its last tag is `v1.1.1` (see [the repositories](HACKING.md#the-repositories-that-make-up-daemonarchy)).
- **[jordanhubbard/omarchy-freebsd](https://github.com/jordanhubbard/omarchy-freebsd)**: the FreeBSD compatibility layer that lets Omarchy run unchanged.
- **[jordanhubbard/daemonarchy-src](https://github.com/jordanhubbard/daemonarchy-src)**: the owned FreeBSD source fork the image's base system and kernel are built from. 1.6.1 uses `6cbe1e6`; review work lands on its `daemonarchy` integration branch.
- **[jordanhubbard/daemonarchy-ports](https://github.com/jordanhubbard/daemonarchy-ports)**: the ports fork that packages all of it. 1.6.1 uses `233fbf92` on its `release/1.6.1` branch. Releases through 1.1.1 used [jordanhubbard/freebsd-ports](https://github.com/jordanhubbard/freebsd-ports/tree/daemonarchy-1.1.1) (`daemonarchy-1.1.1`, and `daemonarchy-1.1-package-baseline` for the 1.1 candidate). Upstream submissions continue independently of Daemonarchy releases.
- **Which repository does what, where a change goes and how they are pinned together:** see [The repositories that make up Daemonarchy](HACKING.md#the-repositories-that-make-up-daemonarchy) in HACKING.md.

## Roadmap

**1.6.1 is available with its limits documented; 1.7 is planned.** See the [roadmap](ROADMAP.md) for remaining
graphics, Bluetooth, enterprise Wi-Fi, installation and boot support, upstream
ports work, and the checks required before release. The
[partition preview guide](docs/testing-1.1-partitions.md) covers installing into
an existing OS/data partition or creating a new one in free space.

## The installer

The installer's screens, its unattended mode, the optional `/usr/ports` and `/usr/src` checkouts and the NVIDIA CUDA offer are described in the [installer reference](docs/installer-reference.md). The step-by-step first install is in the [getting-started guide](docs/getting-started.md); the log, retained evidence and rescue menu are in the [rescue console guide](docs/rescue-console.md).

## Release Engineers

- `jordanhubbard`

## Historical limits of 1.0.1

- Whole-disk installs only; no dual boot.
- UEFI machines only, with Secure Boot turned off: the FreeBSD loader is not signed, and the installed disk has no BIOS boot code.
- The install needs a network connection (wired, or Wi-Fi with WPA-PSK or no password; no enterprise Wi-Fi). The desktop has FreeBSD Wi-Fi and Bluetooth panels; Bluetooth supports input devices only.
- NVIDIA GPUs get no driver.
- Virtual machines install and boot, but Hyprland needs a DRM driver, which FreeBSD VMs lack.

## Names and marks

Daemonarchy is a union of two projects and claims to be neither. Omarchy is the desktop and FreeBSD is the operating system underneath; both are credited by name wherever the system describes what it is (the About screen reads "Omarchy <version> on FreeBSD <release>"). Daemonarchy's own identity — the wordmark, the horned "A", the wallpaper, and the login theme's logo — is original artwork that lives in the `x11-wm/daemonarchy` port, apart from Omarchy's files, which are installed as Omarchy ships them. No FreeBSD or Arch Linux logo is used.

Daemonarchy is not affiliated with or endorsed by Omarchy, the FreeBSD Project, or The FreeBSD Foundation. FreeBSD is a registered trademark of The FreeBSD Foundation. Omarchy is used under the MIT license.

## License

Daemonarchy is licensed as described in [LICENSE](LICENSE); [licenses/README.md](licenses/README.md) lists which components are under which license.
