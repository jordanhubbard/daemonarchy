# SPDX-License-Identifier: BSD-2-Clause
# Sourced by every upstream_build action before anything else (build/rules/pkg.bzl). Needs RECIPE_SRCS, the list of the action's source inputs.
#
# The recipe does not run in the execroot. It runs in a private directory of the same shape, $RECIPE_TMP/x:
#   * every source input is a real copy there (never a link), so nothing a recipe does can reach the checkout;
#   * writing into that source tree is an error all the same (recipe_check_sources fails the build): a recipe builds in its object
#     directory under $TMPDIR, and copies there whatever it must patch, touch or build in place;
#   * bazel-out is a link to the execroot's, whose files (the outputs of other actions) Bazel has made read-only;
#   * its path is named after the action's output (the same in every output base and on every worker), so that what no compiler option can
#     rewrite (a ThinLTO module hash, RPATH padding) is the same too. The sandbox path differs per output base and per sandbox number.
#     Only while another build of the same output runs on this host is the name a random one of the same length.
# Also sets the reproducibility environment: SOURCE_DATE_EPOCH, PYTHONHASHSEED, and path rewriting for clang, rustc and go.
# See recipe_normalise (normalise.sh) for what is cleaned up in the staged tree afterwards.
RECIPE_EXECROOT=$PWD
_iso_base=${TMPDIR:-/tmp}
case $_iso_base/ in "$PWD"/*|*/sandbox/*|*/execroot/*) _iso_base=/tmp ;; esac
RECIPE_TMP=${_iso_base%/}/rcp.$(printf %s "$STAGE_OUT" | cksum | awk '{ printf "%010d", $1 }')
if ! command mkdir -m 700 "$RECIPE_TMP" 2>/dev/null; then
    # left behind by a build that was killed (ours, and its process is gone): take it over; otherwise it is in use
    if [ -O "$RECIPE_TMP" ] && _iso_pid=$(cat "$RECIPE_TMP/pid" 2>/dev/null) && ! kill -0 "$_iso_pid" 2>/dev/null &&
        chmod -R u+w "$RECIPE_TMP" && rm -rf "$RECIPE_TMP" && command mkdir -m 700 "$RECIPE_TMP" 2>/dev/null; then
        :
    else
        RECIPE_TMP=$(command mktemp -d "${_iso_base%/}/rcp.XXXXXXXXXX")
    fi
fi
echo $$ >"$RECIPE_TMP/pid"
mkdir "$RECIPE_TMP/x" "$RECIPE_TMP/t"
trap 'rm -rf "$RECIPE_TMP"' EXIT
if [ -s "$RECIPE_SRCS" ]; then
    # -h: what the sandbox (or the execroot) links to, not the link
    tar -c -h -f - -T "$RECIPE_SRCS" | tar -x -f - -C "$RECIPE_TMP/x"
    # one time for every source file: make finds nothing newer than anything, whatever order the checkout wrote them in
    find "$RECIPE_TMP/x" -type f -exec chmod u+w {} + -exec touch -t 200001010000 {} +
fi
# What the copies are, and a time after them: anything whose status changes later was written by the recipe.
_iso_top=$(cd "$RECIPE_TMP/x" && ls -A)
: >"$RECIPE_TMP/marker"
[ -z "$_iso_top" ] || sleep 1   # file times may have a resolution of one second
recipe_check_sources() {
    local changed
    [ -n "$_iso_top" ] || return 0
    # shellcheck disable=SC2086
    changed=$(cd "$RECIPE_TMP/x" && find $_iso_top -cnewer "$RECIPE_TMP/marker" | head -20)
    [ -n "$changed" ] || return 0
    printf 'ERROR: %s wrote into its sources; build in a directory under $TMPDIR and copy there what must change:\n%s\n' \
        "${STEP_LABEL:-the recipe}" "$changed" >&2
    return 1
}
ln -s "$RECIPE_EXECROOT/bazel-out" "$RECIPE_TMP/x/bazel-out"
cd "$RECIPE_TMP/x"
export TMPDIR="$RECIPE_TMP/t" RECIPE_EXECROOT RECIPE_TMP

# Temporary names below the action's private directory are counted, not random: they end up in __FILE__ and debug information, and no compiler
# option can rewrite a random part in the middle of a path.
mktemp() {
    local a t="" d=0 i=1 n
    for a in "$@"; do
        case $a in -d) d=1 ;; -*) command mktemp "$@"; return ;; *) t=$a ;; esac
    done
    [ -n "$t" ] || t=${TMPDIR:-/tmp}/tmp.XXXXXX
    case $t in "$RECIPE_TMP"/*XXX) ;; *) command mktemp "$@"; return ;; esac
    while [ "$i" -lt 10000 ]; do
        n=${t%%XXX*}$i
        if [ "$d" = 1 ]; then
            command mkdir -m 700 "$n" 2>/dev/null && { printf '%s\n' "$n"; return 0; }
        else
            (umask 077; set -C; : >"$n") 2>/dev/null && { printf '%s\n' "$n"; return 0; }
        fi
        i=$((i + 1))
    done
    command mktemp "$@"
}

: "${SOURCE_DATE_EPOCH:=946684800}"
export SOURCE_DATE_EPOCH PYTHONHASHSEED=0
export CCACHE_DISABLE=1   # meson takes a worker's ccache when it has one: an object cache the action does not declare
export PYTHONPYCACHEPREFIX="$TMPDIR/pycache"   # compiled modules of the sources' own scripts are object files too
# '#' keeps clang quiet about the added options. Clang only; it adds to every compile, whatever CFLAGS the recipe or its build system sets.
export CCC_OVERRIDE_OPTIONS="#+-ffile-prefix-map=$RECIPE_EXECROOT=/build +-ffile-prefix-map=$RECIPE_TMP=/tmp/build +-Wno-unused-command-line-argument"
# build.rustflags, the lowest priority: a recipe's or a project's own RUSTFLAGS replace it
export CARGO_BUILD_RUSTFLAGS="--remap-path-prefix=$RECIPE_EXECROOT=/build --remap-path-prefix=$RECIPE_TMP=/tmp/build"
export GOFLAGS="${GOFLAGS:+$GOFLAGS }-trimpath"
