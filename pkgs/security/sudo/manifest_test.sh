#!/bin/sh
# The built manifest of sudo says: setuid 4111 for usr/bin/sudo (store mode 0555) and owner root:wheel.
set -eu
m="$1"
grep -qx 'f 0555 4111 usr/bin/sudo' "$m" || { echo "no f 0555 4111 usr/bin/sudo row in $m" >&2; cat "$m" >&2; exit 1; }
grep -qx 'o root wheel usr/bin/sudo' "$m" || { echo "no o root wheel usr/bin/sudo row in $m" >&2; exit 1; }
n=$(grep -c ' 4111 ' "$m")
[ "$n" = 1 ] || { echo "expected one setuid file, found $n" >&2; exit 1; }
