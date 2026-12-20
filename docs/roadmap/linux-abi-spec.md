# Linux ABI compatibility specification for Daemonarchy 1.7 (DOCKER-001, MONO-001)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** pending. This specification is derived from direct primary-source inspection of `daemonarchy-src` and Linux `v6.12` LTS on 2026-12-20; kernel implementation and native Linux ELF conformance runs on FreeBSD `amd64` and `aarch64` workers remain open.
- **Method:** automated diff of `daemonarchy-src` (`sys/amd64/linux/syscalls.master`, `sys/arm64/linux/syscalls.master`, `sys/compat/linux/linux_dummy.c`, `linux_fork.c`, `linux_file.c`, `linux_misc.c`, `linux_netlink.c`, `linprocfs.c`, `linsysfs.c`) against upstream Linux `v6.12` LTS (`arch/x86/entry/syscalls/syscall_64.tbl`, `include/uapi/asm-generic/unistd.h`), paired with container/runtime ABI workload analysis and codified in `kernel/linuxabi/abi-matrix.json` and `tools/linuxabi/audit.py`.

## Target ABI baseline

Daemonarchy 1.7 targets **Linux 6.12 LTS ABI parity** on **`amd64`** and **`aarch64`** (`compat.linux.osrelease` bumped from `5.15.0` to `6.12.0` once P0 + P1 gates pass). The canonical machine-readable contract lives in `kernel/linuxabi/abi-matrix.json`, validated by `//tools/linuxabi:audit_test`.

### Measured `daemonarchy-src` baseline vs. Linux 6.12 LTS (2026-12-20)

- **`amd64` (375 Linux 6.12 64-bit/common syscalls):**
  - 277 implemented (`STD`/`NOPROTO`)
  - 73 `DUMMY` (`ENOSYS` stubs in `linux_dummy.c` / `linux_dummy_machdep.c`)
  - 15 `UNIMPL` (legacy obsolete syscalls such as `uselib`, `tuxcall`, `afs_syscall`, `vserver`)
  - 10 missing above syscall 453 (plus 335 `uretprobe`): `futex_wake` (454), `futex_wait` (455), `futex_requeue` (456), `statmount` (457), `listmount` (458), `lsm_get_self_attr` (459), `lsm_set_self_attr` (460), `lsm_list_modules` (461), `mseal` (462)
- **`aarch64` (318 Linux 6.12 64-bit syscalls, excluding 32-bit `*_time64` guards):**
  - 234 implemented (`STD`/`NOPROTO`)
  - 63 `DUMMY` (`ENOSYS`)
  - 11 `UNIMPL` — including **three `amd64`-vs-`aarch64` parity regressions**: `umount2` (39), `sync` (81), and `quotactl` (60), which are implemented on `amd64` but `UNIMPL` on `arm64`
  - 10 missing (`map_shadow_stack`, `futex_wake`/`wait`/`requeue`, `statmount`/`listmount`, `lsm_*`, `mseal`)
- **Partial/stubbed handlers already in `daemonarchy-src`:**
  - `linux_clone3` (`linux_fork.c`): explicitly returns `ENOSYS` for `CLONE_INTO_CGROUP`, `CLONE_NEWTIME`, and `set_tid`, and does not create Linux namespaces (`CLONE_NEWNS`, `CLONE_NEWPID`, `CLONE_NEWNET`, `CLONE_NEWIPC`, `CLONE_NEWUTS`, `CLONE_NEWUSER`, `CLONE_NEWCGROUP`).
  - `linux_mount` (`linux_file.c`): translates only `ext2 -> ext2fs`, `proc -> linprocfs`, `vfat -> msdosfs`, and `fuse* -> fusefs`; lacks `cgroup2`, `sysfs -> linsysfs`, `overlay`, `tmpfs` option translation, `MS_BIND -> nullfs`, and mount propagation (`MS_PRIVATE`, `MS_SLAVE`, `MS_SHARED`, `MS_REC`).
  - `linux_seccomp` (`linux_misc.c`): stub returning `EOPNOTSUPP`/`EINVAL`.
  - `linux_capget` / `linux_capset` (`linux_misc.c`): stubs reporting zero capabilities and rejecting modifications; `linux_prctl` lacks `PR_CAPBSET_DROP` and `PR_CAP_AMBIENT`.
  - `linux_netlink.c`: supports only `NETLINK_ROUTE` (missing `NETLINK_KOBJECT_UEVENT`, `NETLINK_NETFILTER`, `NETLINK_GENERIC`, `NETLINK_SOCK_DIAG`).
  - `linprocfs.c` (80 nodes) and `linsysfs.c` (26 nodes): lack `/proc/<pid>/cgroup`, `/proc/<pid>/ns/*`, `/proc/<pid>/uid_map`, `/proc/<pid>/gid_map`, `/proc/<pid>/setgroups`, `/proc/<pid>/fdinfo/*`, `/proc/<pid>/comm`, `/proc/cgroups`, `/sys/fs/cgroup`, `/sys/devices/system/cpu/cpu*/topology`, and `/sys/class/net/*/operstate`.

## Workload analysis (three binary tiers)

### Tier 1 — Docker & OCI containers (P0, required for `DOCKER-001`)
Target workloads: `dockerd`, `containerd`, `runc`, `crun`, Alpine/Debian/Ubuntu base images, `nginx`, `postgres`, `redis`, `python`, `node`.

1. **`cgroup2` virtual filesystem (`/sys/fs/cgroup`) backed by `racct`/`rctl`:**
   - Enable `kern.racct.enable=1` by default (operator decision, 2026-12-18).
   - Mount type `cgroup2` via `linux_mount` and `fsopen`/`fsmount`; root mount point `/sys/fs/cgroup` exposed by `linsysfs`.
   - Core files: `cgroup.controllers` (reports `cpu memory pids`; `io` omitted until honest), `cgroup.subtree_control`, `cgroup.procs`, `cgroup.threads`, `cgroup.events`, `cgroup.freeze`, `cgroup.kill`.
   - Controllers:
     - `cpu`: `cpu.max` (`rctl pcpu` quota/period cap), `cpu.weight`, `cpu.stat` (`racct` CPU counters).
     - `memory`: `memory.max` (`rctl memoryuse:deny` + OOM event reporting), `memory.high`, `memory.current`, `memory.stat`, `memory.events`.
     - `pids`: `pids.max` (`rctl maxproc:deny` enforced at fork/clone), `pids.current`, `pids.events`.
   - `clone3` `CLONE_INTO_CGROUP` and `/proc/<pid>/cgroup` (`0::<relpath>`) wired to the same cgroup node object.
2. **Linux namespaces over hierarchical FreeBSD jails & VFS:**
   - `unshare`, `setns`, `clone`/`clone3` namespace flags (`CLONE_NEWNS`, `CLONE_NEWPID`, `CLONE_NEWNET`, `CLONE_NEWIPC`, `CLONE_NEWUTS`, `CLONE_NEWUSER`, `CLONE_NEWCGROUP`) backed by hierarchical jails (`VNET` for netns, `sysvipc` for ipcns, per-jail hostname for utsns, per-jail PID view + init reaper for pidns, per-jail root/mount table for mntns, and uid/gid translation tables for userns).
   - Expose namespace handles at `/proc/<pid>/ns/{cgroup,ipc,mnt,net,pid,pid_for_children,user,uts}` and userns maps at `/proc/<pid>/{uid_map,gid_map,setgroups}`.
3. **Container mount & rootfs operations:**
   - Wire `umount2` and `sync` on `aarch64` for immediate architecture parity.
   - Implement `pivot_root`, `openat2` (`RESOLVE_BENEATH`, `RESOLVE_IN_ROOT`, `RESOLVE_NO_SYMLINKS`, `RESOLVE_NO_MAGICLINKS`), and the Linux new mount API (`fsopen`, `fsconfig`, `fsmount`, `open_tree`, `move_mount`, `mount_setattr`) required by `crun` and `runc 1.2+`.
   - Support `overlay` mounts (backed by ZFS clones/snapshots for Docker's overlay2/zfs graphdriver and `unionfs` fallback for ephemeral mounts) and `MS_BIND` via `nullfs`.
4. **Container security & process descriptors:**
   - `seccomp` (`SECCOMP_SET_MODE_FILTER`, `SECCOMP_GET_ACTION_AVAIL`, `PR_SET_SECCOMP`): cBPF filter evaluator hooked into Linuxulator syscall entry supporting `ALLOW`, `ERRNO`, `KILL_PROCESS`/`KILL_THREAD`, `TRAP`, and `TRACE`.
   - `capget`/`capset` + `prctl(PR_CAPBSET_DROP, PR_CAP_AMBIENT)`: real per-credential Linux capability bitsets bridged into FreeBSD `priv_check`.
   - `pidfd_open` and `pidfd_send_signal` backed by FreeBSD `procdesc` (`pdfork`/`pdkill`).
5. **Container networking (`netlink`):**
   - Extend `NETLINK_ROUTE` for veth/bridge creation and netns interface movement (`RTM_NEWLINK`, `RTM_NEWADDR`, `RTM_NEWROUTE`).
   - Add `NETLINK_NETFILTER` translation to `pf(4)` for Docker port publishing and NAT, and `NETLINK_KOBJECT_UEVENT` bridging `devctl` events for device hotplug.

### Tier 2 — Modern Linux language runtimes, toolchains & CUDA (P1)
Target workloads: `glibc 2.38–2.41`, `musl`, Go 1.23+, Rust/`tokio`, Node/`libuv`, Python 3.12+, JVM, CUDA / `nvidia-container-toolkit`.

- `signalfd4` (over `kqueue` `EVFILT_SIGNAL`), `preadv2`/`pwritev2`, `execveat`, `fchmodat2`, `pidfd_getfd`, `process_vm_readv`/`process_vm_writev`.
- `futex_waitv` (critical for Wine/Proton/modern async runtimes).
- `io_uring_setup`/`io_uring_enter`/`io_uring_register` (note: Go/Node/Rust fall back to `epoll` when `ENOSYS`, so `io_uring` is P1 rather than a Docker bring-up blocker, but required for high-throughput Linux apps).
- `/proc/thread-self`, `/proc/<pid>/smaps`, `/proc/<pid>/smaps_rollup`, `/sys/devices/system/cpu/cpu*/topology`, `/sys/kernel/mm/transparent_hugepage`.

### Tier 3 — Linux 6.x hardening & desktop/browser sandboxing (P2)
Target workloads: Chromium, Electron, Firefox, `util-linux 2.40+`, `glibc 2.40+`.

- `landlock_create_ruleset` / `landlock_add_rule` / `landlock_restrict_self` (MAC Framework hook).
- Scoped `bpf(BPF_PROG_TYPE_CGROUP_DEVICE)` for cgroup v2 device allowlists (full arbitrary eBPF JIT programs remain deferred).
- `mseal` (`MAP_ENTRY_SEALED`), `statmount`/`listmount`, `userfaultfd`, `futex_wake`/`futex_wait`/`futex_requeue`, `NETLINK_GENERIC` and `NETLINK_SOCK_DIAG`.

### Explicit honest deferrals (`ENOSYS` / `EOPNOTSUPP`)
- `cgroup2` `io.*` controller: omitted from `cgroup.controllers` until honest block-device throttling exists (operator decision, 2026-12-18).
- `init_module` / `finit_module` / `delete_module`: handled separately under the [Linux driver loader specification](linux-driver-loader-spec.md) Tier B boundary.
- `kexec_load` / `kexec_file_load`, `swapoff`, `lookup_dcookie`, legacy `UNIMPL` syscalls (`uselib`, `tuxcall`, `afs_syscall`, `vserver`): remain honest `ENOSYS`.

## Static binary audit & red-to-green verification workflow

### Empirical audit of upstream `runc v1.6.1` and `crun 1.32` (2026-12-20)

Running `tools/linuxabi/audit.py audit-binary` (combining `DT_SYMTAB` and inline x86_64 `syscall` / aarch64 `svc #0` scanning) against official static Linux release binaries for both `amd64` and `aarch64` returned `verdict: BLOCKED_P0` on all four binaries and empirically confirmed:

- **`runc v1.6.1` (`amd64` & `aarch64`):** directly emits inline syscalls `unshare`, `setns`, `open_tree`, `fsopen`, `fsconfig`, `fsmount` (all currently `DUMMY` in `daemonarchy-src`), and references `/proc/cgroups`, `/proc/<pid>/cgroup`, `/proc/<pid>/ns/{cgroup,mnt,net,user}`, `/proc/<pid>/{uid_map,gid_map,setgroups}`, `/proc/<pid>/task/<tid>/ns/net`, `/proc/thread-self/{fd,mountinfo}`, and `/sys/fs/cgroup`.
- **`crun 1.32` (`amd64` & `aarch64`):** directly emits inline syscalls `unshare`, `setns`, `signalfd4`, `execveat`, `fchmodat2`, plus **`umount2` (`nr 39`, `UNIMPL` on `arm64`)** on `crun-1.32-linux-arm64`, and references `/proc/<pid>/cgroup`, `/proc/<pid>/ns/{mnt,user}`, `/proc/<pid>/{uid_map,gid_map,setgroups}`, `/proc/<pid>/task/<tid>/comm`, `/sys/fs/cgroup`, and `/sys/fs/cgroup/init.scope/cgroup.kill`.

### Verification gates

1. **Static pre-flight (`tools/linuxabi/audit.py`):** Run `python3 tools/linuxabi/audit.py audit-binary --matrix kernel/linuxabi/abi-matrix.json <linux-elf>` on real Linux binaries (e.g., `runc`, `crun`, `containerd`, `dockerd`, `node`, `python3`, `libcuda.so`) to list every P0/P1 syscall (both dynamic imports and inline `syscall`/`svc #0` instructions) and `/proc`/`/sys` gap before running on a worker.
2. **Syscall table drift check:** Run `tools/linuxabi/audit.py diff-syscalls` whenever `//kernel/linuxabi` changes to keep `kernel/linuxabi/abi-matrix.json` synchronized with the actual kernel tables on both `amd64` and `aarch64`.
3. **Executable conformance suite (`//tests/linuxabi`):** Build the standalone Linux ELF64 C conformance runner (`tests/linuxabi/linuxabi_conformance.c`) targeting every P0/P1 contract (`cgroup2`, namespaces, mounts, `umount2` arm64 parity, `seccomp`, capabilities, `pidfd`, `signalfd4`, `/proc` & `/sys` nodes) and execute it on FreeBSD `amd64` and `aarch64` workers (and QEMU) to produce real red-to-green worker receipts before claiming `DOCKER-001` acceptance.
