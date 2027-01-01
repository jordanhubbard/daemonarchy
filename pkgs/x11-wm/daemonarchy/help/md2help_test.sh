#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Builds the shipped help pages and checks what a reader depends on.
set -eu
tool="$PWD/$1"
out="$TEST_TMPDIR/help"
mkdir -p "$out"
set -- install=docs/help/install.md desktop=docs/help/desktop.md updates=docs/help/updates.md networking=docs/help/networking.md \
    handbook=docs/handbook/README.md
for f in building farm packages adding-components; do set -- "$@" "handbook-$f=docs/handbook/$f.md"; done
"$tool" "$out" "$@"
fail() { echo "FAIL: $*" >&2; exit 1; }
grep -q 'href="updates.html"' "$out/index.html" || fail "the front page does not list a task"
grep -q 'href="handbook-farm.html"' "$out/handbook.html" || fail "a handbook link was not rewritten"
grep -q 'class="option" data-label="With Wi-Fi"' "$out/networking.html" || fail "no choice branches"
grep -q 'anchor:"an-update-broke-something"' "$out/index.js" || fail "the search index lacks a heading"
grep -q '<table>' "$out/desktop.html" || fail "no table"
# Every link between pages leads to a page, and nothing is fetched from elsewhere.
for h in $(grep -oh 'href="[^"#:]*\.html' "$out"/*.html | sed 's/^href="//' | sort -u); do [ -f "$out/$h" ] || fail "broken link $h"; done
! grep -qE '(src|<link[^>]*href)="https?:' "$out"/*.html || fail "a page loads something from the network"
! grep -hE 'Omarchy|FreeBSD Handbook' "$out"/install.html "$out"/desktop.html "$out"/updates.html "$out"/networking.html "$out"/index.html || fail "foreign branding"
# Text is escaped.
printf '# T\n\n<script>x</script> and `a<b`\n' >"$TEST_TMPDIR/x.md"
"$tool" "$out" "x=$TEST_TMPDIR/x.md"
! grep -q '<script>x' "$out/x.html" || fail "markup was not escaped"
echo OK
