---
name: bazel-nix-package
description: Build a native Bazel target in daemonarchy-src, turn it into a Nix package with the nix_package rule, build that in a jail with upstream Nix, and move it to another store or peer. Use when asked to show or extend the Bazel-emits-Nix path for NIX-001, RELENG-170 or CACHE-001.
---

# Bazel to Nix package to peer (1.7 prototype)

Procedure for an agent, from the runs recorded in [the 1.7 plan](../../../docs/roadmap/release-1.7.0.md). Hosts, users and keys come from the operator at run time; never write them into the repository, and never read, copy or print a private key. Everything here is unsigned: signing is a separate final release step and keys never live on build hosts.

## Prerequisites on the worker

- A FreeBSD amd64 or aarch64 worker (see the `fleet-workers` skill) with Bazel 9.3.3 (`.bazelversion`), `JAVA_HOME=/usr/local/openjdk21`, and a `daemonarchy-src` checkout with the Bazel files. `--config=freebsd` selects the C toolchain registered for the worker's CPU.
- For the Nix steps: an upstream Nix 2.37 install and a store, built as in [the trial](../../../docs/roadmap/nix-freebsd-trial-20261217.md). Nix runs as root (store database and jails), with `LD_LIBRARY_PATH` pointing at the install, Boost and bdwgc library directories if they are in private prefixes. Add `--extra-experimental-features nix-command` for `nix copy`, `path-info` and `store verify`.

## Steps

1. Build the native target: `bazel build --config=freebsd //bin/echo:echo_nix`. The `nix_package` rule (`//nix:defs.bzl`) stages the binaries and a generated `default.nix` in `bazel-bin/<pkg>/<name>/`. Its attributes (`pname`, `version`, `system`) are set in the BUILD file; change those, not the template.
2. Build it in the jail: `sudo nix-build --option sandbox true --option substituters "" --no-out-link bazel-bin/bin/echo/echo_nix/default.nix`. The empty `substituters` keeps the build hermetic: without it Nix asks cache.nixos.org for each path and a timeout fails the build. Check that `jls` is empty afterwards.
3. Check the output: `sha256` of `<out>/bin/echo` equals that of `bazel-bin/bin/echo/echo`, it runs, and `nix store verify --no-trust <out>` passes.
4. Move it to another store: `sudo nix copy --to file:///tmp/bcache <out>`, copy the directory to the other host, then there `sudo nix copy --from file:///tmp/bcache --to <store> --no-check-sigs <out>`. The second store's root path must be a real path (Nix refuses a symlinked store path; `/home` is a symlink on FreeBSD).
5. Move it through the peer cache: the catalogue digest is the path's `narHash` (hex of the base64 from `nix path-info --json`), the file is `nix nar pack <out>`, stored as `<store>/<family>/<digest>` and served by `disttool serve` (`build/tools/peers.cc`), advertised with `avahi-publish`, found by `disttool discover`, fetched by the dnix HTTP source, and restored with `nix-store --restore`. Use a throwaway port, record each process ID you start, and stop only those.

## More steps that have been run

- **Several programs, one package:** list them in one `nix_package` (`//bin:bin_nix` has 20). Compare every installed file's SHA-256 with its Bazel output, not just one.
- **Target system:** `nix_package`'s `system` is chosen from the CPU with a `select` (`@platforms//cpu:aarch64` gives `aarch64-freebsd`). Build on a worker of the target CPU.
- **A jail rooted in store paths:** as root, make a directory, mount each needed store path read-only with `mount_nullfs -o ro` (the loader and libc paths from the trial, and the package's `bin/`), run `jail -c name=... path=... ip4=disable command=/bin/<prog>`, then unmount every mount and remove the directory. Check `jls` and `mount | grep nullfs` are empty afterwards.
- **An unsigned image:** `//nix:image.bzl`'s `fs_image` stages Bazel outputs with fixed times and `makefs -T 0` and writes a manifest of file and image SHA-256. Check reproducibility by running `bazel clean` and building twice; the two image hashes must match. Mount it read-only (`mdconfig`, `mount -o ro`) and hash the files.

## Gotchas found so far

- `size` is a reserved attribute name in Bazel rules; use another name. `sha256` is `/sbin/sha256`, not `/bin/sha256`. `/rescue` has no `basename`.
- A `glob(["*.h"])` that matches nothing is an error; leave it out where a directory has no headers.
- On aarch64 the feed's `nix` 2.32.4 has no FreeBSD sandbox ("sandboxing builds is not supported on this platform"). An unsandboxed build there needs `--option sandbox false` and, with an empty `nixbld` group, `--option build-users-group ""`. Say so whenever you report that result.
- Add a worker's SSH host key only after its fingerprint is checked against an independent record (for a VM you started, its first-boot console log).

## Known limits (do not claim past them)

- The builder is the host's static `/rescue/sh`, imported as an unhashed seed. The package is not hermetic, and only a copy step runs in the jail.
- Only a package with no references has been moved; closures, a loader and libc in the store, and compiled-in-jail packages are open (see the trial's bootstrap section).
- Passing unsigned copies needs `--no-check-sigs`. A signed `narinfo` catalogue is not done.
- Record what you ran, on which worker, and the exact hashes. Never write a passing result you did not observe.
