# Shared build caches (CACHE-001, 1.7)

> **Update 2026-12-20:** the NFS export is retired. The cache runs over a Bazel HTTP remote cache (bazel-remote) and an
> S3 endpoint (MinIO) with atomic uploads; builders read `DAEMONARCHY_CACHE_HOST` and the S3 credentials from a local env
> file (see `build/cache/README.md` in daemonarchy-src, "Object-store mode"). The NFS and relay text below describes the
> earlier design and is kept as history. The `build/cache/` scripts named below (`bz`, `abi-id`, `gc`, `nfs-forward`, `nix-push`, `nix-pull`) were not
> carried into the monorepo: `build/cache/` does not exist on `main`. What is there: `farmctl cache relay` (the loopback TCP relay for VMs),
> `farmctl cache serve` (a throwaway HTTP cache for trials; both were Python scripts under `scripts/fleet/` until 2026-12-24), `--config=fleet` in `.bazelrc`, and a platform per CPU in
> `build/platforms/BUILD.bazel` that keeps amd64 and aarch64 results apart. The current S3-backed cache is in
> [the world-build record](farm-world-build-2026-12-23.md#the-shared-bazel-cache-is-s3-backed-2026-12-23-after-run-6).

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal CACHE-001 and BUILD-002
- **Completion / archival evidence:** pending. Bazel disk-cache sharing is proved on amd64 and aarch64; the Nix binary cache is proved by substitution on the builder that pushed it, not yet on a second host (see Open items).
- **Method:** scripts in daemonarchy-src `build/cache/` (README there), run on 2026-12-19 on the amd64 hardware builders, two amd64 FreeBSD VMs on a Linux host and three aarch64 FreeBSD VMs on Mac hosts.

## What it is

One ZFS dataset on the file server (quota 8 TB) exported over NFS to every builder, all clients mapped to one numeric
user, so any build user can read and write what another wrote. It is not remote execution: a builder still runs its own
actions on a miss. It is a shared store of results.

    <cache root>/bazel/<abi>/   Bazel disk cache, used through build/cache/bz
    <cache root>/nix/<abi>/     Nix binary cache as a file:// store (narinfo + zstd nars), build/cache/nix-push and nix-pull

## ABI partitions

ABI id = `<os><release>-<cpu>-<12 hex>`, for example `freebsd16.0-amd64-1c0b27ac5e5a`. The hex is a SHA-256 over three parts
(`build/cache/abi-id -v`): the hermetic sysroot's fingerprint (`bazel build //sysroot:fingerprint`, which `bz` builds first;
falls back to a scan of the host `/usr/include` where there is no `//sysroot`), the host system libraries and start files
programs still link against (dropped with `ABI_HERMETIC_LINK=1` once `--//sysroot:hermetic_link` is the default), and the
static `/rescue` tools, which Nix derivations use as their builder and which stay in the key until //sysroot removes that.
`DAEMONARCHY_SYSROOT_DIGEST` overrides the sysroot part. The ABI is also in every Bazel action environment
(`--action_env=DAEMONARCHY_ABI`), so it is part of every action key even if a directory were misnamed.

Shown on 2026-12-19 with the sysroot fingerprint: the amd64 hardware builder and an amd64 VM on another host compute the same id
and the VM hit 7889 of 7889 actions the builder had stored; appending a line to `include/stdio.h` in the VM's tree gave
`...-acc3e8b8e281`, a new partition with 0 of 47 hits; reverting it gave the original id and 47 of 47 hits. Caveat: while a Bazel
server is alive, the sysroot repository rule may not re-run after an edit and revert, so the id can lag; only the partition
name is affected, not correctness. `bazel shutdown` refreshes it.

## Results

Scope `//bin/... //usr.bin/... -//usr.bin/clang/...`, a fresh output root each time, ABI from the sysroot fingerprint:

| Run | Seconds | Result |
| --- | ---: | --- |
| amd64 builder 1, empty partition | 203 | 7889 actions executed |
| amd64 builder 1, fresh output root | 35 | 7889 of 7889 from the cache |
| amd64 builder 2 (a different host, a fresh copy of the tree) | 35 | 7889 of 7889 from the cache |
| aarch64 VM, empty partition of its own (full tree, sysroot-fingerprint id `aarch64-5db5c08e923a`) | 195 | 7952 executed |
| aarch64 VM, fresh output root | 46 | 7952 of 7952 from the cache |

Nix (host-scan id, before the sysroot fingerprint): 354 `bin` and `usr.bin` packages built in 71 s and pushed in 9 s; deleted from the store,
`NIX_CACHE=1 nix/install-world.sh` substituted all 354 in 14 s with no build.

## Builders and mounts (2026-12-19)

| Builder | Mount |
| --- | --- |
| amd64 hardware builder 1 | NFSv4, read/write as the build user |
| amd64 hardware builder 2 | NFSv4, read/write as the build user (rebooted; remounted and re-exported at its new address) |
| two amd64 VMs on the Linux KVM host | NFSv4, read/write as `tester` |
| three aarch64 VMs on Mac hosts | NFSv4 through a loopback relay on the Mac host, read/write as `tester` |
| aarch64 VM on the Linux ARM host | VM not running |

The Mac hosts run QEMU in user-mode networking and macOS denies it access to the local network, so a guest reaches its
host (10.0.2.2) but no LAN address. `build/cache/nfs-forward` relays host loopback port 2049 to the server and must run
in an ssh session that stays open (a detached process loses the permission); the guest mounts the host address. A
permanent fix is to give the QEMU binary the Local Network permission in System Settings, or to run it bridged.

## Policy

- Disk cache: `build/cache/gc` from cron on one host: remove entries older than 60 days, then oldest first down to 90
  percent of 400 GB per ABI partition; remove a partition idle for 180 days. Bazel 9's own collector
  (`--experimental_disk_cache_gc_max_size`) works and is available as `BZ_GC=bazel`, but many builders would run it on one
  directory, so it is off by default.
- Nix cache: no file-by-file trimming; whole ABI partitions age out.
- Signatures: the development cache is **unsigned** and used with `require-sigs = false` for that one `file://` substituter only, on builders
  that already trust the shared dataset. No signing key is read, created, copied or moved by these scripts (SIGN-001).
  The release cache is signed by the key holder: `nix-push` runs `$NIX_CACHE_SIGN_HOOK <cache-dir>` after the copy, and `nix-pull`
  takes `NIX_CACHE_PUBLIC_KEY` and then requires signatures. The holder runs the signing step where the key lives.
- Installer: `scripts/nix-set-export.sh` honours `NIX_CACHE=1` (with `NIX_CACHE_PULL` naming `nix-pull`), so a set export substitutes from the cache.

## Open items

- Second-host Nix pull is done (2026-12-19): the second hardware builder, after its reboot and re-export, fetched all 354 packages from the cache with `nix copy --from` (341 in 2 s, the rest already present) and verified them. `nix-store -r` with many substitutions segfaulted on Nix 2.32.4 there; `nix install-world.sh` on that host was not run (its tree is not refreshed).
- The share is not mounted at boot; mounts are by script, as asked. Persistence is an fstab line per builder, left to the operator.
- aarch64 Nix builds wait for Nix on aarch64. Only one aarch64 VM tree was refreshed (the others still lack //sysroot).
- CXWWHGGJX0's name resolution is flaky (mDNS); its relay session died and its mount was not re-verified.
- `/rescue` and the host libraries remain in the ABI until //sysroot removes `/rescue` as the Nix builder and hermetic linking is the default.
