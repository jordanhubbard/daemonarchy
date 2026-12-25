# 1.7: Bazel, Nix and Docker, and a departure from FreeBSD

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** pending. Nothing here is done until a 1.7 release record names the exact images and their results.

**Decision (operator, 2026-12-16).** 1.7 is a major departure. It is no longer compatible with
FreeBSD. **The 1.6 series is the last FreeBSD-derived branch:** maintenance releases of 1.6 stay
on `release/1.6.1` and its successors, and 1.7 work does not need to preserve FreeBSD compatibility.

**Kernel (operator, 2026-12-16).** 1.7 keeps the FreeBSD kernel. "No longer compatible with FreeBSD" means
dropping FreeBSD ABI, ports and `pkg` compatibility; jails, `rctl`, `cpuset`, the MAC Framework and the
Linuxulator remain the interfaces NIX-002, DOCKER-001 and the src and ports builds are designed against. This
settles the identity question below for the kernel; the userland and the README's "Is it still FreeBSD?" text are
still open.

**Kernel scope (operator, 2026-12-17).** "Keep the FreeBSD kernel" does not mean an unmodified one. Substantial
kernel modifications are expected, for security and for interoperability with Linux drivers (required for VideoCore
support and other Linux compatibility at the driver layer). 1.7 also wants full Linux ABI compatibility for
binaries: the Linuxulator is to be completed far enough to run all popular Linux Docker container images
natively and to load Linux kernel drivers. This is a goal, not a measured state; the survey of what the Linuxulator
lacks today is in [the Docker gap analysis](docker-gap-analysis.md).

## Release gates (operator, 2026-12-24)

Release engineering is manifest driven, with three manifests: `base` and `desktop` are **release blockers**: 1.7.0 does not ship until both build on every ABI; `everything` (the superset of both plus every buildable package of `pkgs/` that is not pruned, `profiles/everything.manifest.json`) runs in the background as validation that everything works before 1.7 ships, and is advisory: its failures are fixed and reported but do not block. `farmctl build release` builds base and desktop and, behind them at a lower priority, everything, and reports the gate of each; see [release builds](../release-builds.md).

## Status on main (2026-12-24)

Written from `main` at `1a2c43397e` (#1157), the farm record in [farm-world-build-2026-12-23.md](farm-world-build-2026-12-23.md) and the PR list. Nothing here is a release claim: no 1.7 image exists.

| Goal | State on main | Evidence |
| --- | --- | --- |
| BAZEL-001 / RELENG-170 | The world builds under Bazel. Farm world builds through `farmctl fanout` passed 36 of 36 chunks (2,592 targets) on both ABIs on seven workers (runs 15 and 16, commits `9fc65ccde7a6` and `6bbbf8a48a8b`), with farmd restarts, stopped-farmd failovers and a farmd rollout to 1.7.15 during the build. amd64 took 518 and 547 s, aarch64 742 and 734 s. | [farm record](farm-world-build-2026-12-23.md), [measurements](build-performance-1.7-measurements.md) |
| NIX-001 / NIX-003 | `build/nix` packages Bazel outputs as Nix packages. Every generated port has a `nix_pkg` target: 130 of 130 built on aarch64 and 129 of 130 on amd64 (`libshout` fails on amd64). `pkg(8)` is a thin C++ shim over dnix (`pkgs/core/shims`; the sh+awk+nix-env prototype `overlay-1.7/usr/sbin/pkg` was removed in #1157). | [farm record](farm-world-build-2026-12-23.md), [pkg shim contract](pkg-shim-contract.md), #1157 |
| Shims | `make` and `pkg` shims and `mkviews` are C++ (`tools/mkviews`, `pkgs/core/shims`); `mkviews.lua`, the 1.4-era sh+jq `tools/worker` daemon and `scripts/gen-pkg-names.py` were retired in #1157. `/usr/src` and `/usr/ports` are views of the monorepo at `/opt/daemonarchy` (#1132). | [usr-src-ports-views](usr-src-ports-views.md) |
| Farm | farmd (C++, `system/farmd-cpp`, `pkgs/core/farmd`) is a mesh with gossip membership, a replicated job ledger and takeover (#1128); source is distributed as content-addressed shards that the mesh announces and farmd serves (#1139, #1156). The sh+jq worker is gone. | [farm-mesh](farm-mesh.md), [farm-service](farm-service.md) |
| MONO-001 | src and ports are merged into `daemonarchy`; ports are converted by `tools/portgen`. Chromium 154 as a reference component is in review (PR #1151, open; #1150 was closed). The count of ports converted is not restated here: see [ports-generator](ports-generator.md). | #1131, #1151 |
| CACHE-001 | Shared Bazel cache is S3-backed with bazel-remote in front (farm record); farmd announces over mDNS (#924). A mDNS-discovered peer-to-peer package cache for end users: not evidenced here. | [shared-caches](shared-caches.md) |
| DOCKER-001 | farmd has cgroup v2 and jail runners (#918). A Linuxulator patch with Docker and Alpine smoke receipts was added on 2026-12-20 (`kernel/linuxabi`, `tools/linuxabi/run-docker-smoke.sh`); whether it is applied to the shipped kernel, and whether Docker is installed by default, is unknown. | [linux-abi-spec](linux-abi-spec.md) |
| Installer media | **Not built.** No 1.7 ISO or image has been produced; distribution sets come from `//:world` (#1099) and the installer dialog for sources exists (#1132). Fixing ISO and installer gaps for x86 and Raspberry Pi 5 test machines is queued after the base and desktop builds are green. | [active queue](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd) |
| Signing off the build hosts | Designed ([remote-signing-design](remote-signing-design.md)); `pkgs/sysutils/signond` exists. Whether it is the implementation of that design, and any signed 1.7 artifact, is unknown. | |
| aarch64 | Trails x86: the merge gate is the amd64 farm build ([aarch64-followups](aarch64-followups.md)). aarch64 world builds pass on the farm (runs above). | |

Unknown or open: the 1.7 identity of the userland and README text, the 1.6 to 1.7 upgrade path, any installer media, and the state of the LITAI-152 retained-project work (its draft directory `tools/retained-draft/` is no longer in the tree).

## Goals

Each goal has a stable ID in [the active queue](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd).

1. **LITAI-152: Literate AI 1.5.2 everywhere.** Every Daemonarchy repository upgrades to the latest
   [literate-ai](https://github.com/jordanhubbard/literate-ai), 1.5.2.
2. **BAZEL-001: a complete migration to Bazel.**
   - Every build script and test harness is ported entirely to Bazel.
   - The existing Makefiles and the batch build infrastructure become native Bazel builds: poudriere
     for ports, and `make` for src (`buildworld`, `buildkernel` and the release targets).
   - Builds use the Bazel cache, and Bazel best practices throughout (hermetic toolchains, remote
     and disk caches, fine-grained targets).
   - All `make`-based scripts and build machinery are deleted. This is a complete migration, not a
     wrapper around the old builds.
   - **Native, not wrapped (operator, 2026-12-17).** The goal is native Bazel rules and Bazel files
     (BUILD and `.bzl`) for every component of src and ports. Running the existing `make` or poudriere
     builds from inside a Bazel action does not meet it and is not counted.
3. **NIX-001: Nix package management.**
   - All package management moves to Nix.
   - The Nix package management tools are added to the src repository in place of the existing
     `pkg` tools.
   - `pkg` becomes a set of simple shim wrappers on top of Nix packages.
4. **NIX-002: Nix and jails.** Nix is integrated fully with jails on Daemonarchy.
5. **NIX-003: everything is a Nix package.** All components are Nix packages.
6. **DOCKER-001: Docker on Daemonarchy** (a [survey of what exists](docker-gap-analysis.md): the Linuxulator has no cgroup support and there is no engine package).
   - Linux cgroups support is added to the Linux emulator (the Linuxulator).
   - The native `docker` command and the Docker infrastructure are ported.
   - Docker is installed by default, from its own package.
7. **RELENG-170: release engineering on Bazel and Nix.** The release-building infrastructure becomes
   entirely Bazel- and Nix-based.
8. **BUILD-002: incremental builds are first class.** A change rebuilds only what depends on it, from
   source to image.
9. **CACHE-001: package caches are first class.** Package cache services are a first-class part of
   the system. They advertise and discover each other with mDNS on the local network, for
   peer-to-peer caching of package content.
10. **5BSD-001: evaluate 5BSD.** A thorough investigation of [5BSD](https://github.com/5BSD), its security work and its SDK.
    The result is a recommendation on integrating them into Daemonarchy 1.7.
11. **MONO-001: unified modular monorepo.** Merge `src` and `ports` completely into `daemonarchy` as one Bazel + Nix + Literate AI package system with no base-vs-ports distinction; see [the monorepo unification plan](monorepo-unification-plan.md).

## Bazel bootstrap (BAZEL-001, started)

The product repository has a `MODULE.bazel` and 92 Bazel test targets under `//tests`: the CI workflow's tests that pass
natively on sparky, the Raspberry Pi loader and rescue tests, and 58 more found by running the tests that look safe in a throwaway
copy with no network and a `sudo` that always refuses. Each runs from the runfiles
root with the repository's files at their repository paths. This is the pattern for the rest: 33 more tests (18 that touch devices, mounts or privileges, or failed when run in
isolation; 15 that need FreeBSD, `pkg`, `literate_ai`, git history, a removable disk or a network, or fail for reasons
still to be looked at), the 137 shell and 251 Python build
scripts here, and the src and ports builds. No `make` or shell machinery is deleted.

```console
~/.local/bin/bazel-9.3.3 --output_user_root=$HOME/.local/share/fleet-migration/puck-volume/bazel-output-9 \
  test //tests:all \
  --disk_cache=$HOME/.local/share/fleet-migration/puck-volume/bazel-disk-cache-9 --test_output=errors
```

- **Targets** are the test file name with `-` and `.` written as `_` (`//tests:clock_floor_sh` runs
  `tests/clock-floor.sh`). `live-image-runtime.sh` needs FreeBSD and is not ported.
- **Inputs are per test.** `tests/inputs.bzl` lists the tracked files each test reads (1 to 299 files), traced with
  `strace` by `scripts/bazel-test-inputs.lua`; regenerate it when a test starts reading a new file. Editing one
  installer file reran 1 of 34 tests (measured before the extra 37 were added). A test that needs a file it never
  opens (for example to count a directory) fails under Bazel and takes `extra_data`.
- **Exceptions.** `boottrace_tools_py` is tagged `no-sandbox` (`pwsh` exits 46 inside the Bazel sandbox);
  `installer_progress_py` is `large` and `exclusive` (about two minutes of tmux on the shared tmux server, which
  breaks when it runs beside itself). `installer-firmware-download-progress.sh` was flaky (about half of plain native runs
  failed: it sampled a log on a 2-second cycle while its fake downloader wrote every second); it now holds each line
  for longer than one sample and passed 12 of 12 native and 8 of 8 sandboxed runs.
- **Bazel version.** `.bazelversion` pins Bazel 9.3.3 and `MODULE.bazel` (bzlmod) takes `rules_shell` 0.10.0 from the
  Bazel Central Registry, which Bazel 9 needs for `sh_test`. Bazel 9.3.3 is installed on sparky as
  `~/.local/bin/bazel-9.3.3` (the aarch64 release binary, checked against the published SHA-256); the Debian
  `/usr/bin/bazel` wrapper reads `.bazelversion` and cannot run it, so call the pinned binary by path.
- **Checked** on sparky: all 92 pass on Bazel 9.3.3 with only their own inputs, and three uncached runs of each found no other flake, the first target fails when its input is
  deliberately broken, an unchanged rerun is fully cached, and `inputs.bzl` regenerates identically.
- **Scale** (tracked files, 2026-12-16): `daemonarchy` 137 shell and 251 Python; `daemonarchy-src` 4,904 make files
  and 2,742 shell; `daemonarchy-ports` 35,842 make files, 525 shell and 1,775 Python; `omarchy` 801 shell.
- **Native FreeBSD run** (msibsd.local, amd64, 2026-12-17): the pkg `bazel9` is 9.3.3, the version pinned here, and runs there.
  The same 92 targets gave 84 pass and 8 fail on the first complete run, after setting `JAVA_HOME` (without it Bazel's local JDK rule
  globs all of `/usr/local` and fails to load) and a `--test_env=PATH` that includes `/usr/local/bin` and `/sbin`. After the fixes below and
  installing `lua54` (exposed as `lua5.4` and `luac`) and the fixes below, the last full uncached run gives **90 of 92**. Fixed: GNU-isms in the tests
  (`stat -c`, `sed -i '$d'`, a string comparison against BSD `wc -l` output, which is space-padded); `rescue-console.sh`, which depended on the
  host having a `daemonarchy-graphics` rc script (the path is now a variable the test pins); and `lua-extensions.py`, whose launcher read a real
  `/tmp/daemonarchy-games.preempt` that was on the host (the test now points it at a nonexistent path; the file did not reappear during the run,
  so the suite does not create it). Still failing: `qemu_worker_py` (QEMU is not installed on the host) and `installer_progress_py`, which
  timed out at 900 s in that run although it passed in two earlier native runs (it takes about two minutes on Linux); the cause is narrowed but not found: run alone, it hangs in
  `test_vt_console_redraws_while_the_session_exists` (the other 61 tests in the file pass), where the installer's redraw loop never issues
  `tmux refresh-client`, although the same `sleep`/`wait` loop works in a plain bash script on that host.
  This is a host-environment result, not a hermetic one: the tests use the host's tools.

- **First native src rules** (2026-12-17/18): [daemonarchy-src #162](https://github.com/jordanhubbard/daemonarchy-src/pull/162) adds
  `MODULE.bazel` (`rules_cc`), `.bazelversion` 9.3.3 and `BUILD.bazel` files with `cc_binary` for `bin/echo`, `bin/cat` and `bin/pwd`.
  They build and run on msibsd.local (FreeBSD 16.0-CURRENT amd64) with no `make`, and matched the system binaries on eight
  output comparisons (`echo -n/-e`, `cat -n/-b/-s -v -e`, `pwd`, `pwd -P`). Findings: (1) the default C++-flavoured link adds
  `libc++` and `libcxxrt` where the base utilities link only `libc` and `libsys`; a `-default_link_libs` feature did not change it,
  so a dedicated FreeBSD C toolchain definition (compiler, `bsd.prog.mk` flags, PIE, hardening, link line) is the next piece of
  work, and every component rule will depend on it; (2) the build uses the host's compiler, headers and libc, so it is not hermetic;
  (3) the components' `tests/` directories (atf, kyua) are not ported; (4) this proves one rule per program by hand, not the "every
  component" goal: 4,904 make files in `daemonarchy-src` still need rules, so generating them from the Makefiles' data is the
  likely route and has not been tried; (5) the local `daemonarchy-src` checkout on sparky is too slow for ordinary git commands
  (a `git branch -D` ran over six minutes), so the change was committed through the GitHub API; use a fresh shallow or sparse clone.
- **FreeBSD C toolchain** ([daemonarchy-src #163](https://github.com/jordanhubbard/daemonarchy-src/pull/163)): `toolchain/` holds a
  `cc_toolchain` that drives the host clang as C compiler and linker with `bsd.prog.mk`-style flags (`-O2`, stack protector, PIE,
  relro, now) and no C++ runtime, registered in `MODULE.bazel`. With it `bin/echo`, `bin/cat` and `bin/pwd` link only `libc` and
  `libsys` like the system binaries, are PIE with `BIND_NOW`, and matched the system programs on seven output comparisons.
  This closes finding (1) above. Still open: it is amd64 only (aarch64 is a copy with the CPU constraint changed), the compiler is
  still the host's, C++ components need their own toolchain, and no program with a library dependency (for example `libutil` or
  `libcrypt`) or generated source has been tried; that is the next test of the approach.
- **A program with a library and an option knob** ([daemonarchy-src #164](https://github.com/jordanhubbard/daemonarchy-src/pull/164),
  [#165](https://github.com/jordanhubbard/daemonarchy-src/pull/165)): `bin/ls` (several sources, `LIBADD=util`, and the `MK_LS_COLORS`
  option that adds `-DCOLORLS` and `termcapw`) builds natively. The option is a Bazel flag, `//config:mk_ls_colors` (`bazel_skylib`
  `bool_flag`, default on as in `bsd.own.mk`): on, it links `libutil` and `libtinfow` exactly as the system `ls` does and matched it on
  28 output comparisons; `--//config:mk_ls_colors=false` drops `libtinfow` and colour output. `lib/libutil` then builds from its own
  source as a `cc_library` (34 sources, plus `pw_scan.c` from `lib/libc/gen`), and `ls` links that instead of the host `-lutil`;
  it matched the system `ls` on 27 comparisons, and `libutil` is gone from its shared-library list. Still missing for libraries: a
  shared build with `SHLIB_MAJOR` and the `Symbol.map` version script (generated from `lib/libc/Versions.def`), header and man-page
  installation (`INCS`, `MAN`, `MLINKS`), and libc and the system headers themselves, which are still the host's.
- **The same rules build natively on aarch64** ([daemonarchy-src #166](https://github.com/jordanhubbard/daemonarchy-src/pull/166)).
  The C toolchain is now registered once per CPU (x86_64 and aarch64) from one config. On a FreeBSD 16.0-CURRENT arm64 worker with
  locally built Bazel 9.3.3, `//bin/echo //bin/cat //bin/pwd //bin/ls` (with the source-built libutil) build in 60 s, are PIE with
  BIND_NOW, and match the system binaries on 18 comparisons with no differences. No C++ toolchain, shared-library rules or
  header and man installation yet.
- **A shared library with a symbol version map** ([daemonarchy-src #167](https://github.com/jordanhubbard/daemonarchy-src/pull/167)).
  `//lib/libutil:libutil.so.10` links from the source-built objects (`-fPIC`, `alwayslink`), takes its soname from `SHLIB_MAJOR`, and gets
  a version map generated from `Symbol.map` and `libc/Versions.def` by the recipe in `share/mk/bsd.symver.mk`. On amd64 it exports the
  same 125 versioned symbols as the system `libutil.so.10`, with the same soname and NEEDED, and the same on the aarch64 worker. PIC is now a toolchain feature
  ([daemonarchy-src #169](https://github.com/jordanhubbard/daemonarchy-src/pull/169): `supports_pic` and `pic`, and `-pie` on executable links only), with the
  same result on both architectures. Still open: installing the `.so` symlink and headers.
- **Bazel emits a Nix package (first step of NIX-001 and RELENG-170)** ([daemonarchy-src #168](https://github.com/jordanhubbard/daemonarchy-src/pull/168)).
  The `nix_package` rule in `//nix:defs.bzl` stages Bazel-built files beside a generated `default.nix` (template `nix/default.nix.tpl`, target
  system a rule attribute). On `msibsd.local`, with the upstream Nix 2.37.0 from [the trial](nix-freebsd-trial-20261217.md), `nix-build --option
  sandbox true` built the `echo` package in a jail: the output has the same SHA-256 as the Bazel `echo`, runs from the store, passes `nix store verify`,
  and no jail was left. **Not hermetic yet:** the builder is the host's static `/rescue/sh`, imported as an unhashed seed, and only a static-tool
  install step runs in the jail. Still open: dependency closures between packages (libraries, the loader), generating the rules for many
  components, aarch64, a signed-free binary cache, and the `pkg` shim.
- **Incremental rebuilds, first measurement (BUILD-002).** On `msibsd.local`, with the six native targets built (`echo`, `cat`, `pwd`, `ls`,
  `libutil.so.10`, `echo_nix`), `bazel build -s` listed the actions that ran after one edit. A comment appended to `lib/libutil/pidfile.c` re-ran
  one compile and stopped there, because the object file was identical. A new global in the same file re-ran the compile, the libutil archive
  link, `ls` and `libutil.so.10`. A new global in `bin/cat/cat.c` re-ran the compile and link of `cat` only. `echo`, `pwd` and `echo_nix` did not
  rebuild, and an unchanged tree ran no actions. This is the component level only: kernel, world and image targets that would show source-to-image
  incrementality do not exist yet. No remote cache was in use for this run.
- **The Bazel-built package moves between two Nix stores (2026-12-18, by hand).** `nix copy --to file:///...` on `msibsd.local` wrote the `echo` package as a
  binary cache (`narinfo`, `nix-cache-info` and an xz NAR, no signatures). On `freebsd.local`, a root `nix copy --from file:///... --to <separate store>
  --no-check-sigs` registered it; `nix store verify --no-trust` passed, `path-info` listed it, and `bin/echo` had the same SHA-256 as the Bazel binary and ran.
  This fills the registration gap noted above for one path with no references. Still open: signed `narinfo` (signing stays a final release step, keys not on
  hosts), closures with references, and an HTTP substituter. The imported path was left in the trial store `~/nixroot` on `freebsd.local`.
- **Fifteen more `bin/` programs** ([daemonarchy-src #170](https://github.com/jordanhubbard/daemonarchy-src/pull/170); the title says 14, the change adds 15).
  `sleep`, `hostname`, `domainname`, `mkdir`, `rmdir`, `rm`, `ln`, `kill`, `sync`, `realpath`, `chmod`, `uuidgen`, `nproc` and `timeout` (one source file each) and
  `date` (two) are native `cc_binary` rules with sources taken from `make -V SRCS`. All build on amd64 in one run (85 actions), are PIE with BIND_NOW, and matched the
  system binaries in 16 comparisons (output, exit status, file operations, signals); one comparison differed only because of my test harness (a parent directory's
  link count and a temporary path in a message). The same 15 built on the aarch64 worker (92 actions) and gave the same 16 comparisons, with the same one harness artifact. `expr` followed ([daemonarchy-src #171](https://github.com/jordanhubbard/daemonarchy-src/pull/171)): its source is generated from `expr.y`, so the BUILD file has a
  `genrule` that runs yacc as the `.y.c` suffix rule in `share/mk/sys.mk` does. It is PIE with BIND_NOW and matched `/bin/expr` on 17 arithmetic, string, comparison, overflow and
  error cases on amd64 (not yet on aarch64). That is 20 `bin/` and `lib/` components so far, of several hundred in `src` and all of `ports`.
  `usr.bin/` followed ([daemonarchy-src #174](https://github.com/jordanhubbard/daemonarchy-src/pull/174)) with 24 more: `basename`, `dirname`, `tee`, `uniq`, `cut`, `printenv`, `id`, `xargs`, `yes`, `tty`, `logname`, `nohup`,
  `false`, `true`, `touch`, `fold`, `expand`, `unexpand`, `rev`, `tsort`, `comm`, `join`, `env` and `cmp` (the last two use the source-built libutil). All 24 build on amd64 and aarch64 as PIE with BIND_NOW and matched the
  system binaries in 46 comparisons on each (arguments, options, standard input, exit status). `id` needed only `-DUSE_BSM_AUDIT`. Candidates that need libraries not yet built (`head`, `tail`, `wc`:
  casper and `xo`; `seq`: libm) and the C++ `users` are left. That is 44 programs in all, of several hundred in `src`.
  Twelve more `bin/` programs followed ([daemonarchy-src #175](https://github.com/jordanhubbard/daemonarchy-src/pull/175)): `cp` (with `-D_ACL_PRIVATE`), `mv`, `dd` (source-built libutil), `test`, `ed`, `chflags`, `getfacl`,
  `setfacl`, `pwait`, `stty`, `kenv` and `chio`. All build on amd64 and aarch64 as PIE with BIND_NOW and matched the system binaries in 18 comparisons on each (file copies, moves and `dd` conversions, `test`
  expressions, `ed` scripts, `stty` output). One comparison was flagged on each only because my harness did not quote parentheses; run directly the two agree. `setfacl` was compared only on its error
  path: the test filesystem has NFSv4 ACLs, so a POSIX.1e entry is refused by both. That is 56 programs in all, of several hundred in `src`.
  `head` and `tail` followed ([daemonarchy-src #176](https://github.com/jordanhubbard/daemonarchy-src/pull/176)) in the `MK_CASPER=no` configuration, which their Makefiles support (it is what `RESCUE` uses): no `-DWITH_CASPER`,
  no `libcasper` or `cap_fileargs`. Those libraries have no Bazel rules yet, so these two builds **omit the Capsicum file-argument sandbox that the shipped `head` and `tail` have**; this is a
  functional gap, not just a build difference, and the BUILD files say so. They build on amd64 and aarch64 and matched the system binaries in 17 and 16 comparisons. That is 58 programs, of several hundred in `src`.
  A further 39 `usr.bin/` programs followed ([daemonarchy-src #178](https://github.com/jordanhubbard/daemonarchy-src/pull/178)): `asa`, `banner`, `biff`, `col`, `colrm`, `column`, `csplit`, `diff3`, `fmt`, `from`, `fsync`,
  `getopt`, `jot`, `lam`, `lockf`, `logins`, `look`, `lsvfs`, `mesg`, `mkfifo`, `mktemp`, `nice`, `nl`, `number`, `pathchk`, `perror`, `printf`, `random`, `renice`, `revoke`, `runat`, `soelim`, `stat`, `sed`,
  `hexdump`, `cksum`, `morse`, `leave` and `lastcomm`. Their BUILD files were produced per directory from `make -V SRCS` and `CFLAGS` by a throwaway script on the builder (not committed); the selection
  rule was: C sources only, no `LIBADD` or `LDADD`, no `-I` flags. All 39 build on amd64 and aarch64 (250 actions) as PIE with BIND_NOW and matched the system binaries in 52 comparisons on each
  (two more comparisons per architecture were flagged, both my harness: `random -e` is random by design and `mkfifo` was run twice in one directory). `mesg`, `biff`, `renice`, `revoke`, `leave` and
  `lastcomm` were built but **not run**, because they change terminal, process or accounting state. That is 97 programs, of several hundred in `src`.
- **An unsigned, reproducible image from Bazel (RELENG-170 plan step 4, first small case)** ([daemonarchy-src #172](https://github.com/jordanhubbard/daemonarchy-src/pull/172)).
  The `fs_image` rule in `//nix:image.bzl` stages Bazel outputs, fixes their times, runs `makefs -T 0` and writes a manifest with the SHA-256 of each file and of the
  image. `//bin/echo:echo_image` (an FFS image holding the Bazel-built `echo` and `pwd`) built twice from clean on `msibsd.local` to identical bytes
  (`57a1651b…0b96`); the first version was not reproducible because `makefs` stamped the current time, which this fixes. Mounted read-only, the files hashed as the manifest says and ran.
  Nothing is signed: the manifest is what a later, separate signing step would sign. Not done: a bootable image, the Nix packages as image content, the ISO and the release
  graph as Bazel targets, aarch64, and doing this on a worker other than `msibsd.local`.
- **A jail whose root is Nix store paths (NIX-002, first run, 2026-12-18, by hand).** On `msibsd.local`, as root, a jail root directory was made of three read-only `nullfs`
  mounts, each a store path: the loader (`tc-libexec`), libc (`tc-lib`) and `bin/` of the Bazel-built `echo-1` package. `jail -c ... ip4=disable command=/bin/echo ...` ran the
  binary and printed its message with exit status 0. The jail root held only `bin lib libexec`; afterwards `jls` was empty and no `nullfs` mount remained. The `tc-*` paths are
  the host-copied toolchain pieces from [the Nix trial](nix-freebsd-trial-20261217.md), so this shows how a closure maps into a jail, not a hermetic closure. Not done: deriving
  the mounts from a package's references (a closure walk), a jail manager or `jail.conf` integration, `rc` and `service` for such jails, and aarch64.
- **One Nix package for all native `bin/` programs (NIX-003, first aggregate)** ([daemonarchy-src #173](https://github.com/jordanhubbard/daemonarchy-src/pull/173)).
  `//bin:bin_nix` is a `nix_package` over the 20 native programs. Built with Nix 2.37.0 in the jail sandbox on `msibsd.local`, all 20 installed binaries are byte-identical
  to the Bazel outputs, `nix store verify --no-trust` passed, `expr` and `echo` ran from the store and no jail was left. The list of programs is written by hand in one BUILD file;
  nothing yet derives it from the targets, and nothing covers libraries, shared-library dependencies (these binaries use the host's libc through the loader) or any component
  outside `bin/`. So "everything is a Nix package" is shown for 20 small programs on one architecture, not for the system.
- **The Bazel-built package on aarch64 (NIX-001, 2026-12-18)** ([daemonarchy-src #177](https://github.com/jordanhubbard/daemonarchy-src/pull/177)). `nix_package` now takes its Nix system from the target CPU (`aarch64-freebsd` or
  `x86_64-freebsd`). On the aarch64 worker, the `nix` 2.32.4 package from the feed built the `echo` package: the binary is byte-identical to the Bazel one, `nix store verify --no-trust` passed
  and it ran. **That build was not sandboxed and ran as root with an empty build-users group**, because 2.32.4 reports "sandboxing builds is not supported on this platform": the FreeBSD jail
  sandbox used on amd64 is in the 2.37 build, which is not packaged for aarch64 here. So aarch64 shows the Bazel to Nix package path, not the jail-isolated build. Not done: building Nix 2.37 on
  aarch64, the jail-sandboxed build there, and the aggregate `bin_nix` package and the jail run on aarch64.
- **A library macro and three more libraries** ([daemonarchy-src #179](https://github.com/jordanhubbard/daemonarchy-src/pull/179)). `freebsd_lib` in `//build:lib.bzl` defines a static archive and a versioned shared object
  (soname from `SHLIB_MAJOR`, optional symbol version map from `Symbol.map` and `libc/Versions.def`) as `bsd.lib.mk` does, replacing the hand-written pair in `lib/libutil`. Applied to `libjail.so.1`,
  `libgpio.so.0` and `libbegemot.so.4` (the last from `contrib/libbegemot`): on amd64 and aarch64 each exports exactly the symbols of the system library, with the same soname and NEEDED. These three have no
  symbol maps. Not done: moving `libutil` onto the macro, libraries with dependencies (the next step: `libsbuf`, `libnv`, `libm`, `libxo`, `libcasper`), header and man installation, and generating the
  `SRCS` lists instead of copying them from `make -V`. That is 3 more libraries and 97 programs, of several hundred components in `src`.
  `libsbuf.so.6` and the `libutil` migration followed ([daemonarchy-src #180](https://github.com/jordanhubbard/daemonarchy-src/pull/180)): the macro gained a `version_def` option, `libsbuf` builds from `sys/kern` with its own
  `Symbol.map` and `Version.def` and exports exactly the versioned symbols of the system library (26), and `libutil` now uses the macro with the same 125 symbols; `ls`, `env`, `cmp` and `dd` still build and run.
  amd64 and aarch64. `libmd` was tried and left: its sources are generated from templates, with per-architecture assembly, a symlinked `sys/md5.h` and extra include paths into `sys/crypto`, so it needs
  generator rules and an architecture switch first. That is 4 libraries and 97 programs.
  `libnv.so.1` followed ([daemonarchy-src #181](https://github.com/jordanhubbard/daemonarchy-src/pull/181)), with a `version_map` option for the ready-made `Version.map` its Makefile names: it builds from `lib/libnv/msgio.c` and four files in
  `sys/contrib/libnv` and exports exactly the 245 versioned symbols of the system library on amd64 and aarch64. That is 5 libraries and 97 programs.
  The Casper chain followed ([daemonarchy-src #182](https://github.com/jordanhubbard/daemonarchy-src/pull/182)). `freebsd_lib` now builds the shared object with `cc_shared_library`, so a library's run-time dependencies (`dynamic_deps`)
  appear as `NEEDED` instead of being copied in. `libcasper.so.1` (39 symbols) and `libcap_fileargs.so.1` (13) export exactly the symbols of the system libraries with the same `NEEDED`; `cap_fileargs` lists only `libnv` because
  the system one does. `head` and `tail` now take the `MK_CASPER` knob as `//config:mk_casper`, on by default: on, they link `libutil`, `libcasper` and `libcap_fileargs` dynamically with `-DWITH_CASPER` and have the **same
  `NEEDED` list as the shipped binaries** (the Capsicum sandbox is back); off, they are the earlier no-Casper build. 17 comparisons on amd64 and 4 on aarch64 matched the system `head` and `tail`. **The `RUNPATH` gap this left was closed afterwards** ([daemonarchy-src #183](https://github.com/jordanhubbard/daemonarchy-src/pull/183)): `freebsd_lib` went back to `cc_binary(linkshared)` and links the shared objects a library needs by file path (`shared_deps`),
  so each is `NEEDED` under its soname and nothing points into the build tree, and it also emits a header-only `<name>_headers` target. On amd64 all eight libraries keep their exact symbols and `NEEDED` with no `RUNPATH`, and `head`
  and `tail`, run with `LD_LIBRARY_PATH` set to the Bazel-built libraries (`ldd` shows `libutil`, `libcasper`, `libcap_fileargs` and `libnv` coming from the build tree), match the system binaries; aarch64 was checked for six libraries and `head` and `tail`.
  `libxo.so.0` followed ([daemonarchy-src #184](https://github.com/jordanhubbard/daemonarchy-src/pull/184)) from `contrib/libxo/libxo`: 130 symbols identical to the system library, `NEEDED` `libutil.so.10`, no `RUNPATH`.
  `df` (libxo, libutil) and `wc` (libxo and, with `//config:mk_casper` on, the Casper libraries) have the same `NEEDED` lists as the shipped binaries. 24 comparisons with the system `df` and `wc` on amd64 (text, JSON and XML
  modes, several files and one missing one) and 10 on aarch64 matched with the Bazel-built libraries loaded. That is 8 libraries and 99 programs.
  Eighteen `sbin/` programs followed ([daemonarchy-src #185](https://github.com/jordanhubbard/daemonarchy-src/pull/185)): `adjkerntz`, `comcontrol`, `conscontrol`, `devfs`, `kldconfig`, `kldload`, `kldunload`, `mdmfs`, `mknod`,
  `newfs_msdos`, `nfsiod`, `nos-tun`, `pfilctl`, `pflowctl`, `reboot`, `recoverdisk`, `reroot_seed` and `shutdown`. They build on amd64 and aarch64 as PIE with BIND_NOW. **They are privileged or state-changing, so they were built and
  not otherwise exercised:** each was run only with an invalid option, and the usage text matches the system binary for 16 of the 18 on both architectures (`shutdown` differed only because the system binary is setuid for the operator
  group, and `reroot_seed` has no system binary). Their behaviour is **untested**. `recoverdisk` links the host `libm` (`LDFLAGS += -lm`), since `libm` has no Bazel rule yet. That is 8 libraries and 117 programs. The earlier note that `head` and `tail` omit the sandbox no longer applies to the default build. That is 7 libraries and 97 programs.
- **The first native port (BAZEL-001, ports; 2026-12-18)** ([daemonarchy-ports #164](https://github.com/jordanhubbard/daemonarchy-ports/pull/164)). `daemonarchy-ports` now has a Bazel module
  (`MODULE.bazel`) that takes the FreeBSD C toolchain from a sibling `daemonarchy-src` checkout, **registered in the ports root module**: without that, Bazel picked its auto-detected toolchain and the programs linked
  `libc++` and were not hardened. `sysutils/dmidecode` 3.7 builds natively: Bazel fetches the distfile and pins it by the SHA-256 in the port's `distinfo`, and the four programs have `cc_binary` rules taken from the upstream
  Makefile (`biosdecode`, `ownership` and `vpddecode` are x86-only and refuse to build on aarch64, as designed). No make or poudriere is involved. The port's only source change, `patch-Makefile`, concerns compilers and
  install paths. On `msibsd.local` the four programs are PIE with BIND_NOW and need only `libc`, like the installed port, and 18 comparisons with it matched (version, help, and real SMBIOS output as root, read-only). On
  the aarch64 worker `dmidecode` built the same way and matched the feed's package on 6 comparisons. **This is one port with no dependencies.** Not done: `pkg-plist` and install steps (staging), ports with `USES`
  (autotools, cmake, python, and so on), dependencies between ports, options (`OPTIONS_DEFINE`), patches other than build-system ones, or any other port, of tens of thousands. The distfile URL is upstream's, not a mirror.
  It then became a Nix package ([daemonarchy-ports #165](https://github.com/jordanhubbard/daemonarchy-ports/pull/165)): `dmidecode_nix` uses the `nix_package` rule from the src module. Built with Nix 2.37.0 in the jail sandbox on `msibsd.local`, the installed
  binary has the same SHA-256 as the Bazel output, ran (version and the machine's product name) and passed `nix store verify --no-trust`; no jail was left. Same limits as `bin_nix`: the builder is the host's `/rescue/sh`, only a copy step runs in the jail,
  and the binary uses the host's libc. On aarch64 (2026-12-18, my QEMU VM, Nix 2.32.4, which has no FreeBSD sandbox, so built with `--option sandbox false`) the Nix output has the same SHA-256 as the Bazel output, `--version` prints 3.7 and `nix-store --verify-path` was clean; that build was not isolated. That is the first port taken from source to a Nix package without make, poudriere or `pkg`.
- **`tr`, `uname` and `split`** ([daemonarchy-src #186](https://github.com/jordanhubbard/daemonarchy-src/pull/186)) have native rules, sources from each Makefile. Built on amd64 and aarch64 and compared with the system binaries (17 and 16 comparisons, 0 differences in output, exit status and the files `split` writes). `split` links the source-built libutil statically, so it needs only libc and libsys. A no-argument `split` run reads stdin and hung my first test; it was killed and is not counted.
- **`apply`** (`LIBADD=sbuf`, linked to the source-built libsbuf) has a native rule (187 in daemonarchy-src). 10 comparisons with the system binary on amd64 and on aarch64, 0 differences. `beep` was looked at and left: its Makefile needs libm, which has no native rule yet.
- **BUILD-002 on aarch64** (2026-12-18, my QEMU VM, no remote cache, targets `ls`, `cat`, `echo` and the libutil `.so`). An unchanged tree ran no actions. A comment-only edit to `cat.c` ran one compile and then stopped (early cutoff: the object was identical, so no link). A new global in `cat.c` ran two actions, compile and link of `cat` only; `ls`, `echo` and libutil did not rebuild. Same shape as the amd64 measurement; still a single machine and a handful of targets, not a fleet or a remote-cache number.
- **Nine more single-source `usr.bin` programs** (`what`, `which`, `who`, `time`, `file2c`, `whereis`, `xstr`, `getent`, `protect`; 188 in daemonarchy-src) have native rules. 36 comparisons with the system binaries on amd64 and on aarch64, 0 differences. `xstr` was built but not run because it writes files. Others in the same list were left: `zzz` (suspends the machine), `chroot` and `setfib` (need privilege).
- **Six more single-source `usr.bin` programs** (`cap_mkdb`, `resizewin`, `elfdump`, `proccontrol`, `chat`, `gencat`; 189 in daemonarchy-src) have native rules. 27 comparisons with the system binaries on amd64 and on aarch64, 0 differences. `elfdump` read `/bin/ls`; `gencat` and `cap_mkdb` wrote only temporary files; `resizewin` and `chat` were compared on usage and error paths only (no terminal, no modem).
- **`//:world` and the conversion order (BAZEL-001; 2026-12-19)** ([daemonarchy-src #207](https://github.com/jordanhubbard/daemonarchy-src/pull/207)). The operator set the order: every src component gets a native rule that yields the same outputs as under `/usr/obj`, then the same for ports, then Nix packages for all of it, then the installer installing Nix packages, then thin `make` and `pkg` shims. `obj_stage` (`build/world.bzl`) collects the outputs of native rules in a tree shaped like the object tree, `usr/src/<machine>/<src dir>/<file>`, and `//:world` builds all of them (193 members after the next item; 962 actions in 11 s warm on amd64). `build/gen_world_members.lua --check` compares the member list with the tree, and `build/world-coverage.py` counts Makefile directories that build something against directories with a `BUILD.bazel`. Walking `/usr/src` on amd64: 2,932 such directories (sys 1,004, usr.bin 358, usr.sbin 382, lib 247, tools 253, tests 136, sbin 100, share 92, bin 41, ...), of which about 192 had native rules at the start. Limits: the layout follows FreeBSD's convention and has not been diffed against a real `buildworld` object tree (none exists on the builder); static archives, manual pages and non-C outputs are not staged yet.
- **`cpuset`, `pkill`, `ps`** (daemonarchy-src, with `//:world` at 193 members) have native rules, linked shared by path as shipped. 20 comparisons with the system binaries on amd64 and on aarch64, 0 differences (`ps -J 0` lists live processes and is not comparable); same NEEDED as the system `ps`, PIE and BIND_NOW. `pgrep` is an install-time link of `pkill`, so it is not an object here. `freebsd-version` was left: its script is generated with `sys/conf/newvers.sh`, which needs `sys` packages.
- **Twelve single-source `usr.sbin` programs** (`ac`, `accton`, `chkgrp`, `extattrctl`, `getfmac`, `getpmac`, `setpmac`, `nfsrevoke`, `tcpdrop`, `tcpsso`, `fdwrite`, `binmiscctl`; 190 in daemonarchy-src) have native rules. 30 comparisons with the system binaries on amd64 and aarch64, 0 differences, all as an unprivileged user, so they cover usage text, error paths and `ac` and `chkgrp` on temporary files. **The privileged behaviour of these programs is untested.**
- **libm (`lib/msun`) builds natively on amd64** (191 in daemonarchy-src): 282 sources resolved along the Makefile's `.PATH` (amd64, x86, ld80, bsdsrc, src), including 26 assembly files, plus `amd64_archlevel.c` from libc, and two symbol maps joined as `SYM_MAPS`. `freebsd_lib` gained `textual_hdrs` for the `.c` and `.S` files msun includes. `libm.so.5` has the same 336 exported symbols and versions as the system library, NEEDED libc only, BIND_NOW and no RUNPATH. A test program run against it and against the system library printed 421 results from about 46 functions (trig, exp and log, gamma, Bessel, pow, fma, rounding) that are bit-identical. **amd64 only:** aarch64 has a different source list (ld128) and is not done; the build also prints compiler warnings from the host `atomic.h` that I have not looked into. With libm native, `seq`, `beep` and `recoverdisk` (which still link the host libm) can move to it.
- **`seq` on the source-built libm** (192 in daemonarchy-src; amd64 only): `LIBADD=m` links `//lib/msun:libm.so.5` by path, so `seq` has NEEDED libm.so.5 and libc and no RUNPATH. 16 comparisons with `/usr/bin/seq` (ranges, steps, formats, separators, errors), 0 differences, run against the Bazel-built libm. Not run on aarch64 (libm is amd64 only). `beep` and `recoverdisk` have not been moved to it yet.
- **libm now builds natively on aarch64 too, and `seq` on both** (193 in daemonarchy-src). `lib/msun` selects sources, compile options and symbol maps by CPU: the aarch64 list is 280 sources from `make -V SRCS` with the `MACHINE_ARCH=aarch64` variables set on the amd64 host (so `make -V` was used for it, see the open question below), the `ld128` long double files, and the `contrib/arm-optimized-routines` math files through a new filegroup. aarch64 `libm.so.5`: 394 symbols with the same versions as the system library, NEEDED libc only. A test program (about 49 functions, including long double `sinl`, `expl` and `tgammal`) printed 451 results that are bit-identical to the system libm on both CPUs. `seq` loses its amd64-only constraint (16 comparisons, 0 differences on aarch64). Still not moved to the source-built libm: `beep` and `recoverdisk`. Not done: other CPUs (the tree has arm, powerpc, riscv lists), and the compiler warnings from the host headers are unexamined.
- **`beep` and `recoverdisk` on the source-built libm** (194 in daemonarchy-src). `beep` is new and `recoverdisk` no longer links the host libm; both have NEEDED libm.so.5 and libc, no RUNPATH. Usage and error paths compared with the system binaries: 10 comparisons on amd64, 9 on aarch64, 0 differences. `beep` with a note argument can drive `/dev/speaker`, and `recoverdisk` reads and writes disks, so neither was run on real work. No program in the tree links the host libm any more.
- **Seven more `sbin` programs that link libutil** (`kldstat`, `swapon`, `rcorder`, `fsck`, `mount_nullfs`, `mount_unionfs`, `mount_fusefs`; 195 in daemonarchy-src) have native rules with the source-built libutil linked in. 29 comparisons with the system binaries on amd64 and aarch64 as an unprivileged user, 0 differences: usage text, error paths, `kldstat` and `swapon -l` listings, and `rcorder` ordering of temporary scripts. **Mounting and filesystem checking were not run**, so the privileged behaviour is untested. The rest of `sbin` needs libraries that have no native rule yet (geom, ufs, kvm, crypto, md, kiconv and others) or generated sources (yacc and lex).
- **libufs, and `clri`, `dumpfs` and `fsirand` on it** (196 in daemonarchy-src). `libufs.so.8` is built from `lib/libufs` plus `gsb_crc32.c` from `sys/libkern` and `ffs_subr.c` and `ffs_tables.c` from `sys/ufs/ffs` (two new `exports_files` packages): 44 exported symbols, the same as the system library, NEEDED libc only, no version script (the Makefile has none). The three programs link it by path. 18 comparisons with the system binaries on a throwaway 16 MB UFS2 image made with the system `newfs`, on amd64 and aarch64, 0 differences, including the bytes of the image after `clri` and after `fsirand -x` with a fixed seed. No real device or mounted filesystem was touched. Programs that need libufs and more (`newfs`, `growfs`, `fsck_ffs`, `quotacheck`) are not done.
- **`newfs` and `growfs`** (197 in daemonarchy-src) have native rules on the source-built libufs (shared by path) and libutil (linked in); `newfs` takes `geom_bsd_enc.c` from `sys/geom`. 23 comparisons per CPU, 0 differences, on amd64 and aarch64: usage and error paths, and filesystems made on 16 MB image files with eight option sets (UFS1 and UFS2, soft updates and journaling, block and fragment sizes, reserve, inode density, group size). The filesystems were compared through `dumpfs` **with the random filesystem id, the times, the checksums, the label and the cylinder-group rotor left out**, because they differ between any two `newfs` runs, so the comparison is of layout, not of identical bytes. `growfs` was run only for usage and errors, not on a filesystem. Not done: `fsck_ffs`, `quotacheck`, `ffsinfo`, `mksnap_ffs`.
- **`fsck_ffs`, `quotacheck`, `ffsinfo` and `mksnap_ffs`** (198 in daemonarchy-src) have native rules; the first three link the source-built libufs by path, and files the Makefiles take from other directories along `.PATH` (`sbin/fsck`, `sbin/fsck_ffs`, `sbin/growfs`) are exported from those packages. 22 comparisons per CPU with the system binaries, 0 differences, on amd64 and aarch64: usage and errors, `fsck_ffs -n` (read-only) on a fresh image and on two deliberately damaged copies, and `ffsinfo` on an image, with the ASLR pointer values it prints left out of the comparison. **A first version of `quotacheck` segfaulted on `-a`**: I had taken `preen.c` from `sbin/fsck` when the Makefile's `.PATH` finds the local `sbin/quotacheck/preen.c` first. The comparison caught it and the rule is fixed; this is the kind of mistake that hand-resolving `.PATH` invites and is an argument for generating the rules (the open question below). No filesystem was mounted or repaired, and `mksnap_ffs` was run only for usage and errors.
- **libbsdxml (`lib/libexpat`) and libgeom** (199 in daemonarchy-src) have native rules. `libbsdxml.so.4` is built from the five `SRCS` found on `.PATH` in `contrib/expat/lib`, with the other files in that directory as textual inputs; `libgeom.so.5` links libbsdxml and libsbuf by path (NEEDED both, no RUNPATH). Same 118 and 38 defined symbol names as the system libraries on amd64 and aarch64. Two test programs run against the system and the Bazel-built libraries print identical output on both CPUs: one parses four XML documents (attributes, entities, CDATA, a malformed document, UTF-8), the other dumps the live kernel GEOM tree (read-only, 42 and 43 lines). **Not compared:** symbol version tags (names only), and the generated `bsdxml.h` that the Makefile installs is not built, so consumers use the host header. libgeom's consumers (`fdisk`, `bsdlabel`, `mdconfig`, `ccdconfig`) are not done.
- **`fdisk`, `bsdlabel`, `mdconfig` and `ccdconfig`** (200 in daemonarchy-src) have native rules on the source-built libgeom (shared by path; `mdconfig` also links libutil from source and `bsdlabel` takes `geom_bsd_enc.c` from `sys/geom`). On amd64, 25 comparisons with the system binaries, 0 differences. **These cover usage text, error paths and `mdconfig -l` listings only:** `fdisk` and `bsdlabel` need a real GEOM device and fail on image files, and I created no md device and touched no disk, so partitioning, labelling and device creation are untested. On aarch64 only `mdconfig` and `ccdconfig` could be compared (11 comparisons, 0 differences), because that VM has no system `fdisk` or `bsdlabel` to compare with; the other two built but were not compared there.
- **libelf builds natively, with generated sources** (201 in daemonarchy-src). This is the first library here with generated C: `libelf_convert.c`, `libelf_fsize.c` and `libelf_msize.c` come from `genrule`s that run `m4` on the `.m4` files in `contrib/elftoolchain/libelf`, as the Makefile does, and the `sys/elf*.h` headers are copied from `sys/sys` into place. The 62 other sources and the `Version.map` come from `contrib/elftoolchain`. `libelf.so.2` has 93 defined symbols with the same names as the system library, NEEDED libc only, no RUNPATH. A test program that reads ELF files (kind, class, section names and sizes, dynamic symbols, `elf_hash`, and a non-ELF file and a missing file) prints identical output against the system and Bazel-built libraries on amd64 (123 lines) and aarch64 (118 lines). Not compared: symbol version tags, only names. libelf's users (`libkvm`, `libdwarf`, `readelf`, `elfdump` is separate) are not done.
- **libkvm and `dmesg`** (202 in daemonarchy-src) have native rules, so a three-library chain is now source-built: `dmesg` over libkvm over libelf. libkvm builds the 21 sources of all CPUs as its Makefile does; its sources include `sys/<cpu>/include/minidump.h` by relative path, so those headers are exported from six new `sys/<cpu>/include` packages. `libkvm.so.7` has 61 defined symbols with the same names as the system library, NEEDED libelf and libc, no RUNPATH. A program that opens kvm on `/dev/null`, reads a process, the load average and swap information through the sysctl paths, and handles a bad executable prints identical output against the system and Bazel-built libraries (libkvm over the Bazel libelf) on amd64 and aarch64; `dmesg` has 7 comparisons per CPU with 0 differences. **No kernel memory or crash dump was read**, so the `/dev/kmem` and core-file paths of libkvm are untested. Symbol version tags were not compared, only names.
- **libmd builds natively** (203 in daemonarchy-src), on both CPUs. Fourteen of its sources are generated: `mdXhl.c` goes through the Makefile's `sed` commands (with a `#define LENGTH`) in `genrule`s, and `sys/md5.h` is copied from `sys/sys`. The rest come from `lib/libmd`, `sys/crypto` (md4c, md5c), `sys/crypto/sha2` and `sys/crypto/skein` through new `exports_files` and header targets. A `select` picks the CPU's files: amd64 md5 and sha1 assembly with their ifunc dispatchers; aarch64 md5 and sha1 assembly plus the sha256 and sha512 arm64 sources, which are separate libraries because the Makefile gives them their own `-march=armv8-a+crypto` and `-march=armv8.2-a+sha3`. `libmd.so.7` has 252 defined symbols with the same names as the system library, soname identical, NEEDED libc only, no RUNPATH. A test program hashing 17 sizes from 0 to 1 MiB (across block boundaries) with MD4, MD5, SHA, SHA1, SHA224/256/384/512, SHA512/224, SHA512/256, RIPEMD160 and SKEIN256/512/1024, plus incremental updates and file hashing, prints the same 247 lines against the system and Bazel-built libraries on amd64 and aarch64 (the aarch64 CPU has SHA2 and SHA512, so the accelerated paths ran). The build prints compiler warnings from the sources (unused variables) that were not examined. Man pages, installed headers, the tests and libcrypt's separate use of these sources are not done; symbol version tags were compared by name only. This unblocks the `sbin` programs that link libmd.
- **`sbin/md5` builds natively** (204 in daemonarchy-src). It links the Bazel-built `libmd.so.7`, `libcasper.so.1` and `libcap_fileargs.so.1` by path (no RUNPATH), with the Makefile's `-DHAVE_CAPSICUM -DWITH_CASPER`. On amd64 its output matched the system tools for 14 command names (the 12 digests plus `md5sum` and `sha256sum`) on a 300 KB and a short file, and the same 14 matched on the aarch64 builder VM with the same NEEDED libraries. **Not done:** the hard-link names, the man page, its tests.
- **`sbin/ddb` builds natively** (205 in daemonarchy-src), linking the Bazel-built `libkvm.so.7` by path (no RUNPATH). On amd64 `ddb capture status` and `ddb script` print the same as the system `ddb`. **Not done:** aarch64, the man page, `ddb.conf` installation, tests. `sbin/ldconfig` was tried and left: it needs the generated `rtld_paths.h` from `libexec/rtld-elf`.
- **Decision (operator, 2026-12-18): no `make` in 1.7.** The earlier idea of generating `BUILD.bazel` files by evaluating the
  Makefiles with `make -V` is **not** accepted: `make` is not used for our own machinery, release engineering or rule
  generation. Rules are written from the sources and Makefile contents read as data, and checked by building and comparing
  the result (symbols, NEEDED libraries, output) as the rules so far were. The existing rules were authored with `make -V`
  as a reading aid; that tool use stops, and a make-free generator (a small parser of the Makefile subset the tree uses,
  or hand authoring) replaces it. **Allowed, as an end-user shim only:** a very simple Makefile that wraps the traditional
  `buildworld`, `installworld` and `world` targets of `/usr/src`, and one per `/usr/ports` directory, around the native Bazel
  rules, until users learn the Bazel methods. Those shims only call `bazel`; nothing in the build, the tests or the
  release depends on them. Not done: either shim.

## LITAI-152 status (daemonarchy applied; other repositories planned)

literate-ai 1.5.2 (`litai 1.5.2`, the release wheel, SHA-256 `63f713c5…68e9` as recorded by GitHub) was installed in
a scratch virtual environment and `litai project lifecycle rebind-standard` was run read-only on 2026-12-16. Nothing
was applied: applying changes `literate.project.json`, makes the documentation-authority review stale, and the 1.4
rebind left that re-recording to an independent reviewer.

| Repository | Plan |
| --- | --- |
| `daemonarchy` | **Applied** in `aff1945a` (2026-12-16, on `main`): `lifecycle_driver` framework digest `ee2278f6…` to `f7d67c22…`, policy identity unchanged. Re-checked 2026-12-18 with litai 1.5.2: `rebind-standard` reports no change required and `litai update` is a no-op (no parent chain). Still open: `litai rebuild --from-accepted-source` (membership and test receipt are stale until then) and the operator's re-recording of the documentation-authority marker. |
| `daemonarchy-desktop` | Changes `lifecycle_driver` and `test_receipt_policy` (the pin is older, `f9ae1b8a…`). |
| `daemonarchy-src` | Changes `lifecycle_driver` and `test_receipt_policy`. Planned from a sparse checkout of the top-level files, so the plan is provisional: re-plan on a full checkout before applying. |
| `daemonarchy-ports` | Changes `lifecycle_driver` and `test_receipt_policy`. Planned from a sparse checkout; provisional in the same way. |
| `omarchy`, `omarchy-freebsd` | Have no `literate.project.json` or `.literate/`, so there is nothing to rebind. Adopting them into literate-ai would be new work and needs a decision. |

The per-repository sequence after review is `litai update --apply`, the reviewed `rebind-standard --apply
--authorize-rebind`, then `litai rebuild --from-accepted-source`.

**The retained-project build cannot run on mudflap today (2026-12-17).** The draft in `tools/retained-draft/` names the amd64 builder `mudflap`, a
FreeBSD VM under KVM on madmax ([the build VM notes](../mastering-1.5.0.md#the-amd64-build-vm-mudflap)). Starting it with `start-vm.sh` failed: QEMU
could not open `recovery-virtio-20261031T004143Z/disk.img`, which no longer exists there (the directory was last changed on 2026-12-13 and holds only
`OVMF_VARS.fd` and `command.json`). The VM was not rebuilt. The start attempt created `boot-20261217T201237Z` and re-pointed `active-boot` at it; no
VM process is running. A native amd64 FreeBSD worker is needed instead, and using one of the other workers for this build is the operator's decision.

**Decision (operator, 2026-12-18).** The LITAI-152 retained-project build wraps the Bazel and Nix build, run on the base-image workers
(amd64 on madmax, aarch64 on sparky). The wrapper is not written yet; until it exists the rebinds stay "stale until rebuild".

**Wrapper started (2026-12-18).** `tools/retained-draft/run-bazel-nix-build.sh SRCDIR OUTDIR TARGET...` builds `nix_package` targets with Bazel,
records the staged files' SHA-256 and the Bazel build events, then builds each package with Nix (`NIX_BUILD` names the command, for example under
`sudo -n`, because a single-user `/nix` is root-owned). On `msibsd.local` it built `//bin/echo:echo_nix`: the store path's `echo` has the staged
file's SHA-256 and runs. Not done: a profile and plan for `litai build --retained-project-plan`, the aggregate `//bin:bin_nix` through this path, a
closed Nix runtime for the workers (the trial Nix needs library paths set by hand), amd64 and aarch64 base-image workers, and any acceptance.

**Superseded (operator, 2026-12-17).** The retained-project draft is a poudriere build of the 1.5.0 ISO with
`pkg` feeds and a signing-key window. 1.7 uses no poudriere, `pkg` or `make`, keeps signing keys off build
hosts, and builds on distributed parallel workers, so the draft does not carry over and no poudriere inputs were
rebuilt on any worker. What the LITAI-152 retained-project build should wrap in 1.7 (the Bazel and Nix build) is
open; until it exists, the rebinds stay "stale until rebuild". A first draft of the Bazel retained profile inputs (a closure spec, a read-only inventory of `msibsd.local` and a run wrapper, with no profile or plan yet) is in the draft provenance (`tools/retained-draft/PROVENANCE-bazel.md`).

## Carried from 1.6.1

- Enforced verified boot of a RAM root, which needs a design that does not load the whole root
  through firmware ([1.6.1 plan](release-1.6.1.md#deferred-to-17)).
- Raspberry Pi 4: the full 8 GiB (`RamLimitTo3GB=0`) and a USB-first boot order in the firmware
  variables.

## Consequences to work out

These follow from the decision. They are recorded here, not decided:

- **Identity.** The kernel is decided (above). What 1.7's userland and base system are, once FreeBSD
  compatibility is no longer a constraint, is still open. What the README's "Is it still FreeBSD?" section and the "Names and marks"
  section then say.
- **Upstream work.** What happens to the daemonarchy-src and daemonarchy-ports forks' tracking of
  FreeBSD, and to upstream submissions.
- **Upgrades.** Whether, and how, a 1.6 system can move to 1.7, given the change of package manager
  and base.
- **Order of work.** What can be built incrementally while the Bazel and Nix migrations are in
  progress, and which release gates (media layout, feature parity, signing) carry over.
