# 1.6.2 amd64 QEMU results

Run on madmax on 2026-12-18 against the final amd64 images (UEFI, KVM, QEMU standard VGA, no GPU). The
harness was `test-qemu.sh` and `tests/` from `release/1.6.2` as it was when the run started. The retained
evidence (commands, serial logs) is outside the repository.

| Run | Parity items | Result |
| --- | --- | --- |
| Desktop: final `daemonarchy-1.6.2-amd64.iso`, UEFI from CD, whole disk | boot.amd64.cd (UEFI), install.whole-disk, install.offline-packages | Installed and booted. 30 checks passed. The one failure is `sddm running`: the VM has no GPU, as in 1.6.1. The `installed-desktop.sh` assertion for the Packages entry printed a traceback because the harness copy predates the fix that accepts `octopkg` (the 1.6.1 desktop package opens octopkg). The installed system had no `[FreeBSD]` repository enabled, `bazel9` 9.3.3, git, sudo and python were present, and the image build's closure check (1,213 packages) passed with `pkg.FreeBSD.org` disabled. |
| Base: final `daemonarchy-base-1.6.2-amd64.iso`, `QA_PROFILE=base` | (the new base image; no 1.5.1 parity item) | All checks passed. |

An earlier run of the candidate desktop image (before the signed bundle was embedded) gave the same 30 passes and
the same failure.
