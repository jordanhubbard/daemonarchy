# 1.6.1 feature parity with 1.5.1

`scripts/feature-parity.py check release/parity-1.5.1.json` passes. The record accounts for all 29
capabilities 1.5.1 shipped:

- **14 results:**
  - the images, trace images, Secure Boot bundle and feeds ([assets.md](assets.md));
  - ten capabilities from the amd64 QEMU runs on the release image ([qemu-amd64.md](qemu-amd64.md)): UEFI
    and BIOS boot from CD and from a USB disk, the loader menu, whole-disk, partition and free-space
    installs, checkouts, installation from the ISO's repository, and the rescue console.
- **2 waivers for retired features:** the live desktop and the graphical installer (operator decision,
  2026-12-11).
- **13 operator waivers of 2026-12-16:** the platforms were validated on release candidates without another
  physical run, because the last changes were small and incremental ([hardware.md](hardware.md)). Each
  waiver names its evidence. `install.extensions` is published with a known issue that 1.5.1 shares.

The GELI install and the arm64 QEMU installs were still running at publication. Their results are
recorded here when they finish and do not change what was published.
