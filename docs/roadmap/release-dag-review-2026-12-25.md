# Release DAG review, 2026-12-25

- **Status:** partial
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** scoped findings and remaining work below; [farm record](farm-world-build-2026-12-23.md). This audit is not release acceptance.


Operator order: "review the DAG to ensure that it's accurate." The release scheduler (`farmctl build release`, `system/farmd-cpp`: `release_graph.*`, `release_dag.*`, `sched.*`) orders the build from one `bazel query` graph (6,583 nodes, 16,510 edges). This is what was checked, what was wrong, what was fixed, and what is left. Tool: `farmctl build release --verify-graph` (new, below).

## Verdict

The graph is a faithful copy of **what `bazel query` sees**, and the scheduler orders it soundly. It is **not** what Bazel builds for one ABI, in three ways:

1. **Foreign-ABI nodes** (found, fixed behind `--abi-graph`): the union graph holds both CPUs' branches of every `select()`. The amd64 run built `//pkgs/kernel/core:kernel_arm64_gen`, which failed and blocked 201 nodes.
2. **Missing toolchain edges** (found, fixed behind `--abi-graph`): about 270 nodes (all of `//build/sysroot`, the cc toolchain) are in every C target's real closure and in none of its graph edges, so a leaf like `//pkgs/core/basename:basename` is "ready" at level 0 and every chunk builds the sysroot itself.
3. **Edges Bazel cannot have** (found, linted): `.pc` `Requires` of a dependency that the dependent does not list (nix needing libnghttp2 through libcurl.pc; libpng needing zlib). Not a graph bug: a BUILD bug the graph cannot see. `--verify-graph` now lists the candidates.

Also found and fixed: a stale `@source_refs` name that made three GPU kernel-module packages unanalysable (the three aarch64 `FAILED` of the last run), and query errors that were silently discarded.

## Method

- Reproduced the driver's two queries (`kind("rule", deps(set(...)))` and `deps(set(...))`, `--noimplicit_deps --keep_going`, `--output=label|graph`) on sparky (`bazel-9.3.3`, `--output_user_root` and `--disk_cache` on the puck volume) and compared with the cache of the last run: 6,585 rule nodes, 6,588 nodes with wanted, 16,525 edges against 6,583 and 16,510. The only edge difference is `//pkgs/drivers-gpu/rpi-videocore-linux:extract_videocore_kmods -> //build/tools:debkmods`, a later commit; the five extra nodes are the same commit. The method is reproducible. (This query ran in a sibling checkout of main of about the same age, because a shared scratch wrapper was overwritten by another agent partway through; I re-ran nothing on my own tree for it, as the cold source-repo fetch exhausted the volume's inodes and I expunged my output base.)
- `cquery` of the FreeBSD configs cannot run on sparky: the `freebsd_sysroot` repository rule needs a clang `/usr/bin/cc` (`-print-resource-dir`). Everything that needs `cquery` was run on **amd64-macdaemon** (read only: `bazel cquery`/`query` over ssh as `farmctl` does, tree `~/bz/farm/9f346d07e9a7`, output root `~/bz/farm-out/verify`; no build, no farmd task, no restart, no other worker). The graph under test is the cache of commit 87998af; the tree there is 9f346d0, which differs only in files outside the sampled closures (dnix, mkset).
- Compared, per ABI (`--platforms` = `--host_platform` = `//build/platforms:freebsd_<abi>`, `--config=freebsd`): the closure of a label under the graph against `cquery` `kind("rule", deps(L))` (toolchains and implicit deps included) and against `query` with implicit deps. Sample: 21 labels chosen for variety (leaf `zlib`, cc_binary `basename`, library `libcam`, genrule-heavy `openssl`, `python312`, `lua54`, `py-sqlite3`, `nix`, `curl`, `git`, `glib20`, `nss`, `flac`, `omacut`, `libinput`, `ar` (toolchain), `kernel`, `drm-612-kmod`), both ABIs.
- Checked the order by driving the real `Scheduler` over the real 6,538 (amd64) and 6,351 (aarch64) node graphs.
- Cross-checked the `Requires:` of every `*.pc`/`*.pc.in` under `pkgs/` against the direct deps of every node.
- Replayed the failures of every past release run (`~/.local/share/farm-o13y/release-*`) and, read only through the macdaemon tunnel (`farmctl task list/logs`), the task logs of the failed chunks.

## Findings

### (b) The union graph is not per ABI: confirmed, fixed behind `--abi-graph`

`kbi` is `alias(actual = select({":kernel_cpu_amd64": ":kbi_amd64", ":kernel_cpu_arm64": ":kbi_arm64"}))`. `query` follows both, so every GPU kernel module pulls `kernel_arm64_gen` into the amd64 closure. Release run 20261225-0819: `FAILED //pkgs/kernel/core:kernel_arm64_gen (amd64) blocks 201 labels`; its log: `cc: error: unsupported option '-mbranch-protection=' for target 'x86_64-unknown-freebsd16.0'`.

Sampled closures (graph minus cquery): `//pkgs/drivers:kernbuild_arm64` is in the graph closure of `zlib` for amd64 (and `kernbuild_amd64` for aarch64); the amd64 closures of nearly every C label also hold `//pkgs/libc/libc:gen_aarch64_string`, `libsys:stubs_aarch64`, `libcrypto:buildinf_aarch64`, `crypto_a64`, `libcompiler_rt:lse_wrappers`, `libmd:md_arm64_*`; the aarch64 closures hold `stubs_amd64`, `buildinf_amd64`. Across the sample: 57 extra nodes for amd64 (32 with the other CPU in the name), 19 for aarch64. The unsampled nodes that the name does not give away (e.g. `crypto_a64_so`) are in the same set: the name test is only a hint.

Fix: `farmctl build release --abi-graph` reads one graph per ABI from `cquery` under that ABI's platform (cached per commit and ABI, key `cquery2`). Validation: with `--abi-graph` the graph closure equals the cquery closure for all 8 sampled labels on both ABIs (`8 identical, 0 extra, 0 missing`, `--verify-graph --abi-graph --sample 8`), including the toolchain and kernel implicit edges. Not the default: it analyses, so it is slower than `query`, and I could only run it on the 21-label sample (about 4 minutes per ABI on a 16 GiB worker for 276 nodes, closer to 500 with the toolchain), not on the whole 6,500-node closure. Run it once on the query worker (ubumeh, most memory) before making it the default.

### (a)/(c) Edges `--noimplicit_deps` and `query` cannot give: confirmed, fixed behind `--abi-graph`

- **Toolchain resolution.** `query` has no toolchain edges at all. Every cc target's `cquery` closure has 204 (aarch64) or 203 (amd64) nodes that the graph lacks: `//build/sysroot:*` (headers, `libs`, `overlay`, `compiler_root`, the generated rpc/rpcsvc sources), the cc toolchain. `basename`: graph closure 1 node, cquery 271 (aarch64) / 267 (amd64). Effect on the release: all 1,642 level-0 nodes are ready at once and each chunk compiles the sysroot it needs before its own targets, the exact duplicated work the scheduler exists to remove.
- **Implicit deps.** The kernel rules (`kernel_*`) have implicit `//`-labelled attribute defaults that `--noimplicit_deps` drops: `kernel` is 3 nodes in the graph and 326 in cquery, 131 of them implicit (`//build/sysroot:fingerprint*`, `//pkgs/devel/jemalloc:headers`, `//pkgs/devel/libdwarf:dwarf`, ...). This is the only sampled rule class with implicit-only edges.
- No other class of mismatch appeared in the sample: after the sets above the closures agree, so `genrule` `tools`, `data`, `exec` versus target configuration and non-CPU `select()` branches lose nothing that `cquery` sees (the sample has few of the last). Edges between two external repositories are dropped on the worker (`grep -v '"@..." -> "@'`); a `//` node reachable only through such an edge would be lost. None was found: the 6,585 rule nodes of a full-closure query are all reached.

`--abi-graph` fixes both: cquery has the toolchain edges and the implicit deps. A cquery graph is per label (the same label under target and exec configurations is one node), so the toolchain/sysroot bootstrap is a cycle: the cc toolchain depends on the sysroot files, the sysroot is compiled by a cc toolchain (another configuration). The scheduler refuses a cycle, so `break_cycles` (`release_dag.cpp`) drops the edges inside each strongly connected component and makes whatever depends on a member depend on all of them (144 nodes on aarch64, 143 on amd64 in the sample; it is logged).

### Query errors were silently ignored: fixed

The driver reads neither the exit status nor the stderr of the two queries (`--keep_going`: "Results may be inaccurate"). A full-closure query printed 96 `ERROR:` lines. Real BUILD defects among them, found by this review:

- `//pkgs/drivers-gpu/{drm-612-kmod,nvidia-drm-612-kmod,nvidia-kmod}` referenced `@source_refs//:pkgs_drivers_drm_612_kmod` (and `pkgs_drivers_nvidia_*`); after the `drivers-gpu` regrouping (#1129) the repository names carry `gpu_`. Hundreds of `kmod_rule` targets there were unanalysable. These are the three aarch64 `FAILED` (`:dmabuf`, `:license`, `:license`) of the 0819 run. **Fixed** (four labels in three BUILD files); the `deps()` of the three packages now loads clean.
- `//pkgs/net/rabbitmq-c` depends on `//pkgs/devel/popt:pkg`, which does not exist (seen by the first full query). Not fixed here (not in the sampled closures; BUILD owner to decide).
- The rest are source-repository extraction errors on a full disk.

`acquire_graph` now keeps the `ERROR:` lines in the cache (`#error<TAB>text`) and `--verify-graph` prints them and fails on any.

### (d) Nodes counted as built versus real work

Kinds of the 6,583 nodes (cached graph): `kmod_rule` 1,946, `cc_binary` 1,613, `genrule` 1,341, `cc_library` 611, `upstream_build` 385, `daemonarchy_pkg` 248, `filegroup` 172, `nix_pkg` 142, `data_install` 30, `alias` 29, `config_setting` 20, `kernel_kbi` 8, `pkg_root` 7, others. 223 nodes (3.4%: `filegroup` 172, `alias` 29, `config_setting` 20, `bool_flag` 2) have no action of their own and count as "built" the moment their chunk returns; platforms, `toolchain()` and flags are the same. They are harmless but inflate the progress counts. **Fixed for new queries**: platform, `toolchain`, `constraint_*`, `config_setting` and flag kinds are no longer nodes (an edge looks through them); the cached union graph keeps them until its next query. Chunks are built with `--skip_incompatible_explicit_targets`: a target incompatible with the ABI is skipped and counted built. With the union graph that includes the foreign nodes of (b); `--abi-graph` removes them (the build still skips what `target_compatible_with` excludes).

### (e) Order: sound

`--verify-graph` drives the real `Scheduler` (chunks of 100, as in a run) over each ABI's graph and checks that no node is taken before every dependency has been built, none in the same chunk as a dependency, every node exactly once and none left: sound on the full 6,538-node (amd64) and 6,351-node (aarch64) graphs (22 rounds), and on a graph with a cycle it reports the cycle. A `Scheduler` property test exists in `sched_test`; the new check is the same property on the real graphs, on demand. No dangling edge (a dependency that is a `//` label without a node): 0.

### (f) Failures of past runs that were missing-dependency symptoms

From `release-*` and the farmd task logs of the failed chunks (macdaemon, read only):

| Run / task | Failure | Class |
|---|---|---|
| 2150, 2214, 2253, 0122 (task 1798178524) | `nix`: `libstore/meson.build:116: Dependency "curl" not found (tried pkg-config)`, `Package libnghttp2 was not found` (blocked 81 dependents in 2150) | `.pc` `Requires.private` of a direct dep (libcurl.pc -> nghttp2); PR #1182 |
| task 1798183378 | `Package 'zlib', required by 'libpng', not found`; `required by 'freetype2'`; `'bzip2' not found` | same class (libpng.pc -> zlib) |
| task 1798210065 | `Package 'xorg-macros' not found` (x11 libs) | build-time tool package not listed (`tools`/`deps`) |
| 0819 | `kernel_arm64_gen` on amd64; 3 `source_refs` | (b) and the stale names above |
| tasks 1798198007, 1798199596, 1798201096, 1798210065 | `Error downloading https://www.x.org/...tar.xz` | infrastructure (fetch), not a dependency |
| task 1798205849 | `curl`: `config.status: error: Something went wrong bootstrapping makefile fragments` | not classified (needs the full log) |

`python312`, `libevent`, `appstream`, `qt6-base`, `omarchy`, `cairo` failed in single chunks of 2253/2347/0122 with no label named in the report and no task id kept: not classified.

**The pkg-config class is systematic.** `upstream_build` sets `DEP_ROOTS` from the direct `deps` only (`build/rules/pkg.bzl`, `dep_env.sh`), and `PKG_CONFIG_LIBDIR` is only those roots' `.pc` files. So a package that lists `A` must list everything A's `.pc` `Requires`. `--verify-graph` finds the candidates by name: **182 (dependent, A) pairs in 22 (A, B) pairs**, the largest `//pkgs/graphics/png:png` requires `zlib` (35 dependents, among them `libportal`, `libnotify`, `qt6-5compat`), `harfbuzz` -> `gobject-2.0`/`icu-uc`/`cairo`/`glib-2.0` (per-subpackage `.pc`: advisory), `xorgproto` -> `xt`/`xau`, `enchant2` -> `gmodule-no-export-2.0`, `polkit` -> `gio-2.0`, `libuuid` -> `sqlite3`. The match is by name and heuristic (a `.pc` module is not always used); it never fails `--verify-graph`. Adding a missing dep does not change the scheduler's ordering rules, it fixes the build: the scheduler orders exactly the Bazel deps, and a build-time need that is not a Bazel dep cannot be ordered by any graph.

## What changed

- `farmctl build release --verify-graph [--sample N] [--abis ...]`: builds nothing. Prints: schedule soundness, dangling edges, the query errors cached with the graph, the pkg-config gaps, and for a deterministic sample per ABI the cquery closure against the graph's (extra, foreign to the ABI, missing, implicit). Exit 1 when not verified. `release_verify.{hpp,cpp}`, tests in `release_verify_test.cpp`.
- `farmctl build release --abi-graph`: the per-ABI cquery graph with `break_cycles`, kinds filter and `#error` lines (`release_graph.cpp`, `release_dag.cpp`, `sched.cpp` cuts `(config)` from cquery node names). Off by default.
- The three GPU BUILD files.

## Residual risk

- `--abi-graph` was run on a 21-label sample, not on the whole closure; its time and memory at 6,500 nodes are not measured. Do not make it the default until one full run on the query worker, then compare with `--verify-graph --sample 100`.
- The cquery closures were compared with the graph from commit 87998af on a 9f346d0 tree, and `farmctl` runs as the 16 GiB macdaemon worker was in use for a release: the sample is small and sequential.
- The union graph (default) still has (b) and the missing toolchain edges: `kernel_arm64_gen`-style failures on the wrong ABI and duplicated sysroot builds will recur until `--abi-graph` is the default.
- `break_cycles` loses the order inside a bootstrap component (it builds in any order, chunks may build the sysroot twice). The component is the toolchain and sysroot only in the sample; a larger component elsewhere would be logged, not rejected.
- The pkg-config check is by name and covers only `.pc` files in the source tree: generated `.pc` files (meson, cmake) are not seen.
- Exec-configuration-only tool dependencies are in cquery's graph but their order relative to the target configuration is not separated (one label, one node).
- Unclassified past failures: `python312`, `libevent`, `appstream`, `qt6-base`, `omarchy`, `cairo`, `curl` (bootstrapping makefile fragments): their task logs are gone or were not read.
- `//pkgs/net/rabbitmq-c` depends on a missing `//pkgs/devel/popt:pkg` (not fixed).
