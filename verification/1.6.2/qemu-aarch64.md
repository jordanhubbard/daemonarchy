# 1.6.2 aarch64 QEMU results

Run on sparky on 2026-12-18 (QEMU, KVM, UEFI) against the candidate `daemonarchy-1.6.2-aarch64.iso`, whose
bytes are the final image (the aarch64 images take no signed input).

| Run | Parity items | Result |
| --- | --- | --- |
| Desktop install | boot.aarch64.uefi, desktop.installed | The image booted under UEFI, installed in 36 minutes and booted the installed system. 31 checks passed. The one failure is the stale Packages-entry assertion described in [qemu-amd64.md](qemu-amd64.md), fixed in the test since. No `[FreeBSD]` repository on the installed system. |

The Pi 5 image has no QEMU install of its own. The aarch64 base image passed `QA_PROFILE=base test-qemu.sh`
under QEMU/KVM (installed in 2 minutes).
