---
name: fleet-workers
description: Add, set up, verify and use FreeBSD build and test workers for Daemonarchy 1.7, including creating FreeBSD VMs on a KVM host and spreading the Bazel suite over several workers through a shared cache. Use when a new worker is needed, a worker looks broken, or fanout across workers must be shown.
---

# Fleet workers (1.7)

Procedure for an agent. The profile lives in `fleet/config.json` (packages, private tool links, test exclusions, VM sizing, cache settings); change that file, not this text, to change behaviour. The operator names the hosts, users and keys at run time: never write them into the repository, and never read, copy or print a private key. Use only public keys.

## Rules

- Every worker runs this skill's setup and verify steps when it is added, and again after any change to it. A worker is "verified" only after the verify step passes on that worker; record the exact output.
- Builds make unsigned artifacts only. Nothing here needs a signing key.
- Install tools with `pkg` on workers; it is a host provisioning tool, not part of the 1.7 build path.
- `packages` is the baseline every build job requires of its worker; a recipe adds its own with `host_packages`. farmd installs what is missing before the job starts, or refuses it (`docs/farm-usage.md`, "Host requirements"), so setup is no longer the only place they are installed.
- cmake, meson, ninja, gmake, pkgconf and patchelf are not installed on workers: every `upstream_build` recipe gets them from monorepo packages (`build/rules/pkg.bzl` `BUILDTOOLS`, see `docs/roadmap/hermetic-build-tools.md`). A worker that has them in `/usr/local/bin` is not wrong, but a recipe never sees them.
- Stop only processes you started, by process id. A shared cache server is unauthenticated: bind it as `fleet/config.json` says and stop it when the trial ends.
- Ask before using a host the operator has not named.

## Create a worker from the Daemonarchy base image (1.7)

Operator decision, 2026-12-18: 1.7 workers come from the base image, so they carry `sudo`, `git`, `bazel9` 9.3.3, `python3` and the
other tools of `profiles/base.packages` from the start. `base_image` in `fleet/config.json` names the release and asset.

1. Download `base_image.asset` (for the worker's architecture) from `base_image.release_tag`, check it against its `.sha256`, decompress it.
2. Install it unattended with the release's own harness (on `release/1.6.x`: `ARCH=aarch64 QA_PROFILE=base WORK=DIR SSH_PORT=N sh test-qemu.sh ISO`; on `main`: `tools/installer-e2e`) (omit
   `ARCH` for amd64; do not set `INSTALL_PORTS` or `INSTALL_SRC`, the base image has no checkouts repository). The harness installs,
   boots, runs the base checks and powers off. Its disk is `DIR/disk.img`; the test user and password are the harness's.
3. Copy `disk.img` to the worker's own disk and boot it with `base_image.cpus` and `base_image.memory`, KVM on a matching architecture,
   user-mode networking and a forwarded ssh port. Install the operator's public key for the test user over ssh once, then use key login only.
4. Clone daemonarchy-src sparsely (`--depth 1 --filter=blob:none --sparse`), set the `base_image.source_sparse_paths`, and build the target.
   Bazel names a missing package when it fails; add that directory to the sparse set and build again until it passes. `JAVA_HOME` is
   `/usr/local/openjdk21` on the image.
5. The first target proven this way was `//sbin/md5` (aarch64, 2026-12-18): same NEEDED libraries as on the older workers and the same output as the system tools.
6. amd64 (2026-12-18): the same steps on a KVM host (QEMU q35, `-bios` OVMF, 8 CPUs, 12G, ssh forwarded on loopback) built `//sbin/md5` with the same
   result. The tree needs `git sparse-checkout init --no-cone` and leading-slash paths (cone mode rejects top-level files); `//sbin/md5` also needed
   `/sys/sys`, `/sys/crypto` and its `sha2` and `skein` subdirectories. Check the host key from inside the VM before trusting a loopback first contact.

The test user's password is the test-VM one: use these workers on a private network only, or change it before any wider use.

## Set up a FreeBSD worker

0. Root: `sudo -n` or `doas -n` must work for the ssh user. A stock FreeBSD EC2 image has neither: once, `ssh -tt EC2 'su root -c "pkg install -y doas && echo \"permit nopass :wheel\" > /usr/local/etc/doas.conf"'` (ec2-user is in `wheel`, the root password is empty). A small EBS root: resize it in the console, then `doas /etc/rc.d/growfs onestart` after checking `gpart show` (ZFS partition last, no swap on it). Details: `docs/fleet-runners.md`.
1. Over ssh, install `packages` from the config with `pkg install` (as root, `sudo -n` or `doas -n`; about 85 s on EC2).
2. Create `private_bin.directory` and the listed links. Tests run with a PATH that starts there.
3. Find JAVA_HOME as the newest `/usr/local/openjdk*`. Bazel's JDK rule needs it on FreeBSD.
4. Record host, OS release, CPU count, memory and `bazel --version`.

## Verify a worker

Copy a source tree to the worker (`git archive` of the commit under test), then run `bazel test --config=<bazel.config> //...` for each `bazel.verify_tests` target with `--repo_env=JAVA_HOME`, `--test_env=PATH=<private bin>:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin` and a fresh `--output_user_root` under the home directory. Report pass or fail for each target. Shut that Bazel server down afterwards.

## Create FreeBSD VM workers on a KVM Linux host

1. Check `/dev/kvm` is usable by the ssh user. If it is not, ask before changing permissions; a time-limited ACL (`setfacl -m u:USER:rw /dev/kvm`) is the least change, and a desktop session resets it within seconds, so set it immediately before each QEMU start.
2. Download `vm.image` for `vm.freebsd_version` from download.freebsd.org, verify it against the published `CHECKSUM.SHA256`, decompress once as the shared base image under `vm.directory`.
3. For each VM, create a copy-on-write qcow2 with `vm.disk` and a seed ISO (volume label `cidata`). FreeBSD's image uses `nuageinit`, which ignores `runcmd` and runs a shell-script user-data (first line `#!/bin/sh`) as root at first boot. So make the user-data a script that creates the operator's user in `wheel`, writes that user's public key to `authorized_keys`, installs `sudo` plus the config's `packages` with `pkg`, and writes a sudoers.d file giving the user passwordless sudo. The official image ships no `sudo`. Start QEMU with KVM, `vm.cpus`, `vm.memory`, user-mode networking forwarding `vm.ssh_port_base`+N to ssh (the management path), a second NIC bridged onto the host's LAN bridge (`-netdev bridge,br=br0` needs the qemu bridge helper; with libvirt, `--network bridge=br0,model=virtio`; for a VM already running, `virsh attach-interface DOMAIN --type bridge --source br0 --model virtio --live --config`), a serial log and a pid file. farmd is then reached directly at the lease address on that NIC (`ifconfig_DEFAULT="DHCP"` in the guest), with no tunnel; reserve the lease by MAC. Use the KVM host as a jump host for ssh only. A seed is read only on a VM's first boot: to change it, recreate the VM's qcow2.
4. Wait for first boot (the package install takes minutes), then check `pkg info -e bazel9`, then run the remaining setup and the verify steps above.
5. farmd must listen on `0.0.0.0:7391` and advertise the LAN address (a NAT address makes peers show the worker as dead): with `mesh.endpoint` unset and seeds configured, current farmd picks the address that routes to the seeds; otherwise set `"mesh": {"endpoint": "http://LAN-ADDRESS:7391"}`. Verify with `farmctl --endpoint URL mesh members` from two other workers. A Mac host running a QEMU guest uses the vmnet-bridged recipe: `docs/roadmap/farm-service.md#adding-a-worker-direct-lan-access`.

## Spread the suite over N workers

1. Put the same source tree on every worker. Start the cache server on one reachable host with the `cache` settings and note its process id.
2. List the test targets (`kind(test, //tests:all)`) minus `bazel.excluded_tests`, sort them, and give worker i the targets whose position modulo N is i.
3. Run all workers at the same time, each with a fresh output root, `--remote_cache=<url>`, `--remote_upload_local_results`, `--noremote_accept_cached` and its own share. Record seconds and pass counts for each.
4. Run the whole list on one worker with a fresh output root and `--noremote_upload_local_results`. The result must say `remote cache hit` for every action and `Executed 0 out of N tests`.
5. Stop the cache server by its process id, remove its directory, and shut down the Bazel servers you started.

State plainly what this shows: static partitioning over a shared cache, not remote execution, and not package builds.


## Host keys of VMs you create

Recreating a VM changes its host keys. Never accept a changed key on assumption. The VM prints its fresh key fingerprints on its serial console (the serial log file); compare them with `ssh-keyscan` from the KVM host. If they match, replace only that VM's `known_hosts` entry. If they do not, stop and ask the operator.

## Checking that trees are identical

Compare with `find . -type f -not -path './bazel-*' | LC_ALL=C sort | xargs sha256 -q | sha256 -q` on each worker. Expect `MODULE.bazel.lock` to differ if Bazel has rewritten it; note it.
