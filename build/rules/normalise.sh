# SPDX-License-Identifier: BSD-2-Clause
# Sourced by every upstream_build action after isolate.sh. recipe_normalise cleans the staged tree after a recipe has succeeded:
#   * text files (.pc, .la, *-config, cmake files, scripts): a dependency or tool root in the build directory is /$PREFIX, where the package it
#     holds is installed; any other build path becomes /build;
#   * ELF files: RPATH entries below the build directory are dropped (they name directories that are gone when the action ends);
#   * gzip files: the time in the header is cleared;
#   * what still holds a build path is listed, so that it is seen.
_norm_write() {   # _norm_write FILE COMMAND...: run a command that changes FILE, keeping a read-only file read-only
    local f=$1 ro=0
    shift
    [ -w "$f" ] || { ro=1; chmod u+w "$f"; }
    "$@"
    [ "$ro" = 0 ] || chmod u-w "$f"
}

_norm_unrecord() { sed '/\.dist-info\/direct_url\.json,/d' "$1" >"$RECIPE_TMP/norm" && cat "$RECIPE_TMP/norm" >"$1"; }

_norm_text() {
    sed -E -e "s#($RECIPE_TMP/x|$RECIPE_EXECROOT)/bazel-out/[^ :;,'\"()=]*\\.(root|stage|pkgroot)/${PREFIX}#/${PREFIX}#g" \
        -e "s#$RECIPE_TMP/x#/build#g" -e "s#$RECIPE_EXECROOT#/build#g" -e "s#$RECIPE_TMP#/tmp/build#g" "$1" >"$RECIPE_TMP/norm"
    cat "$RECIPE_TMP/norm" >"$1"
}

_norm_rpath() {
    local f=$1 old new="" e
    local -a entries
    old=$(patchelf --print-rpath "$f" 2>/dev/null) || return 0
    IFS=: read -r -a entries <<<"$old"
    for e in "${entries[@]}"; do
        case $e in "$RECIPE_TMP"/*|"$RECIPE_EXECROOT"/*) ;; *) new=${new:+$new:}$e ;; esac
    done
    [ "$new" != "$old" ] || return 0
    if [ -n "$new" ]; then _norm_write "$f" patchelf --set-rpath "$new" "$f"; else _norm_write "$f" patchelf --remove-rpath "$f"; fi
}

_norm_gzip() {
    [ "$(od -A n -t x1 -N 2 "$1" | tr -d ' \n')" = 1f8b ] || return 0
    [ "$(od -A n -t x1 -j 4 -N 4 "$1" | tr -d ' \n')" != 00000000 ] || return 0
    _norm_write "$1" _norm_zero "$1"
}
_norm_zero() { printf '\0\0\0\0' | dd of="$1" bs=1 seek=4 conv=notrunc 2>/dev/null; }

recipe_normalise() {
    local stage=$1 f left
    [ -d "$stage" ] || return 0
    # where pip installed a wheel from, a directory of this build: drop the record and its line (with the file's hash) in RECORD
    while IFS= read -r f; do
        grep -qF -e "$RECIPE_TMP" -e "$RECIPE_EXECROOT" "$f" || continue
        rm -f "$f"
        [ ! -f "${f%/*}/RECORD" ] || _norm_write "${f%/*}/RECORD" _norm_unrecord "${f%/*}/RECORD"
    done < <(find "$stage" -type f -path '*.dist-info/direct_url.json')
    while IFS= read -r f; do
        _norm_write "$f" _norm_text "$f"
    done < <(LC_ALL=C grep -rlIF -e "$RECIPE_TMP" -e "$RECIPE_EXECROOT" "$stage" 2>/dev/null)
    if command -v patchelf >/dev/null 2>&1; then
        while IFS= read -r f; do
            [ "$(od -A n -t x1 -N 4 "$f" | tr -d ' \n')" != 7f454c46 ] || _norm_rpath "$f"
        done < <(LC_ALL=C grep -rlF -e "$RECIPE_TMP" -e "$RECIPE_EXECROOT" "$stage" 2>/dev/null)
    fi
    while IFS= read -r f; do _norm_gzip "$f"; done < <(find "$stage" -type f -name '*.gz')
    left=$(LC_ALL=C grep -rlF -e "$RECIPE_TMP" -e "$RECIPE_EXECROOT" "$stage" 2>/dev/null) || true
    [ -z "$left" ] || printf 'recipe-paths: the build directory (the same in every build, unless two of one output ran at once) is still named in:\n%s\n' "$left" | sed "s#^$stage/#  #" >&2
}
