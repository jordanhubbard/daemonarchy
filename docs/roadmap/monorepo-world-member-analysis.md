# Which `//:world` members go where in the monorepo (MONO-001 analysis)

- **Status:** active
- **Scope / notes:** draft analysis for operator review; initial slices have started landing per [import mechanics](monorepo-import-mechanics.md)
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending; the per-member table is `monorepo-world-member-classification.tsv`
- **Method:** every label in `build/world_members.bzl` of daemonarchy-src main after #371 (3187 members) was classified by its source directory and by the third-party code its BUILD file takes from `contrib/` and `crypto/`, then compared with the ports tree origins. Matching is by name, not by bytes, so the overlap counts are approximate and cover only ports already in the tree. Dispositions are proposals.

Historical snapshot (as of 2026-12-20, daemonarchy-src main after #371): the member counts and the "Where each member goes" targets are the proposal, not the result. Checked 2026-12-24: the targets `//drivers/native`, `//drivers/linux`, `//pkgs/libs`, `//pkgs/storage`, `//pkgs/dev`, `//pkgs/containers`, `//pkgs/sys` and `//boot` as the home of those members were replaced by the one-level taxonomy (`pkgs/drivers-<class>/<name>`, `pkgs/boot`, and the ports categories; [taxonomy](monorepo-taxonomy.md)). `kernel` is `//pkgs/kernel/core`, `linuxabi` and `linuxdrv` are `//pkgs/kernel/{linuxabi,linuxdrv}`. Source paths in the text (`kerberos5/`, `krb5/`, `stand/`, `rescue/`, `lib/libpam/modules`, `usr.sbin/pkg`) are `daemonarchy-src` paths. `release/1.6.x` is a branch of the sibling `daemonarchy-*` repositories.

## Operator direction (2026-12-20)

`stand/` and `rescue/` are legacy components to be replaced by tools that follow their intent, not their implementation. `stand/` is ancient and probably need not exist. `rescue/` was built when a recovery tool could not be netbooted and a system could not be booted from earlier ZFS snapshots. Consequences here: no `rescue` target is added to `//:world`; `stand` members are classified *replace by intent* (boot the kernel; ZFS boot environments are already supported), and the plan's `//boot` and `//profiles/rescue` should be read that way. A netboot recovery profile is hypothetical and not planned.

## Obsolete components stay behind (operator, 2026-12-20)

1.7 is an entirely new system, so obsolete components are not imported. They stay in daemonarchy-src and daemonarchy-ports on `release/1.6.x` only. In the table below, *replace by intent* (`stand`) and *drop candidate* members are left behind, not moved; a replacement is built only where the intent is still needed. ZFS boot environments are already supported, so they need nothing new; netboot recovery is hypothetical and is not a requirement.

## Totals

| Disposition | Members |
|---|---|
| move | 2339 |
| test-only | 498 |
| dedupe-with-port | 212 |
| overlap | 86 |
| replace-by-intent | 27 |
| drop-candidate | 25 |
| total | 3187 |

## Where each member goes

| Target | Members |
|---|---|
| //pkgs/core | 1082 |
| //pkgs/kernel/core | 654 |
| //tests | 498 |
| //drivers/native | 286 |
| //pkgs/libs | 201 |
| //pkgs/security | 146 |
| //pkgs/net | 103 |
| //pkgs/storage | 92 |
| //pkgs/dev | 71 |
| //boot | 27 |
| //pkgs/containers (virtualization) | 11 |
| //drivers/linux | 5 |
| //pkgs/sys | 4 |
| //pkgs/kernel/linuxabi | 4 |
| //pkgs/kernel/linuxdrv | 3 |

## Findings

1. **Two Kerberos stacks (86 members).** `kerberos5/` (Heimdal, 46) and `krb5/` (MIT, 40) both build the GSSAPI, krb5 and kadm5 libraries and servers. One should go. Both also exist as ports (`security/heimdal`, `security/krb5`).
2. **Vendored upstream also in ports (212 members).** The same upstream is built once from `contrib/` or `crypto/` and once as a port, which splits SONAME ownership. Largest: LLVM (54, `devel/llvm21`), OpenZFS (46), OpenSSH (15), OpenSSL, NTP, ncurses, libarchive, zstd, unbound and wpa (table below). The plan wants one canonical target per upstream. The in-tree tools (`tar`, `cpio`, `unzip`, `pkgconf`, `ssh`, ...) keep their own targets and depend on the canonical library target.
3. **Kernel (654 members): `//sys:kernel` and its modules.** 286 go to `//drivers/native`; 5 Linux-ABI drivers (iwlwifi, rtw88, rtw89, ath10k, linuxkpi_wlan) belong under `//drivers/linux` or the linuxdrv KBI; 4 to `//pkgs/kernel/linuxabi`; the rest (filesystems, netgraph, ipfw, geom, crypto framework) stay under `//pkgs/kernel/core`. `ports/*-kmod` drivers such as drm-kmod are not world members and belong in `//drivers/linux` as well.
4. **Tests and build tools (498).** `tests/` programs (280) and the `tools/` build-verification set (218) are not packages. They belong under `//tests`.
5. **`stand/` (27 members, replace by intent).** The i386 BIOS loaders (`boot0`, `boot2`, `btx`, `cdboot`, `pxeldr`, `gptzfsboot` and the rest, 17 members), `userboot` (3) and `kboot` (1) have no place in an amd64/aarch64 EFI system. The EFI loaders and `boot1` (6) are what boot the kernel today; the replacement must cover the same intent: boot the kernel and the already supported ZFS boot environments. Netboot is hypothetical.
6. **`rescue/` is not a world member and should not become one.** Booting from ZFS boot environments (already supported) replaces the static crunch. If the plan's `//profiles/rescue` is kept at all, it should be a profile built from ordinary packages, not a crunched binary; a netboot recovery tool is hypothetical.
7. **Legacy candidates (25).** `usr.sbin/pkg` (1.7 drops pkg), sendmail and its tools, tcp_wrappers (`libwrap`, `tcpd`, `tcpdchk`), `telnet`, `ppp` and `pppctl`, `ypldap` and the `ipf` family. Nothing is removed by this document.
8. **Members that belong with another component.** `lib/libpam/modules` with pam-krb5 into `//pkgs/security`; `libbsm` and `libauditd` with the audit tools; `lib/libarchive/tests` and the other `lib/*/tests` into `//tests`; `usr.sbin/bhyve` with `lib9p` and `libvmmapi` into one virtualization package; `libcxxrt`, `libc++` and `libblocksruntime` with the LLVM toolchain package.
9. **Strata.** `libc`, `libsys`, `libthr`, `libm`, rtld and the small core libraries are stratum `core` and may not depend on `system` or `app` packages. The in-tree LLVM and OpenSSL sit in `core` while their ports counterparts would be `app`, which is another reason to keep only one of each.

## Vendored upstream also in ports

| Upstream in src | Port origin | Members |
|---|---|---|
| llvm-project | devel/llvm21 | 54 |
| openzfs | filesystems/openzfs | 27 |
| openssh | security/openssh-portable | 15 |
| elftoolchain | devel/elftoolchain | 10 |
| openssl | security/openssl | 8 |
| ncurses | devel/ncurses | 7 |
| ntp | net/ntp | 7 |
| libarchive | archivers/libarchive | 6 |
| unbound | dns/unbound | 5 |
| zstd | archivers/zstd | 5 |
| wpa | net/hostapd + net/wpa_supplicant | 5 |
| atf | devel/atf | 4 |
| googletest | devel/googletest | 4 |
| bsddialog | devel/bsddialog | 4 |
| xz | archivers/xz (not yet converted) | 4 |
| libpcap | net/libpcap | 4 |
| pkgconf | devel/pkgconf | 4 |
| libucl | textproc/libucl | 4 |
| bzip2 | archivers/bzip2 | 3 |
| ldns | dns/ldns | 2 |
| file | sysutils/file | 2 |
| openpam | security/openpam | 2 |
| dma | mail/dma | 2 |
| less | sysutils/less | 2 |
| tcsh | shells/tcsh | 1 |
| smart | sysutils/smart | 1 |
| libcbor | security/libcbor | 1 |
| libedit | devel/libedit | 1 |
| expat | textproc/expat2 | 1 |
| libfido2 | security/libfido2 | 1 |
| heimdal | security/heimdal | 1 |
| sqlite3 | databases/sqlite3 | 1 |
| libyaml | textproc/libyaml | 1 |
| zlib | archivers/zlib-ng (zlib-compat) | 1 |
| one-true-awk | lang/nawk | 1 |
| bmake | devel/bmake | 1 |
| tnftp | ftp/tnftp | 1 |
| bc | math/bc | 1 |
| ldns-host | dns/ldns | 1 |
| kyua | devel/kyua | 1 |
| flex | textproc/flex | 1 |
| mandoc | textproc/mandoc | 1 |
| nvi | editors/nvi | 1 |
| wireguard-tools | net/wireguard-tools | 1 |
| byacc | devel/byacc | 1 |
| tcpdump | net/tcpdump | 1 |

FreeBSD-only code (libxo, libnv, mtree, bsnmp, openbsm, lib9p, blocklist, the pf tools, ofed and others) has no port and moves as it is.
