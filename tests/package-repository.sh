#!/bin/sh
# Candidate feed selection and malformed image metadata, without installing a system.
set -eu
here=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
. "$here/overlay/usr/local/libexec/daemonarchy-installer/package-repository"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
package_repository_prepare "$work"
[ "$package_repository_tag" = packages-16-amd64 ]
package_repository_write_dependencies "$work/dependencies.conf" /public/key
[ ! -e "$work/dependencies.conf" ]
for tag in packages-16-amd64 packages-16-amd64-1.1.1 packages-16-amd64-1.1.0-rc.2; do
    printf '%s\n' "$tag" >"$work/package-repository-tag"
    package_repository_prepare "$work"
    [ "$package_repository_tag" = "$tag" ]
done
printf '%s\n' packages-16-amd64-1.1.1 >"$work/package-repository-tag"
package_repository_prepare "$work"
package_repository_write_dependencies "$work/dependencies.conf" /public/key
grep -qx 'Daemonarchy-Dependencies: {' "$work/dependencies.conf"
grep -q 'signature_type: "pubkey"' "$work/dependencies.conf"
grep -q 'packages-16-amd64-1.1.1' "$work/dependencies.conf"
grep -q 'pubkey: "/public/key"' "$work/dependencies.conf"
grep -q 'priority: 9' "$work/dependencies.conf"
for tag in '' packages-16-amd64- other-repository 'packages-16-amd64-../bad' 'packages-16-amd64-bad tag'; do
    printf '%s\n' "$tag" >"$work/package-repository-tag"
    if package_repository_prepare "$work" 2>/dev/null; then
        echo "Accepted invalid repository tag: $tag" >&2
        exit 1
    fi
done
printf 'packages-16-amd64-rc2\nunexpected\n' >"$work/package-repository-tag"
if package_repository_prepare "$work" 2>/dev/null; then
    echo 'Accepted multiline repository metadata' >&2
    exit 1
fi
# The image ABI selects its architecture's feed family and refuses another's.
rm -f "$work/package-repository-tag" "$work/dependencies.conf"
echo FreeBSD:16:amd64 >"$work/ABI"
package_repository_prepare "$work"
[ "$package_repository_arch" = amd64 ] && [ "$package_repository_stable_tag" = packages-16-amd64 ]
[ "$package_repository_tag" = packages-16-amd64 ]
echo FreeBSD:16:aarch64 >"$work/ABI"
package_repository_prepare "$work"
[ "$package_repository_arch" = aarch64 ] && [ "$package_repository_tag" = packages-16-aarch64 ]
package_repository_write_dependencies "$work/dependencies.conf" /public/key
[ ! -e "$work/dependencies.conf" ]
printf '%s\n' packages-16-aarch64-1.4.0 >"$work/package-repository-tag"
package_repository_prepare "$work"
package_repository_write_dependencies "$work/dependencies.conf" /public/key
grep -q 'releases/download/packages-16-aarch64-1.4.0"' "$work/dependencies.conf"
rm -f "$work/dependencies.conf"
for tag in packages-16-amd64 packages-16-amd64-1.4.0; do
    printf '%s\n' "$tag" >"$work/package-repository-tag"
    if package_repository_prepare "$work" 2>/dev/null; then
        echo "aarch64 image accepted another architecture's feed: $tag" >&2
        exit 1
    fi
done
echo FreeBSD:16:amd64 >"$work/ABI"
printf '%s\n' packages-16-aarch64 >"$work/package-repository-tag"
if package_repository_prepare "$work" 2>/dev/null; then
    echo 'amd64 image accepted the aarch64 feed' >&2
    exit 1
fi
for abi in FreeBSD:16:arm64 FreeBSD:15:amd64 ''; do
    printf '%s\n' "$abi" >"$work/ABI"
    if package_repository_prepare "$work" 2>/dev/null; then
        echo "Accepted unsupported image ABI: $abi" >&2
        exit 1
    fi
done
package_repository_tag_validate packages-16-aarch64-1.4.0 aarch64
if package_repository_tag_validate packages-16-aarch64-1.4.0 2>/dev/null; then
    echo 'The default amd64 validation accepted an aarch64 tag' >&2
    exit 1
fi
# A signed snapshot of the upstream packages: preferred when listed, skipped
# (a dead shard stops the install when others answered) and ignored when it is not one of ours.
base=https://github.com/jordanhubbard/daemonarchy/releases/download
package_mirror_probe() { case "$1" in *upstream-down) return 1 ;; *) return 0 ;; esac; }
rm -f "$work/mirror.conf"
package_repository_write_mirror "$work/mirror.conf" /public/key "$work/no-such-list"
[ ! -e "$work/mirror.conf" ]
printf '%s\n' "$base/packages-16-amd64-1.4.1-upstream-1" \
    "$base/packages-16-amd64-1.4.1-upstream-2" 'https://evil.example/packages-16-amd64-x' \
    "$base/packages-16-aarch64-1.4.1-upstream-1" "$base/packages-16-amd64-bad;rm" '' >"$work/package-mirror"
package_repository_write_mirror "$work/mirror.conf" /public/key "$work/package-mirror" 2>"$work/mirror.err"
grep -qx 'Daemonarchy-Mirror-1: {' "$work/mirror.conf"
grep -qx 'Daemonarchy-Mirror-2: {' "$work/mirror.conf"
[ "$(grep -c '^Daemonarchy-Mirror-' "$work/mirror.conf")" = 2 ]
grep -q 'upstream-1"' "$work/mirror.conf" && grep -q 'upstream-2"' "$work/mirror.conf"
! grep -q 'upstream-down\|evil\|aarch64\|rm' "$work/mirror.conf"
grep -q 'signature_type: "pubkey"' "$work/mirror.conf" && grep -q 'pubkey: "/public/key"' "$work/mirror.conf"
grep -q 'priority: 5' "$work/mirror.conf"
grep -q 'not one of ours' "$work/mirror.err"
# aarch64 images take only aarch64 shards.
rm -f "$work/mirror.conf"
package_repository_write_mirror "$work/mirror.conf" /public/key "$work/package-mirror" aarch64 2>/dev/null
[ "$(grep -c '^Daemonarchy-Mirror-' "$work/mirror.conf")" = 1 ] && grep -q 'packages-16-aarch64-1.4.1-upstream-1' "$work/mirror.conf"
# A shard that answers on the third try is not down; one that never answers is, and the install stops
# when others answered: no mixing of pkg.FreeBSD.org into a snapshot install.
. "$here/overlay/usr/local/libexec/daemonarchy-installer/package-repository"
tries=0
fetch() { tries=$((tries + 1)); [ "$tries" -ge 3 ]; }
sleep() { :; }
package_mirror_probe "$base/packages-16-amd64-1.4.1-upstream-1"
[ "$tries" = 3 ]
tries=0
fetch() { tries=$((tries + 1)); return 1; }
if package_mirror_probe "$base/packages-16-amd64-1.4.1-upstream-1"; then echo 'A dead shard answered' >&2; exit 1; fi
[ "$tries" = 3 ]
unset -f fetch sleep
package_mirror_probe() { case "$1" in *upstream-down) return 1 ;; *) return 0 ;; esac; }
printf '%s\n' "$base/packages-16-amd64-1.4.1-upstream-1" "$base/packages-16-amd64-1.4.1-upstream-down" >"$work/partial-list"
rm -f "$work/mirror.conf"
if package_repository_write_mirror "$work/mirror.conf" /public/key "$work/partial-list" 2>"$work/partial.err"; then
    echo 'An install with a dead shard went ahead' >&2; exit 1
fi
grep -q 'package mirror packages-16-amd64-1.4.1-upstream-down unreachable after 3 tries: check the network and retry; the installer will not mix in pkg.FreeBSD.org' "$work/partial.err"
echo 'PASS: package mirror shards are preferred, validated, per architecture, retried, and a dead one stops the install'

# pkg takes the newest version across repositories, so the transaction turns pkg.FreeBSD.org off
# while a shard answers (a 1.4.1 candidate took 63 packages from it) and leaves it on otherwise.
printf '%s\n' "$base/packages-16-amd64-1.4.1-upstream-1" "$base/packages-16-amd64-1.4.1-upstream-2" >"$work/all-answer-list"
rm -f "$work/mirror.conf"
package_repository_write_mirror "$work/mirror.conf" /public/key "$work/all-answer-list" 2>/dev/null
[ "$(package_repository_freebsd_enabled "$work/mirror.conf")" = no ]
rm -f "$work/mirror.conf"
[ "$(package_repository_freebsd_enabled "$work/mirror.conf")" = yes ]
printf '%s\n' "$base/packages-16-amd64-1.4.1-upstream-down" >"$work/down-list"
# no shard answers at all: the upstream repository stays on, as before
package_repository_write_mirror "$work/mirror.conf" /public/key "$work/down-list" 2>"$work/none.err"
[ "$(package_repository_freebsd_enabled "$work/mirror.conf")" = yes ]
grep -q 'No package mirror answered; using pkg.FreeBSD.org' "$work/none.err"
# The installed system reuses the validated shard list without probing the
# network again, with the target's public key path and the transaction's repo names.
package_mirror_probe() { echo 'package_mirror_probe called in no-probe mode' >&2; return 1; }
rm -f "$work/installed-mirror.conf"
package_repository_write_mirror "$work/installed-mirror.conf" /target/key "$work/all-answer-list" amd64 no-probe 2>"$work/noprobe.err"
[ ! -s "$work/noprobe.err" ]
[ "$(grep -c '^Daemonarchy-Mirror-' "$work/installed-mirror.conf")" = 2 ]
grep -qx 'Daemonarchy-Mirror-1: {' "$work/installed-mirror.conf"
grep -qx 'Daemonarchy-Mirror-2: {' "$work/installed-mirror.conf"
grep -q 'upstream-1"' "$work/installed-mirror.conf" && grep -q 'upstream-2"' "$work/installed-mirror.conf"
grep -q 'pubkey: "/target/key"' "$work/installed-mirror.conf"
! grep -q '/public/key' "$work/installed-mirror.conf"
if package_repository_write_mirror "$work/bad-probe.conf" /public/key "$work/all-answer-list" amd64 bogus 2>/dev/null; then
    echo 'Accepted an invalid mirror probe mode' >&2; exit 1
fi
[ ! -e "$work/bad-probe.conf" ]
# The installed FreeBSD override disables all three moving official repositories,
# and is not written when no snapshot shard is configured.
rm -f "$work/FreeBSD.conf"
package_repository_write_freebsd_override "$work/FreeBSD.conf" "$work/installed-mirror.conf"
grep -qx 'FreeBSD-ports: { enabled: no }' "$work/FreeBSD.conf"
grep -qx 'FreeBSD-ports-kmods: { enabled: no }' "$work/FreeBSD.conf"
grep -qx 'FreeBSD-base: { enabled: no }' "$work/FreeBSD.conf"
rm -f "$work/FreeBSD.conf"
package_repository_write_freebsd_override "$work/FreeBSD.conf" "$work/no-mirror.conf"
[ ! -e "$work/FreeBSD.conf" ]
installer=$here/overlay/usr/local/libexec/daemonarchy-installer/install
grep -q 'freebsd_enabled=\$(package_repository_freebsd_enabled "\$repos/mirror.conf")' "$installer"
grep -q '^  enabled: \$freebsd_enabled$' "$installer"
# The installed system keeps the validated snapshot shards with its own key path, copies
# the mirror list, and disables the moving official repositories only when the transaction
# configured a snapshot; without one it keeps the fallback FreeBSD repositories.
grep -Fq 'if [[ $freebsd_enabled == no ]]; then' "$installer"
grep -Fq 'package_repository_write_mirror "$TARGET/usr/local/etc/pkg/repos/Daemonarchy-Mirror.conf"' "$installer"
grep -Fq '/usr/local/etc/pkg/keys/daemonarchy.pub "$ISO_SHARE/package-mirror"' "$installer"
grep -Fq '"${package_repository_arch:-amd64}" no-probe' "$installer"
grep -Fq 'package_repository_write_freebsd_override "$TARGET/usr/local/etc/pkg/repos/FreeBSD.conf"' "$installer"
grep -Fq '"$TARGET/usr/local/etc/pkg/repos/Daemonarchy-Mirror.conf"' "$installer"
grep -Fq 'cp "$ISO_SHARE/package-mirror" "$TARGET/usr/local/share/daemonarchy-installer/package-mirror"' "$installer"
# The install stops on the dead shard before pkg first touches the target: the stop sits on the
# write_mirror call, and that call comes before the first pkg command line of the transaction.
stop=$(grep -n '^package_repository_write_mirror .* || exit 1$' "$installer" | head -1 | cut -d: -f1)
first_pkg=$(grep -n '^pkg_command=(' "$installer" | head -1 | cut -d: -f1)
[ -n "$stop" ] && [ -n "$first_pkg" ] && [ "$stop" -lt "$first_pkg" ]
echo 'PASS: the install transaction uses the upstream repository only when no mirror shard answers'
echo 'PASS: a dead shard stops the installer before any package is touched'
echo 'PASS: stable fallback, candidate feed selection and invalid metadata rejection'
echo 'PASS: per-architecture feed families never cross'
echo 'PASS: the installed system reuses the validated closure shards without probing and disables moving FreeBSD repositories'
