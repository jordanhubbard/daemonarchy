# Deduplicating `//:world` members against ports (MONO-001)

- **Status:** active
- **Scope / notes:** Kerberos, source-wins-over-ports, and the 2026-12-20 super-source + lockfile decision ([monorepo-supersource-architecture.md](monorepo-supersource-architecture.md)) are confirmed; `src_port.bzl` below is superseded
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; see [the member analysis](monorepo-world-member-analysis.md) for the 212 members and 86 Kerberos members this works from
- **Verification note (2026-12-24):** this is a decision record of 2026-12-20 to 2026-12-23 and its counts are not refreshed. Paths without a `pkgs/`, `build/` or `third_party/` prefix (`kerberos5/`, `krb5/`, `lib/libcom_err`, `usr.sbin/wpa`, `secure/lib/libssh`, `contrib/unbound`, `crypto/heimdal`) are paths in the pre-monorepo `daemonarchy-src` tree, not in this repository. `build/ports/src_port.bzl` was never created (superseded, see below). `bazel/ports.list` is now `build/ports/ports.list`. `mk2bazel.py` (`Tools/bazel/mk2bazel.py`) was a `daemonarchy-ports` tool and is not in the monorepo. The wrappers `pkgs/libs/p5-Sereal-*` and `pkgs/security/py-pynacl` were removed on 2026-12-23 (#1131). Sections that say "in progress in daemonarchy-src" or "daemonarchy-ports main" refer to the pre-monorepo repositories.
- **Decision (operator, 2026-12-20):** pick one Kerberos and deduplicate against ports; obsolete components stay on the 1.6.x branches only.

> **Tooling retired (2026-12-24, [python-removal](python-removal.md)):** `genpathmap.py` and its `PORT_IN_TREE` table were deleted (the import is finished; the decisions are in `freebsd-path-map.json` and `taxonomy-map.tsv`); they remain in git history, last at `611080faad`.

## Kerberos: MIT krb5 stays, Heimdal is left behind

`kerberos5/` (Heimdal, 46 members) and `krb5/` (MIT, 40) build the same libraries. MIT krb5 is the one Linux userland, Docker, Samba/AD and the Linux ABI compat world expect, and src already builds it and uses it for `pam_krb5`, `gssd` and `librpcsec_gss`. Outside `kerberos5/` itself, Heimdal is referenced only by `lib/libgssapi` (headers), `usr.bin/compile_et` (MIT has `krb5/util/compile_et`), `lib/libtelnet` (Kerberos support only without MIT; telnet is a legacy candidate), the `nix/` components and `crypto/heimdal`. The `security/heimdal` port is not carried either.

## Policy: the stratum decides which side stays

The plan lets a package depend only on the same or a lower stratum. So:

1. **Core-stratum libraries and tools stay in-tree** and the port counterpart is not carried. They are linked by core code, are often FreeBSD-patched, and a core package may not depend on an `app` package.
2. **Leaf applications come from the port** (`upstream_build` or the converted port), and the `contrib/` copy is left behind. Nothing in core needs them.
3. **Libraries needed only by a leaf application** follow that application. A library a core package links is core, whatever its upstream: libldns is core because ssh links it.
4. Where both sides exist, the canonical target is the only one that provides the SONAME; `duplicate-soname` refusal in `//build/nix:index.py` enforces it.

## Per-upstream decision

| Upstream | In-tree members | Keep | Why |
|---|---|---|---|
| openssl | 8 | in-tree | libcrypto/libssl are core (libfetch, ssh, many tools) |
| openssh | 15 | in-tree | essential, FreeBSD-patched, uses libfido2/libcbor |
| zlib, bzip2, xz, zstd | 1, 3, 4, 5 | in-tree | core compression libraries (libarchive, kernel tools) |
| libarchive (tar, cpio, bsdcat, unzip) | 6 | in-tree | `tar` is core |
| expat, libyaml, libucl, libxo | 1, 1, 4, n/a | in-tree | linked by core (flua, mandoc, pkgconf, base tools) |
| ncurses, libedit, openpam, file/libmagic, less, mandoc | 7, 1, 2, 2, 2, 1 | in-tree | base userland and `man` |
| pkgconf, bmake, byacc, flex, one-true-awk (awk) | 4, 1, 1, 1, 1 | in-tree | build tools and POSIX awk; Wave 2 self-hosts them |
| elftoolchain | 10 | in-tree | the binutils replacement |
| LLVM/Clang | 54 | in-tree | the hermetic toolchain (stratum 0); `devel/llvm21` is not carried |
| OpenZFS | 46 | in-tree | coupled to the kernel, one ABI fingerprint; `filesystems/openzfs` port is not carried |
| atf, kyua, googletest | 4, 1, 4 | in-tree | the test suite needs them at the base |
| sqlite3 | 1 | port | only `pkg` used it, and 1.7 drops pkg |
| ntp | 7 | port | leaf service |
| tcpdump, libpcap | 1, 4 | port | leaf tool and its library; `ipfwpcap` and `ipf` follow |
| ldns (libldns, `drill`, `host`) | 2+1 | in-tree | `libssh` links it (`secure/lib/libssh` with MK_LDNS, for DNSSEC-validated SSHFP lookups), so sshd, ssh and pam_ssh need it in core; the `dns/ldns` port has no `host` binary |
| unbound (daemon, tools, libunbound) | 5 | port | leaf resolver service; nothing in core links it once ldns stays in-tree |
| libcom_err, compile_et, compile_et_static | 3 | MIT krb5 (`krb5/util/et`) | MIT krb5 ships the same library and tools; the in-tree `lib/libcom_err` and `usr.bin/compile_et` (Heimdal-era copies) are left behind (coordinator, 2026-12-23) |
| libgssapi | 1 | MIT krb5 (`krb5/lib/gssapi`) | the 1.7 tree ships MIT krb5 (Kerberos is optional); `lib/libgssapi` wraps Heimdal headers, so it is left behind, not deduped against Heimdal (coordinator, 2026-12-23) |
| libunbound (`libprivateunbound`) | 1 | port (`pkgs/dns/unbound`) | the port is imported and provides libunbound; `contrib/unbound` is left behind (coordinator, 2026-12-23) |
| wpa (hostapd, wpa_supplicant) | 5 | port | leaf daemons for hardware Wi-Fi |
| tcsh, nvi, tnftp, dma, wireguard-tools, bsddialog, smart | 1 each (dma 2, bsddialog 4) | port | leaf applications |
| sendmail | 10 | left behind | legacy MTA; `dma` or a port covers mail |

Members with no port (libxo, libnv, mtree, bsnmp, openbsm, lib9p, blocklist, the pf tools, ofed, and the rest of FreeBSD-only code) move as they are.

## What this means for the count

Most of the upstream-built members stay in-tree and the port is not carried (LLVM and OpenZFS alone are 100 of them). About 40 members are left to the port and come off the world list; the rest are libraries that follow their application. Heimdal's 46 members, sendmail's 10 and the other legacy candidates are left behind. (Counts are by member name and approximate.)

## The installer is replaced, not migrated (operator, 2026-12-20)

`usr.sbin/bsdinstall` and its helpers are not migrated: the daemonarchy installer replaces the installer entirely. They are left behind on 1.6.x with the other obsolete components. That removes the `bsdinstall` users of `bsddialog` (`distextract`, `distfetch`, `partedit`); `usr.sbin/kbdmap` and `usr.sbin/tzsetup` still use it, so `bsddialog` stays until those two are dealt with.

## Order of work

1. Kerberos (in progress in daemonarchy-src): switch `libgssapi`, `compile_et` and `libtelnet` to the MIT variant and drop the Heimdal members.
2. Leaf applications: remove each from `build/world_members.bzl` as its port is verified to build on both CPUs and to produce the same files; record the path in `build/fetch/freebsd-path-map.json`.
3. Core duplicates: in the monorepo, drop the port-side build of each upstream listed as in-tree so only one provides the SONAME.

## Ports dedupe decisions recorded during the ports import (operator, 2026-12-20)

- Ports whose in-tree counterpart wins are not carried: `archivers/libarchive`, `archivers/zstd`, `archivers/liblz4`, `archivers/zlib-ng`, `devel/googletest`, `dns/ldns` (`PORT_IN_TREE` in `genpathmap.py`; the path map excludes them).
- `devel/automake`, `devel/pkgconf` and `devel/ninja` stay as ports: port builds need them and src does not have them.
- Carried as converted leaf ports: unbound, tnftp, hostapd, libpcap, wireguard-tools, smart, smartmontools.
- **Keep the in-tree copies of tcpdump, ntp, wpa_supplicant, sqlite3, tcsh, nvi and dma until their ports are converted** (the usr.bin/usr.sbin slice keeps them). Converting them is the next ports priority after `pkgs/net` and `pkgs/security`. State of the ports tree (daemonarchy-ports main, 2026-12-20), none of them has a `BUILD.bazel`:
  - `net/tcpdump` 4.99.7: GNU configure with `gmake`, depends on libpcap (converted); feasible.
  - `net/ntp` 4.2.8p18: configure with `autoreconf` and libtool; feasible where autoconf, automake and libtool are on the builder (not on the arm64 VMs without unpacking tools).
  - `databases/sqlite3` 3.54.1: its own configure, ncurses; feasible.
  - `mail/dma` 0.14: BSD make, `ssl`, bison and flex; needs a hand rule (no make in 1.7).
  - `security/wpa_supplicant` (not `net/`): BSD-make ports with the wpa configuration file; needs a hand rule with the src `usr.sbin/wpa` options.
  - `shells/tcsh` and `editors/nvi` are absent from the ports tree (only `shells/tcshrc`, `editors/nvi2` and `nvi-m17n` exist); they need a new port or stay in-tree.
- Correction: `devel/gmake` is **not** excluded. `build/ports/toolchain.bzl` makes it the tool of every `gnu_configure` and `make` port (the software's own generated Makefiles need it; 1.7 itself does not use make). It is carried with automake, pkgconf and ninja in the `ports-toolchain` slice.
- `tcsh` and `nvi` stay in-tree for now because no port exists. This is a deferral, not a reversal of the rule that leaf applications come from ports: they move to ports when a port is written.

## Source wins over ports on conflict (operator, 2026-12-20, initial 1.7 pass)

This supersedes "leaf applications come from the port" for the initial 1.7 pass: where a port and a src component are the same program or library (same name and upstream; installed paths where both lists exist), the src copy stays and the port is not carried (`PORT_IN_TREE` in `genpathmap.py`, applied by the importer). The leaf-port conversion work (tcpdump, ntp, wpa_supplicant, sqlite3, dma) is dropped because the src copies stay; tcsh and nvi stay in-tree for the same reason. `devel/gmake`, `devel/automake` and `devel/ninja` stay as ports (no src counterpart).

Conflict table. "Imported" means the src counterpart is in the monorepo now. Matching was by name and upstream against `pkgs/core` and `third_party`; install lists were not compared (the src packages have no staged install list yet), so each row is a name-and-upstream decision.

| Port origin | src counterpart | Status |
|---|---|---|
| archivers/libarchive, archivers/zstd, archivers/liblz4, archivers/zlib-ng, devel/googletest, dns/ldns | in-tree libs and test framework | excluded (earlier decision) |
| net/libpcap | `pkgs/net/libpcap-src`, `pkgs/net/libpcap` | excluded; imported port package removed |
| net/hostapd | `pkgs/net/wpa` | excluded; imported port package removed |
| archivers/gzip | `pkgs/archivers/gzip` | excluded |
| devel/patch | `pkgs/devel/patch` | excluded |
| devel/libcbor | `pkgs/security/libcbor` | excluded |
| textproc/libyaml | `pkgs/textproc/libyaml` | excluded |
| converters/libiconv | `pkgs/textproc/iconv` | excluded |
| devel/libevent, textproc/expat2 | `pkgs/net/libevent`, `pkgs/textproc/expat` | kept for now: `dns/unbound` depends on them; they go with unbound |
| dns/unbound | not imported yet (`contrib/unbound` was left out for the port) | kept until the src copy is restored |
| ftp/tnftp, net/wireguard-tools, sysutils/smart, sysutils/smartmontools | not imported yet | kept until the src copies are imported |
| devel/pkgconf | `pkgs/devel/pkgconf` and `pkgs/devel/pkgconf-src` exist | **recorded exception** to source wins: kept because port builds use it as their tool; ends when the ports toolchain points at the src pkgconf (through the provider below) |
| net/tcpdump, net/ntp, databases/sqlite3, mail/dma, security/wpa_supplicant | `third_party` and `pkgs/core` copies | not converted; src stays |

A port package that remains and depends on an excluded port keeps a `//:pruned-excluded-dependency` label until its dependency is rewired: a `port` rule's `deps` need a port provider, which a src package does not give, so an adapter or a host-provided dependency is needed (open question for the Nix and lib agents).

### A port provider for src packages (superseded 2026-12-20 by super-source `PkgOutputInfo` unification)

> **Superseded (operator, 2026-12-20):** Do **not** implement `src_port.bzl` or wrap `src` packages in `/usr/local` `PortInfo` trees. Per [monorepo-supersource-architecture.md](monorepo-supersource-architecture.md), `port_build` / `PortInfo` / `/usr/local` are retired: third-party C/C++/system/desktop packages unpack pre-patched source in-tree under `pkgs/<category>/<name>` and emit `PkgOutputInfo` (and `CcInfo`) under unified `/usr`, linking directly against in-tree `//pkgs/archivers/zstd`, `//pkgs/textproc/expat`, `//pkgs/net/libevent`, `//pkgs/security/openssl-src`, and `//pkgs/devel/pkgconf`. That eliminates `//:pruned-excluded-dependency` and lets `devel/libevent`, `textproc/expat2`, and `devel/pkgconf` drop cleanly as soon as `unbound` and remaining native packages migrate to `PkgOutputInfo`. The earlier draft below is retained only as historical context for why `PortInfo` failed.

Problem (historical): a `port` rule takes `deps` and `tools` that must carry `PortInfo` (`root`: a tree with `usr/local/...`, `plist`, `closure`). A src package does not, so a port that depends on an origin that source wins (zstd, libevent, expat, pkgconf as a tool, ...) cannot name it: the importer prunes the label to `//:pruned-excluded-dependency` (17 today).

Proposal, three small pieces:

1. `src_port(name, src, prefix_map)` in `build/ports/src_port.bzl`: a rule that takes the staged output of a src package (the `install.list` tree of its `nix_pkg`, or the `//:world` staging tree filtered to the package) and returns `PortInfo` whose `root` is a tree with `usr/local/{include,lib,libdata/pkgconfig,bin,share}` built from the src files (`prefix_map` default `usr/` to `usr/local/`; symlinks, never copies, so the hash of the port that links it does not change with a rename), a `plist` listing those paths and `closure = depset([root])`. Ports then link the src copy exactly as they linked the port, with the same SONAMEs: the src ABI fingerprint, not the port version, decides compatibility.
2. A table in `genpathmap.py`: `PORT_IN_TREE[origin]` gains a second element, the label of the provider (`"//pkgs/archivers/zstd:port"`). The map carries `redirect` entries `{from_repo, prefix, to_label}` and the importer's label rewrite resolves a dependency on an excluded origin to that label instead of pruning it (`prune_excluded_labels` stays for origins with no provider).
3. Each src package that must serve ports declares one `src_port` target next to its `nix_pkg` (hand-written, in the lib agent's package; the importer does not guess).

Why not host-provided dependencies: the staged closure keeps the ports hermetic and comparable; a host dependency hides the src copy that the product ships. Open points for the lib and Nix agents: whether ports keep the `/usr/local` prefix in 1.7 (the plan unifies `/usr`; with a unified prefix `prefix_map` becomes the identity and the symlink tree is the package root itself), and the staging output the lib agent exposes for a package (`install.list` or a tree).

## Ports left out of the import, with reasons

Only the 2,949 converted ports of daemonarchy-ports are imported (`build/ports/ports.list` (then `bazel/ports.list`) minus the source-wins exclusions and ports-mgmt). Everything else stays out because its Makefile reader or build system is not modelled yet, not because it is judged unwanted; they come in through the importer as they are converted.

| Group | Why it stays out |
|---|---|
| `ports-mgmt` | 1.7 drops pkg and ports management |
| The 176,000 files (588 MB) of unconverted ports | no `BUILD.bazel` yet; their Makefiles are not imported (no make) |
| cran, php extensions, tex, qt-dist, ocaml, imake, ruby (non-gem), nodejs, linux emulation (`linux_base`, `linux-*` USES=linux), kmod USES, waf, scons, mono, dotnet, erlang, elixir, lazarus, cabal, zig, apache, gnustep, mate, xfce, pyqt | `UNSUPPORTED_USES` of `mk2bazel.py`: the framework's effect on the build is not modelled and a wrong BUILD file would be worse than none |
| GOPATH-style go, java maven and gradle | no module lock or offline dependency pinning (golock covers GO_MODULE only) |
| BSD-make ports with no gmake (HAS_CONFIGURE for BSD make, `do-build` absent, `.if` forms the reader does not model, e.g. dma, wpa_supplicant, sqlite3) | no make in 1.7; they need a hand rule, and source wins over ports for those that have a src copy |
| electron, chromium and its forks, brave, cef, qt6-webengine, virtualbox, samba, freecad, swift, llvm port, vscode | very large or need dependency closures not yet converted; llvm is in-tree |
| ports of the source-wins table | the src copy stays (see above) |

## Ports still carrying `//:pruned-excluded-dependency` (2026-12-21)

Nine `port(...)` wrappers load but fail at analysis, because their only dependency was an origin that source wins. They are not world members and are retire-bound, so they are not rewired to a `PortInfo` adapter (superseded, see above). Each moves to an unpacked in-tree `upstream_build` when the component is needed, with the dependency taken from the `:root` targets of `build/rules/pkg_root.bzl` (`//pkgs/devel/libzstd:root`, `libsqlite3`, `libarchive`, `libexpat`, `//pkgs/security/openssl:root`, `libz`).

| Package | Pruned dependency (original port dep) | Rewire target |
|---|---|---|
| `pkgs/archivers/c-blosc2` | `archivers/liblz4`, `archivers/zstd` | liblz4 (no root yet), `//pkgs/devel/libzstd:root` |
| `pkgs/archivers/kf6-karchive` | `archivers/zstd` | `//pkgs/devel/libzstd:root` |
| `pkgs/archivers/libzip` | `archivers/zstd` | `//pkgs/devel/libzstd:root` |
| `pkgs/mail/dovecot` | `archivers/zstd` (and `--with-libwrap`, which is dropped: tcp_wrappers is not part of 1.7) | `//pkgs/devel/libzstd:root` |
| `pkgs/libs/p5-Sereal-Decoder`, `p5-Sereal-Encoder` | `archivers/zstd` | wrapper origins resolve from lockfiles, no rewire; removed 2026-12-23 (#1131) |
| `pkgs/math/flann` | `archivers/liblz4` | liblz4 root (not yet) |
| `pkgs/devel/gumbo` | `devel/googletest` (test only) | deferred with googletest |
| `pkgs/sysutils/dtc` | `textproc/libyaml` | deferred with libyaml |

`hyprutils` no longer carries the label on main.

## Consumers of the unpacked libsodium and boehm-gc (2026-12-21)

`pkgs/security/libsodium` and `pkgs/devel/boehm-gc` are now unpacked `upstream_build` packages (targets `:libsodium` and `:boehm-gc`, each a `PkgOutputInfo` root; the boehm-gc build is threaded and also installs `bdw-gc-threaded.pc`), no longer `port()` wrappers with a `:pkg` target. Three retire-bound wrappers still name the old targets and fail analysis; none is a world member:

| Package | Old dependency | Disposition |
|---|---|---|
| `pkgs/devel/boehm-gc-threaded` | `boehm-gc:pkg`, `libatomic_ops:pkg` | superseded: the unpacked boehm-gc is the threaded build; the wrapper goes with the wrapper prune |
| `pkgs/security/py-pynacl` | `libsodium:pkg` | wrapper origin (python): resolves from a lockfile, no rewire; removed 2026-12-23 (#1131) |
| `pkgs/dns/unbound` | `libsodium:pkg`, `expat2:pkg`, `libnghttp2:pkg`, `libevent:pkg` | needs an in-tree conversion (unpack, `upstream_build` with the `libexpat` and `openssl` roots, plus libnghttp2 and libevent unpacks); deferred, not on the default closure |

Still carrying `//:pruned-excluded-dependency`: `kf6-karchive` (Qt6 not in tree), `flann` (needs the lz4 root; 34 MB tarball) and `dovecot` (autotools, many patches; the `--with-libwrap` option of the port is dropped, tcp_wrappers is not part of 1.7). `dtc` and `c-blosc2` are converted (#880); `libzip` was converted by #807.
