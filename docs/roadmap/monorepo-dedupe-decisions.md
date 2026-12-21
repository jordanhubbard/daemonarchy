# Deduplicating `//:world` members against ports (MONO-001)

- **Status:** proposal; the Kerberos choice below is made, the rest is a policy and a per-upstream table for review
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; see [the member analysis](monorepo-world-member-analysis.md) for the 212 members and 86 Kerberos members this works from
- **Decision (operator, 2026-12-20):** pick one Kerberos and deduplicate against ports; obsolete components stay on the 1.6.x branches only.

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
