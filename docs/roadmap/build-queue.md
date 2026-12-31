# Build queue

The durable list of builds and checks that the roadmap and open pull requests still need, each runnable on any worker of its ABI.
Intent lives here, in git; live state lives on the farm. A host or worker restart loses neither: this file survives, and every open row is a
mesh job whose key is the row ID, replicated across the mesh and moved to another worker of the right ABI when its worker is lost.

## How it works

1. **One row per build or check.** `ID` is stable and unique (`AREA-name`); it is the mesh job key. `Ref` is a full 40-hex commit, so the result
   is about exact bytes; the job fetches that commit onto whichever worker takes it (`$HOME/bz/mirror.git`, then `$HOME/bz/farm/REF`), so the
   commit must be pushed. `Command` runs in that tree, in backticks, with no `|` in it; `$OUT` is a per-row Bazel output root.
2. **Submit through the mesh, never with a bare `task submit`.** `scripts/fleet/build-queue.lua reconcile` submits each open row with
   `farmctl mesh submit --key ID --retries 3 --arch ABI`. A bare `task submit` is lost when its node restarts, which is how the 2026-12-30
   freebsd.local reboot lost the `linux64` build.
3. **Reconcile at the start of every session, and after any host or worker restart.** `build-queue.lua status` shows each row's state;
   `reconcile` submits the rows the mesh does not know. It is idempotent (a key the mesh knows is never submitted twice), and it neither edits this
   file nor resubmits a failed row: only a lost worker is retried automatically; a real failure is for a person to read.
4. **Retrying a failed row.** A mesh key is single-use, so a row that failed and has been fixed is retried under a new ID: add `-r2` (then `-r3`)
   and say in the old row's `Status` what failed (`failed: task ID, reason`). Attempt 1 of the three first rows (2026-12-30) failed in setup, not in
   Bazel: the 2 GiB job limit killed an unbounded `git archive` of the 6.8 GB tree, so the fetch now caps git's memory-mapped pack windows.
   A retry (`-r2`, ...) keeps the Bazel output root of the first attempt (the root is named from the ID without the `-rN` suffix), so it continues from what
   was already built on that worker instead of starting cold. Jobs ask for 28,800 s of wall time (`FARM_WALL`): the node default of 4 hours killed the
   `linsysfs` module build (2026-12-30, `wall time limit exceeded` at 14,405 s, not a compile error) and a job cannot ask for more than the node's maximum.
   Jobs also ask for 6,144 MiB (`FARM_MEM_MIB`): the node default of 2 GiB killed the `linsysfs` module build (`memory limit exceeded` after 833 s, 2026-12-31).
5. **Closing a row.** When a row has succeeded, change its `Status` to `done`, then the receipt (task id, host, date). A receipt is evidence from the
   farm, never a statement that the build should pass. A row held for a reason says so in `Status` and is skipped.

`FARM_ENDPOINTS` (space separated, tried in order, default `http://freebsd.local:7391`) names mesh nodes; `FARMCTL` names the client.

## Queue

| ID | Covers | ABI | Ref | Command | Status |
|----|--------|-----|-----|---------|--------|
| LINUX-linux64-amd64-r3 | 5BSD-002: `//pkgs/linux-compat/linux64` and `linux_common` build (branch `feat/linux64-kmod`) | amd64 | 7ec41d4157948efec020d63065fe643ba29adcee | `bazel --output_user_root=$OUT build --config=freebsd-amd64 --keep_going --curses=no --color=no --noshow_progress --jobs=4 --remote_cache=http://10.11.100.4:9200 --remote_upload_local_results //pkgs/linux-compat/linux64:linux64 //pkgs/linux-compat/linux_common:linux_common` | done: succeeded, task 1798684113-0676d007 on amd64-freebsd, 2026-12-30; amd64 only, not booted; PR #1325 |
| FLEET-1310-amd64-r2 | #1310 amd64 check: `release_progress_test`, `fleet_ops_test` | amd64 | a68261b94ac21948b3248be884b2d08f9e8933a1 | `bazel --output_user_root=$OUT test --config=freebsd-amd64 --keep_going --curses=no --color=no --noshow_progress --jobs=4 --remote_cache=http://10.11.100.4:9200 --remote_upload_local_results //system/farmd-cpp:release_progress_test //system/farmd-cpp:fleet_ops_test` | done: succeeded, task 1798682786-c4dae672 on amd64-freebsd, 2026-12-30; #1310 merged |
| FLEET-1297-amd64-r5 | #1297 amd64 check: `fleet_model_test`, `fleet_service_test`, `fleet_ops_test`, `release_progress_test` | amd64 | 987851733fbde45f86c327ed55e73fa7054d1608 | `bazel --output_user_root=$OUT test --config=freebsd-amd64 --keep_going --curses=no --color=no --noshow_progress --jobs=4 --experimental_repository_downloader_retries=5 --remote_cache=http://10.11.100.4:9200 --remote_upload_local_results //system/farmd-cpp:fleet_model_test //system/farmd-cpp:fleet_service_test //system/farmd-cpp:fleet_ops_test //system/farmd-cpp:release_progress_test` | done: succeeded, task 1798685989-06109f14 on amd64-freebsd, 2026-12-30; #1297 merged |
| LINUX-linsysfs-amd64-r4 | 5BSD-002: `//pkgs/linux-compat/linsysfs` build with the CPU topology, THP and virtual net imports (branch `import/5bsd-linsysfs-cpu-net`) | amd64 | 21e9cc52058c76b926ab95a643a6d451da9604fa | `bazel --output_user_root=$OUT build --config=freebsd-amd64 --keep_going --curses=no --color=no --noshow_progress --jobs=4 --experimental_repository_downloader_retries=5 --remote_cache=http://10.11.100.4:9200 --remote_upload_local_results //pkgs/linux-compat/linsysfs/...` | done: succeeded, task 1798709062-044fd5d5 on amd64-msibsd, 2026-12-31 (compile only; not loaded or booted) |
| LINUX-linsysfs-kernel-amd64-r2 | 5BSD-002: amd64 kernel with `cpu_physical_topology()` (x86 `mp_x86.c`, `sys/smp.h`) from the linsysfs import branch | amd64 | 491f83b292586f900544f11d1f752310e285f31f | `bazel --output_user_root=$OUT build --config=freebsd-amd64 --keep_going --curses=no --color=no --noshow_progress --jobs=4 --experimental_repository_downloader_retries=5 --remote_cache=http://10.11.100.4:9200 --remote_upload_local_results //pkgs/kernel/core:kernel_amd64` | done: succeeded, task 1798702845-632202e0 on amd64-msibsd, 2026-12-31, 650 s with a warm cache; amd64 only, not booted |
| LINUX-linuxdrv-core-aarch64 | linuxdrv_core builds for aarch64 (the x86 interrupt-flag test guarded in linuxdrv_device.c and linuxdrv_pci_kbi.c; branch `fix/linuxdrv-aarch64-irqflag`) | aarch64 | 8812bfc373c881fd0b59b22de32bb6409979ada8 | `bazel --output_user_root=$OUT build --config=freebsd-aarch64 --keep_going --curses=no --color=no --noshow_progress --jobs=4 --experimental_repository_downloader_retries=5 --remote_cache=http://10.11.100.4:9200 --remote_upload_local_results //pkgs/linux-compat/linuxdrv_core:linuxdrv_core` | done: succeeded, task 1798703050-4d1e022f on arm64-lyf, 2026-12-31 (compile only; not booted) |
