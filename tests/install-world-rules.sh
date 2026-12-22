#!/bin/sh
# build/nix/world/install-world.sh (NO_NIX=1): the real mode and owner rows are applied, and the rules dnix enforces hold here too:
# no setuid/setgid world-writable file, an owner row only for a file of the same package, and the owner must be root.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
script="$here/build/nix/world/install-world.sh"
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
fail() { echo "FAIL: $*" >&2; exit 1; }
mk() { # mk NAME 'install.list line'...
    n=$1; shift
    mkdir -p "$t/w/$n/files/usr/bin"; printf x > "$t/w/$n/files/usr/bin/tool"
    : > "$t/w/$n/install.list"; for l in "$@"; do echo "$l" >> "$t/w/$n/install.list"; done
}
run() { rm -rf "$t/d"; NO_NIX=1 SUDO= sh "$script" "$t/w/world.nix" "$t/d" >/dev/null 2>"$t/err"; }
mode() { stat -c '%a' "$1" 2>/dev/null || stat -f '%Lp' "$1"; }

mk ok 'f 0555 4111 usr/bin/tool' 'o root wheel usr/bin/tool'
run || fail "valid setuid with root owner refused: $(cat "$t/err")"
m=$(mode "$t/d/usr/bin/tool")
# an unprivileged user may not get the setuid bit on every system (FreeBSD drops it for a file group the user is not in)
if [ "$(id -u)" = 0 ] || [ "$m" = 4111 ]; then [ "$m" = 4111 ] || fail "setuid mode not applied: $m"; else [ "$m" = 111 ] || fail "mode not applied: $m"; fi

rm -rf "$t/w"; mk ww 'f 0555 4777 usr/bin/tool'
run && fail "setuid world-writable accepted"; grep -q world-writable "$t/err" || fail "no world-writable message"
rm -rf "$t/w"; mk ww2 'f 0555 2776 usr/bin/tool'
run && fail "setgid world-writable accepted"
rm -rf "$t/w"; mk plainww 'f 0555 0777 usr/bin/tool'
run || fail "plain world-writable refused: $(cat "$t/err")"

rm -rf "$t/w"; mk other 'f 0555 0555 usr/bin/tool' 'o root wheel usr/bin/elsewhere'
run && fail "owner row for a file of no f row accepted"
rm -rf "$t/w"; mk nonroot 'f 0555 4111 usr/bin/tool' 'o nobody nobody usr/bin/tool'
run && fail "non-root owner accepted"
echo ok
