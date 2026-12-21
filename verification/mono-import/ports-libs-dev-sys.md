# Ports batches pkgs/libs, pkgs/dev, pkgs/sys, and the source-wins exclusions

Source daemonarchy-ports eaf559d3b573a0936f66a261b264234de4fb0b22. Slices ports-libs (1,660 files), ports-dev (5,281), ports-sys (284);
ports-net re-imported (759 files, 16 removed: net/libpcap and net/hostapd lose to their src counterparts), ports-security unchanged.
Pruned dependencies on excluded ports: 17 (11 libs, 4 dev, 1 sys, 1 net) fail loudly with `//:pruned-excluded-dependency` until rewired.

Equivalence, real runs (SHA-256 of every `pkg.root` file and `pkg.plist`, daemonarchy-ports `//<origin>:pkg` versus the monorepo package):

| Port | amd64 | aarch64 |
|---|---|---|
| textproc/expat2 | identical (16) | identical (16) |
| devel/ninja | identical (6) | identical (6) |
| devel/gmake | identical (38) | identical (38) |
| devel/libffi | identical (13) | identical (13) |
| sysutils/smart | identical (6) | identical (6) |
| net/wireguard-tools | identical (8) | identical (8) |
| ftp/tnftp | identical (3) | identical (3) |
| devel/pkgconf | identical (27) | build failed in BOTH trees: port_build wants meson from a toolchain port |
| devel/pcre2 | identical (244) | build failed in both trees (not diagnosed) |
| devel/automake | identical (129) | build failed in both trees (not diagnosed) |
| security/libsodium | identical (86, earlier run) | build failed in both trees (needs pkgconf) |
| sysutils/smartmontools | 2 files differ | 2 files differ |

smartmontools: `smartctl` and `smartd` differ on both CPUs only in the configure line embedded in the binaries, which contains the
random build directory `/tmp/port.<random>` that port_build.sh creates (baseline and monorepo each get their own); every other
string is equal. This is a property of the port builder, present in the baseline, not of the import.
Not run: dns/unbound (needs www/libnghttp2 from pkgs/apps, not imported).
