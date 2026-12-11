# Daemonarchy 1.6.0 release notes

<!-- Template for the draft release pull request (scripts/prepare-release.py copies it to
docs/release-1.6.0.md). Written on 2026-12-10 from the retained native acceptance records for the
exact RC1 images and the merged support-limitation record (docs/roadmap/release-1.6.0.md). Before
publication the owner re-checks every claim below against the evidence and removes what did not
ship. The upper-case words between pairs of at-signs are filled by scripts/fill-release.py.
For the published result use docs/release-1.6.0.md and release/current.json. -->

Daemonarchy 1.6.0 moves the desktop to Omarchy 4.6.0 on FreeBSD 16.0-CURRENT, adds enforced
verified boot for the amd64 RAM-live installer, and carries the native ARM theme and package work
for both architectures. Published 2026-12-11. The
[GitHub release](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.6.0)
is the authority for the final images, asset hashes and publication state.

## What you download

- `daemonarchy-1.6.0-amd64.iso.xz` (1,833,238,680 bytes, SHA-256
  `27eb3506e9bf3cd3b94f33aad6159538ee32c805dcfdd74a3f9895345ce4a66b`), the x86-64 image for UEFI.
- `daemonarchy-1.6.0-aarch64.iso.xz` (1,137,406,924 bytes, SHA-256
  `12e2c712c19710e6f5e1b5412d87449545b5cff90df4228b3923ffd391f44e8e`), the arm64 image, UEFI only.
- A `.sha256` file for each image, which covers the compressed file you download.
- The signed Secure Boot bundle `daemonarchy-1.6.0-boot.txz` with its detached `.sig`,
  and the public certificate in PEM and DER form (amd64; aarch64 has none).

- The hardware bring-up trace images `daemonarchy-hwtrace-1.6.0-amd64.img.xz` (20,228,380 bytes, SHA-256
  `c7240ac8c20c42e8088e9fa9096caaa03a13b436d9735ca25406487091862356`) and `daemonarchy-hwtrace-1.6.0-aarch64.img.xz`
  (15,233,324 bytes, SHA-256 `a61f103d912fcf02518de251a1e1a110c909a54273a79a4cbf65d98ba16f2c20`), each with a `.sha256`.
  They are built from the exact accepted ISOs and have **not been run on any machine**, virtual or physical.

Decompress an image before writing it:
`xz -dc daemonarchy-1.6.0-amd64.iso.xz | dd of=/dev/<usb-device> bs=1M`.

The base is FreeBSD 16.0-CURRENT, OSVERSION `1600032`, built from daemonarchy-src
`6cbe1e6`; the ports are daemonarchy-ports `be19f4dc`. The installer commit is
`60647a5c`. The signed application feeds are `packages-16-amd64-1.6.0-rc1-consolekit-r1` and
`packages-16-aarch64-1.6.0-rc1-consolekit-r1`; the optional source and ports checkouts are
`checkouts-16-amd64-1.6.0-rc1-consolekit-r1` and `checkouts-16-aarch64-1.6.0-rc1-consolekit-r1`.

## What changes

- **Omarchy 4.6.0 desktop** (`4.6.0_2`) with the ARM theme, on both architectures. Login is SDDM
  into a Hyprland session with a panel, terminal, native browser launcher and graphical package
  manager. The installed command router carries the portable Omarchy commands and excludes
  Linux-only ones.
- **Enforced verified boot for the amd64 RAM-live installer.** The completed RAM root
  (`boot/mfsroot.uzip`) is authenticated by the signed boot manifest before media finalization,
  so an unsigned or altered RAM root is refused before userspace. The installed system boots
  with the verified kernel and the module policy in the state "loaded active enforce locked":
  an unsigned kernel module is rejected with a kernel diagnostic.
- **Update, activation and rollback recovery on amd64.** A signed boot bundle can be activated
  and rolled back, and a damaged bundle or one with a bad signature is rejected, each followed by
  a reboot and the same policy check.
- **Native package feeds.** Signed application and checkout feeds for each architecture are
  published as pre-release assets and consumed by the installer.
- **Release gates.** Redundant publication gates were retired in favour of native acceptance of
  the exact release images; see the [gate inventory](release-gates.md).

## What was verified

Native virtual-machine acceptance on the exact release images, run on actual workers:

- **amd64** (`27eb3506e9bf3cd3b94f33aad6159538ee32c805dcfdd74a3f9895345ce4a66b`, enforced profile): UEFI install, Secure Boot boot, SDDM login,
  Hyprland, panel, terminal, native browser and package manager (eight desktop checks), the 331-command
  installed router, the native module-policy probe, and the activation and rollback recovery phases.
- **aarch64** (`12e2c712c19710e6f5e1b5412d87449545b5cff90df4228b3923ffd391f44e8e`): UEFI install and boot, the same eight desktop checks and the
  329-command installed router.

A first amd64 enforced run failed twice because its harness wrote the policy result only to the
video console; the fix writes the same result to the serial console, with the image and every
assertion unchanged. The retained records are in [the acceptance record](../verification/release-1.6-rc1-runtime-acceptance-20261210.json).

## What is not done, and why

| Item | Why it is not in this release |
| --- | --- |
| Physical Raspberry Pi 4 | **Does not boot.** Tried on 2026-12-10 from a USB stick, it stops with "Firmware not found" and cannot open the stick. The image has only `EFI/BOOT/BOOTAA64.EFI`, with no Raspberry Pi firmware, so the Pi 4 needs separately supplied UEFI firmware that 1.6.0 does not provide. Unsupported. |
| Physical Raspberry Pi 5, Intel MacBookPro16,1 and Apple M2 | Untested. No fresh image was installed on physical hardware. See the [support limitations](roadmap/release-1.6.0.md#physical-hardware-support-limitations-operator-decision-2026-12-10). |
| NVIDIA RTX Spark (aarch64) | Native hardware acceptance is still pending. |
| Running the hardware trace images | Built from the accepted ISOs but never booted, in a virtual machine or on hardware. |
| Bazel builds and Nix package management | Deferred to [1.7](roadmap/release-1.7.0.md). |
| Upgrading an installed system by image | Not tested and not supported; a new base arrives with a new image. |

A virtual-machine result does not qualify physical timing, firmware, storage, thermal or power
behavior.

## aarch64 image

The release aarch64 ISO itself was installed and run to a desktop in native QEMU/KVM on sparky (8 desktop checks, 329 router commands). No physical aarch64 install is claimed. See [aarch64.md](aarch64.md).

## Hardware status and limits

- **No Wi-Fi or Hyprland guarantees.** Wi-Fi depends on the chipset and firmware, and
  the desktop depends on the GPU driver.
- No physical MSI or MacBook run of the final amd64 image; recorded as a support limitation.

## Upgrading

Application packages update with `pkg upgrade` from the signed feed. The kernel, loader and boot
files arrive only with a new image.
