# 1.6.1 arm64 QEMU results (release images r6 and rpi5 r5)

Run on sparky on 2026-12-16 against the published images:

- `daemonarchy-1.6.1-aarch64.iso.xz` (`aa0fc1b5…`, raw `c8495f8d…`)
- `daemonarchy-rpi5-1.6.1-aarch64.iso.xz` (`45f323ae…`)

The setup was QEMU 8.2.2 with KVM on the `virt` machine, edk2 `QEMU_EFI.fd` and the default virtio-net card. The
harness was the unmodified `test-qemu.sh ARCH=aarch64` from `2b746dea`, with
`EXPECTED_PACKAGE_REPOSITORY_TAG=packages-16-aarch64-1.6.1-r4`. Both installs fetched all 904 packages without
a network stall. The retained evidence (commands, serial logs and screenshots) is outside the repository.

| Run | Parity items | Result |
| --- | --- | --- |
| A1: Pi 4 and generic image, with checkouts and `tests/qemu-desktop.py` | boot.aarch64.uefi, desktop.installed | The image installed in 56 minutes. All 24 base checks passed, among them `booted using UEFI firmware`, `sddm running`, the HDA sound check and the selected signed feed (`packages-16-aarch64-1.6.1-r4`). The ports and src checkouts were clean depth-1 trees at `233fbf92` and `6cbe1e6a`. The desktop check reported "PASS: graphical login, input, native browser and package manager"; it ran on virtio-gpu with software rendering, not VirGL. The harness exited 1 only because `tests/installed-desktop.sh` still expected the OctoPkg Packages entry (stale; fixed after `2b746dea`). |
| A2: Raspberry Pi 5 image | boot.aarch64.uefi | The image installed in 49 minutes, and all 24 base checks passed, `booted using UEFI firmware` and `sddm running` among them. It hit the same single stale-test failure. |
| X1: Extensions on the generic live installer | install.extensions | Run directly, the helper fails with `env: python3: No such file or directory`, the known issue shared with 1.5.1. Run with `python3.12`, it verified the signed `extensions-16-aarch64-1.6.1` index and listed all five extensions. |
