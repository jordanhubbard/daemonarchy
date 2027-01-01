# Documentation index

Release status: this is unreleased Daemonarchy 1.7; these documents describe the finished system.

The root `README.md` describes **Daemonarchy 1.7 monorepo
development**. Start with `HACKING.md` for current
commands, `PROJECT.md` for goals and evidence boundaries, and
`ROADMAP.md` for work and release gates. The [Daemonarchy Handbook](handbook/README.md)
describes the system.

## Monorepo development

- [Daemonarchy Handbook: building, the farm, packages and adding components](handbook/README.md)
- [Building one component with Bazel](build-with-bazel.md)
- [Release manifest builds, reports and resume](release-builds.md)
- [Using the farm](farm-usage.md), [shared task pool](farm-pool.md) and [shared build cache](shared-build-cache.md)
- [Source shards](source-shards.md), [source views](install-sources.md) and [`make` / `pkg` shims](make-pkg-shims.md)
- [Current product architecture and evidence boundaries](architecture/design-traceability.md)
- [Active queue](roadmap/active-work.md) and [release gates](roadmap/release-1.7.0.md)

## Development plans and implementation records

The guides above describe `main`. Earlier multi-repository build and release
procedures stay on `release/1.6.x`. Dated records below retain the scope of the
results they document; they are not the development workflow for this branch.
Published release identity is retained separately in
[`release/current.json`](../release/current.json).

- [1.7 plan: Bazel, Nix and Docker, and a departure from FreeBSD](roadmap/release-1.7.0.md)
- [Monorepo unification: import decisions and retained implementation record (MONO-001)](roadmap/monorepo-unification-plan.md)
- [1.7 plan: super-source tree and NixOS-style lockfiles — retiring the `src` vs. `ports` pipeline split (MONO-001)](roadmap/monorepo-supersource-architecture.md)
- [1.7 plan: Linux ABI compatibility specification (Linux 6.12 LTS, `amd64` and `aarch64`)](roadmap/linux-abi-spec.md)
- [Source-built kernel to MacBook desktop: build and physical boot gates](roadmap/kernel-desktop-boot.md)
- [Linux T2 compatibility: native PCI/ALSA work and remaining hardware gates](roadmap/t2-linux-compatibility.md)
- [Linux driver installation priorities from the physical hardware inventory](roadmap/linux-driver-installation-inventory.md)
- [Literate AI 1.6.0 controller runtime and reviewed lifecycle rebind](roadmap/literate-ai-1.6-upgrade.md)
- [1.7 plan: Linux device driver loader and KBI specification (`//pkgs/kernel/linuxdrv`)](roadmap/linux-driver-loader-spec.md)
- [1.7 plan: shared build caches (CACHE-001)](roadmap/shared-caches.md)
- [1.7 plan: Nix, what upstream already has](roadmap/nix-gap-analysis.md)
- [1.7 plan: Nix in a FreeBSD jail, a first amd64 trial (partial)](roadmap/nix-freebsd-trial-20261217.md)
- [1.7 plan: the pkg shim contract for Nix](roadmap/pkg-shim-contract.md)
- [Monorepo `make` and `pkg` shims over Bazel and Nix](make-pkg-shims.md)
- [1.7 plan: peer-to-peer package caches, a design](roadmap/package-cache-design.md)
- [1.7 plan: the installer's Nix backend (package sets, layout, generations)](roadmap/nix-installer.md)
- [1.7 plan: remote signing with keys off the build hosts, a design](roadmap/remote-signing-design.md)
- [1.7 plan: release engineering on Bazel and Nix, and incremental builds](roadmap/releng-bazel-nix-plan.md)
- [1.7 plan: Docker and the Linuxulator, a gap analysis](roadmap/docker-gap-analysis.md)
- [5BSD evaluation for 1.7 (draft)](roadmap/5bsd-evaluation.md)
- [Linux emulation: 5BSD compared with Daemonarchy](roadmap/linux-emulation-5bsd-comparison.md)
- [Literate AI 1.6.0 controller adoption](roadmap/literate-ai-1.6-upgrade.md)
- [1.7 plan: arm64 port baseline of a real Raspberry Pi 5 and the gap to the monorepo](roadmap/arm64-port-status-20261227.md)
- [Build environment policy: what comes from the monorepo, what from the host (2026-12-28)](roadmap/build-environment-policy-20261228.md)
- [Chromium for the desktop profile: dependency and build plan](roadmap/chromium-plan.md)
- [CodeGraph index for developers and agents (tooling)](roadmap/codegraph-index.md)
- [Build tools of `upstream_build` are monorepo packages (2026-12-26)](roadmap/hermetic-build-tools.md)
- [1.7 plan: installer medium (amd64 UEFI)](roadmap/installer-media.md)
- [Porting the rest of the 1.6.x installer to 1.7: inventory, dispositions and work slices](roadmap/installer-port-inventory-20261227.md)
- [1.7 plan: hardware trial matrix (the 1.6.1 trials and 1.7 status)](roadmap/release-1.7-hardware-trial-matrix.md)
- [1.7 plan: x86 GPIO pin interrupts (`gpio_intr`, ACPI `GpioInt`, `amdgpio`, and Intel follow-on)](roadmap/x86-gpio-interrupts.md)
- [Release provenance audit: are `base` and `desktop` built from monorepo sources on the farm? (2026-12-26)](roadmap/release-provenance-audit-20261226.md)
- [Release toolchain: what is built by the worker's compiler (stage 0), and what is not (2026-12-27)](roadmap/release-toolchain-stage0-20261227.md)
- [Apple T2 Linux driver: hardware trial results, 2026-12-27](roadmap/t2-hardware-trials-20261227.md)
- [Top-level audit: which trees are 1.6-only (MONO-001)](roadmap/toplevel-audit.md)
- [Validation tier import: conventions for the test-only components (MONO-001)](roadmap/validation-tier-import.md)

- Licenses of the components in this repository: see `licenses/README.md` at the repository root
- [Application note: MacBook Pro 16-inch (2019)](application-note-macbookpro16-1.md)
- [Application note: NVIDIA RTX Spark laptop (aarch64)](application-note-rtx-spark.md)
- [MacBookPro16,1 physical acceptance for 1.3.1](testing-macbookpro16-1-1.3.1.md)
- [Product architecture and acceptance traceability](architecture/design-traceability.md)
- [Enterprise Wi-Fi](enterprise-wifi.md)
- [FreeBSD application and menu policy](freebsd-application-policy.md)
- [Getting started with Daemonarchy](getting-started.md)
- [Presentations: user and engineering slide decks for 1.5.x](presentations/README.md)
- [Newcomer tutorial: course source, narration script and evidence](tutorial/README.md)
- [Hardware quirks](hardware-quirks.md)
- [GPU report: which GPU the desktop uses](gpu-report.md)
- [Login trace: timing from the login screen to a usable desktop](login-trace.md)
- [Post-mortem: the 1.4.0 image stopped installing (tigervnc-viewer)](post-mortem-1.4.0-tigervnc.md)
- [Optional ports and system source: space estimate](optional-source-sizing.md)
- [EFI loader cannot find loader.lua](repair-efi-root.md)
- [Installation logs and the rescue console](rescue-console.md)
- [Active work](roadmap/active-work.md)
- [Historical 1.3.2 network debugging plan](roadmap/release-1.3.2.md)
- [1.4.0 plan: Literate AI cross-repository build and release orchestration](roadmap/release-1.4.0.md)
- [1.4.1 plan: measured faster installation and deferred exact-image checks](roadmap/release-1.4.1.md)
- [1.5.0 plan (opened as 1.4.2): re-scoped to evidenced work](roadmap/release-1.5.0.md)
- [1.5.1 plan: network upgrades, forkability and the framework-executed goals deferred from 1.5.0](roadmap/release-1.5.1.md)
- [Earlier 1.3.1 diagnostics scope and preflight evidence](roadmap/release-1.3.1.md)
- [Owned FreeBSD source builds](source-builds.md)
- [Remote build worker (historical 1.4 plan and implementation status)](remote-worker.md)
- [Complete FreeBSD source and ports Component coverage](roadmap/freebsd-components.md)
- [Native Component execution and build performance](roadmap/build-performance.md)
- [Parallel native workspace and executor selection](roadmap/native-workspace.md)
- [Manual Secure Boot certificate enrollment](secure-boot.md)

- [Unpublished 1.2.0 plan and worker model](roadmap/release-1.2.0.md)


- [NetGDB peer-close patch for human review](contributions/netgdb-peer-close.md)

- [1.4 install screen demos](demos/installer-visuals/README.md)

## 1.7 user guides

Task-oriented guides for the user-facing features of Daemonarchy 1.7. The design records are under [roadmap/](roadmap/active-work.md).

- [Using the build farm: farmd, farmctl and farmctl fanout](farm-usage.md)
- [Fleet runners as data: static, on-demand and cloud runners](fleet-runners.md)
- [Release builds on your farm: world, all ports and the release gate](release-builds.md)
- [Building with Bazel in the monorepo](build-with-bazel.md)
- [Using the shared build cache](shared-build-cache.md)
- [The fleet web page and farm metrics](fleet-ui-and-metrics.md)
- [Source shards: distributing the tree to workers](source-shards.md)
- [Installing the sources: the "Install daemonarchy sources" dialog and the views](install-sources.md)
- [Unattended install answers (`daemonarchy-install.conf`)](installer-answers.md)
- [The `make` and `pkg` shims](make-pkg-shims.md) and [the remote build worker](remote-worker.md) (historical 1.4 design, retired from main; superseded by farmd)

## 1.6.x-era tooling records

These describe the pre-monorepo 1.6.x system; the scripts they name exist only on the 1.6 release branches. Each carries a status line.

- [Pinned package dependency graphs](package-dag.md)
- [Native package resolution checks](native-package-plan.md)
- [Signed catalogue and package payload checks](signed-package-snapshot.md)
- [Installer reference: unattended installs, optional checkouts, CUDA and cudalab](installer-reference.md)
- [Hardware trace stick: reset-surviving boot trace](boottrace.md)
- [Installer remote agent debug mode](remote-agent-debug.md)
- [aarch64 inventory and VMware worker bring-up (ARCH-001)](aarch64.md)
- [Disposable QEMU worker ownership](native-qemu-worker.md)
- [Measured installer progress](installer-progress.md)
- [Package reuse provenance inventory](package-reuse-inventory.md)
- [Release measurement and pending QA drivers](release-measurements.md)
- [Verified package retention and iterative installer cache](verified-artifact-cache.md)
- [Cross-repository retained input graph](release-input-graph.md)

## Historical records

- [Published artifact notes](release-1.6.2.md), matching the retained published release record

Release notes, test records and mastering notes for 1.1 to 1.6. They are kept as written; each carries a `Status: historical` line and must not be rewritten.

- [Daemonarchy 1.5.1 release notes](release-1.5.1.md)
- [Daemonarchy 1.5.0 release notes](release-1.5.0.md)
- [Daemonarchy 1.3.1 release notes and evidence](release-1.3.1.md)
- [1.3.1 package repository key rotation](package-repository-key-rotation-1.3.1.md)
- [Mastering a release image: resumable steps](mastering-1.4.1.md)
- [Mastering notes for 1.5.0: the re-roll sequence and the build VM](mastering-1.5.0.md)
- [ADOPT-002 and SRC-001 native adoption steps for the operator](native-adoption-steps.md)
- [1.4 live5 unsigned release candidate and hwtrace dev6, October 28](testing-1.4-live5-20261028.md)
- [1.4 live7 unsigned acceptance candidate, October 29](testing-1.4-live7-20261029.md)
- [1.4 live8 and live9 unsigned acceptance candidates, October 29](testing-1.4-live8-live9-20261029.md)
- [Lua-repaired live4: exact TUI/live-mode boot checks](testing-1.4-live4-lua4-20261028.md)
- [Hardware trace stick: QEMU/OVMF checks, October 27](testing-1.4-boottrace-20261027.md)
- [Hardware trace stick: raw-block writes, self-report and ring, October 27](testing-1.4-hwtrace-rawblock-20261027.md)
- [MSI capture candidate dev5: exact USB VM evidence](testing-msi-dev5-20261027.md)
- [MSI capture candidate dev7: legacy VGA probe skip](testing-msi-dev7-20261028.md)
- [MSI capture candidate dev8: no legacy VGA probe on UEFI boots](testing-msi-dev8-20261028.md)
- [MSI capture candidate dev10: AT RTC left alone on a UEFI port conflict](testing-msi-dev10-20261028.md)
- [Hardware trace image with the network hand-over: QEMU record, October 31](testing-1.5-trace-mvp-20261031.md)
- [1.4.0 test record](testing-1.4.0.md)
- [Daemonarchy 1.1.0 release notes (historical)](release-1.1.0.md)
- [1.1.1-to-1.3.1 application package reuse inventory](evidence/release-1.3.1-package-reuse-inventory.md)
- [Remote build worker: hosted tests and sample workloads, October 28](testing-remote-worker-20261028.md)
- [1.1 BIOS development checks](testing-1.1-bios.md)
- [Bluetooth audio development checks](testing-1.1-bluetooth-audio.md)
- [Final 1.1 image qualification](testing-1.1-final-image.md)
- [Physical hardware observations](testing-1.1-hardware-observations.md)
- [Private headless rescue checks, 2026-10-15](testing-1.1-headless-rescue.md)
- [1.1 live image size qualification](testing-1.1-image-budget.md)
- [1.1 shallow checkout and driver development checks](testing-1.1-live-checkouts.md)
- [Native desktop application checks, 2026-10-15](testing-1.1-native-apps.md)
- [Testing the 1.1 partition installer](testing-1.1-partitions.md)
- [1.1 source and ports refresh preparation](testing-1.1-refresh.md)
- [Remote agent debug preview checks](testing-1.1-remote-debug.md)
- [Secure Boot development and production evidence](testing-1.1-secureboot.md)
- [Preliminary 1.0.1 upgrade and rollback checks](testing-1.1-upgrade.md)
- [Hyprland in QEMU: VirtIO DRM development checks](testing-1.1-vm-graphics.md)
- [LIVE-001 live desktop preview: native build and bhyve cases, October 26](testing-1.4-live-desktop-20261026.md)
- [LIVE-001 live desktop under QEMU/VirGL: desktop, fallback, network parity and graphical install, October 27](testing-1.4-live-desktop-virgl-20261027.md)
- [1.4 live4 development candidate (own-source kernel and loader) and hwtrace dev3, October 27](testing-1.4-live4-20261027.md)
- [Daemonarchy 1.1.1 refresh](testing-1.1.1.md)
- [MacBookPro16,1 first-boot investigation](testing-macbookpro16-1.md)
- [MacBook installer fatal NVMe investigation, October 22](testing-macbookpro16-1-installer-20261022.md)
- [Private MacBook Wi-Fi and EFI timer preview images, October 22](testing-macbookpro16-1-wifi-preview-20261022.md)
- [MacBook signed firmware handoff candidate, October 23](testing-macbookpro16-1-firmware-handoff-20261023.md)
- [MacBook physical S3 suspend and resume trial, October 24](testing-macbookpro16-1-s3-20261024.md)
- [MacBook Apple T2 NVMe fatal status: root cause and driver fix, October 26](testing-macbookpro16-1-nvme-20261026.md)
- [1.2 loader test ISO and qualification](testing-1.2-test-iso.md)
- [1.4 development: network-debug native rerun, October 26](testing-1.4-network-debug-20261026.md)
- [Preserved managed workspaces archive (nested source checkout, 2026-12-27)](history/managed-workspaces/sparky-20261227--nested-src/README.md)
