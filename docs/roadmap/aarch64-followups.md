# aarch64 follow-ups

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** pending; this is a running list that stays active while any line below remains

The merge gate is a fresh-root AMD64 farmd build plus GitGuardian (operator 2026-12-22). aarch64 verification trails and does not block merging. One line per PR merged on amd64 evidence only: "#NNNN name: aarch64 pending"; remove the line when the aarch64 build and smoke run pass.

**Status (2026-12-24):** the PR lines below were not re-verified against aarch64 runs. aarch64 world builds pass on the farm (runs 15 and 16 in [the farm record](farm-world-build-2026-12-23.md)), but that does not clear an individual line.

- #1010 aether 4.30.0: aarch64 pending (needs a FreeBSD arm64 npm cache asset, second sha256-pinned extra_archives entry)
- gap: py312-wheel skipped (needs flit_core)
- #1039 owe-lockfeed: aarch64 pending
- #1047 epiphany: aarch64 pending
- #1049 omacut: aarch64 pending
- #1055 docs headers: docs only, no aarch64 work
- farmd (#1012, #1048, #1054, #1056, #1058, #1062, #1063 and the farmd package PR): the full aarch64 suite `bazel test -c opt //system/farmd-cpp:all` on the Linux aarch64 host passed 18/18 on 2026-12-23 (api, attach, config_file, farm, farmctl, fleet_ui, integration, local_setup, make_shim, mdns, monitor, rollout, rootkind, runner, scheduler, tls, ui, update); those PRs are no longer pending. Not covered: the FreeBSD aarch64 VMs (the jail runner and root-kind tests run only as root on FreeBSD amd64).
- #1074 quickshell: aarch64 pending
- #1088 opus, speex, libexif, libxshmfence, openh264: aarch64 pending
- #1098 libXcomposite, libXdamage, libXi, libXrandr, libXScrnSaver, libXtst, nspr (native), nss: aarch64 pending
- validation tier B1 (tests/sys kern, pmc, netinet, cddl: build-only, manual-tagged): aarch64 pending
- validation tier B2 (rest of tests/sys, third_party/pjdfstest: build-only, manual-tagged): aarch64 pending
- validation tier B3 (tools/tools, #1117: build-only): aarch64 pending
- validation tier B4 (tools/regression, #1118: build-only): aarch64 pending
- validation tier B5 (tools/test, tests/include, tests/oclo, share/examples/tests, tools/diag, tools/bus_space, #1119: build-only): aarch64 pending
- ports batch 1 (lzo2, zip, giflib, jbigkit, mpfr, mpc, libksba, npth, pcre, check, gsed): aarch64 pending
- port_install PkgOutputInfo adapter, lzip reader, libidn2, gawk: aarch64 pending
- DTrace userspace tracing (USDT, then pid): [arm64-dtrace-userspace.md](arm64-dtrace-userspace.md)
