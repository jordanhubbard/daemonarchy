# aarch64 follow-ups

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** pending; this is a running list that stays active while any line below remains

The merge gate is a fresh-root AMD64 farmd build plus GitGuardian (operator 2026-12-22). aarch64 verification trails and does not block merging. One line per PR merged on amd64 evidence only: "#NNNN name: aarch64 pending"; remove the line when the aarch64 build and smoke run pass.

- #1002 tobi-try: aarch64 pending
- #1010 aether 4.30.0: aarch64 pending (needs a FreeBSD arm64 npm cache asset, second sha256-pinned extra_archives entry)
- #1004 py312-setuptools: aarch64 pending
- #1006 py312-docopt: aarch64 pending
- #1007 py312-pyyaml: aarch64 pending
- gap: py312-wheel skipped (needs flit_core)
- #1022 appstream and libadwaita: aarch64 pending
- #1023 tensaku: aarch64 pending
- #1026 libnotify, #1027 udiskie, #1028 polkit-qt-1 and bsdisks, #1030 harfbuzz/pango/at-spi2-core/gtk30 typelibs: aarch64 pending (libnotify, udiskie, bsdisks queued on the aarch64 VM)
- #1025 json-glib, gmp, nettle, p11-kit, iso-codes, gsettings-desktop-schemas: aarch64 pending
- #1032 gcr and libportal: aarch64 pending
- #1041 kbi_arm64 and if_brcmfmac (amd64 only) and sys/modules arm64 bulk build: aarch64 pending
- wifi-firmware-kmod (49 flavors, linux-firmware 20260410): data only, arch independent; aarch64 pending
- gpu-firmware-kmod (985 firmware modules, 183 flavors, drm-kmod-firmware 20260519) and kmod.bzl firmw_srcs: aarch64 pending
- #1039 owe-lockfeed: aarch64 pending
- #1047 epiphany: aarch64 pending
- #1049 omacut: aarch64 pending
- #1055 docs headers: docs only, no aarch64 work
- farmd (#1012, #1048, #1054, #1056, #1058, #1062, #1063 and the farmd package PR): the full aarch64 suite `bazel test -c opt //system/farmd-cpp:all` on the Linux aarch64 host passed 18/18 on 2026-12-23 (api, attach, config_file, farm, farmctl, fleet_ui, integration, local_setup, make_shim, mdns, monitor, rollout, rootkind, runner, scheduler, tls, ui, update); those PRs are no longer pending. Not covered: the FreeBSD aarch64 VMs (the jail runner and root-kind tests run only as root on FreeBSD amd64).
