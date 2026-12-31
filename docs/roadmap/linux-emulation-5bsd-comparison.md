# Linux emulation: 5BSD compared with Daemonarchy (5BSD-002)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal 5BSD-002 (follows 5BSD-001, the 5BSD evaluation)
- **Completion / archival evidence:** pending. This is a source comparison made on 2026-12-29/30. Nothing from 5BSD was built, loaded or run, and no Daemonarchy kernel was booted for it. Importing the capabilities listed under "Actions" is open work; each import must be built on an amd64 farm worker and booted in QEMU before it merges.
- **Method:** the two trees were diffed from git history and read from source, not from READMEs. 5BSD's own documents were used only to find files; every row below says whether it was verified in source, not found, or is only a claim.

## Revisions compared

| Tree | Revision | Date | Note |
| --- | --- | --- | --- |
| 5BSD `dev` | `2374aaf1abbed2b579ecbd6e997223d6b4abb63a` | 2026-12-29 | The branch with the Linux work. |
| 5BSD `main` | `074c42ade353caedca05e3234c3cb20f28bf5231` | 2026-05-14 | A stale publish-only mirror of FreeBSD; it has none of the work below. |
| FreeBSD base of 5BSD `dev` | `c2b7fe4a9e94a0edba9dd2772874928b565c4f9e` | 2026-10-08 | Merge base with `freebsd/main`; "what 5BSD added" is `base..dev`. |
| FreeBSD `main` | `f0c743d4ffbac723498e4896f8e6fe2a99b1b2e7` | 2026-12-29 | Used to ask whether upstream has since gained what 5BSD has (it has not, for the syscall table). |
| FreeBSD base of Daemonarchy | `2496a1c6b14e7d2dc01b8e55412f54aca73a31a4` | 2026-11-27 | Merge base of `daemonarchy-src` `13cef3b5` (the pinned import source of `pkgs/kernel`) with `freebsd/main`. |
| Daemonarchy `main` | `8af181560f471eedc51638cc5f25074238b0c798` | 2026-12-29 | Worktree base for this document. |

5BSD `dev` is not a small patch set: against its FreeBSD base it changes 37,858 files, 173 of them under the Linux emulation paths
(`sys/compat/linux`, `sys/{amd64,arm64,riscv,x86}/linux`, `linprocfs`, `linsysfs`, `lindebugfs`, `linuxkpi`, the Linux module directories):
+45,365 / -4,534 lines. The branch has 7,616 commits (7,076 non-merge) that are not in current FreeBSD `main`; one author, under three spellings, wrote about 97% of the non-merge
ones, and 23 are credited to a coding agent. Merged FreeBSD history makes up the rest of the branch.

Licensing of what was read: the new 5BSD Linux files carry `SPDX-License-Identifier: BSD-2-Clause` and a 2026 copyright line naming the 5BSD
author; FreeBSD-derived files keep their BSD-2/3-clause headers; the top-level `COPYRIGHT` is FreeBSD's. `contrib/README.5BSD` records that Fuchsia
Starnix was a behavioural reference and test-idea source only and that no Starnix implementation source was copied. A GitHub licence field reads
"Other" (the FreeBSD layout). Treat any import as BSD-2-Clause, keep the headers and the original copyright holder, and check each file's own header
before copying (a file without a header must not be imported).

## Does 5BSD's claim hold?

The claim is that 5BSD "added additional Linux emulation to the FreeBSD kernel". **Verified in source: yes, a lot.** The amd64 syscall table grew from
350 declared slots (277 implemented) to 368 (332 implemented, counting the one reject-only `seccomp`), numbered to 472; the arm64 table from 297 (234) to
322 (289); new files exist for pidfd, signalfd, legacy AIO, perf events, quota, remap, a RISC-V backend and amd64 ptrace register sets; `linprocfs` and
`linsysfs` gained large parts; the native kernel was changed underneath (pseudofs, inotify path identity, FUSE per-open handles, rseq). There are 227
`tests/sys/kern/linux_*` programs and a 74-file QEMU gate under `tools/test/linuxulator` (the tests were counted, not run). Its own documents are candid
about the limits: namespaces, the new mount API, `seccomp` enforcement, cgroup controllers, `io_uring`, `bpf`, `landlock` and `init_module` are absent or reject.
Two limits matter when reading the numbers: counts are dispatch, not conformance (the repository says so itself), and the qualification claims are amd64
Linux64 only; 5BSD removed Linux32 on 2026-10-15 and treats arm64 as build parity and riscv64 as experimental.

## Daemonarchy: what is actually in `main`

This is the point to read first, because it is smaller than the roadmap suggests.

- `pkgs/kernel/linuxabi` (the Linuxulator) is **identical to the FreeBSD base** except `linux_dummy.c` and the new `linux_kmod_load.c` (`init_module`,
  `finit_module` and `delete_module` for the Linux driver loader). The amd64 and arm64 `syscalls.master`, `linprocfs`, `linsysfs`, `lindebugfs` and
  `linuxkpi` are byte-identical to the base (compared with `diff -r`). amd64: 280 implemented, 70 `DUMMY`; arm64: 237 implemented.
- The large Linuxulator work (the "Docker" patch) is **stored, not applied**: `pkgs/kernel/linuxabi/patches/freebsd16-linuxulator-docker.patch`
  (29 files, +5,691/-388). It applies cleanly to the base (checked with `patch --dry-run` and a real apply in a scratch tree) and would give amd64 316 and
  arm64 276 implemented syscalls. [The Linux ABI spec](linux-abi-spec.md) reports it running Alpine containers on a live arm64 VM; that was not repeated here.
- **There is no Bazel target for `linux64.ko` or `linux.ko` in the monorepo.** A search of every `BUILD.bazel` and `.bzl` finds `linux_common`, `linprocfs`,
  `linsysfs`, `linux_ntsync`, `linuxkpi` and the `linuxdrv_*` modules, but nothing that compiles `linux_file.c`, `linux_misc.c`, the machine-dependent
  `linux_sysvec.c` or the VDSO. `pkgs/drivers/kmod.bzl` supports `assym.inc` but has no step for the `linux_assym.h` header and the VDSO link (`linux_locore.o`, `linux_vdso_gtod.o`, `linux_vdso.so.o`) that `sys/modules/linux64/Makefile` performs. Until that target
  exists, no Linuxulator syscall change can be built or tested through the monorepo.
- Reading the stored patch's code shows it is bring-up, not a finished design, and it must not be treated as an implementation to export:
  `unshare` and `setns` return 0 without isolating anything; `pivot_root` is a `chroot` with a special case for the process name `dockerd`; `seccomp` accepts
  a filter program and enforces nothing (it returns 0 for `SECCOMP_SET_MODE_FILTER`); `mseal` only checks the range is mapped; `pidfd_open` is
  `pdopenpid` with `PD_DAEMON`; `/proc/<pid>/ns/*` inode numbers are derived from the jail id; `/proc/sys/user/max_user_namespaces` reports 65536 although
  user namespaces do not exist; `uid_map` accepts writes; `smaps` figures are approximations; `execve` of `/proc/self/fd/N` appears to stage the file through a temporary path (`linux_procfd_to_execfd`). A success return without the promised restriction is false assurance, and the spec itself lists replacing these as remaining work.
- `pkgs/kernel/linuxdrv` is original and large: a zero-compilation ELF64 `.ko` loader for unmodified Linux binary drivers (`loader/`, 4.4k lines, amd64 and
  arm64 relocations, W^X arenas, BTI veneers, digest allowlist) and 21k lines of KBI providers (`kbi_providers/`: core, PCI, platform and device tree,
  DRM, USB, ALSA, debugfs, firmware, Raspberry Pi firmware mailbox), with 32 host test programs, on top of an unchanged copy of FreeBSD's LinuxKPI.
  Qualified: relocation and live execution of the Raspberry Pi `vc4`/`v3d` binaries on an arm64 VM (per the loader spec; not repeated here). Not qualified:
  bare-metal Pi display, the T2 MacBook transport (its dry load still fails), headphone-jack and sustained audio (the T2 and audio documents say so).

## Comparison table

Legend for the evidence column: **S** verified in source by reading the files named; **N** searched for and not found; **C** a claim in a document that I could not
verify in source; **T** I did not run it. No runtime behaviour of either tree was observed by me. "DA main" is the monorepo; "DA patch" is the stored, unapplied
patch. "base" is the FreeBSD revision above for that tree.

| Capability | FreeBSD base | 5BSD `dev` | Daemonarchy | Evidence and paths | Action |
| --- | --- | --- | --- | --- | --- |
| amd64 syscall dispatch, implemented / declared | 277 / 350 (73 `DUMMY`, 15 `UNIMPL`) | 332 / 368 (36 `DUMMY`, 18 `UNIMPL`, one reject-only `seccomp`) | main 280 / 350; patch 316 | S: `sys/amd64/linux/syscalls.master` and the `DUMMY()` files, parsed in all trees. Counts are dispatch, not conformance | import (see below) |
| arm64 syscall dispatch | 234 / 297 | 289 / 322 | main 237; patch 276 (`umount2`, `sync`, `quotactl` parity) | S: `sys/arm64/linux/syscalls.master` | import |
| Syscall numbers above 453 | none | 454-472 declared; implemented: `futex_wake/wait/requeue`, `statmount`, `listmount`, `mseal`, `*xattrat`, `file_getattr/setattr`, `fchroot`, `quotactl_fd64`; `DUMMY`: `lsm_*`, `open_tree_attr`, `listns`, `rseq_slice_yield`, `uprobe`, `uretprobe` | patch: up to 462 (`futex2`, `mseal`); main none | S | import |
| futex2 (`futex_waitv`, wake, wait, requeue) | `DUMMY` | implemented over per-address umtx entries (`linux_futex.c`) | patch implements; main `DUMMY` | S for 5BSD source and the patch text; T | import 5BSD's |
| pidfd (`pidfd_open`, `send_signal`, `getfd`, `waitid(P_PIDFD)`, `CLONE_PIDFD`) | `DUMMY` | own file type with exit ordering and pid-reuse guard (`linux_pidfd.c`, 753 lines) | patch: wrapper over `pdopenpid` with `PD_DAEMON` (reaping and signal semantics differ) | S | import 5BSD's; drop the patch's |
| `signalfd4` | `DUMMY` | own file type over `kern_sigtimedwait`, kqueue-aware (`linux_signalfd.c`) | patch: read-only implementation without that integration | S | import 5BSD's |
| Legacy AIO (`io_setup`, `io_submit`, ...) | `DUMMY` | implemented over native AIO with a mapped ring (`linux_aio.c`, 1,180 lines) | none | S | import |
| `perf_event_open` | `DUMMY` | current-thread software counters only (`linux_perf.c`); hardware, sampling, rings rejected | none | S; T | import (low priority) |
| `io_uring` | `UNIMPL`/`DUMMY` | `UNIMPL` (deferred by the author) | none | S | none; neither has it |
| `execveat`, `openat2`, `fchmodat2`, `preadv2`/`pwritev2`, `readahead`, `cachestat`, `mlock2`, `process_madvise`, `process_vm_*`, `tee`, `vmsplice`, `adjtimex` | `DUMMY` or partial | implemented, option coverage reviewed per flag in its book | patch implements most; main none | S | import 5BSD's |
| ptrace: `SEIZE`, `INTERRUPT`, `LISTEN`, `GETREGSET` for GPR, x87, SSE, XSAVE, debug registers | partial | implemented, with a kernel-only `PT_KERN_SEIZE` (`linux_ptrace.c`, `linux_ptrace_registers.c`) | none | S for the files; T | import after the syscall batch |
| rseq | basic | extended with a scheduler-switch hook (`sysentvec.sv_schedswitch`) | base | S for the file diff (`linux_rseq.c`); C for the hook | import (touches the kernel scheduler path; needs review) |
| Namespaces: `unshare`, `setns`, `clone3` `CLONE_NEW*` | `DUMMY`; `clone3` rejects | `unshare(CLONE_FS/CLONE_FILES)` subset only; `setns` `DUMMY`; `clone3` rejects `CLONE_NEW*` | patch: `unshare` and `setns` return 0 without isolating | S | none now; real design pending (see spec) |
| cgroup v2 | none | read-only: `/proc/<pid>/cgroup` is `0::/`, cpuset root; no controllers | patch: directory population under `/sys/fs/cgroup` and stub `/proc/cgroups`; no enforcement | S | none now |
| New mount API (`fsopen`, `fsconfig`, `fsmount`, `fspick`, `open_tree`, `move_mount`, `mount_setattr`) and `pivot_root` | `DUMMY` | `DUMMY` | patch implements the `fs*` family with a context object; `pivot_root` is `chroot` | S | candidate to rebuild properly; the patch's version is not exportable |
| `seccomp` | rejects | rejects (`seccomp` is the one reject-only handler) | patch: probes answered, filter accepted and not enforced | S | do not export the patch's; neither tree enforces |
| `landlock`, `bpf`, `keyctl`, `fanotify`, `userfaultfd`, `lsm_*` | `DUMMY` | `DUMMY` | `DUMMY` | S | none |
| Capabilities (`capget`, `capset`, `prctl` ambient) | stub | `prctl` ambient and bounding-set handling and `/proc` status fields consistent with an emulated model | patch fixes probes | S for the code; T. Neither has real Linux capability sets | none |
| ELF branding: musl on arm64 | glibc only on arm64 | glibc loader path only | patch adds `linux_muslbrand` (`/lib/ld-musl-aarch64.so.1`) | S: `sys/arm64/linux/linux_sysvec.c` in each tree | **upstream to 5BSD** (staged) |
| Linux32 on amd64 | present | removed 2026-10-15 | present (unchanged from base) | S | none |
| riscv64 Linux backend | none | experimental (`sys/riscv/linux`) | none | S; T | none (no riscv64 target) |
| Netlink | `NETLINK_ROUTE` | adds `NETLINK_KOBJECT_UEVENT` (registered in `linux_netlink.c`) and `NETLINK_SOCK_DIAG` dumps (constants seen in source; dumps are a claim) | patch: loopback name translation for `NETLINK_ROUTE` | S | import after the syscall batch |
| Sockets | base | abstract `AF_UNIX`, `AF_VSOCK`, `SO_COOKIE`, multicast filters (`linux_socket.c` is largely rewritten against the base) | patch: `MSG_PEEK|MSG_TRUNC` with length 0, limited to 64 KiB | S | import 5BSD's |
| `linprocfs` | basic | `cgroup`, `cpuset`, `fd`, `fdinfo`, `comm`, `mountinfo`, `task/<tid>`, `/proc/net/*`, `status` fields; pseudofs v3 | patch adds `ns/*`, `uid_map`, `smaps`, `cgroups`, `fdinfo` (approximate) | S for the diff size (`linprocfs.c` +1,673 against its base); C for the file list and for pseudofs v3 (from its book) | import 5BSD's (needs pseudofs v3) |
| `linsysfs` | basic | CPU topology, online/offline/kernel_max, `/sys/devices/virtual/net`, THP files, net class and statistics | patch adds `/sys/fs/cgroup` and `operstate` | S for the diff; needs `cpu_physical_topology()` in `sys/x86/x86/mp_x86.c` | **import** (first small import) |
| inotify path identity, FUSE per-open handles | base | native kernel changes (`vfs_inotify.c`, `sys/fs/fuse`, `VOP_FILECLOSE`) | none | S | import later; kernel-wide |
| `/dev` nodes for DRM, input, hidraw | native drm-kmod | none in the Linuxulator | `linuxdrv_drm` makes `/dev/dri/card*` and `renderD*` for a loaded Linux binary DRM driver | S for the provider; N for 5BSD | none |
| Loading Linux kernel modules (`init_module`, `finit_module`, `delete_module`, ELF64 `.ko` loader, KBI providers) | `DUMMY` | `DUMMY`; its security chapter says `ENOSYS` is intended | implemented: `linux_kmod_load.c`, `linuxdrv_loader`, providers (core, PCI, platform/OF, DRM, USB, ALSA, debugfs, Pi firmware) | S for both; Pi live run per the spec; T | none for 5BSD: different design and licence posture (GPL binary drivers); not a small patch |
| T2 MacBook, Apple, USB and ALSA through the loader | none | none | partial: operator-confirmed built-in speaker output; the unmodified T2 binary still fails its dry load; jack reporting and extra formats open | S for the tests in tree; C for the hardware record in `t2-linux-compatibility.md` | none for 5BSD |
| LinuxKPI | source LinuxKPI | adds SDIO bus, FullMAC Wi-Fi, OF, clk (for Pi 4 / Zero 2 W brcmfmac); "physical Pi boot, Wi-Fi ... validation remain outstanding" per its own commit | unchanged copy of the base plus `linuxdrv` providers | S; the SDIO work is unvalidated on hardware by the author's own statement | candidate, not imported (see below) |
| `ntsync` | upstream | upstream | upstream (`linux_ntsync`) | S: same files in all three | none |
| Tests and audit | `tests/sys/compat/linux` | 227 `linux_*` programs in `tests/sys/kern`, a QEMU ZFS-root gate, DTrace observation profiles | 2 freestanding probes (`tests/linuxabi`), an ELF/syscall auditor (`tools/linuxabi`), `abi-matrix.json`, a Docker smoke script | S for existence; T for results | import tests together with each feature |
| Build wiring of the Linuxulator | make | make and generated Bazel | `linux_common`, `linprocfs`, `linsysfs` in Bazel; **no `linux64`** | S, N | **P0 prerequisite** |

## Actions

### Upstream to 5BSD (prepared locally, nothing opened)

Only one item passes the bar of being correct, small and absent from 5BSD: the arm64 musl loader brand. Everything else of ours that 5BSD lacks is either
a bring-up shim that grants nothing (see above), or a different architecture (the `.ko` loader), or already done better in 5BSD. The staged patch is
under `~/Src/ext/5BSD-prs/` in the preparing host's checkout (not in this repository). It was not built in the 5BSD tree.

### Import into Daemonarchy

Order of work, with the reason for the order:

1. **P0: a `linux64` (and `linux`) module in Bazel** for amd64 and arm64, with the genassym and VDSO steps. Without it nothing below can be built or booted
   through the monorepo, and the stored patch cannot be retired.
2. **`linsysfs` CPU topology, CPU lists, `/sys/devices/virtual/net`, net class statistics and THP files** from 5BSD (3-way merged against 5BSD's FreeBSD base;
   the merge is conflict-free), with the one kernel helper `cpu_physical_topology()`. `linsysfs` already builds in Bazel, so this is the first import that
   needs no P0.
3. The new files with no dependency on kernel rewrites: `linux_pidfd.c`, `linux_signalfd.c`, `linux_aio.c`, `linux_quota.c`, `linux_remap.c`, `linux_perf.c`
   (each pulls small hooks into `sys/file.h`, `kern_sig.c` and the syscall tables); then the syscall-table and `linux_file.c`/`linux_misc.c` batches.
4. Kernel-wide pieces that must be reviewed as kernel changes, not as Linux compatibility: pseudofs v3 (needed by the full `linprocfs`), inotify path identity,
   FUSE per-open handles, the rseq scheduler hook, `PT_KERN_SEIZE`.
5. Not to import: the 5BSD Bazel wiring (generated for its own layout), the riscv64 backend, the SDIO/FullMAC stack until it is validated on hardware and wanted
   for a Daemonarchy Pi board (the loader route already covers Pi VideoCore; Pi Wi-Fi is not in scope), 5BSD's MAC and security modules (see the evaluation).

Replace, do not keep: the patch's no-op `unshare`/`setns`, `chroot`-based `pivot_root`, the filter-accepting `seccomp`, the `dockerd` name test and the
fake namespace and `max_user_namespaces` values, once real namespaces exist. Until then they should be marked experimental wherever they are enabled.

## Limits of this comparison

- I read source and git history. I built nothing from 5BSD and ran none of its tests. All behaviour statements about 5BSD at run time are unverified.
- Implemented-syscall counts come from the `syscalls.master` entries minus the `DUMMY()` files; a handler can exist and support few options (5BSD's own
  documents say so). Quality of individual handlers was sampled, not audited.
- The patch's claims in [the Linux ABI spec](linux-abi-spec.md) about a live Docker run were not reproduced here.
- 5BSD `dev` and FreeBSD `main` diverge from a 2026-10-08 base; differences caused by FreeBSD commits after that date (for example in `linsysfs`) are not
  5BSD's work and were excluded when merging.
- Authorship: the two main author names in 5BSD history and the agent-marked commits are public in the repository; nothing about them was assumed beyond that.
- The Daemonarchy base revision is the merge base of the pinned source import; later upstream cherry-picks into `pkgs/kernel` (for example GPIO interrupt
  work) exist in `main` and were not enumerated; they do not touch `linuxabi`, `linprocfs`, `linsysfs` or `linuxkpi`, which compare equal to the base.
