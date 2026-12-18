# 1.6.2 feature parity with 1.5.1

`scripts/feature-parity.py check release/parity-1.5.1.json` accounts for all 29 capabilities 1.5.1 shipped:

- **Results for the 1.6.2 images:** the images, trace images, Secure Boot bundle and feeds ([assets.md](assets.md));
  UEFI boot from CD, whole-disk install and installation from the ISO's repository on amd64
  ([qemu-amd64.md](qemu-amd64.md)); UEFI boot and the installed desktop on arm64 ([qemu-aarch64.md](qemu-aarch64.md)).
- **Operator waivers of 2026-12-18:** the capabilities that were not run again on the 1.6.2 images (BIOS and USB
  boot, loader menu, partition, free-space and GELI installs, checkouts, rescue console, the hardware items) carry
  over from 1.6.1, because 1.6.2 is a small change over it and uses the same inputs ([hardware.md](hardware.md)).
  Each waiver names its 1.6.1 evidence.
- **Waivers kept from earlier decisions:** the live desktop and the graphical installer (retired, 2026-12-11).
  `install.extensions` keeps the known issue 1.6.1 shipped with.
