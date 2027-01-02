#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Is a component reproducible? Builds the targets twice from nothing, in two output bases whose paths differ in length, and compares every
# staged package tree (*.stage, *.root) byte for byte: the targets' and those of everything they are built from, build tools included.
#
#     scripts/repro-check.sh [-w WORKDIR] [-1] [-o BAZEL_OPTION]... //pkgs/print/harfbuzz:harfbuzz [//label...]
#
# Between two hosts: run it with -1 (one build) on each and diff the two WORKDIR/a.manifest files (one line per file, SHA-256 and path).
# No cache is read or written for the targets unless an -o option adds one (what it serves is then not a second build). WORKDIR (default: a
# new directory under $TMPDIR) keeps the output bases, logs and manifests, and is not removed. Exit status: 0 identical, 1 something
# differs, 2 the build failed, Bazel refused to upload an output, or the build changed the checkout.
set -eu
work=
opts=
sides="a b-with-a-longer-path"
while getopts w:o:1 c; do
    case $c in w) work=$OPTARG ;; o) opts="$opts $OPTARG" ;; 1) sides=a ;; *) exit 64 ;; esac
done
shift $((OPTIND - 1))
[ $# -gt 0 ] || { echo "usage: $0 [-w WORKDIR] [-1] [-o BAZEL_OPTION]... //label..." >&2; exit 64; }
cd "$(dirname "$0")/.."
[ -n "$work" ] || work=$(mktemp -d "${TMPDIR:-/tmp}/repro.XXXXXX")
mkdir -p "$work"
work=$(cd "$work" && pwd)
case $(uname -s) in FreeBSD) config=--config=freebsd-$(uname -p) ;; *) config= ;; esac
if command -v sha256 >/dev/null 2>&1; then sum="sha256 -r"; else sum=sha256sum; fi
# what a build changes in the source tree is newer than this (a `touch` too, which git status does not show)
: >"$work/started"

manifest() {   # manifest OUTPUT_PATH: "hash  path" of every file (and link target) of every package tree
    (
        cd "$1"
        find . -type d \( -name '*.stage' -o -name '*.root' \) -prune | while IFS= read -r t; do
            # one file a run: FreeBSD's sha256 fails with EINVAL part way through a long argument list and leaves the rest out
            find "$t" -type f -exec $sum {} \; | awk '{ print $1 "  " $2 }'
            find "$t" -type l | while IFS= read -r l; do printf 'link:%s  %s\n' "$(readlink "$l")" "$l"; done
        done | LC_ALL=C sort -k 2
    )
}

bad=0
for side in $sides; do
    log=$work/$side.log
    # a skipped upload is only reported when there is a cache to upload to: an empty one of this build's own
    # shellcheck disable=SC2086
    bazel --output_user_root="$work/$side" build $config --keep_going --disk_cache="$work/$side.cache" --remote_cache= $opts "$@" >"$log" 2>&1 ||
        { echo "build failed, see $log" >&2; bad=2; }
    # all configurations: the build tools (exec configuration) have their own directory beside the targets'
    out=$(bazel --output_user_root="$work/$side" info $config output_path 2>/dev/null)
    bazel --output_user_root="$work/$side" shutdown >/dev/null 2>&1 || true
    manifest "$out" >"$work/$side.manifest"
    if grep 'Skipping uploading outputs' "$log" >&2; then bad=2; fi
    grep -E -A 20 '^(recipe-paths|ERROR: .* wrote into its sources)' "$log" | grep -v '^INFO' | head -60 || true
done
find . -path ./.git -prune -o -path ./.worktrees -prune -o -newer "$work/started" -print >"$work/changed"
[ ! -s "$work/changed" ] || { echo "the build changed the checkout:" >&2; head -20 "$work/changed" >&2; bad=2; }

count() { sed -E 's/^[^ ]*  //; s/(\.stage|\.root)\/.*/\1/' "$1" | LC_ALL=C sort -u | wc -l | tr -d ' '; }
n=$(count "$work/a.manifest")
[ "$n" -gt 0 ] || { echo "nothing was built" >&2; exit 2; }
if [ "$sides" = a ]; then
    echo "$n package trees listed in $work/a.manifest"
    exit "$bad"
fi
diff "$work/a.manifest" "$work/b-with-a-longer-path.manifest" | sed -n 's/^[<>] [^ ]*  //p' | LC_ALL=C sort -u >"$work/differing-files"
sed -E 's/(\.stage|\.root)\/.*/\1/' "$work/differing-files" | LC_ALL=C sort -u >"$work/differing-trees"
differ=$(wc -l <"$work/differing-trees" | tr -d ' ')
head -40 "$work/differing-files"
echo "$n package trees compared, $differ differ (output bases, logs and manifests: $work)"
[ "$bad" = 0 ] || exit "$bad"
[ "$differ" = 0 ]
