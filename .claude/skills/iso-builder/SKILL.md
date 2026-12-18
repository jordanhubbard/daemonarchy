---
name: iso-builder
description: Build and check a 1.6.x Daemonarchy base or desktop ISO for amd64 or aarch64 with poudriere and build-iso.sh, then install-test it under QEMU. Use when a 1.6.x image must be rebuilt or a new image builder host is needed. 1.7 does not use poudriere.
---

# ISO builder (1.6.x only)

1.6.x still uses poudriere, `pkg` and the key windows. The 1.7 rules (no poudriere, `pkg` or `make`; keys off hosts) do not apply here. Nothing in this skill reads, copies or prints a signing key. Publishing a release needs the operator's confirmation each time.

## Builder host

One host per architecture, native: FreeBSD 16.0-CURRENT with root and poudriere. An aarch64 builder can be a FreeBSD VM on an aarch64 Linux KVM host (a 16 vCPU, 32 GB guest with a 180 GB second disk works). Make that VM by installing the published aarch64 ISO with `test-qemu.sh ARCH=aarch64` (about 30 minutes), then boot the installed disk.

1. Put a data disk at `/usr/daemonarchy` (UFS). Install `poudriere` and `git`.
2. Sets: FreeBSD's snapshot site no longer carries 16.0-CURRENT. Take `base.txz`, `kernel.txz` and `lib32.txz` from `/usr/freebsd-dist` on the previous published ISO of the same architecture (extract with `xorriso -osirrox on -indev ISO -extract /usr/freebsd-dist DIR`), and check them against the `MANIFEST` and `__FreeBSD_version` in `sys/param.h`.
3. Jail: `poudriere jail -c -j r162 -v 16.0-CURRENT -a ARCH -m tar=base.txz`, then extract `kernel.txz` and `lib32.txz` into the jail root.
4. Ports: shallow clone (`--depth 1`) of daemonarchy-ports `release/1.6.2` (a full clone is several GB and slow), then `poudriere ports -c -p daports162 -m null -M DIR`.
5. `poudriere.conf`: `NO_ZFS=yes`, `BASEFS`, `POUDRIERE_DATA`, `DISTFILES_CACHE`, `USE_TMPFS=no`.
6. For `build-iso.sh` the jail needs a source tree at `/usr/src` with the top-level makefiles, `share`, `tools`, `etc`, `include` and `sys` (sparse checkout of daemonarchy-src at the revision in the checkout catalogue). Poudriere image runs `make delete-old` there and fails without it, and a tree with only `sys` is not enough. `net/if_brcmfmac-kmod` (amd64 only) also needs `sys` there.

## Packages

Bulk-build the base origins (every name in `profiles/base.packages`, plus `ports-mgmt/pkg`, `security/sudo`, `shells/bash`), then the live-root origins (`devel/gum`, `archivers/7-zip`, `net/wifi-firmware-kmod`, amd64 also `net/if_brcmfmac-kmod`). A bulk run commits its packages only at the end. To stop one, send SIGINT to the `sudo poudriere ... bulk` process id you started (poudriere 3.4.8 has no stop command).

`ttfx` and `tzupdate` need Rust, which took over three hours single-threaded. Take them from the published feed of the previous release (`packages-16-ARCH-1.6.1-r4`), copy them into `All/` of the real packages directory (`.real_*`, as root) and regenerate the catalogue with `cd DIR && pkg repo -q .` (an absolute path fails with "No package files").

## Image

Run `build-iso.sh` as root (it calls poudriere directly) with `ARCH`, `IMAGE_PROFILE`, `JAIL`, `PTREE`, `POUDRIERE_ETC`, `POUDRIERE_DATA`, `SET_CACHE_DIR` (the verified sets), `OUTDIR`, `CHECKOUT_CATALOG` (a published checkout catalogue directory), `OMARCHY_PACKAGE_FILE` (base profile only) and the three public `SECUREBOOT_*` files from the previous release. aarch64 also needs `PLATFORM_BOOT_FIRMWARE` and `PLATFORM_BOOT_FIRMWARE_SHA256` (the pinned pftf RPi4 v1.53 ZIP, see docs/aarch64.md). The base profile names the ISO `daemonarchy-base-VERSION-ARCH.iso`.

## Install test

`QA_PROFILE=base WORK=NEW_DIR sh test-qemu.sh ISO` (`ARCH=aarch64` for arm). Pitfalls seen:

- On the meateater KVM host `/dev/kvm` loses a `setfacl` ACL within seconds. Run a loop that re-applies it every 0.2 s while QEMU starts, and stop it by its process id afterwards.
- A guest larger than the host's free memory is killed by the host's out-of-memory killer. Check `free -g` first.
- The shutdown WITNESS lock-order message on the 16.0-CURRENT kernel is not a failure.
- Use a fresh `WORK` each time.

Record what was built, from which inputs, and what passed, in `docs/roadmap/release-1.6.2.md` on `main`, then cherry-pick it.
