# Docker on Daemonarchy: what a Daemonarchy host has today (DOCKER-001)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal DOCKER-001
- **Completion / archival evidence:** pending. This is a read-only survey of one host. Nothing was built, installed or run, and no container was started.
- **Method:** observed on `msibsd.local` (FreeBSD 16.0-CURRENT amd64, Daemonarchy-built kernel) on 2026-12-18: the kernel sources in `/usr/src/sys/compat`, `kldstat`, `sysctl`, and `pkg search` against the configured feed. The local source tree may differ from the `daemonarchy-src` main branch; the cgroup findings should be re-checked there.

## Findings

- **The Linux emulator has no cgroup support.** The only cgroup references under `sys/compat/linux` are the `clone3` flags in `linux_fork.[ch]`:
  `CLONE_NEWCGROUP` is defined, and `CLONE_INTO_CGROUP` is rejected with the message "unsupported clone3 option CLONE_INTO_CGROUP". `linprocfs` and `linsysfs`
  have no cgroup file (no `/proc/<pid>/cgroup`, no `/sys/fs/cgroup`), and `linux_mount.c` has no `cgroup` or `cgroup2` filesystem type. A Linux container
  runtime that expects cgroup v2 therefore cannot start under it today. This is the first half of DOCKER-001.
- **The emulator is loaded and reports Linux 5.15.0** (`linux.ko`, `linux64.ko`, `linux_common.ko`; `compat.linux.osrelease` is `5.15.0`).
- **Resource accounting is off.** `kern.racct.enable` is 0. Native FreeBSD limits are `rctl`/`racct`, which need `kern.racct.enable=1` at boot, so a cgroup layer
  built on them also needs that tunable set by default.
- **No Docker engine package.** The feed has `docker-cli`, `docker-buildx`, `docker-compose`, `docker-machine`, `docker-registry` and `lazydocker`, but a search for
  `moby`, `dockerd`, `docker-ce` and `docker-engine` found nothing. The daemon is the part that must be ported (the second half of DOCKER-001).
- **FreeBSD's own container tooling is present:** `containerd`, `nerdctl`, `podman`, `buildah`, `skopeo`, `conmon`, `runj` and `ocijail` (the last two are described as
  experimental, proof-of-concept OCI runtimes for jails), plus CNI plugins (`cni-epair`, `cni-dnsname`). These run FreeBSD-native OCI containers in jails. They
  do not run Linux images by themselves.
- **Nothing is installed by default.** `pkg info` finds none of `docker`, `containerd` or `podman` on this host.

## What this means for the goal

DOCKER-001 has three separable parts, in dependency order:

1. **cgroup v2 in the Linuxulator**: a `cgroup2` mount type, the per-process membership files in `linprocfs`, `CLONE_NEWCGROUP`, and `CLONE_INTO_CGROUP`, backed
   by `racct`/`rctl` and jails for the controllers that have a native equivalent (cpu, memory, pids, io where possible). Which controllers can be honest and which
   must report as absent is a design decision for the operator.
2. **The engine**: a Docker daemon (or an API-compatible one built on `containerd`) running on FreeBSD, choosing between Linux containers on the emulator and
   FreeBSD-native containers in jails. The operator's goal text says "the native `docker` command and the Docker infrastructure are ported", which reads as the
   former, with the jail-based path as a later alternative.
3. **Packaging and default installation**: its own package ("installed by default, from its own package"), which under the 1.7 plan is a Nix package built by Bazel.

The first part is kernel work in a tree the operator has said stays and is modified, so it belongs on the 1.7 kernel track (see
[the 1.7 plan](release-1.7.0.md)). No part is started.

## Open questions

- **Linux containers or jail containers first?** The goal text implies the Linuxulator; the existing tooling (`podman`, `ocijail`, `runj`) is jail-based.
- **Which cgroup controllers must work for the first release?** A Docker daemon with no memory or cpu limits runs, but `docker run --memory` would silently do nothing unless the emulator says so.
- **`kern.racct.enable`**: turning it on by default costs a little memory and some overhead on every process; the operator should accept that before it is the default.
