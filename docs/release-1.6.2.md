# Daemonarchy 1.6.2 release notes

Status: release record (1.6.2, the latest published 1.6 release; see release/current.json)

Daemonarchy 1.6.2 follows 1.6.1 and is a small release over it. It adds the **`daemonarchy-base`** image, a
FreeBSD 16-CURRENT system with the developer tools and no desktop, for x86-64 and arm64, and it carries the
fixes made after 1.6.1. The desktop images are the 1.6.1 desktop rebuilt: the base system, the ports, the
kernel, the desktop packages and the signed feeds are the same. Published December 18, 2026. The
[GitHub release](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.6.2-r3)
is the authority for the final images, asset hashes and publication state.

The tag is `daemonarchy-1.6.2-r3`. The tags `daemonarchy-1.6.2` and `daemonarchy-1.6.2-r2` are earlier base-image
pre-releases; they stay as published and their images are superseded by this release.

## Highlights

- **The `daemonarchy-base` image.** A text-mode installer image with no Hyprland, Mesa, GPU drivers or
  browser. It installs FreeBSD with `sudo`, `git`, `bazel9` (9.3.3, the version this repository pins),
  `python3` and `python312` with `sqlite3`, `lua54`, `tmux`, `jq`, `curl`, `rsync` and `ca_root_nss`, and
  leaves a console system with `ssh`. The list is the file
  `overlay/usr/local/share/daemonarchy-installer/profiles/base.packages`: change the file to change the
  image. It exists to make fleet workers and build VMs from Daemonarchy itself instead of a stock
  FreeBSD image. The desktop images are built from the same manifests (base plus desktop), so their
  contents are now declared in files, and the desktop ISO's own repository also carries the base closure.
- **Fixes since 1.6.1** (cherry-picked from `main`): Raspberry Pi USB-first boot, including hybrid ISO
  sticks, and remote debugging that resumes at boot on boards without a `ttyv0` console; a stable
  remote-debug host key; native-plan acceptance of pkg 2.9.4 reverse-dependency annotations; BSD
  portability of four tests; the parity test list and the firmware-progress test. See the
  CHANGELOG (`CHANGELOG.md`).
- **Nothing else changes.** The signed boot bundle is the 1.6.1 bundle with its release label changed, signed
  with the same certificate. The application feeds are the published 1.6.1 feeds.

## What you download

| File | Size (bytes) | SHA-256 of the file | For |
| --- | ---: | --- | --- |
| `daemonarchy-1.6.2-amd64.iso.xz` | 1,574,225,996 | `146c6d96c229e4a2c6d153f5d78d29f6b460513c525b8f135c0bbf84c94a8734` | x86-64 PCs and Intel Macs, UEFI or legacy BIOS, with the desktop |
| `daemonarchy-1.6.2-aarch64.iso.xz` | 964,774,976 | `ac3d1f163ab11ab78be93710b1b87305262d057350f813841d9d3fc7d9acdb4b` | Raspberry Pi 4, and arm64 UEFI machines and virtual machines, with the desktop |
| `daemonarchy-rpi5-1.6.2-aarch64.iso.xz` | 960,834,824 | `cdcc1ab19de82b5190479b4a2cf95f3ce40cedcf59478907c69c227755f8db82` | Raspberry Pi 5 only, with the desktop |
| `daemonarchy-base-1.6.2-amd64.iso.xz` | 820,321,760 | `4e9c211d897a036cbddaacca3b2542181055000fb2dad1e5c2fcb1aeb9a6c0a0` | **new:** developer-tools base system, no desktop, x86-64 |
| `daemonarchy-base-1.6.2-aarch64.iso.xz` | 750,378,644 | `98f98ea00203e69543bdbb661cbc0978c0380495262f7b4a4022b0e075cdadb8` | **new:** developer-tools base system, no desktop, arm64 UEFI |
| `daemonarchy-hwtrace-1.6.2-amd64.img.xz` | 20,243,508 | `026d9d9a411896cfd7ec2ab68bb17484851d06894a1ab6904c8bae0e75e3e1ef` | bring-up trace stick, amd64 |
| `daemonarchy-hwtrace-1.6.2-aarch64.img.xz` | 15,248,264 | `2485d09590ce4e2743276b95f2182c86608af78ea853bb92b003e7ac3f521de2` | bring-up trace stick, arm64 |

- A `.sha256` file for each image, which covers the compressed file you download.
- The signed Secure Boot bundle `daemonarchy-1.6.2-boot.txz` (10,548,424 bytes, SHA-256
  `e9e4572354f649fd281325f4fdae99acc38101279dd184dfaacfb340503c9f8a`) with its detached `.sig`, and the public certificate as `daemonarchy-1.6.2.pem` and
  `daemonarchy-1.6.2.der` (amd64 only). The certificate is the one 1.6.1 and 1.5.1 used, so a machine that
  enrolled it keeps working.
- The trace images are not installers. Each carries its installer image's own kernel and loader and no
  keys; see [the trace image](boottrace.md).

Decompress an image while writing it:
`xz -dc daemonarchy-1.6.2-amd64.iso.xz | sudo dd of=/dev/<usb-device> bs=1M conv=fsync`.

The base is FreeBSD 16.0-CURRENT, OSVERSION `1600032`, built from daemonarchy-src `6cbe1e6`. The ports are
daemonarchy-ports `233fbf92`. The installer is the `daemonarchy-1.6.2-r3` tag. The application feeds are the
published 1.6.1 feeds, `packages-16-amd64-1.6.1-r4` and `packages-16-aarch64-1.6.1-r4`, and the optional source and ports
checkouts are `checkouts-16-amd64-1.6.1-r4` and `checkouts-16-aarch64-1.6.1-r4`; they were not rebuilt or re-signed
because their inputs did not change. The installer's games come from `extensions-16-amd64-1.6.2` and
`extensions-16-aarch64-1.6.2`, whose contents are byte-identical to 1.6.1's.

## What was checked, and what was not

- **QEMU installs of the final images** (amd64 (`verification/1.6.2/qemu-amd64.md`),
  arm64 (`verification/1.6.2/qemu-aarch64.md`)): the amd64 desktop (30 checks passed), the arm64 desktop
  (31 passed), and both base images (all checks passed, including `bazel --version` 9.3.3). The one
  failing check on the desktop is `sddm running`: the QEMU guest has no GPU, as in 1.6.1. The Pi 5 image has no
  install of its own.
- **No physical hardware run.** The operator decided on 2026-12-18 that none is required, because 1.6.2 is a
  small change over 1.6.1 (record (`verification/1.6.2/hardware.md`)). The MSI Raider 18 HX, the MacBookPro16,1
  and the Raspberry Pi 4 and 5 results of [1.6.1](release-1.6.1.md#hardware-results) carry over; 1.6.2 was not
  installed on them.
- **Feature parity with 1.5.1** is recorded in [the parity record](../release/parity-1.5.1.json): nine
  capabilities have results for the 1.6.2 images and the rest are covered by named operator decisions
  (summary (`verification/1.6.2/parity.md`)).
- **Media layout** has no regression against the 1.5.1 baselines for the three desktop images.

## Known issues

- The [1.6.1 known issues](release-1.6.1.md#known-issues) remain unless listed as fixed above; no
  fix for them was made or checked in 1.6.2.
- The Packages menu entry of the shipped desktop package opens OctoPkg, not `daemonarchy-pkg`: the desktop
  package is the 1.6.1 one. A 1.6.2-labelled desktop package would need a ports change and a new
  daemonarchy-desktop tag, which this release does not make.
- The base image's package repository is on the ISO. A later `pkg upgrade` uses the stock FreeBSD
  repository for those packages.

## Upgrading

Application packages update with `pkg upgrade` from the signed feed. Moving from 1.6.1 needs no reinstall: the
feeds are the same. Upgrading an installed system through the image has not been tested and is not supported.
