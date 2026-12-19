# Shared build caches (CACHE-001, 1.7)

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

ABI id = `<os><release>-<cpu>-<12 hex>`, for example `freebsd16.0-amd64-463e7a800b81`. The hex is a SHA-256 over the host
`/usr/include` tree, the system libraries and start files, and the static `/rescue` tools (`build/cache/abi-id`). Native
rules still read the host headers, so two hosts with different headers must not share entries; they get different
partitions. The ABI is also in every Bazel action environment (`--action_env=DAEMONARCHY_ABI`), so it is part of every action key
even if a directory were misnamed. When ag-hs makes the sysroot hermetic, the fingerprint becomes that target's digest
(`DAEMONARCHY_SYSROOT_DIGEST`); nothing else changes.

Shown: a copy of the headers with one line appended to `stdio.h` gets `...-a8220cc19b75` instead of `...-7f1007149316`;
a build with that id in the cache directory of the real ABI hit 0 of 47 actions, and the same build with the real id hit
47 of 47.

## Results

Scope `//bin/... //usr.bin/... -//usr.bin/clang/...`, a fresh output root each time:

| Run | Seconds | Result |
| --- | ---: | --- |
| amd64 builder 1, empty partition | 165 | 7889 actions executed, 385 MB stored |
| amd64 builder 1, fresh output root | 25 | 7888 of 7889 from the cache |
| amd64 builder 2 (a different host, a fresh copy of the tree) | 28 | 7889 of 7889 from the cache |
| aarch64 VM, empty partition of its own (771 actions, sparse tree) | 48 | 771 executed, 55 MB stored |
| aarch64 VM, fresh output root | 25 | 771 of 771 from the cache |

Nix: 354 `bin` and `usr.bin` packages built in 71 s and pushed in 9 s; deleted from the store, `NIX_CACHE=1 nix/install-world.sh`
substituted all 354 in 14 s with no build.

## Builders and mounts (2026-12-19)

| Builder | Mount |
| --- | --- |
| amd64 hardware builder 1 | NFSv4, read/write as the build user |
| amd64 hardware builder 2 | NFSv4, read/write as the build user (down at the end of the run, see Open items) |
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

- Second-host Nix substitution (pull on a different machine of the same ABI) was not run: the second hardware builder was unreachable.
- The share is not mounted at boot; mounts are by script, as asked. Persistence is an fstab line per builder, left to the operator.
- aarch64 Nix builds wait for Nix on aarch64.
- The `/rescue` directory is part of the ABI because derivations use it as their builder; a Nix package set built with a different `/rescue` lands in another partition.
