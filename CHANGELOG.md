# Changelog

## Unreleased

### Added (1.7, on `main`)

- `farmctl build` schedules the dependency graph (`bazel query`, cached per commit and ABI): leaves first, each node built exactly once, a node
  starts when its dependencies are built, a failed node blocks everything above it (reported as one root cause with what it blocks), `--resume`
  rebuilds the failed roots and their blocked dependents, and the progress lines show ready, running, blocked and the parallelism in use.
  `--no-graph` keeps the flat list.
- A stopped release leaves nothing running: every chunk cancelled by Ctrl-C, `--fail-fast` or `farmctl task cancel` is followed by `bazel shutdown` and a
  TERM/KILL of its server and compilers over the worker's ssh (never a base another task uses or a protected one); `farmctl farm gc` stops orphaned Bazel
  servers (idle 30 min, no task names the base) and works over ssh when a loaded worker's farmd does not answer. Chunk slots follow the worker's measured
  free memory (`status.utilization.mem`) instead of only `mem_gib`/6; `fanout_slots` is documented.
- Disk space is part of the release cycle: `farmctl farm gc` (all workers at once, `--dry-run`, `--keep-recent`, `--max-used`, `--local` for the dispatcher host)
  removes stale Bazel output bases, old trees and shards; `farmctl build` reuses one output base per worker slot (`rel-<abi>-<slot>`) instead of one per chunk
  per run, runs the gc before and after (`--no-gc`), reports what was freed per worker, and places no chunk on a worker whose disk is 92% full (it cleans it
  and says `low disk`). The `fanout` chunk script removes its output base when it ends.
- No Python in the monorepo maintainer tooling of `build/closure`, `build/fetch`, `build/cutover` and `build/tests`: the
  default-entry check is C++ (`bazel run //build/closure:check_targets -- --tree .`, test `//build/closure:check_targets_test`); the
  label check, the `pkgs/INDEX` generator and the world-member generator are Lua 5.4 (`lua5.4 build/closure/check_labels.lua`,
  `build/fetch/genindex.lua`, `build/gen_world_members.lua [--check]`, replacing `check-world.sh`). The monorepo importer and its
  generators, the status reports (`closure.py`, `default_closure.py`), `ports_rank.py`, `gen_man_layout.py` and `retire_cutover.py`
  are retired: the import is finished and their output is committed. See `docs/roadmap/python-removal.md`.
- Release builds on your farm: `farmctl build world`, `ports` and `release` (aliases `farmctl world|ports|release`; `make buildworld` and
  `make -C /usr/ports build-all` run them) build the distribution manifests `base`, `desktop` and the new generated `everything`
  (`profiles/everything.manifest.json`: every buildable package) on the farm, per ABI, with back-pressure, retries, `--resume`,
  `--detach` and a per-manifest report. `base` and `desktop` are release blockers; `everything` is advisory (exit status 3).
  The local farmd is a valid farm of one. See `docs/release-builds.md`.
- Developer documentation for 1.7: the "Developing Daemonarchy 1.7" quick start in `HACKING.md`, READMEs for
  `build/`, `pkgs/`, `system/`, `system/farmd-cpp/`, `boot/`, `fleet/`, `scripts/fleet/`, `tools/`, `tools/portgen/`,
  `tools/mkviews/` and `build/platforms/`, and user guides (`docs/farm-usage.md`, `build-with-bazel.md`,
  `shared-build-cache.md`, `fleet-ui-and-metrics.md`, `source-shards.md`, `install-sources.md`).
- Farm: `farmd` and `farmctl` (`system/farmd-cpp`). Back-pressure from the node's own measurements (CPU, memory, disk and
  disk I/O, queued per running); a peer mesh with gossip membership, a replicated job ledger and takeover of a dead
  owner's jobs, with leases that fence lost attempts; `farmctl fleet submit --retries` resubmits a job whose worker is lost;
  `fleet join`, `leave` and `discover`; a self-update that a rolling `fleet update` pushes one worker at a time.
  `farmctl fanout` is the 1:n submit-and-collect driver (placement on the worker with the most room, retry
  elsewhere, one result; registry and DNS failures count as infrastructure failures and are retried). The fleet web page and
  Prometheus metrics (`/v1/metrics`) with `farmctl scrape`.
- Source shards: the commit's tree reaches workers as content-addressed shards (`farmctl srcsync` and `farmd`, per-package); with
  `mesh.src_dir` set, farmd announces the shards it holds and serves them at `GET /v1/src/<sha256>`, and
  `farmd` asks the mesh first when it assembles a tree (`POST /v1/srcsync/assemble`). `srcsync.py` and its python3 worker requirement are gone (farmd 1.7.4); shards are byte-identical to the old ones.
- Ports: `tools/portgen` generates native Bazel packages from FreeBSD ports without running `make` (131 generated and
  building on amd64 in the first batches; Nix packages for them). Drivers are grouped as `pkgs/drivers-<class>/<name>`.
- Bazel and Nix: src and ports build natively with Bazel (Bazel 9.3.3, `//:world`, a platform per CPU so the shared remote
  cache keeps amd64 and aarch64 apart); Bazel emits Nix packages and `DIST-001` base and desktop sets. Shared build cache
  (`bazel-remote` with an S3 tier). `pkgs/INDEX` lists every component.
- The installer asks one question, "Install daemonarchy sources": the monorepo at `/opt/daemonarchy` and `/usr/src` and
  `/usr/ports` as optional views.

### Changed (1.7, on `main`)

- Root documentation now describes the monorepo, native Bazel/Nix build and
  farm workflow. Older multi-repository procedures remain on `release/1.6.x`;
  `main` tracks development version and milestone 1.7.0. Published release
  identities and artifacts are unchanged.
- `make` (`system/farmd-cpp/make_shim.cpp`), `pkg` (`daemonarchy-pkg` in `pkg(8)` mode) and `mkviews` are single C++
  implementations; `make` and `pkg` submit farmd jobs that can be attached, detached and cancelled.

### Removed (1.7, on `main`)

- No Python under `tools/` and almost none under `scripts/` (operator, 2026-12-24): `tools/portgen` (`//tools/portgen`), `tools/linuxabi` (`//tools/linuxabi:linuxabi-audit`), `tools/boottrace` (`:stick`, `:decode-boottrace`) and `scripts/installer-e2e` (`//tools/installer-e2e`) are C++; `extension-bundle` is C++ (`//system/extensions:extension-bundle`, `seal-games` is `daemonarchy-plugin-seal`), `version` and `bazel-test-inputs` are Lua. The superseded Python and its tests are removed. The 1.6.x release scripts (`prepare-release`, `fill-release`, `verify-release-assets`, `release-current`, `release-check-1.4`, `media-layout`), the unexercised boottrace loop and QEMU drivers and the `scripts/fleet/prototypes` are retired from `main` (the release scripts and boottrace drivers remain on `release/1.6.2` and `release/1.6.3`). Remaining: `peer-*.py` and `import-apple-bcm4364-firmware.py` (loaded by `build/` and `tests/` Python). The `mkset`/`sign` verbs of `installer-e2e` are C++ now (`tools/installer-e2e/sets.cc`).
- The 1.6-only trees (image tooling, rescue and similar) are retired from `main` and remain on `release/1.6.x`
  (`build/cutover/retire-at-cutover.tsv`).
- The shell/`jq` worker (`tools/worker`), the shell `pkg` in `overlay-1.7`, `mkviews.lua` and
  `tests/make-pkg-shims.sh` (replaced by the C++ shims and `make_shim_test`, `pkg_test`, `mkviews_test`).

### Fixed

- Remote debugging resumes an approved grant at boot from the new `daemonarchy_debug` rc service, so
  boards without a `ttyv0` console (Raspberry Pi 5) no longer lose the listener after a reboot.
- Stopping or unpairing remote debugging keeps the server's host key; only agent approvals are revoked,
  so the fingerprint no longer changes with every new pairing.
- Raspberry Pi: an inserted USB stick boots before the installed system (`usb-first.lua`, with a
  five-second key escape; hybrid ISO sticks are chained through their EFI partition). The installer
  no longer registers a UEFI boot entry on a Pi, where it could only reach the installer stick's own
  firmware variables.

## 1.6.2 (December 18, 2026)

Base: FreeBSD 16.0-CURRENT (OSVERSION `1600032`), daemonarchy-src `6cbe1e6`, ports `233fbf92`; unchanged from 1.6.1.
Application and checkout feeds are the published 1.6.1 feeds (`-r4`); extensions feeds `extensions-16-amd64-1.6.2` and
`extensions-16-aarch64-1.6.2`. See the [release notes](docs/release-1.6.2.md).

### Added

- `daemonarchy-base-1.6.2-amd64.iso.xz` and `daemonarchy-base-1.6.2-aarch64.iso.xz`: a developer-tools image with no
  desktop (`sudo`, `git`, `bazel9` 9.3.3, `python3`, `python312` with `sqlite3`, `lua54`, `tmux`, `jq`, `curl`,
  `rsync`), chosen by `profiles/base.packages`. Image contents are manifest-driven: base plus desktop manifests.

### Fixed

- Raspberry Pi: an inserted USB stick boots before the installed system, and remote debugging resumes at boot on
  boards without a `ttyv0` console. The remote-debug host key is kept across pairings.
- Four tests are portable to BSD; the parity test list, the firmware-progress test and pkg 2.9.4 reverse-dependency
  annotations in native-plan acceptance are fixed.

## 1.6.1 (December 16, 2026)

Base: FreeBSD 16.0-CURRENT (OSVERSION `1600032`), daemonarchy-src `6cbe1e6`, ports `233fbf92`, installer
`2b746dea`. Application feeds `packages-16-amd64-1.6.1-r4` and `packages-16-aarch64-1.6.1-r4`, checkout
feeds `checkouts-16-amd64-1.6.1-r4` and `checkouts-16-aarch64-1.6.1-r4`, extensions feeds
`extensions-16-amd64-1.6.1` and `extensions-16-aarch64-1.6.1`. See the [release notes](docs/release-1.6.1.md).
Restarted from the `daemonarchy-1.5.1` tag after 1.6.0's images were withdrawn; 1.6.0 stays a pre-release tag.

### Highlights

- Raspberry Pi 4 and Raspberry Pi 5 install and run the desktop (CPU rendering on the UEFI framebuffer), from
  `daemonarchy-1.6.1-aarch64` and the new `daemonarchy-rpi5-1.6.1-aarch64` image.
- No regressions from 1.5.1, enforced: the media-layout gate (`scripts/media-layout.py`) and the feature-parity
  gate (`scripts/feature-parity.py`, `release/parity-1.5.1.json`).
- Omarchy 4.6.0, Hyprland 0.57.2 and Aquamarine 0.16.0 on FreeBSD 16-CURRENT `6cbe1e6`, with Daemonarchy branding
  inside Omarchy.
- NVIDIA 620.73.04 with 12 more GPU IDs; the installer's CUDA option installs CUDA 13.5 and Cudalab builds and
  runs (RTX 5080).
- A whole-disk install refuses counterfeit-capacity disks before writing them.

### Added

- `daemonarchy-rpi5-VERSION-aarch64` image with the rpi5-uefi v0.3 firmware (`force_turbo=0`); `PLATFORM_BOARD`
  in `build-iso.sh` and `master-release.sh`.
- The Pi 4 UEFI firmware (pftf v1.53) in a 16 MiB FAT16 EFI partition on the aarch64 image, copied to the
  target by the installer.
- Raspberry Pi graphics through `efifb_drm` with software rendering; Omarchy's lighter look from the first
  configuration load on the Pis (x11-wm/omarchy 4.6.0_5).
- Disk capacity check before the whole-disk layout (`tests/disk-capacity.sh`).
- Media-layout and feature-parity release gates; `release/media-baseline/`.
- Daemonarchy's mark in Omarchy's splash, `logo.svg` and branding.

### Changed

- FreeBSD 16-CURRENT `6cbe1e6` (OSVERSION 1600032), ports with Omarchy 4.6.0, ConsoleKit2 seat fixes.
- NVIDIA 620.73.04 and its generated GPU table; CUDA 13.5 for the installer's CUDA option.
- The installer pins the image's exact Hyprland and Aquamarine archives before any disk write.
- The MacBook firmware screen runs after the network check and downloads with progress.
- The hostname is asked again with Omarchy 4.6's setup form; its prompts are translated.
- The install trace starts before preflight and records target and package evidence.
- Installer Ctrl-C is reliable; the progress screen bounds its terminal output.
- Remote debugging stays usable when state storage fills; the rescue menu's SDDM retry is bounded.
- The source checkout catalogue names src `6cbe1e6` and ports `be19f4dc`.

### Fixed

- The installer reported "CUDA and cudalab could not be installed" after a successful CUDA setup (since 1.5.1).
- The capacity check made the kernel log "the primary GPT table is corrupt"; the old table is cleared first.
- A Pi 4 overheated and shut down at the desktop while the shell redrew continuously.

### Removed

- The live desktop and the graphical installer (operator decision, 2026-12-11). The medium boots into the text
  installer and no longer carries Hyprland, seatd, D-Bus, Mesa, foot, GTK 3, sudo or the `live` account.

### Known limitations

- 14 to 34 package scripts report errors during `pkg -r` installation without affecting the result, as in 1.5.1.
- The USB image's backup GPT header is zero, as in 1.5.1.
- The configurator's pre-install Extensions step does nothing (the helper needs `python3`, the medium has `python3.12`), as in
  1.5.1; the install screen's Extensions menu works.
- No GPU acceleration on the Raspberry Pis; the Pi 5's onboard Ethernet and Wi-Fi do not work; the Pi 4 is
  limited to 3 GiB.
- The NVIDIA RTX Spark is untested with 1.6.1.

## 1.5.1 (November 7, 2026)

Base: FreeBSD 16.0-CURRENT (OSVERSION `1600029`), daemonarchy-src `cb38d64`, ports `8e28793a`, installer
`b6b91517`. Application feeds `packages-16-amd64-1.5.1` and `packages-16-aarch64-1.5.1`, checkout feeds
`checkouts-16-amd64-1.5.1` and `checkouts-16-aarch64-1.5.1`. See the [release notes](docs/release-1.5.1.md).
The amd64 image was installed on the MSI Raider 18 HX and the MacBookPro16,1. On the NVIDIA RTX Spark the arm64
image still hangs after starting the fourth CPU; Spark support moves to 1.6. The onboarding video was deferred.

### Added

- A newcomer README and a narrative-first HACKING guide; [installer reference](docs/installer-reference.md).
- User and engineering slide decks under [docs/presentations](docs/presentations/README.md).

### Changed

- The boot menu waits 10 seconds instead of 3, on the image and the installed system (#290).
- The Packages menu opens `daemonarchy-pkg`; OctoPkg stays as **Packages (OctoPkg)** (daemonarchy-ports #53).

### Fixed

- The arm64 virtio-net receive stall: virtqueue notification checks use a full barrier on every architecture
  (daemonarchy-src #59, #61).
- A failed installation stops on a failure screen with the end of the install log and a menu (view the log,
  shell, reboot, power off) instead of a bare shell after `[exited]`; a progress warning no longer turns a
  successful installation into a failure ([#257](https://github.com/jordanhubbard/daemonarchy/issues/257), #281).
- Console messages no longer shift the install screen: the live image keeps syslog off the console, the screen
  redraws itself (and on `C-b r`), and ntpd tolerates a large clock step
  ([#244](https://github.com/jordanhubbard/daemonarchy/issues/244), #282).

## 1.5.0 (November 4, 2026)

Base: FreeBSD 16.0-CURRENT (OSVERSION `1600029`), daemonarchy-src `303b364`,
ports `e84b4c4c`. Application feeds `packages-16-amd64-1.5.0-r2` and `packages-16-aarch64-1.5.0-r2`,
checkout feeds `checkouts-16-amd64-1.5.0-r2` and `checkouts-16-aarch64-1.5.0-r3`. See the
[release notes](docs/release-1.5.0.md). Opened as 1.4.2 and renamed 1.5.0 (1.4.2 was never released).
On 2026-11-03 1.5.0 was re-scoped to evidenced work: it is not gated on Literate AI 1.4.0 and the
framework-executed goals (BUILD-001, COMP-001, PERF-001, PERF-002, DEV-001 and the native halves of
ADOPT-002, SRC-001 and RELEASE-001) moved to 1.5.1. The SIGN-001 process rule
was documented for 1.5.0, but its command count and timing were not retained
in the release record; that acceptance and the other unfinished 1.5.0 goals
are carried into [the 1.5.1 plan](docs/roadmap/release-1.5.1.md#unfinished-150-acceptance).
Two hardware trace images ship, one per architecture.

### Added

- Windows programs and Steam as virtual apps on amd64 (`daemonarchy-wine`, `daemonarchy-steam`): first launch
  sets up Wine with Wine Mono and DXVK, graphics checks, and generic `install` and `run` for any Windows
  program. Checked headless on a build VM only. The Mono and DXVK recipe was contributed by Sam Sheridan.
- `daemonarchy-pkg`, the graphical package manager (GUI-001, partly): catalogue, plan, transaction helper,
  GTK 4 window, theme and an offer to remove unused dependencies; packaged as `ports-mgmt/daemonarchy-pkg`.
  The menu still opens OctoPkg; no real-desktop evidence yet.
- Sandboxed Lua extensions (SDK API 1.5) and a first fish-tank extension (EXT-002).
- aarch64: the VirtIO GPU stack and a render-node dumb-buffer patch (aarch64 only) in `drm-612-kmod`, and the
  graphics service's driver reattach; a QEMU guest reaches the SDDM greeter and the session in software.
  An emulated HDA sound device and check in the aarch64 QEMU harness.
- NVIDIA RTX Spark laptop (aarch64): an official target whose support is deferred from 1.5.0: tested, not yet working, to be debugged later. The image boots the kernel
  and reaches init only with `kern.smp.disabled=1`; the draft kernel fix boots further and then panics, and is not part
  of 1.5.0 (`docs/application-note-rtx-spark.md`).
- Roadmap: BUILD-001 (10x faster builds and release cycle with Literate AI 1.4, gated on framework 1.4.0; deferred to 1.5.1), DESKTOP-001 and the 1.5.0 plan;
  documentation authority checks (`tests/docs-lifecycle.py`), a generic 1.4.x release gate
  (`scripts/release-check-1.4.py`) and the 1.5.0 release machinery (`scripts/prepare-release.py`,
  `scripts/fill-release.py`).
- HACKING: the repositories that make up Daemonarchy, where a change goes and how the pieces are pinned.

### Changed

- Login on the MSI Raider 18 HX is about 1.6 s faster: `x11-toolkits/aquamarine` (daemonarchy-ports #44)
  force-probes connectors only on hotplug and otherwise uses the kernel's cached status, so i915 no longer
  waits out a DisplayPort detect on an unplugged port twice. Login to quickshell went from 2.95 s to 1.32 s
  warm on that one machine (first version of the patch; the shipped version excludes `nvidia-drm` and was
  run once). Not tested: hotplug on Intel- and NVIDIA-wired ports, session resume, lid, VT switch.
- MacBookPro16,1 Wi-Fi: `if_brcmfmac-kmod` (daemonarchy-ports #37, port revision 3) honours a firmware
  link-down once the key is installed, so the interface no longer stays `associated` with no traffic. Evidence
  is fault injection only (5 of 5 injected link-downs honoured and recovered); a real firmware-side loss was
  not reproduced and the physical retest is pending. It is a kernel-bound package, so it ships with the
  rebuilt module and re-signed boot bundle in the image, not through `pkg upgrade`.
- The login recorder starts after `ldconfig`, so `python3.12` can load (#230).

### Known limitations

- The MacBookPro16,1 Wi-Fi stall fix (daemonarchy-ports #37) is fault-injection tested only and is a
  kernel-bound package needing a rebuilt module and re-signed boot bundle; a physical retest is pending.
- A candidate 2.4 GHz channel-1 handshake failure on the MacBook is not investigated.
- The framework-executed goals have not run natively under Literate AI and moved to 1.5.1; no
  build-efficiency gain is claimed.
- The NVIDIA RTX Spark laptop is tested and does not work yet; support is deferred and the kernel fix is not in
  this release.

## 1.4.1 (October 31, 2026)

Base: FreeBSD 16.0-CURRENT (OSVERSION `1600029`), daemonarchy-src `303b364`,
ports `dd277aff`. Application feeds `packages-16-amd64-1.4.1-r2` and
`packages-16-aarch64-1.4.1-r2`, checkout feeds `checkouts-16-amd64-1.4.1-r2` and
`checkouts-16-aarch64-1.4.1-r2`. See the [release notes](docs/release-1.4.1.md).

### Added

- Parallel package fetch from signed Daemonarchy feeds on GitHub (zstd packages),
  with the whole installer closure hosted by us for amd64 and aarch64; install trace
  and metrics.
- The installer is built on a separately packaged visual SDK; four arcade games ship
  as installer extensions, downloaded from signed feeds when chosen.
- Remote debugger leases, state from reality, orphan cleanup and a watchdog.
- Cudalab as a virtual app, with the Choreograph, icon and sound fixes and `--update`.
- An arm64 installer image, for community validation: verified to boot and install in
  QEMU only.

### Fixed

- Package integrity is verified before the optional CUDA step (the 1.4.0 NVIDIA install failure).
- The live system no longer needs the install stick to reboot or power off (stick-pull panic).
- Aquamarine exit-time fault.

### Known limitations

- The MacBookPro16,1 Wi-Fi driver can stall in a dead associated state; the fix
  (daemonarchy-ports #37) is deferred to 1.5.0 (1.4.2 was renamed 1.5.0 and never released).
- Display-driver sleeps of about 1.6 s at login; a first-login delay is under investigation.
- aarch64: no real hardware, GPU desktop, sound or Wi-Fi result.

## 1.4.0 (2026-10-29)

Base: FreeBSD 16.0-CURRENT (OSVERSION `1600029`), daemonarchy-src `06e5befc`,
ports `b7857842`. Application feed `packages-16-amd64-1.4.0`, checkout feed
`checkouts-16-amd64-1.4.0`. See the [release notes](docs/release-1.4.0.md).

### Added

- MSI Raider 18 HX support: `vmd(4)` accepts bus-offset setting 3, so the NVMe
  drive behind Intel VMD is visible to the installer (src#47); `ig4(4)`
  attaches to the Arrow Lake-S PCH I2C controller `8086:7f4c`, which carries
  the touchpad (src#48); and the installer forces the GuC on for Meteor Lake
  and Arrow Lake graphics (`compat.linuxkpi.i915_enable_guc=3`, PR #128), without
  which the desktop never started.
- A signed Secure Boot boot profile in the image, so the MacBookPro16,1 installer
  can stage and verify the BCM4364 Wi-Fi firmware.
- CUDA 13.2 and cudalab, offered by default on NVIDIA hardware and downloaded
  over the network at install time; a failed download does not fail the install
  (PRs #130, #131 and #132). Unified Memory is not supported.
- `test-qemu.sh` runs aarch64 images (`ARCH=aarch64`).
- The ISO is published xz-compressed.

### Changed

- The Apple T2 internal USB link is kept out of DHCP, route and DNS choice, and
  installed systems have a clock floor (NET-001/NET-002).
- Eleven packages in the signed feed: cliamp, herdr, omacalc, omacut,
  omarchy-nvim, omasnap, omawrite, owe, owe-lockfeed, ttfx and usage.

### Not in 1.4.0

- The exact-image installer network matrix and image-based upgrade and rollback
  moved to 1.4.1, with a target of a ten times faster install
  ([plan](docs/roadmap/release-1.4.1.md)).
- aarch64 is not published: the arm64 image boots in QEMU but its package feed
  has no Chromium or Hyprland.
- The MacBookPro16,1 has no sound (no driver for the T2 audio function).

## Historical: unreleased notes recorded before 1.3.1 (superseded)

These entries were written under an "Unreleased" heading before 1.3.1 and are kept as history; the current unreleased work is the first section of this file.

### Planned for 1.4.0

- GPU-001: cross-vendor glmark2 diagnostics and a Daemonarchy showcase with
  measured renderer evidence and physical FreeBSD AMD, NVIDIA and Intel MacBook
  checks; software fallback is explicitly separate from GPU qualification.
- NET-002: diagnose installed-boot DHCP waits on missing/disconnected Ethernet
  and deliver bounded first-usable-interface selection with one route/DNS owner
  and bounded offline boot, separately from installer NET-001. These entries
  record planned scope, not implementation or acceptance; DEBUG-003 remains P0.
  Code-level implementation: DHCP and Wi-Fi installs run every dhclient in the
  background (a port with a link but no DHCP server no longer holds devd and
  the other ports' clients), wait at most 10 seconds at boot for the first
  usable connection (5 with no carrier), and install `daemonarchy-netselect`
  with dhclient hooks so one serialized owner publishes the default route and
  resolv.conf, failing over on link loss. Covered by
  `tests/installed-boot-network.sh`; exact-image and physical timing are
  pending.
- NET-001/NET-002: the Apple T2 controller's internal USB link (cdce on USB
  `05ac:8233`, the MacBookPro16,1 `ue0`) is no longer treated as Ethernet. The
  installer leaves it out of DHCP, route and DNS choice, and every install adds
  `daemonarchy-t2link` (a devd attach rule on the USB ids and an
  `rc.conf.d/network` fragment) so it carries IPv6 link-local only, with no
  IPv4 and no dhclient, whatever its interface number. Checked by hand on the
  MacBook without a reboot; covered by `tests/network-bringup.sh` and
  `tests/installed-boot-network.sh`.
- HW-004: T2 Touch ID through fprintd. The ports tree's new
  `security/t2-touchid` (KaiT2en's bridge, disabled by default) reached the
  MacBook's Secure Enclave over the T2 link, which reported the expected
  locked, empty inventory on a Mac without macOS. Login by finger needs
  macOS-enrolled fingers; the enabling procedure is documented but untested.

### Changed

- Current-state documentation now tracks the published 1.3.1 release. The
  getting-started guide, HACKING.md, PROJECT.md, the documentation index,
  hardware, Secure Boot, remote-debug, enterprise Wi-Fi, rescue, application
  policy and checkout-sizing guides, the MacBook application note and the
  `secureboot/` READMEs no longer present 1.1.1 as current. The 1.4 network
  bring-up, unattended network check, live desktop and `.iso.xz` download are
  described as upcoming. The default checkout catalogue shipped on the image is
  now the published 1.3.1 catalogue (`checkouts-16-amd64-1.3.1-r2`).
- `release/current.json` records the latest published release and its exact
  public assets. `scripts/release-current.py` updates it from, and checks it
  against, the published GitHub release. `tests/docs-release-sync.py` fails CI
  when a current-state document names an older release as current, an older
  image name, checksum or size, or an unreleased version as available. The
  release procedure updates the record first, then the guard enforces the rest.

## 1.3.1 — 2026-10-25

[README.md](https://github.com/jordanhubbard/daemonarchy/blob/daemonarchy-1.3.1/README.md)

This is the next production release after 1.1.1; **1.2.0 was not published**.
This entry covers the complete interval since 1.1.1. The first section records
the October 24 release candidate and its evidence. The development section
below retains the other work from that interval with its actual qualification
boundaries;
repository development is not itself a claim that a feature is in the public
ISO or has passed physical acceptance.

- On October 24 the operator confirmed that all pre-production checks passed
  on the Intel 16-inch MacBook Pro and waived only an additional physical
  acceptance rerun of the final public ISO. Existing observations retain their
  original artifact scope; no final-ISO physical result or hardware-rooted T2
  attestation is claimed. Native build, signing, feed, ISO integrity and
  publication checks remain release gates. See the [decision
  record](verification/macbook-release-decision-1.3.1.json). The development
  checkpoints below describe their state when recorded; references to then-open
  physical tests are historical and do not reinstate a 1.3.1 release gate.

- Require a retained, hashed native source, package, signing and ISO evidence
  record for the 1.3.1 production release gate. Keep the separately configured
  LitAI project receipt unqualified until its native lifecycle is admitted.
- Reuse five exact 1.1.1 application archives after native 1600029 install,
  dependency, file and runtime checks. The first exact-ISO bhyve install found
  `py312-brotli` absent from its FreeBSD mirror catalogue. Add that verified
  native archive to the versioned signed feed, retain the failed install as
  historical evidence, and verify the corrected 204-package public catalogue
  with a native 1600029 client before repeating ISO QA.
- Preserve approved installed-system debugging keys, server identity and private
  state across reboot. Resume the existing session without Unpair or fresh
  confirmation; retain explicit revocation and unknown-key refusal. Keep
  retrying after slow network bring-up while the approved grant remains active.

### October 24 candidate checkpoints (historical)

The following bullets retain the state of each candidate when it was recorded.
Their then-open checks are not current release blockers. The operator-confirmed
MacBook pre-production pass and final-ISO rerun waiver govern hardware
acceptance; the public release record governs final artifact results.

- On MacBookPro16,1, correct the offset EFI framebuffer reservation in the
  Navi14 driver and skip stalled LED output reports for the built-in T2 keyboard.
  The refreshed graphics package and one-boot quirked kernel reached a visible
  Hyprland desktop: the operator entered a password, and the pointer worked
  after initial lag. These fixes were merged into source and ports `main`, but
  were not yet in a published image at this checkpoint.
- Record the MacBook Pro 16 fatal NVMe event reproduced during installer package
  extraction. At this checkpoint its cause and fresh-image storage I/O
  acceptance were open. The BCM4364 driver and firmware handoff were integrated
  as a release candidate;
  sustained input and full physical acceptance from that image were open then.
- Identify the MacBook's BCM4364 revision 4, TCM geometry and B3 firmware path
  on physical hardware. A private FreeBSD-native diagnostic module reaches
  firmware protocol 7, attaches to net80211 and repeatedly scans nearby access
  points using the candidate `bali-HRPN-u` board data, Apple seed footer and
  matching CLM and TxCap blobs. The operator joined a WPA2 network from the
  desktop panel; the radio received a DHCP address and reached its
  gateway. The installer candidate retained a kernel-matched preview module
  and staged firmware on the installed target. Fresh-image boot, reconnect, maintainable
  driver integration and redistributable firmware acquisition were open at
  this checkpoint.
- Prepare a private MacBook preview ISO with the MacBook-tested Radeon package,
  updated Wi-Fi panel, keyboard LED tunable and a WPA completion wait before
  installer DHCP. The offline repository contains the exact refreshed packages;
  the image is for hardware testing, not public distribution.
- Correct the private ISO's inherited EFI loader selection after the MacBook
  still paused at the three-second countdown. The revised image uses the
  native-tested timer loader for live boot and MacBook target installation.
  Collect several installer Wi-Fi scans, stop a pre-authentication wireless
  DHCP client, extend WPA/DHCP waits, and require a lasting address and default
  route on `wlan0`. The first physical join needed a second attempt and later
  lost its address; the revised path awaited a fresh hardware test at that
  checkpoint.
  That candidate could select a scanned AP by BSSID when one network name
  has several, and it keeps live Ethernet debugging while Wi-Fi becomes the
  package-download route. Both paths passed focused native tests; the ISO run
  was open at that checkpoint.
  Bound-check Broadcom scan security records after a malformed result crashed
  `ifconfig -v`; a native-built preview module then returned ten BSSIDs and
  passed gateway and Internet traffic over Wi-Fi alone. Fresh-install and
  reboot qualification were open at that checkpoint.
- Prepare the next MacBook installer image to stage a packaged BCM4364 driver
  and acquire board firmware from a verified Apple recovery image or local
  media before disk changes. Bind the selected firmware to the signed target
  handoff and refuse wireless-ready installation if required files or the
  driver are missing. The combined source passed contract validation and
  Secure Boot unit checks; a complete ISO and physical reinstall were pending
  then. The later final-ISO physical rerun was waived.
- Replace the Broadcom preview driver's per-packet console output with
  read-only transmit-path counters, including missing and full flow rings.
  The port patches apply to its pinned source and match the native diagnostic
  module. The revised package still needed native QA and a MacBook traffic
  trace at that checkpoint. A separate candidate carried FreeBSD ports' Qt 6
  platform-detection fix; its desktop package rebuild and runtime check were
  pending then.
- Expose approved remote-debug grant, listener, connection and address status
  in the desktop network menu without publishing private pairing state. The
  native reboot and SSH fixture passes; the operator confirmed the menu's
  listener address and Unpair control on the physical MacBook. Retain the
  installed debugger's active Wi-Fi profile as root-only state and recreate
  the wireless interface during recovery when no network address is usable.
  A controlled physical wireless teardown and recovery passed; full reboot
  recovery with the packaged driver was open at that checkpoint.
- Prepare a separate package-repository signing key for the 1.3.1 candidate
  and a versioned feed. The new public key and rotation plan are recorded in
  `docs/package-repository-key-rotation-1.3.1.md`; the stable feed and installed
  1.1.1 trust key remain unchanged. Existing installations need an explicit
  trust enrollment because the old private key is unavailable on the current
  native builder. An encrypted recovery copy of the new key passed a streamed
  public-fingerprint restore check. Signed candidate publication and upgrade
  acceptance were open at that checkpoint.
- Record a physical MacBook S3 trial on the installed 1.1.1 system. Resume
  kept the same kernel but showed ACPI PCIe power-state timeouts, a Broadcom
  firmware trap, transient input loss, and a stale wireless default route.
  Wired networking recovered after selecting its route. No new-image S3
  qualification was claimed at that checkpoint; see
  `docs/testing-macbookpro16-1-s3-20261024.md`.
- Merge the reviewed product, FreeBSD source and ports branches into their
  respective main branches. The selected source incorporates FreeBSD CURRENT
  through `a3d1d4e8`; all eight hosted source checks pass at `d63d77f4`.
  Ports `7e417dae` retains the reviewed package baseline and Chromium. The
  exact native world, kernel and release sets passed on both FreeBSD builders;
  the full package build and final ISO were in progress at that checkpoint.
- Stage a signed optional source and ports checkout feed for those exact commits.
  A native client authenticated and installed its seed packages and reproduced
  the selected trees; the feed was not yet published or tested from the final
  ISO at that checkpoint. The replacement signed checkout feed `r2` was
  subsequently published and its 11 assets verified.
  Prepare a replacement Secure Boot certificate as a separate candidate because
  the 1.1 private boot key is not on the release builder. Physical db enrollment,
  enforced boot and signed update/recovery acceptance were outside that
  candidate's claimed qualification.
- Track the complete network bootloader debugger and MSI early-kernel capture
  under 1.3.2. This MacBook candidate does not claim MSI installation or
  attestation.


This history covers the installer repository from its first commit and all GitHub
release records. Dates below are GitHub publication dates in UTC; a date embedded
in a snapshot tag is the image's identifier and can differ from its publication
date. Entries describe the behavior and evidence recorded for that release, not
support guarantees for every machine. Related desktop and compatibility changes
are included where the corresponding release notes identify them.

**Publication sequence:** 1.1.1 preceded this 1.3.1 release candidate. The superseded 1.1.0 and preview.13 drafts and the
previously published 1.1.0-rc.1 release assets were removed at the operator's
request on October 18 to avoid download confusion and reclaim storage.
Their historical entries and source tags are preserved. “1.1-release” in testing discussions refers to the 1.1
work; it is not a separate published tag in this repository. The proposed name
1.1-rc2 was replaced by 1.1.1 before publication.

### Other development since 1.1.1 (not claimed as shipped in the 1.3.1 ISO)

- Installer: replace elapsed-time progress estimates with measured milestones,
  archive and package observations; add bars, spectrum and scope views, plain
  output, reduced motion and terminal resize handling.

- Add bounded parallel authenticated package acquisition with separate native pkg
  databases, verified-byte progress and fresh retry. Preserve serial inputs.
  Native regression covers an eight-package historical subset; final release
  inputs, installation scheduling and installer/GUI integration remain pending.

- Preserve owned disposable-QEMU cleanup through repeated termination signals.
  Revoke inspection, finish the existing bounded shutdown and retain terminal
  evidence before returning an interrupted status. Controller regression checks
  cover the reproduced orphan-child defect; actual VM renewal remains separate.

- Authenticate frozen package catalogues with a pinned public key and verify
  fetched archives through native pkg, retaining exact payload inventories and
  independent SHA-256 hashes. Support read-only offline replay and reject
  diagnostics even when a native command exits zero. Installation and final
  release admission remain separate requirements.

- Compare native pkg dry-run proposals and imported package/dependency records
  with pinned selection graphs in fresh private databases. Keep metadata and
  partial failures, enforce internal process deadlines and reject mismatched
  plans. This development check does not install or authorize packages.

- Add read-only package dependency graphs from pinned repository catalogues,
  with exact archive identities, per-selection closure and space estimates,
  repository conflict and ABI/OSVERSION refusal checks. Native solver acceptance,
  transaction execution and safe parallel installation remain unfinished.

- Build tooling: select original source authority in place through a reviewed
  metadata-only plan and qualified combined Standard distribution. Preserve
  original source layout and receipt requirements; native execution profiles,
  current receipts and image qualification remain unfinished.

- Select an exact EFI/Lua pair for a loader-only live test image, verify both
  identities before image assembly and reject conflicting Secure Boot bundles.
  Controller/native staging controls pass; no new ISO or boot result is claimed.

- Allocate a fresh private staging directory for each installer ISO build, retaining
  preceding and failed attempts. This prepares parallel test-image authoring;
  it does not publish or qualify a new ISO.
- Repair fastfetch's OS Age on FreeBSD: replace the GNU stat invocation with an
  explicit native stat/date calculation and report `Unknown` for unusable times.
  Verified on the installed 1.1.1 desktop; [ports PR #8](https://github.com/jordanhubbard/daemonarchy-ports/pull/8) carries the package fix.
- Fix ignored EFI handoff errors and shared-NIC IPv4 fragment loss in the source
  fork. Native sanitizer checks and actual UEFI fragmented NFS/TFTP regressions
  pass; physical firmware and continuous kernel debugging remain release work.

- Harden the source fork's UEFI console against invalid firmware mode/frame
  sizes and refuse native kernel handoff when the debug NIC did not quiesce.
  The actual driver passes native scripted failure checks with address/undefined
  behavior sanitizers and explicit RX allocation balance; physical firmware,
  alternate handoffs and release acceptance remain pending.

- Make wired UEFI loader debugging a release blocker and state FreeBSD-only
  product acceptance explicitly. The source fork now passes a native EFI build
  and initial real UEFI console tests, including remote show/set/boot, replay
  refusal, reconnect and local recovery without a peer or NIC. Physical
  firmware/NIC and remaining netboot/fault checks still block acceptance.

- Inspect source-built compiler/sysroot package provenance and dependencies:
  verify 524 pkgbase manifests and locate compiler resources, C++ headers/runtime,
  startup objects and linker in a six-package candidate closure. Record both
  symbolic and hard-link custody requirements; SDK admission remains pending.

- Complete the unprivileged source world, kernel, package and installer-set build.
  All 537 recorded artifact hashes, phase logs and installer-manifest references
  independently verify. The source archive matches all 114,710 Git members and
  138 symlinks with root ownership and matching modes/bytes. Payload acceptance,
  SDK admission, ISO creation and boot testing remain open.

- Qualify the `6e370033` development wheel and its isolated FreeBSD installation,
  including 37 verified distributions, signing and SQLite. All 24 original
  source tests and 11 independent acceptance cases pass. Cleanup succeeds and a
  retained local-runtime receipt is admitted, with all 34 records verified.
  Canonical SDK, pkg and release qualification remain open.

- Reconcile the preceding traversal candidate's retained evidence: full controller
  regression and its exact wheel pass. Native installed lifecycle qualification
  and the subsequent private-prefix repair retain separate pending states.

- Preserve the preceding `587ad3f1` native lifecycle failure: compilation and documentation
  pass, but two of 24 original cases cannot launch through the private allocation
  directory. Record 16 passing native source-level checks of the scoped access
  repair separately from the subsequent successful installed retained run.

- Record native input-custody checks for all 114,710 tracked source-fork paths,
  including modes and 138 symlinks. Keep this evidence separate from complete
  Component registration, dependency resolution and package admission.
  Track the 28 toolchain aliases through the separate native SDK admission work.

- Renew the framework development candidate to `587ad3f1` in an isolated native
  environment after full Python 3.11 and exact installed-wheel checks. Verify
  offline dependencies, installed bytes, signing and SQLite; native source
  lifecycle, SDK admission and physical cut-over remain pending.

- Document POSIX ACL readiness for disposable retained-build workers and record
  the start of an unprivileged, KVM-backed source SDK baseline. Completed SDK
  admission, packaging and performance qualification remain pending.

- Clarify the 1.2 wired-debugging roadmap: existing loader UDP networking and
  panic-only kernel NetGDB require separate loader control, kernel debugging and
  early-driver qualification across the firmware handoff.

- Add a finite QEMU worker supervisor and FreeBSD inspection relay. Bind fresh
  read-only inspections to an operator-selected plan and actual owned process,
  QMP state, disk and seed. Preserve console/session records and enforce request
  deadlines and shutdown cleanup. Twelve controller checks and actual FreeBSD
  boot/root-relay inspection pass. Actual supervisor interruption also powers off
  the guest cleanly and removes its inspection socket while retaining evidence.
  Native automatic expiry and installed lifecycle qualification remain open.

- Record eleven passing native framework source checks for local orchestration,
  secondary-account access and cleanup-bound receipt admission. A separate live
  QEMU allocation-owner probe verifies fresh inspection and lifetime revocation.
  Prepare the source harness to use reviewed test views and the existing secondary
  account. Installed qualification and the complete source lifecycle remain open.

- Add tested numeric secondary identities and FreeBSD descriptor ACL custody
  in framework PR #87. Record live allocated-guest scope and read-only-view
  probes, preserving pending full SDK, installed lifecycle and package admission.

- Verify all 24 original parser/utility cases in a disposable FreeBSD guest,
  including root and explicitly unprivileged cases, with no skips. Preserve the
  failed fixture-inheritance probe and exact ACL/account/payload restoration.
  Installed framework permission management and lifecycle admission remain open.

- Record the qualified controller wheel and verified dependency bootstrap,
  reviewed source rebind, disposable native guest and isolated ACL-capability
  checks. Native dependency production and verified installation now pass on the
  build worker and disposable guest, including real cryptographic operations.
  Native focused checks pass (29 passed, one optional skip); installed input
  verification has a median of 9.23 seconds versus 19.79 seconds in three warm
  samples. Whole-build performance, scoped grants and package acceptance remain
  pending.

- Retain the renewed native source lifecycle's supervised exit and original
  test result: 23 pass, one required privileged skip, correctly refused before
  acceptance. Record the separate input-verification performance experiment
  without claiming full build or release qualification.

- Add an isolated build-worker framework preview with the tested strict-SBOM
  optimization and corrected source-version/linker inputs. Retain the first
  native run's 23-pass/one-root-skip result without awarding acceptance.

- Document the five-owner original-source retained build prototype and observed
  native products, preserving explicit missing acceptance, package and whole-tree
  qualification. Link the exact reviewed source entry point and CI evidence.

- Install the exact candidate common CLI on both native roles and validate the
  reviewed source/ports projects and all five native locks. Retain the preceding
  CLI aliases and active workspace selection; executable native profiles and
  current lifecycle receipts remain unfinished.

- Reopen the native LZ4 probe package in private staging and pass five CLI/library
  checks against its payload, without installing it on the worker. Canonical
  package admission and VM installation/recovery remain open.

- Run the original parser/utility ATF inventory against native probe products:
  23 cases pass and the root-required deallocation case remains explicitly
  skipped. Privileged and independent acceptance remain open.

- Establish reviewed original ports authority and two FreeBSD/pkg locks in
  [ports PR #7](https://github.com/jordanhubbard/daemonarchy-ports/pull/7), using
  the complete installed Standard evidence policy. Original implementations
  remain in place; deployment, native execution and per-unit qualification
  remain open.

- Add deployment and inspection for a parallel native workspace with independent
  pinned source/ports checkouts, upstream remotes and isolated output roots.
  Eight real-Git checks cover preserved local/failed state, independent object
  storage, upstream refresh and selection drift and pass on both FreeBSD roles.
  Both deployed workspaces use separate ZFS storage. Diagnostic make probes build
  the original parser/utility and build/test/package the LZ4 port. Installed
  Component execution, complete provenance and measured executor selection remain
  open.

- Prepare exact original-suite reporting and independent utility file-effect
  expectations in the source fork: 24 original cases and eleven verifier cases.
  Framework build-output command lookup passes its full local regression
  (1,809 passes, 42 skips); native/installed execution and actual source-unit
  qualification remain open in [framework PR #81](https://github.com/jordanhubbard/literate-ai/pull/81).

- Select explicit FreeBSD and pinned native-pkg policies for the initial source
  units. The framework candidate passes 1,805 local checks with 42 skips;
  native/installed renewal and original unit compilation remain open.

- Register and lock the first original source header/parser/utility contracts
  without moving the FreeBSD tree. Record explicit original authority and
  separate three authored units from zero admitted units or qualified packages.
  Native lifecycle and operator framework deployment remain open.

- Preserve exact original Kyua result states in retained test reports, including
  expected failures and root-required skips. Thirteen checks pass on FreeBSD,
  including actual Kyua/ATF fixtures. Complete original-unit compilation, tests
  and lifecycle admission remain open.

- Acquire the reviewed native compiler bootstrap seed with bounded byte, mode,
  link and linker-script custody. Ten refusal/capture checks pass on FreeBSD.
  The helper and documentation are available in the operator source checkout;
  SDK admission, original-source compilation and full Component lifecycle remain
  unqualified.

- Stream large filemon records without loading the whole record into memory;
  retain finite per-file and aggregate bounds, stable-file checks and immutable
  custody. Thirty tests pass on native FreeBSD, and the actual 39 MB source
  archive trace passes capture and hash verification. Preserve the full traced
  run as failed after its old collector limit; independently verify its 537
  artifacts and all eight release sets without claiming lifecycle acceptance.

- Establish the operator-development work item for conventional `/usr/src` and
  `/usr/ports` checkouts, isolated native outputs and a complete Literate AI
  incremental build/test/package/ISO/installation workflow. Rename the owned ports
  fork to `daemonarchy-ports`, preserving its branches and history. Full native
  Component lifecycle qualification remains open.

- Prepare optional native filemon/meta-mode tracing in the source controller,
  preserving source dependency files and retaining immutable phase observations.
  Seventeen controller checks pass locally and in controller CI; native tracing
  setup/execution and canonical action/package qualification remain pending.

- Preserve unqualified native directory references without treating dots inside
  source paths as machine contexts. Retain returned query output for diagnosis;
  unresolved references still refuse closure admission. Eleven portable checks
  pass and a native two-seed probe retains an unresolved legacy CSU reference.

- Add bounded native directory-dependency observation with explicit target/host
  contexts, shared Makefile inputs, dependency ordering and failure/cycle refusal.
  Ten portable checks pass; the native `bin/ls` observation resolves 19 directory
  nodes and 52 edges. Complete native action/Component/package admission remains open.

- Add pinned Git-tree discovery for complete source and ports input inventories,
  with nine refusal/identity tests and CI. Record 4,620 source/support candidates
  and 35,204 ports origins; native dependency resolution, canonical Component
  registration and per-unit pkg qualification remain open.
- Keep filemon meta-mode progress output quiet so crunchgen's structured make
  queries retain their original protocol. Preserve the failed full tracing
  attempt; all 27 controller/bootstrap checks pass on FreeBSD after the fix.

- Validate native filemon header-read capture, unchanged object reuse and
  changed-header invalidation with preserved trace snapshots. Audit the actual
  524-package pkgbase catalog and its 1,082 runtime dependency edges. Complete
  canonical compilation graphs and per-unit provenance remain open.

- Establish PERF-001 for measured native Component execution and faster ISO
  builds, permitting Bazel, Buck2 or another executor after correctness and
  end-to-end measurements. The recovered development build finished; no speedup is claimed.

- Add the owned FreeBSD source-build controller and GENERIC/diagnostic profiles
  in daemonarchy-src, with native pkgbase/installer-set preparation, isolated
  staging, resumable bounded phases and byte-verification records. Eleven
  controller checks pass locally, in CI and on FreeBSD; the first native baseline
  build finished after a retained set-phase failure and exact-plan resume. Its
  533 recorded artifacts and eight MANIFEST set hashes verify. Fix source/ports
  archive symlink handling and root ownership, and bind all MANIFEST-listed sets
  into artifact verification. The corrected full source archive matches all
  114,642 Git files; all 21 controller checks pass on FreeBSD. Package, boot and
  release qualification remain pending.
- Require the complete source and ports trees to be modeled as canonical Literate
  AI Components, including shared inputs, variants and selected native dependency
  closures. Full-tree Component registration and lifecycle acceptance are open
  work under COMP-001; two aggregate build wrappers do not satisfy this scope.

- Record the MSI startup video's last visible legacy-RTC warning and document a
  targeted one-boot RTC-disable comparison. The reset cause and workaround remain
  unconfirmed; no automatic boot setting changes.

- Adopt in-place Literate AI product goals, eight logical Component contracts,
  public integration boundaries, stable work IDs, documentation reachability and
  an acceptance inventory. Retain original source, native commands and published
  release identities. Native lifecycle execution and release enforcement remain
  separate, unqualified follow-up work; no current passing receipt is claimed.

## 1.1.1 — 2026-10-18

Status: published with operator-authorized deferral of further physical-hardware
and final installation-matrix evidence. The native ISO audit and release asset
integrity checks passed; outstanding qualification is not claimed as passing. The tag is
`daemonarchy-1.1.1`, with a versioned application feed
`packages-16-amd64-1.1.1`. See [the current evidence](docs/testing-1.1.1.md).

### Changed

- Refresh the FreeBSD source pin to
  `bdcfeac3e1cb8ce3f05c32d8a7ad3597deb48bdf` (`1600028`) and the ports integration
  to `f7d7ee897405dcb8ce87e674588a4e1b3bfba00e`, based on upstream ports
  `b1306594c4a601f98a3d28cbf6fc0569e218245f`. Kernel modules are rebuilt against
  the selected source. This CURRENT revision changes the driver ABI; packages
  alone cannot migrate an older kernel and its modules.
- Keep the selected source's existing Secure Boot policy patches and project
  enrollment certificate. Network debugging beyond the upstream GENERIC
  facilities is deferred to 1.2; this release does not introduce a source fork
  for loader or early-kernel network debugging.
- Select signed, versioned application and optional-checkout repositories rather
  than changing the existing unversioned stable application feed. Publish the
  pinned 1.1.1 checkout repository separately from the installer image.
- Accept exact shallow Git source identities during image construction while
  retaining checks for the selected revision and clean source state.
- Preserve dependency resolution from official repositories when adopting rebuilt
  candidate packages. Select already installed public-feed packages, force their
  candidate payloads into use, and preserve unrelated private-package selections.
- Reject application-feed adoption across incompatible base/driver ABI versions.
  Verify installed package integrity before an installation is marked complete.

### Fixed

- Create the original ZFS boot environment with `canmount=noauto` and explicitly
  mount it for installation. An inactive original root must not automatically
  cover a selected replacement environment or hide its `/dev` during boot.
- Rescue option 2 switches between pairing and unpairing a remote debugging
  agent. Unpairing disconnects active access, clears stale state, and permits a
  fresh pairing session.
- Draw the rescue menu after late boot output settles, without requiring the
  user to press Return to reveal it.
- Leave graphics unready when a requested DRM driver fails device attachment,
  even if module loading succeeds and DRM character nodes survive the failure.
  Check attached active devices and card/render nodes before permitting SDDM.
  These prerequisites do not certify compositor rendering.

### Debugging observability

- Start a bounded, private diagnostic collector after console-approved SSH
  authentication. Retain kernel-output deltas, recent system messages, process
  names, storage/memory statistics and named sensor probes; avoid broad sysctl
  enumeration and never consume the operator's console input.
- Add `daemonarchy-debug snapshot` and `daemonarchy-debug observe`. Restart a
  dead collector on a later approved connection and stop generation-bound
  collection when the pairing is revoked.
- Optionally capture passive devd broadcast events when Python and the event
  socket are available. This does not replace devd or enable network kernel
  debugging; unavailable events are recorded explicitly.
- Add `scripts/capture-remote-debug.py` to retain a finite SSH diagnostic stream
  on the controller with private, bounded log parts, periodic synchronization,
  idle notices and a final disconnect record. A reset can still occur before
  the target transmits its last output; this is not a guaranteed panic capture.

### Validation and limits

- Add a [MacBook Pro application note](docs/application-note-macbookpro16-1.md)
  separating recognized Navi14 GPU hardware from failed initialization and
  documenting the unattached BCM4364 wireless controller and wired workaround.

- Refreshed native base and policy-kernel builds and isolated normal, enforced,
  unsigned-loader and altered-kernel boot checks are recorded. These component
  checks do not substitute for the final ISO installation matrix.
- All 749 source-package builds, 24 isolated native port checks and the final
  combined repository pass completed successfully. The final ISO passed BIOS and
  enforced UEFI boot plus its embedded boot-environment mount-policy fixture.
- The physical HP passed a coordinated base/kernel/package upgrade, rollback to
  its original base, return to 1.1.1, and AMD Wayland greeter rendering. The operator also confirmed that normal authenticated `jkh` login opens the
  desktop and that its applications work. All four preceding-image VM
  installation/desktop configurations passed, including actual Chromium and
  OctoPkg UI checks, matching boot/module profiles and optional source/ports
  checkouts in the UEFI plain case. A controller-only module-alias assertion was
  corrected and the affected installed system passed its actual profile/GUI
  recheck; the original failure remains recorded.
- All four disposable VMs also passed actual one-time clone boots and GUI checks
  after explicitly correcting their original root to `canmount=noauto`.
  The original root stayed inactive, devfs remained visible and the persistent
  original boot fallback remained unchanged. These preceding-image component and
  corrected-property results are not full installations from the final ISO; see
  [the exact scopes and receipts](docs/testing-1.1.1.md#actual-installation-desktop-and-corrected-root-clone-results).
- The operator authorized publication without further physical-hardware evidence.
  Existing hardware failures and untested behavior remain limitations, including
  the MacBook Pro's repeated resets during package installation and its missing
  desktop. Authorization is not a passing hardware test.
- Record known Python IMAP/POP command-injection and setuptools path-traversal
  dependency advisories in the qualification record; build QA and signatures
  do not establish a vulnerability-free package set.

## 1.1.0 — Unpublished draft, removed

Former GitHub draft: `daemonarchy-1.1.0`.
The draft was created on 2026-10-17 and describes reusing the tested rc.1
artifacts. Commit `f69ac50` records that intended release, but neither a commit
message nor draft release notes establish publication. The draft and its assets were removed on October 18;
1.1.1 supersedes that unpublished promotion.

## 1.1.0-rc.1 — 2026-10-16

Status: published October 16; release record and assets removed October 18
at the operator's request. The source tag and this change history are retained.

### Added

- BIOS installation alongside UEFI, with plain ZFS and GELI/ZFS installation
  tests; selected GPT partition and free-space installation in addition to
  whole-disk installation.
- Optional depth-1 `/usr/ports` and `/usr/src` checkouts from signed, pinned
  download repositories, with ownership and revision checks after installation.
- Console-approved remote SSH debugging, authenticated session/activity feedback,
  explicit completion, and installed rescue/debugging tools.
- Manual-enrollment Secure Boot using the project's production certificate,
  signed loader and matching boot/module manifests. Retained boot environments
  support explicit update validation, activation and rollback.
- Native FreeBSD desktop defaults, Chromium, OctoPkg and the `daemonarchy`
  command; QEMU VirtIO/VirGL support for a real Hyprland desktop.
- HiDPI console handling, installer connectivity diagnostics and clock controls,
  persistent authoring caches, and matching 32-bit compatibility libraries.

### Changed

- Use the October 12 FreeBSD CURRENT snapshot,
  `3ceb5f150bc121f5e6a3e0cc8b289279338405a1` (`1600027`), with matching external
  drivers. Keep application-package updates distinct from base/kernel updates.
- Remove unsupported Linux/Arch-only menu actions. CUDA toolkit/menu entry
  installation remains disabled in the final candidate; an earlier development
  preview's Cudalab behavior is not a final-release capability claim.
- Add native enterprise Wi-Fi profile handling and an A2DP/SBC Bluetooth audio
  path while retaining explicit real-device qualification gaps.

### Recorded evidence and limits

- Exact candidate installation, reboot and graphical application checks passed
  in four QEMU configurations: enforced UEFI and BIOS, each plain and encrypted.
  The UEFI plain case also checked both optional working checkouts.
- Signed boot maintenance passed update, altered-candidate rejection, rollback
  and return; application-package upgrade and rollback from 1.0.1 passed.
- ASRock X570/RTX 4090 recovery failure, MSI Raider early resets and Apple T2
  recovery problems remained unresolved. Enterprise Wi-Fi authentication,
  Bluetooth headset/HID regressions and refreshed bhyve qualification remained
  open. The release notes retain the detailed scope of each result.

## 1.1.0-preview.13 — Unpublished draft, removed

Former GitHub draft: `daemonarchy-1.1.0-preview.13`, created 2026-10-16 and
removed with its assets on October 18. This hardware-testing draft selected the October 12 snapshot, matching drivers,
Chromium/OctoPkg, lib32 and signed downloadable checkouts. Its notes explicitly
left VM graphics, production Secure Boot and physical acceptance incomplete at
that point. It is not an additional published installer release.

## 1.1.0-preview.1 — 2026-10-15

Status: published source prerelease; **no ISO**.
[Release notes](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.1.0-preview.1).

- Tag installer source at `d276a75` while keeping 1.0.1 as the installable image.
- Introduce development work for selected-partition/free-space installs, BIOS
  boot code, optional shallow checkouts and console-approved remote debugging.
- Improve HiDPI consoles and Ethernet-only installation; stage GPU-specific
  Vulkan and NVIDIA/Linuxulator/Cudalab integration.
- The notes required matching `linux-nvidia-libs` before image construction and
  explicitly retained open acceptance items. Later 1.1 policy changes supersede
  this preview's optional CUDA/toolkit behavior.

## 1.0.1 — 2026-10-10

Status: published stable release.
[Release notes and assets](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.0.1).

- Move Daemonarchy artwork, SDDM theme, FreeBSD menu and tools into
  `jordanhubbard/daemonarchy-desktop`.
- Move `freebsdize`, compatibility tools, FreeBSD command overrides and session
  units into `jordanhubbard/omarchy-freebsd`. Ports fetch those releases instead
  of embedding their source files.
- Extend the development checkout tool and hacking guide to both repositories.
  The patched Quickshell change is now in upstream FreeBSD ports.
- Preserve desktop behavior from 1.0.0: Omarchy 4.0.4 on the October 5 FreeBSD
  CURRENT snapshot. Both ports passed `poudriere testport`; file comparisons
  found only license-source and build-time icon differences.
- The exact ISO passed unattended installation and all 20 recorded installed
  system checks. UEFI/Secure Boot off and whole-disk restrictions remained;
  graphical VM login, NVIDIA, enterprise Wi-Fi and Bluetooth audio remained
  outside the release's qualified behavior.

## 1.0.0 — 2026-10-09

Status: first published stable release using Daemonarchy's own semantic version.
[Release notes and assets](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-1.0.0).

- Move to the October 5 FreeBSD CURRENT snapshot used by the package builders,
  with Omarchy 4.0.4; report the Daemonarchy version in the installer and installed
  version file.
- Restore package-recorded owners after installation, repairing D-Bus helpers,
  desktop authorization and printing permissions.
- Rebuild target-system linker hints, GSettings schemas and GIO caches so GTK
  applications start correctly.
- Integrate native Wi-Fi/Bluetooth panel behavior, session audio and authorization
  startup; fix the Boot Environments menu and reduce idle panel polling.
- Add the beginner's installation guide and screenshots.
- The exact ISO passed all 20 recorded installed-system checks. Bare-metal
  evidence covered cold-boot sound, polkit, Bluetooth firmware and Wi-Fi network
  listing; Wi-Fi association and actual Bluetooth device pairing remained untested.

## 16.0-20261007 — 2026-10-07

Status: published snapshot release.
[Release notes and assets](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-16.0-20261007).

- Add the signed online `packages-16-amd64` repository so installed systems can
  receive Daemonarchy application updates between image releases.
- Retain the image's package repository as `Daemonarchy-ISO`, including driver
  modules tied to its kernel.
- Record migration from an older installation to the signed feed on bare metal;
  the exact ISO passed all 18 recorded installed-system checks.

## 16.0-20261002 — 2026-10-02

Status: published snapshot release.
[Release notes and assets](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-16.0-20261002).

- Add System > FreeBSD tools for boot environments, home snapshots/restoration,
  jails, bhyve virtual machines, DTrace and source-checkout development.
- Adapt AI-agent launchers to install their tools through FreeBSD packages or
  the Linux compatibility layer on first use.
- Repair sudo-rule locations, link `/bin/bash` to packaged Bash, remove a broken
  duplicate FreeBSD repository entry and fix the install progress counter.
- Add the QEMU installation harness and hacking guide; retain installed-system
  checks and bare-metal menu observations without claiming graphical VM login.

## 16.0-20261001-2 — 2026-10-02

Status: published corrective snapshot; the tag retains its October 1 identifier.
[Release notes and assets](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-16.0-20261001-2).

- Fix first login by configuring SDDM's user and full Omarchy session path; add
  the new account to `audio`.
- Always show network selection with Ethernet/Wi-Fi adapter states, DHCP,
  static addressing and hidden-network choices.
- Offer optional SSH, enable Avahi hostname discovery and preserve the chosen
  network configuration on the installed system.
- Add the install dashboard and retry failed package downloads. The package
  counter display bug was retained as a known issue for the next snapshot.
- The exact image passed unattended installation, reboot and recorded account,
  service and SDDM configuration checks. These were not graphical VM tests.

## 16.0-20261001 — 2026-10-01

Status: first published installer snapshot, subsequently superseded.
[Release notes and assets](https://github.com/jordanhubbard/daemonarchy/releases/tag/daemonarchy-16.0-20261001).

- Provide a UEFI amd64 live installer for Omarchy on FreeBSD 16.0-CURRENT, with
  keyboard/network/account configuration, whole-disk ZFS and optional GELI.
- Install from official packages plus bundled Omarchy and matching driver
  packages; add a bhyve unattended-install harness and patched Quickshell.
- **Known defects:** a fresh installed SDDM rejected passwords and audio group
  membership was missing. The next snapshot fixes these defects.
- Initial bhyve installation/boot checks and a separate bare-metal desktop
  observation did not qualify this exact ISO on physical hardware. BIOS,
  Secure Boot, NVIDIA and graphical VM login were not supported by this image.

## Initial development — 2026-09-30

Commit [`80879fa`](https://github.com/jordanhubbard/daemonarchy/commit/80879fa42a6012ac91b2946618128c9471eb91e3)
created the proof-of-concept installer, configurator, live overlay and bhyve
harness. Follow-up commits bundled patched Quickshell, enabled default NAT in
bhyve tests and rejected account names reserved by FreeBSD packages. There was
no separately published September 30 installer release.

## Supporting repository releases

These GitHub releases carry signed package/catalogue or optional-checkout data;
they are not additional installer versions. A published feed does not establish
that its corresponding installer has been released. Feed tags may be retained
while their assets are updated; use the catalogue and payload hashes for exact
artifact provenance.

| Published (UTC) | Tag | Purpose |
| --- | --- | --- |
| 2026-10-18 | [`packages-16-amd64-1.1.1`](https://github.com/jordanhubbard/daemonarchy/releases/tag/packages-16-amd64-1.1.1) | 510 signed application/dependency packages for OSVERSION `1600028`; all 515 asset names, sizes and digests verified, with native public-catalogue/root-download and wrong-key checks. This feed does not upgrade an older base/kernel. |
| 2026-10-17 | [`checkouts-16-bdcfeac3e1cb-f7d7ee897405-v1`](https://github.com/jordanhubbard/daemonarchy/releases/tag/checkouts-16-bdcfeac3e1cb-f7d7ee897405-v1) | 1.1.1 source `bdcfeac3e1cb` (`1600028`) and ports `f7d7ee897405`; signed-catalogue, install, materialization, integrity and wrong-key checks recorded before publication. |
| 2026-10-16 | [`packages-16-amd64-1.1.0-candidate`](https://github.com/jordanhubbard/daemonarchy/releases/tag/packages-16-amd64-1.1.0-candidate) | Versioned signed application feed for 1.1 candidate provenance. |
| 2026-10-16 | [`checkouts-16-3ceb5f150bc1-08a6370a019a-v1`](https://github.com/jordanhubbard/daemonarchy/releases/tag/checkouts-16-3ceb5f150bc1-08a6370a019a-v1) | October 12 source plus the combined final 1.1 ports baseline. |
| 2026-10-16 | [`checkouts-16-3ceb5f150bc1-28d8f145fbec-v1`](https://github.com/jordanhubbard/daemonarchy/releases/tag/checkouts-16-3ceb5f150bc1-28d8f145fbec-v1) | October 12 source plus an earlier preview ports baseline. |
| 2026-10-13 | [`checkouts-16-a52c50b4b7c2-6fb491f4c73a-v1`](https://github.com/jordanhubbard/daemonarchy/releases/tag/checkouts-16-a52c50b4b7c2-6fb491f4c73a-v1) | October 5 source plus the initial 1.1 development ports baseline. |
| 2026-10-07 | [`packages-16-amd64`](https://github.com/jordanhubbard/daemonarchy/releases/tag/packages-16-amd64) | Original signed application update repository; distinct from the versioned 1.1.1 feed. |

## Maintaining this history

Add concrete user-visible changes under the next unreleased version. At release,
record the actual publication date and exact tag, then replace pending statements
with links to completed evidence or explicit limitations. Keep draft, prerelease,
installer and supporting-feed states distinct. Inspect both the installer Git
history and the pinned desktop/compatibility/ports inputs; a version bump alone
is not a behavior change. Never convert an operator's publication authorization
or a component test into a claim that the final image or physical hardware passed.
