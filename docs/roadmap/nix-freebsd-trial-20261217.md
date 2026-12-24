# Upstream Nix on FreeBSD amd64: first trial (NIX-002 evidence, partial)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals NIX-001 and NIX-002
- **Completion / archival evidence:** pending. This records one native amd64 run on one worker. It is not a complete result: only one impure compiled package was built, Nix's own FreeBSD tests were not run, nothing ran on aarch64, and the pkg shim (NIX-001) and "everything is a Nix package" (NIX-003) are untouched.
- **Verification (2026-12-24):** a dated record of one run on 2026-12-17; the paths in it (`/rescue/sh`, `bin/hello`, store paths) are paths on the trial host and inside the Nix store, not repository paths. Since then `pkgs/sysutils/nix` has been imported into the tree and the installer and package manager use Nix 2.37 ([nix-installer.md](nix-installer.md)); no aarch64 or sandbox-jail result is recorded here.
- **Method:** run by hand on `msibsd.local` (FreeBSD 16.0-CURRENT amd64, kernel built 2026-12-02), the worker the operator named for this work. Everything below was observed in that run.

## What was shown

Upstream Nix at commit `406cb26a35ece3d6bf557f50df1969d709bd7599` (version 2.37.0, 2026-12-16) built with meson and clang 21.1.8,
and `nix --version` reports 2.37.0. The installed `nix` binary has SHA-256
`7c1aa5688175a7ec67359976d9d1eb6ffde2582bdcf657be0f86d72a94ea7ce0`.

A derivation with `system = "x86_64-freebsd"`, whose builder was FreeBSD's static `/rescue/sh` imported into the
store, built under the FreeBSD jail sandbox (`--option sandbox true`). Inside the jail the root held only `bin build
dev etc nix tmp`; `/home` did not exist. The output was written as the build user and `nix store verify` accepted it.
`jls` was empty afterwards, so the jail was removed.

## Unit test run (same worker, same day)

Built with unit tests on and run with `meson test` (rapidcheck's gtest extra built from source, since the pkg lacks it;
commit `2c3c4365`). Nix has no FreeBSD-only functional tests; its FreeBSD-conditional code is in the unit tests.

| Suite | Result |
| --- | --- |
| `nix-util-tests` | 951 passed, 2 skipped, 6 failed. **Five are real**: IPv6 zone-id URLs come back with `%00%00` appended (for example `...%25enp0s25%00%00`); Nix defers zone-id parsing to Boost.URL (here 1.93.0), so the cause is probably there, but that was not established. **One is my setup**: `runProgram2.leakedFDsAreClosed` runs its child with a cleared environment, so the private Boost prefix (found through `LD_LIBRARY_PATH`) is not found (`libboost_random`) |
| `nix-store-tests` | **crashed (SIGSEGV)** in `nix_api_store_test_base.build_from_json`, at `ChrootFreeBSDDerivationBuilder::prepareSandbox()`: the same null `buildUser` dereference as above (backtrace from `lldb`) |
| `nix-expr-tests` | **crashed (SIGSEGV)** at the same `prepareSandbox()` line |
| two other suites | passed |

The run was by an unprivileged user without a build-users group, which is the case that crashes. Whether upstream's own
FreeBSD CI exercises it is unknown. 
## A compiled package (impure)

A derivation `hello-c` (`system = "x86_64-freebsd"`) compiled a four-line C program with the host's `/usr/bin/cc` inside
the jail, wrote `bin/hello` and ran it there. The jail exposed the host toolchain read-only through
`--option extra-sandbox-paths "/libexec /lib /usr/lib /usr/bin /usr/libexec /usr/include /bin"`. Output
`/nix/store/ivkf9a8im5hq4v71z6fm6v2lsksdjmdk-hello-c`; `bin/hello` SHA-256
`dfa8cff291d5d9299a101bf6974f2348d962158c16bae94dd84fb4c082154dc0`; it printed its message both in the jail and from the host.

**This is not a hermetic package.** Its inputs include the host's compiler, libc and headers, so the output depends on the
host, and the binary's interpreter is the host's `/libexec/ld-elf.so.1`. A jail has no `/libexec`, so a toolchain made
only of store paths cannot start without a loader solution (a copied loader plus rewritten interpreter paths, or
statically linked tools). That is the bootstrap problem the Bazel and Nix plan has to solve; this trial does not.

## The same package with the toolchain taken from the store

The host directories `/libexec`, `/lib`, `/usr/lib`, `/usr/bin`, `/usr/libexec`, `/usr/include` and `/bin` were first
copied into the store (`nix store add`, seven `tc-*` paths), then listed as derivation inputs and mapped into the jail
at the standard locations with `--option extra-sandbox-paths "/libexec=<store path> ..."`. The derivation `hello-c2`
compiled and ran a C program there: output `/nix/store/z8jhc5j767f9iralkbvmijx7sb8and1d-hello-c2`, `bin/hello` SHA-256
`f650e68a61692316736a47d417a54509c66846f01c4f5ca376e2feb02a44445a`, and `jls` was empty afterwards.

The compiler and libc seen by the build are now content-addressed store paths, not live host directories. It is
still **not** a bootstrap: the seven paths are copies of this host's own binaries, and the mapping is a daemon option,
not part of the derivation, so another machine given the same `.drv` would need the same option. A real bootstrap has
to produce the toolchain from source, or from a pinned and verified seed, and carry the mapping in the derivation.

## A second worker: freebsd.local (stock kernel)

The same installed Nix prefix (copied from `msibsd.local`; `nix` SHA-256 `7c1aa568…7ce0`, identical) ran on `freebsd.local` (amd64, FreeBSD
16.0-CURRENT `main-n289479-a6deeaa2fb3b`, a stock kernel built 2026-09-20, unlike msibsd.local's Daemonarchy-built one). With a separate store root
(`--store /usr/home/jkh/nixroot`, real path because `/home` is a symlink and Nix refuses symlinks in the store path), its own build group and user
(`nixtrial`, `nixtrial1`) and `--option sandbox true`, the `/rescue/sh` derivation built in a jail with the same result: a jail root of `bin build dev
etc nix tmp`, no `/home`, and no jail left afterwards. The machine's existing `/nix` store (1,038 entries from March) was not touched.
Added to that host: packages `libblake3`, `libcpuid`, `lowdown`, `editline`, `openssl`, `nghttp2`, `libgit2`, `libarchive`, `curl`, `sqlite3`, `brotli`,
`zstd` (those not already present), the group and user above, `~/nix-trial` and `~/nixroot`. Only the one shell derivation was run there; the
compiled package and the unit tests were not.

## A third worker, and the same derivation on all three

`macdaemon.local` (amd64, a fresh install of the same Daemonarchy-built FreeBSD 16.0-CURRENT kernel as `msibsd.local`, no earlier Nix) ran the same
prefix (`nix` SHA-256 `7c1aa568…7ce0`) with the default `/nix`, a `nixbld` group and `nixbld1`, and built the `/rescue/sh` derivation in a jail with the
same result (jail root `bin build dev etc nix tmp`, no `/home`, no jail left). Installing the runtime packages there also upgraded an unrelated
package, `node24` (24.22.3 to 24.23.0_1), as a pkg dependency; that was not intended.

An identical derivation (`jail-same`: echo a line and list the jail's root) built on all three gave **byte-identical output**, SHA-256
`1b2253063096e46553c276d7ca0b7160695194f89df1b3830e39c9b39514be60`. `msibsd.local` and `macdaemon.local` produced the same store path
(`xdnv5bym…`). `freebsd.local` produced a different path (`zyijky7i…`), because the derivation imports the host's `/rescue`, which differs between its
September stock kernel and the December build, so the input differs. This shows the jail builder gives the same result across these three machines for
one trivial derivation; it does not show reproducibility for a real package, and the inputs were host files.

## What it took (not clean)

| Problem | What was done | Status |
| --- | --- | --- |
| Upstream needs Boost 1.93 or newer; the host has 1.92 | Built Boost 1.93.0 (SHA-256 `f398a927…b0febb`) under `~/nix-trial/deps` | Workaround, private prefix |
| pkg `boehm-gc` 8.2.10 lacks `gc_pthread_redirects.h` | Built bdwgc 8.2.10 (`832cf4f7…cc47`) in the same private prefix | Workaround; looks like a ports defect |
| `/usr/include/netlink/netlink_snl.h` is not valid C++ (implicit `void *` conversions at lines 360, 877, 878, 1196) | A private copy with four casts, found first on the include path. The system header was not changed | Workaround; **a fix belongs in daemonarchy-src** |
| Project builds with `-Werror=...` and the host headers warn | A compiler wrapper that treats external include dirs as system and orders `/usr/local/include` last | Workaround |
| `ChrootFreeBSDDerivationBuilder::prepareSandbox()` dereferences `buildUser` and segfaults when there is none (`build-users-group` empty) | Created group `nixbld` and one no-login user `nixbld1`, as the Nix installer would | Upstream bug, found by `lldb`; not reported |

Added to the host (all on `msibsd.local`): packages `nlohmann-json`, `libsodium`, `lowdown`, `toml11`, `bison`,
`flex`, `openssl`, `libblake3`, `libcpuid`, `nghttp2`, `gmake`, `boehm-gc`, `editline`, `zstd`, `cmake`, `re2c`;
`/nix/store`; group `nixbld` and user `nixbld1`; and the work tree `~/nix-trial`.

## What is not shown

- A hermetic package: the one compiled package above depends on the host toolchain.
- A clean Nix test run: see the unit test table; the functional tests were not run.
- aarch64: nothing was run.
- Multi-user daemon operation, fetchers, network access in the sandbox, or a binary cache.
- That the four host workarounds are acceptable for a Daemonarchy build; they argue for building these pieces
  ourselves (see the Bazel plan) rather than relying on host packages.
