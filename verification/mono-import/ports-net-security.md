# Ports batches: tool ports, pkgs/net, pkgs/security (amd64)

Source daemonarchy-ports eaf559d3b573a0936f66a261b264234de4fb0b22. Slices ports-toolchain (16 files), ports-net (775), ports-security (450).
Importer rewrites: 241 + 122 labels name ports of other domains not yet imported (resolve as the batches land); 1 pruned dependency
(`pkgs/mail/dovecot` on the in-tree zstd, which is not imported yet; it fails loudly with `//:pruned-excluded-dependency`).

Equivalence (real runs on the amd64 builder, FreeBSD, Bazel 9.3.3; `bazel build //<port>:pkg` in daemonarchy-ports and
`//pkgs/<domain>/<port>:pkg` in the monorepo; SHA-256 of every file of `pkg.root` plus `pkg.plist`): identical, no difference:

| Port | pkg.root entries | Result |
|---|---|---|
| net/libpcap | 88 | identical |
| net/wireguard-tools | 8 | identical |
| net/hostapd | 5 | identical |
| ftp/tnftp | 3 | identical |
| security/libsodium | 86 | identical |

Not built on amd64: dns/unbound (needs textproc/expat2, domain pkgs/libs, not imported yet).

aarch64 (FreeBSD arm64 VM, same Bazel, same ports commit; tools from ~/ptools unpacked there: gmake, cmake, ninja; no bison, autoconf):

| Port | pkg.root entries | Result |
|---|---|---|
| net/wireguard-tools | 8 | identical |
| net/hostapd | 5 | identical |
| ftp/tnftp | 3 | identical |
| security/libsodium | - | build failed in BOTH trees (its dependency port devel/pkgconf failed, exit 2); cause not diagnosed |
| net/libpcap | - | build failed in BOTH trees (exit 2, no bison on the VM); cause not diagnosed |

A port that fails identically on the baseline and the monorepo is recorded, not counted as a pass.
