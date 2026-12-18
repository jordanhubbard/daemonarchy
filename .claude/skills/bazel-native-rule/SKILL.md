---
name: bazel-native-rule
description: Write and verify a native Bazel rule for one FreeBSD src component (a program or a library) in daemonarchy-src, from its Makefile, on amd64 and aarch64. Use when asked to extend BAZEL-001 with more components.
---

# Native Bazel rule for a src component (1.7)

Procedure for an agent, from the runs recorded in [the 1.7 plan](../../../docs/roadmap/release-1.7.0.md). Hosts, users and keys come from the operator at run time; never write them into the repository. Whether `make -V` may be used to read Makefiles is an open operator question in the plan; until it is answered, use it only at authoring time and say so in the PR.

## 1. Read the Makefile as make sees it

In the component directory run `make -m <tree>/share/mk SRCTOP=<tree> -V SRCS -V LIBADD -V CFLAGS -V SHLIB_MAJOR -V .PATH`. Send stderr to `/dev/null`, or its error text lands in `SRCS`. For another CPU add `MACHINE`, `MACHINE_ARCH`, `MACHINE_CPUARCH`, `TARGET` and `TARGET_ARCH`.

- **Resolve every source along `.PATH`, in order.** The first directory that has the file wins. A component can carry its own copy of a file that a sibling also has (`quotacheck/preen.c` against `fsck/preen.c`); taking the wrong one built and then crashed. Check with `ls` in each `.PATH` directory.
- Sources from another directory need `exports_files` in that directory's `BUILD.bazel` (create one if missing) and a label such as `//sbin/fsck:fsutil.c`.
- Files a source includes as text (`#include "x.c"`, `.S` files that include `.S` files) go in `textual_hdrs`, not `srcs`.
- Headers from `lib/libc` and similar: a filegroup in that package, `-I` in `copts`.
- Options like `MK_CASPER` become `bool_flag` knobs in `//config`, default as in `src.opts.mk`.

## 2. Write the rule

- Programs: `cc_binary`. A library `LIBADD` is either `deps = ["//lib/x:x"]` (linked in from source, the static archive) or linked shared by path with `shared_link` from `//build:lib.bzl` (as shipped: NEEDED, no RUNPATH). Match what the system binary's `readelf -d` shows.
- Libraries: `freebsd_lib` in `//build:lib.bzl` (static archive, header-only target, versioned `.so`). Give it the Symbol.map and Versions.def the Makefile uses.
- Per-CPU lists use `select` on `@platforms//cpu:x86_64` and `aarch64`.
- Leave a comment naming the Makefile and the variables the list came from.

## 3. Verify on both CPUs

Build on the amd64 builder and the aarch64 builder (`bazel build --config=freebsd`, `JAVA_HOME` set). Then, as an unprivileged user:

- Programs: compare output and exit status with the system binary over usage, error paths and safe real input. Feed `</dev/null` to every run (a program that reads stdin hangs otherwise). Take the exit status from the program, not from a filter after a pipe (`${PIPESTATUS[0]}`). Filter only what differs between any two runs (ASLR pointers, times, random ids) and say what you filtered.
- Libraries: `nm -D --defined-only` symbols and `objdump -T` versions against the system library, `readelf -d` for soname, NEEDED and no RUNPATH, and a test program that prints results run against both. Run programs against the Bazel-built library with `LD_LIBRARY_PATH` and confirm with `ldd`.
- Never run what changes state or needs privilege (mounts, suspend, accounting, writes to devices). Use throwaway files such as a `truncate`d image. Build such programs and compare usage and errors only, and say so.
- Stop only processes you started, by PID.

## 4. Land it

Changes reach `main` first. Open a PR in `daemonarchy-src` with the evidence and limits, then a roadmap note in `daemonarchy`. Do not merge without the operator's standing approval. Count comparisons, say what was not run, and do not call a component done beyond what was compared.
