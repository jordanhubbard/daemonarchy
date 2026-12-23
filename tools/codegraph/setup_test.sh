#!/bin/sh
# setup.sh with a stand-in codegraph on PATH: version pin, install refusal, init vs sync, status.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/bin" "$T/repo/tools/codegraph"
cp "$here/setup.sh" "$T/repo/tools/codegraph/setup.sh"
cat > "$T/bin/codegraph" <<'X'
#!/bin/sh
[ "$1" = "--version" ] && { echo "${FAKE_VERSION:-1.6.2}"; exit 0; }
echo "$@" >> "$FAKE_LOG"
X
chmod +x "$T/bin/codegraph"
export PATH="$T/bin:$PATH" FAKE_LOG="$T/log"
: > "$T/log"
S="$T/repo/tools/codegraph/setup.sh"
fail() { echo "FAIL: $1" >&2; exit 1; }

"$S" >/dev/null || fail "first run"
grep -q '^init -y ' "$T/log" || fail "no index: init"
mkdir -p "$T/repo/.codegraph"; : > "$T/repo/.codegraph/codegraph.db"
: > "$T/log"; "$S" >/dev/null || fail "second run"
grep -q '^sync ' "$T/log" || fail "index present: sync"
grep -q '^init' "$T/log" && fail "must not re-init"
: > "$T/log"; "$S" --status >/dev/null || fail "status"
grep -q '^status ' "$T/log" && ! grep -q '^sync\|^init' "$T/log" || fail "status changes nothing"
FAKE_VERSION=1.5.0 "$S" >/dev/null 2>&1 && fail "wrong version must stop"
echo "ok"
