# Docker on Daemonarchy: Linuxulator gap analysis (DOCKER-001)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal DOCKER-001
- **Completion / archival evidence:** pending. This is a source survey and a proposed order of work. Nothing was built, run or tested, and no container was started.
- **Method:** read of `daemonarchy-src` `sys/compat/linux`, `linprocfs` and `linsysfs` at `origin/main` (`cd5583370c40`) on 2026-12-16. What Docker and `runc` need comes from general knowledge of Linux containers, not from a Docker version I built or ran.

## What the Linuxulator does today

| Area | Finding in the source |
| --- | --- |
| cgroups | No cgroup filesystem, and `linprocfs` and `linsysfs` have no cgroup entries. The only mentions are the clone flag constants and `clone3` refusing `CLONE_INTO_CGROUP` with `ENOSYS` (`linux_fork.c`). |
| Namespaces | `linux_clone_proc` translates `CLONE_VM`, `CLONE_SIGHAND`, `CLONE_FILES`, `CLONE_FS`, `CLONE_VFORK` and similar sharing flags. The `CLONE_NEW*` flags (`NEWNS`, `NEWUTS`, `NEWIPC`, `NEWUSER`, `NEWPID`, `NEWNET`, `NEWCGROUP`) are defined in `linux_fork.h` but nothing in `linux_clone_proc` acts on them, so a program that asks for a namespace gets none and is not told. `clone3` refuses `CLONE_NEWTIME`, `CLONE_INTO_CGROUP` and `set_tid` with `ENOSYS`. |
| `unshare`, `setns`, `pivot_root` | Stubs in `linux_dummy.c` (`DUMMY`), which return `ENOSYS`. |
| Newer mount API | `open_tree`, `move_mount`, `fsopen`, `mount_setattr` are stubs. `mount` and `umount2` are implemented. |
| Others stubbed | `bpf`, `keyctl`, `perf_event_open`, `userfaultfd`, `memfd_secret`. |
| Present | `seccomp` (`linux_seccomp`) and `PR_SET_NO_NEW_PRIVS` exist in `linux_misc.c`. I did not check how much of seccomp is implemented. |

The `linuxkpi` `cgroup.h` header is for graphics drivers, not for containers.

## What a container runtime needs that is missing

From general knowledge of `runc`/Docker, not verified against a build: mount, PID, UTS, IPC and network namespaces (and usually user namespaces); `unshare`, `setns` and `pivot_root`; cgroups for CPU, memory and process limits, normally cgroup v2 mounted at `/sys/fs/cgroup`; an overlay or equivalent layered root filesystem; virtual Ethernet pairs and a bridge, plus NAT rules; and `/proc` and `/sys` views that match the container.

## Proposed order of work

FreeBSD already has the isolation primitives these Linux features can map onto: jails (including `vnet` for networking), `rctl` and `cpuset` for limits, `nullfs`, `unionfs` and ZFS clones for layered roots. The work is the Linux-facing surface, in this order, each with a test that runs a real Linux binary:

1. **Honest failure first.** Make a refused namespace request fail instead of being ignored, so no program believes it is isolated when it is not.
2. **cgroup v2 as a pseudo-filesystem**, backed by `rctl` and `cpuset`: `cgroup.procs`, `memory.max`, `cpu.max`, `pids.max`, accounting files, `CLONE_INTO_CGROUP`, and the `/proc/<pid>/cgroup` entry. This is the goal's stated first requirement.
3. **Namespaces on jails:** `unshare`, `setns` and `CLONE_NEW*` map to jail creation and attach, with `vnet` for `NEWNET`. `pivot_root` and the new mount calls come with the mount namespace.
4. **Port the `docker` command and its infrastructure** (daemon, containerd, runc or a jail-based runtime) and package them as one package for default installation.
5. **Acceptance:** start a standard Linux image, set a memory limit, observe the limit enforced, and tear it down, on amd64 first and on aarch64 (Pi 4 and Pi 5) after.

## Open questions

- **Kernel base.** Steps 2 and 3 are written against FreeBSD jails, `rctl` and the Linuxulator. If the 1.7 base changes (an open item in [the 1.7 plan](release-1.7.0.md)), this order must be redone.
- **Runtime choice.** Whether to run the Linux `runc` on this Linuxulator or a jail-native OCI runtime. I have not evaluated existing FreeBSD container projects and the `5BSD` modules ([5BSD evaluation](5bsd-evaluation.md)) do not cover this.
- **Network and NAT.** Which firewall the 1.7 base ships.
