# 1.7 Bazel build performance measurements (amd64-freebsd)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** pending; the measurements below are for amd64-freebsd only and aarch64 was not measured

Measured 2026-12-22 on the farm worker amd64-freebsd: 8 vCPU Skylake, 8,541,151,232 bytes RAM, FreeBSD 16.0-CURRENT, ZFS, 16 GiB swap, Bazel 9.3.3,
tree at commit 207200b363 (matches main at the time). Every build ran as a farmd `bazel` task. x86 only: aarch64 was not measured.

## What was built

The target set is 1,621 targets chosen by the previous measurer, not a `bazel query`-defined buildworld. 1,606 are under //pkgs (libc 556, sysutils 248,
devel 197, net 176, core 133, toolchain 80, security 78, filesystems 63, and smaller groups) and 15 are //system, //sdk and //tests targets. It
excludes the other 906 //pkgs targets (list B) and the kernel, ports and Nix packaging. It is therefore not equal to `make buildworld`.
It does pull in LLVM, Clang and LLDB built from source (//pkgs/toolchain/clang-dev).

## Cold build

Fresh --output_user_root, no remote cache, `--config=freebsd --keep_going`, `--jobs=6 --local_resources=memory=4900`, JSON trace profile with target labels.

| Measure | Value |
|---|---|
| Wall clock (BEP wallTimeInMs) | 9,640.9 s (160.7 min) |
| Loading + analysis | 28.9 s; execution started at 10.8 s |
| Actions | 40,870 executed, 53,215 created; 45,152 targets configured; 1,396 packages loaded |
| Critical path | 205.4 s (152.7 s of it one Clang Registry.cpp compile) |
| Runners | processwrapper-sandbox 34,137; internal 6,733 |
| CppCompile | 30,433 actions, user 50,516 s, system 2,173 s |
| CppLink | 1,675 actions, user 108 s, system 60 s |
| Genrule | 1,484 actions, user 563 s |
| Time with all 6 slots busy | 7,827 s of 9,628 s (81%); mean concurrency 5.62 |
| Bazel server CPU | 4,250 s |

Compile time by target (profile, summed seconds): libllvm 17,800; libclang 14,086; liblldb 7,021; libllvmextras 1,731; libcrypto 1,274; llvm-tblgen 1,265;
libc 1,264; libc++ 751. The first three are 38,907 s of 53,324 s of compile time (73%). The slowest single actions were Clang/LLVM compiles of 70 to 153 s.
Repository fetches: 191 events, 81 s summed over threads; the largest were rules_kotlin 8.6 s, freebsd_sysroot 7.4 s, protobuf 5.6 s.
No upstream_build recipe actions are in this set, so per-recipe unpack cost was not measured.

The profile was written with --experimental_profile_include_primary_output, which makes Bazel merge small actions; the profile holds 17,405 action
events against 40,870 executed, so use the table above for counts and the profile for durations.

### Duplicate compiles across configurations

From the profile: 3,354 compiles in the exec ("[for tool]") configuration took 2,919 s; 2,551 sources were compiled in both the exec and target
configuration, of which the exec side cost 2,815 s (5.3% of compile seconds). A second target configuration (freebsd-fastbuild-ST) accounted for 2,714
compile events, 1,378 s (2.6%). Together about 8% of compile time is a second compile of the same source.

### Memory and the earlier lost run

The first cold attempt (same targets, --jobs=8, default RAM limit) was lost at about 38.7k of 40.9k actions when the host rebooted at about 13:10.
Cause unknown: /var/crash held only `minfree` and /var/log/messages restarts at boot. Its partial profile (20,538 events, 5,409 s) showed 83% of
the time at 8 concurrent actions. In the --jobs=6 rerun a once-a-minute sample of memory showed minimum free 87,945 pages (343 MiB), peak swap use
226,868 KiB, and ZFS ARC at 2.87 GB in one sample (vfs.zfs.arc.max left at 0, i.e. unset). No reboot occurred. That the --jobs=8 run died from memory
pressure is a hypothesis; the --jobs=6 run shows the host reaching its free-memory floor and swapping.

## No-op and incremental (same root, --jobs=6)

| Build | Elapsed |
|---|---|
| No-op right after the cold build | 25.2 s (1,648 action cache hits) |
| No-op, second and third | 1.77 s (after restoring the edit; 1 compile) and 1.15 s |
| One leaf source changed (comment added to pkgs/core/cat/cat.c) | 2.10 s, 2 actions: 1 sandboxed compile, link was a cache hit |

## Sandbox cost (single run each, fresh roots)

Subset: the first 60 //pkgs/core targets of the list. It pulls in 13,762 actions, because of the toolchain and sysroot.

| Strategy | Elapsed | Critical path | Actions |
|---|---|---|---|
| default (processwrapper-sandbox) | 880.2 s | 89.9 s | 13,762 |
| --spawn_strategy=local | 678.3 s | 75.9 s | 13,381 |

Local was 23% faster. The sandbox run came first and both started cold, so file cache effects may favour the second run; this is one pair of runs.

## Comparison

- `make buildworld` baseline: about 2 h on this host (not rerun). This cold build took 160.7 min at 6 jobs for a different, partly larger set (it
  includes LLDB and the daemonarchy //system targets). It is not a like-for-like comparison.
- The macdaemon cold `//build/nix/world:all` went from 15,439 to 52,131 actions in about two hours at --jobs=10 on 16 threads; this run executed
  40,870 actions in 160.7 min on 8 vCPU at --jobs=6.
- Farm records: 345 tasks, 27.7 task-hours, 163 failed tasks accounting for about 17.9 of those hours.
- Arithmetic from the measured CPU time: 52.7k s of compile CPU spread over 8 vCPU is 6,590 s (110 min), so even perfect 8-way use cannot reach 2 h
  minus a margin for this set on this host.

## Ranked causes and fixes

1. LLVM, Clang and LLDB compiled from source: 73% of compile seconds. Fix: take the clang-dev toolchain from the shared build cache or a prebuilt base
   image instead of building it in every cold world. This preserves outputs if the cache holds the same bits.
2. Compute and memory limits of the worker: 8 vCPU and 8 GiB RAM. --jobs=6 left 2 of 8 slots idle (81% of time at 6) and still hit 343 MiB free and
   swapped; --jobs=8 was followed by a reboot. Fix: more RAM, cap ZFS ARC (vfs.zfs.arc.max) and then use --jobs=8; run cold world builds on a larger
   worker.
3. Sandbox overhead: 23% on the subset. Fix: use `--spawn_strategy=local` (or sandboxing only for generator actions) for farm builds that are
   already isolated in a worker; check that outputs are byte-identical before adopting it.
4. Second compile of the same source in the exec and extra target configurations: about 8% of compile seconds. Fix: build tools in one configuration
   (share exec and target objects where flags match).
5. Retried failures: 17.9 of 27.7 farm task-hours were failed tasks, nearly all agents iterating on recipes. Fix: a cheap `bazel build --nobuild` or
   analysis check before a full task, and limits on retries.
6. Not a significant cost here: Bazel start and loading (analysis 28.9 s of 9,641 s), repository fetch (81 s summed), no-op (1.2 to 25 s), incremental
   leaf change (2.1 s). Per-recipe re-unpack of upstream trees was not in this target set and is not measured.

No speedup was implemented: none above is proven output-preserving by this run.

## Update (2026-12-24): farm world builds with the shared cache, runs 10 to 16

The measurements above are one worker, no remote cache, 2026-12-22. Later runs through farmd with the shared Bazel cache (S3 tier) are recorded in
[the farm world build record](farm-world-build-2026-12-23.md) (runs 10 to 16); the numbers below are copied from it, not remeasured, and that record has the commits and the caveats.

| Run | What | Wall | Remote cache hits |
|---|---|---|---|
| 10 | `msibsd` (amd64), 34,298 actions | 100 s | 89% |
| 10 | `macdaemon` (amd64), 32,617 actions | 163 s | 93% |
| 10 | `yowza` (aarch64, whole list on one VM), 45,154 actions | 3,047 s | 72% |
| 10b | `freebsd` (amd64, 2,592 targets), 45,498 actions | 2,260 s | 71% |
| 13 | amd64, `fanout.py`, 3 workers, 2,592 targets | 546 s | not stated |
| 13 | aarch64, `fanout.py`, 1 VM, 2,592 targets | 2,618 s | not stated |
| 14 | amd64 3 workers / aarch64 3 VMs, 36/36 chunks each | 524 s / 1,096 s | not stated |
| 15 | amd64 / aarch64, 7 workers, 36/36 chunks | 518 s / 742 s (a rerun of the aarch64 half: 776 s) | not stated |
| 16 | amd64 / aarch64, 7 workers, 36/36 chunks | 547 s / 734 s | not stated |

Read against the cold build above: a cold single-worker build of the 1,621-target set took 9,641 s; the same class of work with the cache warm and the 2,592-target list split over
workers takes under 10 minutes on amd64 and about 12 minutes on aarch64 (runs 15 and 16). Different target sets and commits, so this is not a like-for-like speedup. aarch64 was measured here
only through the farm record above; no cold aarch64 profile like the table at the top exists.
