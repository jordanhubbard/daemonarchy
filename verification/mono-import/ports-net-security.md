# Ports batches: tool ports, pkgs/net, pkgs/security (amd64)

Source daemonarchy-ports eaf559d3b573a0936f66a261b264234de4fb0b22. Slices ports-toolchain (16 files), ports-net (775), ports-security (450).
Importer rewrites: 241 + 122 labels name ports of other domains not yet imported (resolve as the batches land); 1 pruned dependency
(`pkgs/net/dovecot` on the in-tree zstd, which is not imported yet; it fails loudly with `//:pruned-excluded-dependency`).

Equivalence (real runs on the amd64 builder, FreeBSD, Bazel 9.3.3; `bazel build //<port>:pkg` in daemonarchy-ports and
`//pkgs/<domain>/<port>:pkg` in the monorepo; SHA-256 of every file of `pkg.root` plus `pkg.plist`): identical, no difference:

| Port | pkg.root entries | Result |
|---|---|---|
| net/libpcap | 88 | identical |
| net/wireguard-tools | 8 | identical |
| net/hostapd | 5 | identical |
| ftp/tnftp | 3 | identical |
| security/libsodium | 86 | identical |

Not built: dns/unbound (needs textproc/expat2, domain pkgs/libs, not imported yet). aarch64: NOT RUN, the arm64 VM was not reachable
from this session (no known address); this PR is not complete until it is.
