#!/bin/sh
# Render the architecture diagrams with Archify and write the styled pages to
# doc/doxygen/architecture/.
#
# usage: sh maintainer/architecture/regenerate.sh <archify-dir> <git-checkout>
#
#   <archify-dir>   an Archify checkout (https://github.com/tt-a1i/archify)
#   <git-checkout>  a git checkout of the LAME mirror whose top directory
#                   holds lame/. Archify reads the source files the overview
#                   names at the revision in overview.architecture.json.
#
# Needs Node.js. Every diagram must pass Archify's showcase checks, or the
# script stops and leaves the existing pages as they are.
set -u
prog=$(basename "$0")
here=$(cd "$(dirname "$0")" && pwd)
top=$(cd "$here/../.." && pwd)
out=$top/doc/doxygen/architecture

[ $# -eq 2 ] || { echo "usage: sh $prog <archify-dir> <git-checkout>" >&2; exit 2; }
archify=$(cd "$1" && pwd) || exit 2
checkout=$(cd "$2" && pwd) || exit 2
[ -f "$archify/bin/archify.mjs" ] || { echo "$prog: $archify is not an Archify checkout" >&2; exit 2; }
[ -d "$checkout/lame" ] || { echo "$prog: $checkout has no lame/ directory" >&2; exit 2; }
mkdir -p "$out" || exit 1

tmp=$(mktemp -d "${TMPDIR:-/tmp}/lame-arch.XXXXXX") || exit 1
trap 'rm -rf "$tmp"' EXIT

# name   Archify type   source file
set -- \
    overview architecture overview.architecture.json \
    psymodel dataflow     psymodel.dataflow.json \
    quantize workflow     quantize.workflow.json \
    api      sequence     api.sequence.json

while [ $# -ge 3 ]; do
    name=$1 type=$2 json=$3
    shift 3
    if [ "$type" = architecture ]; then
        node "$archify/bin/archify.mjs" deliver "$type" "$here/$json" "$tmp/$name.html" \
            --quality showcase --repo-root "$checkout" --json > "$tmp/$name.json" 2>&1
        rc=$?
    else
        node "$archify/bin/archify.mjs" deliver "$type" "$here/$json" "$tmp/$name.html" \
            --quality showcase --json > "$tmp/$name.json" 2>&1
        rc=$?
    fi
    if [ $rc -ne 0 ]; then
        echo "$prog: $json failed Archify's checks:" >&2
        cat "$tmp/$name.json" >&2
        exit 1
    fi
    node "$here/lame-style.mjs" "$tmp/$name.html" "$tmp/arch-$name.html" "$archify" || exit 1
done

for name in overview psymodel quantize api; do
    cp "$tmp/arch-$name.html" "$out/arch-$name.html" || exit 1
    echo "$prog: wrote doc/doxygen/architecture/arch-$name.html"
done
