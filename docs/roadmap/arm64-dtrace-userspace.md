# aarch64 DTrace userspace tracing (USDT, then the pid provider)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** pending; done when M1 (USDT) has a recorded run on an aarch64 guest with our kernel and `fasttrap.ko`, and the milestones below are either closed or moved to the queue

Operator request (2026-12-29): userspace tracing with DTrace on aarch64, USDT first, then the pid provider. Not on the 1.7.0 release critical path: it must not
take farm slots from the release rebuild. This page records what is true in this tree, the gaps, and the plan. It is a plan, not a result; the
state column is updated as milestones are proved.

## 1. Claims checked against this tree

An outside analysis (a public comment, read from FreeBSD main source, not run) made the claims below. Each was checked here by reading the vendored files; none
was run. "Holds" means true of this tree, not of FreeBSD main.

| # | Claim | Result | Evidence in this tree |
|---|---|---|---|
| 1 | fasttrap is built for amd64 and powerpc only | Holds in spirit, i386 aside | `pkgs/sysutils/dtrace-kmod/fasttrap/BUILD.bazel` lists only `uts/intel/dtrace/fasttrap_isa.c` with the `uts/intel` include path and `archs = ["amd64"]`. `dtraceall.c` guards its `MODULE_DEPEND(fasttrap)` with `amd64 \|\| i386 \|\| powerpc`. No powerpc ISA tree is vendored, so only the Intel file builds. `build/nix/world/incompat.bzl` lists `pkgs_sysutils_dtrace-kmod_fasttrap` under the aarch64 incompatible set, so the world set leaves it out. |
| 2 | `uts/aarch64/sys/fasttrap_isa.h` is a placeholder | Holds | It defines only `fasttrap_instr_t` (`uint32_t`) and a `XXX` comment. `uts/aarch64/dtrace/fasttrap_isa.c` is 29 lines: the CDDL header and nothing else. |
| 3 | libdtrace aarch64 `dt_isadep.c`: return probe is a stub, entry and offset have code | Holds | `pkgs/misc/opensolaris/opensolaris/lib/libdtrace/aarch64/dt_isadep.c`: `dt_pid_create_return_probe()` logs "unimplemented" and returns `DT_PROC_ERR`; `dt_pid_create_entry_probe`, `dt_pid_create_offset_probe` and `dt_pid_create_glob_offset_probes` are implemented (4-byte aligned offsets). |
| 4 | Kernel tracing on arm64 (fbt, kinst, sdt, profile, systrace) exists | Present in the tree, not run | `fbt` and `kinst` have `aarch64` sources and per-arch selects in `pkgs/sysutils/dtrace-kmod/{fbt,kinst}/BUILD.bazel`; `dtrace` builds `cddl/dev/dtrace/aarch64/*`; `sdt`, `profile`, `systrace` are arch-neutral and built for both arches (`kmod()` default `archs`). `systrace_linux` and `systrace_linux32` are aarch64-incompatible. |
| 5 | USDT was expected to be straightforward (review D22360), the pid provider more work | Unverified | The review is not in the tree and was not fetched. See section 2 for what the tree shows, which agrees with the second half. |

Findings the claims did not mention, all from the tree:

- **The arm64 trap path has no userspace fasttrap hooks.** `arm64/arm64/trap.c` has `dtrace_trap_func` and `dtrace_invop_jump_addr` (kernel side) but no call
  of `dtrace_pid_probe_ptr` or `dtrace_return_probe_ptr`; a user `BRK` becomes `SIGTRAP`. amd64 calls both from `trap.c`. `kern/kern_dtrace.c`, `sys/dtrace_bsd.h`
  and the generic `fasttrap.c` already define the pointers, scratch-space code (`fasttrap_scraddr`) and the thread state.
- **`dt_link.c` already has an aarch64 `dt_modtext()`** (call to `nop`, tail jump to `ret`) and aarch64 DOF relocations (`R_AARCH64_PREL64`). It does not tell
  is-enabled sites from probe sites: both become `nop`, so the result register `x0` is not zeroed and an is-enabled probe reads as true even with no consumer.
  The x86 code clears `%eax` for is-enabled sites.
- `fasttrap_impl.h` selects `fuword64` for `__amd64__` only, so a 64-bit aarch64 build would use the 32-bit accessors.
- `dtrace_getufpstack()` in `cddl/dev/dtrace/aarch64/dtrace_isa.c` is a stub that prints `IMPLEMENT ME`; `ustack()` uses `dtrace_getupcstack`, which is implemented.
- The `uts/aarch64` tree has no `dtrace_subr` hooks for signals delivered while a thread runs from scratch space (amd64 has `dtrace_safe_defer_signal`
  and `dtrace_safe_synchronous_signal`).
- No `modules/` Makefiles are vendored: the Bazel `kmod()` rules in `pkgs/sysutils/dtrace-kmod/*/BUILD.bazel` are the only module build.

## 2. Design

FreeBSD's fasttrap executes the displaced instruction out of line in a per-thread scratch slot in the traced process, then traps back. aarch64 follows
that, with the usual fixed-width simplifications:

- **Tracepoint**: replace the 4-byte instruction at the probe address with `BRK #FASTTRAP_IMM` (`0xd4200000 | imm << 5`, comment value in `ESR_EL1`). The kernel
  dispatches an EL0 `BRK` whose comment matches to `dtrace_pid_probe_ptr`; any other `BRK` is an ordinary `SIGTRAP`.
- **Return trap**: the scratch slot holds the displaced instruction followed by `BRK #FASTTRAP_RET_IMM`, dispatched to `dtrace_return_probe_ptr`, which restores
  the next pc.
- **Emulated in the kernel (position dependent or control flow)**: `B`, `BL`, `B.cond`, `CBZ`/`CBNZ`, `TBZ`/`TBNZ`, `ADR`, `ADRP`, `LDR` (literal), `RET`/`BR`/`BLR`,
  and `NOP`. All other instructions run out of line. Exclusive load/store pairs (`LDXR`/`STXR` families) cannot be stepped out of line safely and are refused at
  tracepoint creation.
- **Arguments**: `x0` to `x7` through `fasttrap_anarg()`; further arguments from the stack; USDT argument maps read `x0..x7` then the stack.
- **Is-enabled**: the linker rewrites the site to `mov x0, #0`; an enabled probe makes the kernel set `x0` to 1 and skip the instruction.

## 3. Gaps and milestones

| Milestone | Scope | State |
|---|---|---|
| M1: USDT on aarch64 | Kernel: EL0 BRK dispatch in `trap.c`. fasttrap: `uts/aarch64/sys/fasttrap_isa.h`, `uts/aarch64/dtrace/fasttrap_isa.c` (install/remove, `fasttrap_pid_probe`, `fasttrap_return_probe`, emulation, argument fetch), `fasttrap_impl.h` 64-bit accessors. libdtrace: is-enabled encoding in `dt_link.c`. Packaging: per-arch select in `fasttrap/BUILD.bazel`, drop the aarch64 incompatible entry, `fasttrap` in the aarch64 module set | **merged (#1312, #1313, #1314), not yet run**: `fasttrap.ko` and libdtrace build on the amd64 farm; `fasttrap_isa.c`, `fasttrap.c` and `trap.c` pass a local clang `-Wall -Werror` check for aarch64-freebsd; the aarch64 kernel build and the QEMU run are pending (farm busy with the release rebuild) |
| M2: pid provider, entry and offset | `pid$target:::entry` and `pid$target:<fn>:<off>` use the same fasttrap path; needs `dt_pid_create_entry_probe`/offset (present) and a symbol lookup through libproc on aarch64. Needs a function-boundary check (`ftp_faddr`, `ftp_fsize`) | planned |
| M3: pid return probes | `dt_pid_create_return_probe()` in `lib/libdtrace/aarch64/dt_isadep.c`: a scan of the function for `ret` and for branches leaving it, one tracepoint each (the `FASTTRAP_T_RET` and branch-out cases of `fasttrap_return_common`) | **userland merged (#1313), not yet run**: the scan was run on the host against a hand-made instruction sequence; the kernel side is in M1 |
| M4: other gaps (notes only) | `cpc` provider through hwpmc on aarch64; `stack()` / `ustack()` as values (`dtrace_getufpstack` stub); error injection (`dtrace -w` style fault injection, kernel `kinst`/`fbt` side); signals while in scratch space | tracked here, not scheduled |

## 4. Test plan

1. Build the aarch64 kernel and `fasttrap.ko` through the farm (arm64 workers, one task per node, honour 503, queue behind the release rebuild). Compile-only check
   of the touched amd64 targets to show no regression.
2. Boot the 1.7 arm64 image in QEMU/KVM with AAVMF on sparky using the installer-media harness (`tests/installer-media/acceptance.cc`) with that kernel and module;
   no real hardware and no farm worker loads an untested module.
3. In the guest: load `dtrace` and `fasttrap`, run a small program with a USDT provider, and run `dtrace -n 'testprov*:::probe'` against it with and without
   is-enabled probes. M2: `dtrace -n 'pid$target:a.out:main:entry' -c ./a.out`. Record the exact D scripts and output.
4. The acceptance case `arm-dtrace` of `tests/installer-media/acceptance.cc` (`acceptance --arch aarch64 --image IMG --work DIR --kit KITDIR arm-dtrace`; KITDIR holds `kernel`, `fasttrap.ko`, `libdtrace.so.2`, `crt1.o`, `crti.o`, `crtn.o`) does steps 2 and 3. The medium's loader loads the kernel under test from a second disk (`boot disk1p1:/kernel`), the commands are typed at `ttyv0` through the QEMU monitor (`sendkey`; the PL011 serial line has no carrier signal and a shell on it exits at once on the current medium), the test program is built in the guest with the image's `clang`, `ld.lld` and `dtrace -G` (the medium has no libc headers, so `tests/dtrace-aarch64/usdt_test.c` declares what it uses), and the guest writes its output to the payload disk, which the host reads back.

Receipt, 2026-12-30: `acceptance --arch aarch64 ... arm-dtrace` passed all seven checks on sparky (QEMU/KVM, AAVMF). Kit: the arm64 farm build of `15f6ea1c3a`
(kernel, `fasttrap.ko`, `libdtrace.so.2`, `crt*.o`); medium: the 2026-12-28 `installer_image_arm64_base`. `fasttrap.ko` loaded; the USDT probes and the
is-enabled probe behaved; `pid$target::work:entry` fired ten times with x0 as arg0; `pid$target::work:return` fired with the return values. Two defects were in the
guest script, not in the kernel or libdtrace: `dtrace -G` needs an `ld` (the medium has only `ld.lld`), and `LD_LIBRARY_PATH=/mnt` was set only for `dtrace -G`, so
the later `dtrace -n` runs used the medium's own libdtrace, whose return-probe function is a stub ("unimplemented"). Not yet run: real hardware, BTI/PAC binaries,
the exclusive-monitor refusal cases.

## 5. Risks

- Out-of-line execution needs an executable per-thread scratch page in the user process; hardened or W^X-enforcing processes cannot be traced (as on amd64).
- Emulation errors corrupt the traced process; the classifier must be conservative and refuse, not guess.
- Exclusive-monitor sequences, `BTI` landing pads and `PAC` instructions change what may be displaced. A `BTI` landing pad moved into the scratch slot is
  harmless, but a tracepoint on one must keep the landing pad semantics for the next instruction; this is to be measured on BTI-enabled binaries.
- A tracepoint between a load-exclusive and its store-exclusive clears the exclusive monitor on every hit, so such a loop never completes while the probe is enabled (the instructions themselves are refused; the neighbours are not).
- Signals delivered while a thread is in its scratch slot can skip the return probe (no `dtrace_safe_*signal` equivalent yet).
- The kernel change in `trap.c` is a modification of the vendored FreeBSD kernel on `main` only; it is cherry-picked to no 1.6.x branch.
- aarch64 verification trails and never blocks a merge (standing rule); the amd64 build and GitGuardian gate merges.
