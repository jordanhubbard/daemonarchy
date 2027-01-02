#!/usr/bin/env bash
# build/rules/isolate.sh and normalise.sh, against a made-up execroot: a recipe that writes into its sources must fail and leave the originals
# alone, temporary names must be the same in every build, and the staged tree must hold no build path.
set -eu
rules="$PWD/build/rules"
t=$(mktemp -d "${TEST_TMPDIR:-/tmp}/iso.XXXXXX")
fail() { echo "FAIL: $*" >&2; exit 1; }

mkdir -p "$t/checkout/pkgs/x/src" "$t/execroot/pkgs/x/src" "$t/execroot/bazel-out/bin/dep.root/usr" "$t/execroot/bazel-out/bin/x.stage"
echo original >"$t/checkout/pkgs/x/src/configure"
touch -t 201501010000 "$t/checkout/pkgs/x/src/configure"
chmod 444 "$t/checkout/pkgs/x/src/configure"
ln -s "$t/checkout/pkgs/x/src/configure" "$t/execroot/pkgs/x/src/configure"   # as a sandbox presents a source file
echo pkgs/x/src/configure >"$t/execroot/x.srcs"
ls -l "$t/checkout/pkgs/x/src" >"$t/before"

build() {
    (
        cd "$t/execroot"
        export RECIPE_SRCS=x.srcs PREFIX=usr TMPDIR="$t" STAGE_OUT=bazel-out/bin/x.stage
        . "$rules/isolate.sh"
        . "$rules/normalise.sh"
        [ "$PWD" != "$t/execroot" ] || fail "the recipe runs in the execroot"
        [ ! -L pkgs/x/src/configure ] || fail "a source is still a link"
        w=$(mktemp -d "$TMPDIR/build.XXXXXX")
        echo "$w" >"$t/name"
        cp pkgs/x/src/configure "$w/c" && touch "$w/c"   # a copy in the object directory is the recipe's to change
        recipe_check_sources || fail "a recipe that only reads its sources was refused"
        case ${1:-} in
            edit) echo changed >pkgs/x/src/configure ;;
            touch) touch -t 199901010000 pkgs/x/src/configure ;;
            new) : >pkgs/x/src/object.o ;;
            delete) rm pkgs/x/src/configure ;;
        esac
        [ -z "${1:-}" ] || { ! recipe_check_sources 2>"$t/err" || fail "writing into the sources ($1) was not refused"; grep -q 'wrote into its sources' "$t/err" || fail "no message"; }
        out=bazel-out/bin/x.stage
        printf 'prefix=/usr\nCflags: -I%s/bazel-out/bin/dep.root/usr/include\nfrom %s and %s\n' "$PWD" "$RECIPE_EXECROOT" "$w" >"$out/x.pc"
        printf page | gzip >"$out/x.1.gz"
        si="$out/x.dist-info"
        mkdir "$si" && printf '{"url": "file://%s"}' "$w" >"$si/direct_url.json"
        printf 'x.dist-info/direct_url.json,sha256=abc,1\nx.dist-info/METADATA,sha256=def,2\n' >"$si/RECORD"
        recipe_normalise "$PWD/$out"
    )
}

for how in edit touch new delete; do build "$how"; rm -r "$t"/execroot/bazel-out/bin/x.stage/*; done
build
ls -l "$t/checkout/pkgs/x/src" | cmp - "$t/before" || fail "the checkout changed"
[ "$(cat "$t/checkout/pkgs/x/src/configure")" = original ] || fail "the source changed"
out="$t/execroot/bazel-out/bin/x.stage"
printf 'prefix=/usr\nCflags: -I/usr/include\nfrom /build and /tmp/build/t/build.1\n' | diff - "$out/x.pc" || fail "build paths left in x.pc"
[ "$(od -A n -t x1 -j 4 -N 4 "$out/x.1.gz" | tr -d ' \n')" = 00000000 ] || fail "gzip time not cleared"
[ ! -e "$out/x.dist-info/direct_url.json" ] || fail "direct_url.json left"
[ "$(cat "$out/x.dist-info/RECORD")" = "x.dist-info/METADATA,sha256=def,2" ] || fail "RECORD still names direct_url.json"
cp "$t/name" "$t/name.first"
cp "$out/x.pc" "$t/pc.first"
rm -r "$out"/*
build
cmp "$t/name" "$t/name.first" || fail "the build directory differs between builds"
cmp "$out/x.pc" "$t/pc.first" || fail "x.pc differs between builds"
[ -z "$(ls -d "$t"/rcp.* 2>/dev/null)" ] || fail "private directories were left behind"
echo PASS
