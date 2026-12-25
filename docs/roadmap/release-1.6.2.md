# 1.6.2: the daemonarchy-base image and the post-1.6.1 fixes

> **1.7 supersedes this mechanism (2026-12-24):** 1.7 builds with Bazel and Nix on farmd workers; poudriere, `pkg(8)` and `make` are not used as build tools there. See [the 1.7 status on main](release-1.7.0.md#status-on-main-2026-12-24). The text below is the historical record of what was planned or done for this release.

- **Status:** partial
- **Owning queue item:** [REL162-001](active-work.md#rel162-001-release-162-with-the-daemonarchy-base-image-and-the-post-161-fixes)
- **Completion / archival evidence:** 1.6.2 was published as tag `daemonarchy-1.6.2-r3` on 2026-12-18 (see [release notes](../release-1.6.2.md) and `release/current.json`). The plan below was written on 2026-12-17 before the build; which of its acceptance items were met is recorded in the release notes, not here.
- **Method:** the operator's decision, the contents of `release/1.6.2` on 2026-12-17 (six cherry-picked fixes over `daemonarchy-1.6.1`), and a read of `build-iso.sh`, `origins.sh`, `build-hwtrace-image.sh` and the mastering notes.

**Decision (operator, 2026-12-17).** A `daemonarchy-base` distribution is cut as a 1.6.2 deliverable. It does not carry the desktop packages, but its dependency list has the fundamental developer tools: `sudo`, `git`, `bazel` and others. It is used instead of the stock FreeBSD 15.2 images to create fleet VM workers. 1.6.2 is the right vehicle because it is still relatively stock FreeBSD and pulls in only a small number of changes. The x86 and arm ISOs are mastered from the `release/1.6.2` branch, 1.7 deliverables are adjusted to start from the base ISO, and 1.6.2 is released first.

## Why

The first fleet VM workers were built from the stock FreeBSD 15.2 cloud-init image. They had no `sudo`, `git` or Python `sqlite3`, and the package repository's Bazel was 9.2.0 while the repository pins 9.3.3, which was the reason their Bazel test results were not reused from the 16.0-CURRENT workers' cache. Upgrading the VMs to Bazel 9.3.3 from the `latest` package branch made the test-runner action key identical to the 16.0-CURRENT workers' (`3f8fe5a7…` for `docs_lifecycle_py`). Whether the VMs then pass the three tests that failed on them (missing `git` and `py312-sqlite3`) has not been rerun. A base image with the right tools, a matching Bazel and a known kernel removes those differences.

## What 1.6.2 carries

**Scope (operator, 2026-12-17), closed.** The only 1.6.2 goals are: the cherry-picked fixes below, the
split package manifests (a base manifest and the desktop manifests, see "Package manifests"), and the
publication step for the additional base images. No other significant change to the 1.6.1 build
machinery is requested. Anything else stays on `main` for 1.7.

- The six fixes already cherry-picked onto `release/1.6.2` from `main` (each `-x`): Raspberry Pi USB-first boot and remote debugging without a console, finding hybrid-ISO sticks in the USB-first hook, the USB-first changelog wrap, native-plan acceptance of pkg 2.9.4 reverse-dependency annotations, the racy firmware-download progress test, and the 1.6.1 parity-test list.
- The new `daemonarchy-base` image (below).
- Other 1.6.2 roadmap items (operator, 2026-12-17: "cherry-pick the other open 1.6.2 roadmap items too"). No queue item other than REL162-001 targets 1.6.2, so the candidates were the commits on `main` after `daemonarchy-1.6.1`. All but four are 1.7 work (Bazel, Nix, the package cache, direction and trial records) and stay on `main`: 1.6.2 is meant to stay close to stock. The four BSD-portability fixes were cherry-picked with `-x` (their 1.7 roadmap hunks dropped): `0d9c397d` (resign-boot-bundle-rebundle and windows-apps-install tests), `0b29384b` (live-power test compares `wc -l` numerically), `12fee351` (`daemonarchy-rescue` and its test no longer depend on the host's daemonarchy-graphics rc script) and `fcd5b72b` (lua-extensions test independent of the host's preempt file). Their five tests pass natively on the release branch. Any further item is named by the operator and lands on `main` first.

## The `daemonarchy-base` image

A third image type beside the standard install ISO and the hardware-trace image ([build-hwtrace-image.sh](../../build-hwtrace-image.sh)). Proposed shape, to be confirmed with the operator:

- **Same kernel, base system and installer as 1.6.1.** No desktop: none of `x11-wm/*`, Hyprland, Quickshell, the Omarchy apps or GPU drivers beyond what boot needs.
- **Developer tools on the dependency list**, chosen in a configuration file, not in code (the 1.7 rule): `sudo`, `git`, `bazel9`, `python312` with `py312-sqlite3`, `lua54`, `bash`, `tmux`, `jq`, `curl`, `rsync`, `ca_root_nss`. `bazel9` brings its JDK. The file is the place to add or remove a tool.
- **Bazel version.** The repository pins Bazel 9.3.3. The package feed for the image must carry a matching `bazel9`, so the feed, not the stock quarterly repository, is the source.
- **Built for x86 (amd64) and arm (aarch64).** One ISO each, mastered from `release/1.6.2`.
- **Useful as a VM image.** A cloud-init-style first boot or an installer preset so that a VM worker can be made from it without hand setup. Not designed yet.

## Design: an installer profile, controlled by configuration

Read of `overlay/usr/local/libexec/daemonarchy-installer/install` (952 lines, 2026-12-17): the package list is one hard-coded array (`pkg bash sudo daemonarchy octopkg wifi-firmware-kmod`, then GPU, browser and firmware packages), and GPU selection, MacBook firmware, CUDA, the desktop user setup and the GPU configuration run through the whole script. A package list alone cannot make a base image. The proposed change:

- **A profile name baked into the image** by `build-iso.sh` (`IMAGE_PROFILE`, default `desktop`, new value `base`), read by the installer from a file in its share directory.
- **A package list per profile in a configuration file**, for example `profiles/base.packages`, one package per line. The `desktop` profile keeps today's behaviour exactly, so 1.6.1's installs do not change.
- **The `base` profile skips** GPU selection and configuration, CUDA, MacBook firmware, the browser and the desktop (`daemonarchy`, Hyprland, Quickshell) steps, installs the profile's packages, creates the operator's user with `sudo`, and leaves a console system with `ssh`.
- **A different image name and label** (`daemonarchy-base-VERSION-ARCH.iso`) so it cannot be mistaken for the standard ISO, and release checks that know the new type (`master-release.sh verify`, the media and parity gates).
- **Checked by an installation**, not by reading the script: a QEMU install of the base ISO, then a boot and the tools present (`sudo`, `git`, `bazel --version` equal to the repository pin). The existing installer tests cover the `desktop` profile and must still pass unchanged.

An alternative, a cloud-image-style bootable disk image for VMs, avoids the installer but is not what the operator asked for (ISOs for x86 and arm). It could be added later from the same package list.

## How it is built, and what has to exist first

1.6 still uses poudriere, `pkg` and the key windows, as documented in HACKING.md (`HACKING.md`) and [the mastering notes](../mastering-1.5.0.md). The 1.7 rules (no poudriere, `pkg` or `make`; keys off hosts) do not apply to 1.6.2.

- **A builder.** The old amd64 builder VM (`mudflap`) no longer exists. A native FreeBSD 16.0-CURRENT machine with root and poudriere is needed for amd64, and a native aarch64 one for arm. One of the existing 16.0-CURRENT workers is the likely amd64 builder; whether to use it or create a VM is the operator's call.
- **A jail and the release sets.** The poudriere jail is made from `base.txz`, `kernel.txz` and `lib32.txz` (`scripts/cache-release-sets.sh`), which fetches them from FreeBSD's snapshot site. On 2026-12-17 that site lists only 14.5-STABLE and 15.2-STABLE under `snapshots/amd64/`; `16.0-CURRENT/` returns 404, and the 1.6.1 release assets carry the ISOs, boot bundle, hardware-trace images and checksums but no sets. So the pinned sets cannot be downloaded again. The jail source must come from Daemonarchy's own artifacts instead. The published 1.6.1 amd64 ISO carries them: `/usr/freebsd-dist/base.txz`, `kernel.txz`, `lib32.txz` and a `MANIFEST`. They were checked on 2026-12-17: the ISO's SHA-256 matched its published `.sha256` (`5ee3fafa…`), the three sets matched the `MANIFEST`, and the base set's `__FreeBSD_version` is 1600032. So the 1.6.2 jail can be made from the 1.6.1 ISO's own sets, which reproduces 1.6.1's world and kernel. The aarch64 ISO is expected to carry the same layout and has not been inspected.
- **A ports tree and package feed.** The pinned `daemonarchy-ports` revision for `release/1.6.2`, and the base package set built or fetched into the feed.
- **Signing.** The boot bundle and feed signatures use the existing key windows. Nothing here reads or moves a key.

## Order of work

1. Name the other 1.6.2 roadmap items and confirm the base package list.
2. Land the base image type and its package list on `main`, then cherry-pick it to `release/1.6.2` (and the same for `daemonarchy-ports`, `daemonarchy-src` and the others if they change; the six repositories are treated as one group).
3. Prepare the builders: confirm the sets, make the jail and ports tree, build the feed.
4. Master the amd64 and aarch64 ISOs, run `master-release.sh verify` and the parity gates, and run native and VM checks on the exact images.
5. Create a VM worker from the amd64 base ISO and run the fleet-workers skill on it as the first test of the image.
6. Operator review, signing, and only then publication, which needs the operator's confirmation. 1.7 work then starts from the base ISO.

Nothing is released by this plan.

## Package manifests

Every package on a 1.6.2 image comes from a manifest in
`overlay/usr/local/share/daemonarchy-installer/profiles/`. The installer's own `pkg`, `bash` and
`sudo` and the hardware-selected GPU packages are the only other inputs.

- `base.packages` is the daemonarchy-base image: developer tools only.
- The desktop image is `base.packages` plus `desktop.packages`, the per-architecture list
  (`desktop.amd64.packages`, `desktop.aarch64.packages`) and the conditional lists
  (`desktop.macbook.packages`, `desktop.cuda.packages`).

The base image has no graphics, desktop or window-manager goal. `bazel9` depends on `openjdk21`,
whose port has no headless option, so about 35 X11, font and audio libraries arrive as a side
effect. The operator accepts this: a `-nox11` variant would conflict with X11-enabled packages
later. `tests/installer-profile.py` checks that the base manifest names no desktop package and that
the desktop manifests do not repeat base.

## Result: the amd64 base image (2026-12-17)

Published as the pre-release [daemonarchy-1.6.2](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.6.2) (operator-approved publication), tag at `433e83ba` of `release/1.6.2`. It carries `daemonarchy-base-1.6.2-amd64.iso.xz` (SHA-256 `6845d20d…b8267b`, 820,171,352 bytes; raw ISO `5d13bdc0…c678e8`, 1,550,204,928 bytes) and its `.sha256`.

- **Built** on `msibsd.local` with poudriere (jail from the 1.6.1 ISO's sets, ports `release/1.6.2`): 182 base-manifest packages, no failures, then `IMAGE_PROFILE=base build-iso.sh`. The ISO repository holds 84 packages, the closure of `base.packages`.
- **Inputs not built here:** `ttfx` and `tzupdate` for the live root come from the published 1.6.1 feed (the Rust build was abandoned after about three hours); the Secure Boot bundle, signature and certificate, the checkout catalogue and the setup-form `omarchy` package are the published 1.6.1 files. `net/if_brcmfmac-kmod` was built in the jail with the kernel's `sys/` tree from daemonarchy-src `6cbe1e6a7156`.
- **Checked:** `QA_PROFILE=base test-qemu.sh` on `meateater.local` (QEMU, UEFI, KVM): install in about 10 minutes, boot, and all checks passed, including sudo, git, `bazel --version` 9.3.3, python sqlite3 and no desktop package installed or running. The install log shows a WITNESS lock-order warning at shutdown from the 16.0-CURRENT kernel.
- **Not done:** the aarch64 base image (no native aarch64 builder yet), a 1.6.2 desktop ISO, `master-release.sh verify` and the parity gates (they are written for the desktop image), and a boot test with Secure Boot enabled.

## Result: the second cut, amd64 and aarch64 (2026-12-17)

Published as the pre-release [daemonarchy-1.6.2-r2](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.6.2-r2), tag at `ca569493` of `release/1.6.2`. The first pre-release and its bytes are unchanged. This cut adds `python3` to `base.packages` and the aarch64 image.

| Image | .xz SHA-256 | .xz bytes | raw ISO SHA-256 |
| --- | --- | --- | --- |
| `daemonarchy-base-1.6.2-amd64.iso.xz` | `5bd5e710…09dec5a5` | 820,201,324 | `f5631e13…cda934` |
| `daemonarchy-base-1.6.2-aarch64.iso.xz` | `98f98ea0…cdadb8` | 750,378,644 | `80810b69…8846b2` |

- **aarch64 builder:** a FreeBSD 16.0-CURRENT arm64 VM (16 vCPU, 32 GB, 180 GB data disk) on the aarch64 Linux KVM host, made by installing the published 1.6.1 aarch64 ISO. Jail from that ISO's `base`, `kernel` and `lib32` sets (checked against its `MANIFEST`, `__FreeBSD_version` 1600032). 237 packages built, none failed, in 1 h 44 min. `ttfx` and `tzupdate` came from the published 1.6.1 aarch64 feed, as on amd64. Firmware is the pinned pftf RPi4 v1.53 ZIP (SHA-256 matched). The steps are in `.claude/skills/iso-builder/SKILL.md`.
- **Checked:** `QA_PROFILE=base test-qemu.sh` passed all checks for both images. amd64 under QEMU/KVM on `meateater.local`; aarch64 under QEMU/KVM on the aarch64 builder host (install in 2 minutes).
- **Repository test suite on the installed amd64 base image:** the first worker passed 34 of 95 because only `python3.12` existed, so `python3` was added to the base manifest. On the rebuilt image 91 of 95 pass (excluding `installer_progress_py` and `qemu_worker_py`). The four failures are not base packages: `installed_boot_network_sh` needs `flock(1)`, `rescue_console_sh` hits `$!` unbound under `set -u` with this bash, `apple_firmware_offline_sh` probes real recovery disks, and `remote_worker_sh` times out. They are open for 1.7 test portability.
- **Not done:** signed 1.6.2 package feeds, a 1.6.2 desktop ISO, `master-release.sh verify` and the parity gates for the base images, and Secure Boot boot tests.

## Decision: a full 1.6.2 release (operator, 2026-12-18)

The operator asked for a full 1.6.2 release with both the base and the desktop images, meeting every release goal 1.6.1 met, plus the new base images. The 1.6.x series stays FreeBSD-based, so `make`, poudriere and `pkg` remain the 1.6.2 build path. This supersedes the earlier "closed scope" paragraph only in adding the desktop images and the signed feeds; no other 1.6.1 machinery is to change.

**Inputs that did not change since 1.6.1** (checked 2026-12-18): daemonarchy-ports `release/1.6.1` and `release/1.6.2` are the same commit (`233fbf92`); `secureboot/*`, the kernel and loader inputs are unchanged on `release/1.6.2`, so the Secure Boot bundle needs one relabel signature to `1.6.2`, not a full re-sign. The desktop packages and kernel-bound modules of the 1.6.1-r4 feeds and of the published 1.6.1 ISOs are therefore the same inputs.

**Deliverables** (the 1.6.1 asset set, relabelled, plus the base images): `daemonarchy-1.6.2-{amd64,aarch64}.iso.xz`, `daemonarchy-rpi5-1.6.2-aarch64.iso.xz`, `daemonarchy-base-1.6.2-{amd64,aarch64}.iso.xz`, `daemonarchy-hwtrace-1.6.2-{amd64,aarch64}.img.xz`, the signed boot bundle and certificates, each with `.sha256`; signed feeds `packages-16-ARCH-1.6.2`, `checkouts-16-ARCH-1.6.2` and `extensions-16-ARCH-1.6.2`; the release record, notes and parity record.

**Order** (one signing session, per SIGN-001):

1. Assemble the 1.6.2 package sets on each builder: the 1.6.1 desktop packages (from the published 1.6.1 ISO's repository and the r4 feeds) plus the base-manifest closure already built for the base images.
2. Build unsigned desktop ISOs (amd64, aarch64, rpi5) with `build-iso.sh`, and run `master-release.sh verify`, `media-layout.py`, the parity gate and QEMU installs on the exact images.
3. Freeze, then one signing session: boot relabel, the amd64 and aarch64 feeds, the extensions. Nothing reads or moves a key; each window is run on the key host.
4. Rebuild the three desktop ISOs and both base ISOs against the signed catalogues, repeat verify and QEMU QA, build the trace images from the final ISOs.
5. Hardware results: 1.6.1's recorded results do not carry to new bytes unless the operator again decides the differences are covered, as on 2026-12-16 (record in `verification/1.6.2/hardware.md`). Physical runs need the operator.
6. Fill the release record and notes, run `docs-release-sync` and `verify-release-assets.py`, then publish only with the operator's confirmation. Published 1.6.2 pre-release tags and bytes stay as they are; the final release uses a new tag.

## Result: unsigned desktop candidates (2026-12-18)

Built from `release/1.6.2` at `3cbbc8e` with `build-iso.sh` (`IMAGE_PROFILE=desktop`, `REQUIRE_PACKAGE_MIRROR=yes`, the 1.6.1 `packages-16-ARCH-1.6.1-r4` tag and the two `1.6.0-upstream` closure shards; the closure check accepted 1,213 packages on amd64 with pkg.FreeBSD.org disabled). These are candidates for QA: the signed 1.6.2 feeds, the relabelled boot bundle and the final images are not made yet, and nothing is published.

- **Package sets.** Each builder's poudriere set was the base build plus the packages of the published 1.6.1 ISO of the same architecture (SHA-256 of both ISOs matched their published `.sha256`): 453 packages on amd64 (214 added), 435 on aarch64 (196 added). The desktop ISO now also carries the base-manifest closure (`build-iso.sh`, #614/#615); before, only the base ISO did, and a desktop install would have needed a feed that holds `bazel9`.
- **Sets and firmware.** `base`, `kernel` and `lib32` from the 1.6.1 ISOs, checked against their `MANIFEST`; the pftf RPi4 v1.53 and rpi5-uefi v0.3 ZIPs matched their pins.

| Image | Raw ISO SHA-256 | `.xz` SHA-256 | `.xz` bytes |
| --- | --- | --- | --- |
| `daemonarchy-1.6.2-amd64` (msibsd) | `e88a389b…93daf944` | `806ec1d3…3bbb9d0e` | 1,574,114,592 |
| `daemonarchy-1.6.2-aarch64` (aarch64 VM) | `ee7adeb7…9df0ca28` | `ac3d1f16…d9acdb4b` | 964,774,976 |
| `daemonarchy-rpi5-1.6.2-aarch64` (aarch64 VM) | `a7f553a7…e34bbaa2` | `cdcc1ab1…55f8db82` | 960,834,824 |

- **Checks run.** `media-layout.py` found no regression against the 1.5.1 baseline for all three (the aarch64 one with `--require-pi4-esp`, the Pi 5 one with `--require-pi5-esp`). `test-qemu.sh` installed the amd64 image under QEMU/KVM on madmax (about 30 minutes) and the aarch64 image on sparky (36 minutes), each from the ISO's repository and the feeds with `[FreeBSD]` count 0; `bazel9` 9.3.3, `git` and `sudo` were installed by the desktop install. amd64 passed 30 checks; its one failure is `sddm running` (no GPU in the VM, as in 1.6.1). aarch64 passed 31; its one failure is the stale `installed-desktop` Packages-entry assertion, which also printed on amd64. That test is fixed on main and `release/1.6.2` (#616 and its cherry-pick). The Pi 5 image has no QEMU install of its own (same root as the aarch64 image).
- **Not done:** `master-release.sh verify` and the parity gate on the final images, the closure shard check for 1.6.2 roots (the 1.6.0 shards were enough), the signed feeds, the boot bundle relabel, the extensions, the hardware trace images, the base ISOs rebuilt against the signed tags, hardware results, and publication. The key windows are written for the retired amd64 build VM; running them against msibsd and the aarch64 VM needs a worker target for the key host, which is an operator decision (the key would be placed in memory on a host that is not a disposable VM).

## Result: signing and the final assets (2026-12-18)

The operator approved using the 1.6.1 certificate for 1.6.2 and the key windows on msibsd (amd64) and the aarch64 VM (2026-12-18). One signing session ran from madmax against msibsd; nothing read, copied or printed a key file, and each window printed only hashes. The key host's `ssh-worker.sh` was pointed at msibsd (the old one is kept beside it as `ssh-worker.sh.mudflap-20261217`), msibsd's host key was added to madmax's `known_hosts` after its ED25519 fingerprint matched the one already trusted from sparky, and a 1.6.2 `key-windows-162.env` was written. Both windows were first run with `TEST=1` (throwaway key, no signing); the tmpfs was verified before any byte was written, swap came back on, and the key file was gone on exit.

- **Boot bundle.** `boot-relabel-window.sh` re-labelled the signed 1.6.1 bundle to 1.6.2: one signature, and only `bundle.json` differs, only in `release`. The boot tree was rebuilt on msibsd from the published 1.6.1 bundle plus `boot` from the 1.6.1 sets, and verified against the 1.6.1 bundle's signature before signing. `daemonarchy-1.6.2-boot.txz` is 10,548,424 bytes, SHA-256 `e9e45723…503c9f8a`, its `.sig` `e266a0fc…a446c3ec`. `openssl dgst -sha256 -verify` against the certificate's public key, run on sparky, says Verified OK. The PEM is byte-identical to 1.6.1's (`26009db0…`) and the DER equals 1.6.1's (`ee140e7a…`).
- **Extension feeds.** The five bundles rebuilt byte-identical to the published 1.6.1 ones on both architectures. `extensions-window.sh` signed `extensions-16-amd64-1.6.2` and `extensions-16-aarch64-1.6.2`; all ten bundle signatures came out identical to the published 1.6.1 ones (a check that the same pinned key signed), and both feeds verify with the pinned public key and the feed name (a wrong name is refused). I also verified the aarch64 feed on sparky against the pinned key; the wrong key was refused.
- **Application and checkout feeds are reused, not re-signed.** The ports (`233fbf92`), the source (`6cbe1e6a`) and the kernel modules are the same as in 1.6.1, so the images use the published, signed `packages-16-ARCH-1.6.1-r4` and `checkouts-16-ARCH-1.6.1-r4` feeds and the two `1.6.0-upstream` closure shards. The base-manifest packages (`bazel9` 9.3.3 and the rest) are carried on the ISO's own repository, not in a feed; an installed system that upgrades later gets them from the stock repository.
- **Final images.** The amd64 desktop and amd64 base ISOs were rebuilt with the signed 1.6.2 bundle (the ISO's embedded bundle, signature and certificate hash equal the signed ones). The aarch64 desktop and Pi 5 images take no signed input, so the candidates above are final, and the aarch64 base image is the published `daemonarchy-1.6.2-r2` file byte for byte.

| Asset | Bytes | SHA-256 |
| --- | ---: | --- |
| `daemonarchy-1.6.2-amd64.iso.xz` | 1,574,225,996 | `146c6d96…c94a8734` |
| `daemonarchy-1.6.2-aarch64.iso.xz` | 964,774,976 | `ac3d1f16…d9acdb4b` |
| `daemonarchy-rpi5-1.6.2-aarch64.iso.xz` | 960,834,824 | `cdcc1ab1…55f8db82` |
| `daemonarchy-base-1.6.2-amd64.iso.xz` | 820,321,760 | `4e9c211d…b9a6c0a0` |
| `daemonarchy-base-1.6.2-aarch64.iso.xz` | 750,378,644 | `98f98ea0…75cdadb8` |
| `daemonarchy-hwtrace-1.6.2-amd64.img.xz` | 20,243,508 | `026d9d9a…75e3e1ef` |
| `daemonarchy-hwtrace-1.6.2-aarch64.img.xz` | 15,248,264 | `2485d095…3f521de2` |

The trace images were built from the final ISOs' own kernel and loader (`build-hwtrace-image.sh -V 1.6.2 -Z`, no keys). Eighteen files are staged with their `.sha256` files, which all pass `sha256sum -c`.

- **QEMU installs of the final images.** amd64 desktop: 30 checks passed, the one failure is `sddm running` (no GPU in the VM) and the harness copy predates the `installed-desktop` fix, so its Packages-entry assertion still printed; `[FreeBSD]` count 0. amd64 base (`QA_PROFILE=base`): all checks passed. The aarch64 desktop passed 31 checks on the candidate bytes, which are the final bytes; the Pi 5 image has no install of its own.
- **Release tooling.** The record tools did not know a base image. `verify-release-assets.py`, `prepare-release.py` and `fill-release.py` now take `"profiles": ["base"]` and name `daemonarchy-base-VERSION-ARCH.iso.xz` from 1.6.2 (#621 and its cherry-pick; the 1.6.2 asset list is 18 files).
- **Not done:** the 1.6.2 release notes template, `prepare-release.py` and `fill-release.py` runs and the release record, `master-release.sh verify` and the parity gate on the final images, hardware results (or the operator's decision that 1.6.1's carry over), the CHANGELOG and README sentences, and publication, which needs the operator's confirmation.
