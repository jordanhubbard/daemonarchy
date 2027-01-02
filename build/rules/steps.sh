# SPDX-License-Identifier: BSD-2-Clause
# Sourced by upstream_build ahead of every recipe (bash): says which step the recipe is in, and keeps all of its output where it can be read while
# it runs. It only watches: the recipe's commands, redirections and exit status are its own.
#
#   <output base>/steps.events   one line per step begun:  <unix time> TAB <label> TAB <step>
#   <output base>/steps.out      every line the recipe printed or wrote to a *.log file, as "<label>| <line>"
#
# The output base is read from the action's own directory, so a plain `bazel build` and a farm build write the same files with no flag. Where the
# action may not write there (a strict sandbox) nothing is recorded and the build goes on.
case $PWD in
    */sandbox/*) _step_ob=${PWD%/sandbox/*} ;;   # the innermost one: the action's own sandbox
    *) _step_ob=${PWD%/execroot/*} ;;
esac
_step_label=${STEP_LABEL:-unknown}
_step_events=$_step_ob/steps.events
_step_out=$_step_ob/steps.out
_step_now=

_step_emit() {
    [ "$1" = "$_step_now" ] && return 0
    _step_now=$1
    printf '%s\t%s\t%s\n' "$(date +%s)" "$_step_label" "$1" >>"$_step_events" 2>/dev/null || true
}

# Called by the rule after the recipe: the package is done (a recipe that fails never gets here). A recipe that installed no file or link
# has failed, whatever its exit status: Bazel would cache the empty package. The path is fixed now, before the recipe changes directory.
_step_stage=${STAGE_OUT:+$PWD/$STAGE_OUT}
_step_done() {
    if [ -n "$_step_stage" ] && [ -z "$(find "$_step_stage/" \( -type f -o -type l \) 2>/dev/null | head -n 1)" ]; then
        echo "upstream_build: ${_step_label}: the recipe installed nothing under \$STAGE_OUT" >&2
        exit 1
    fi
    [ -z "$_step_now" ] || _step_emit done
}

# The step a command begins, from the program it runs (not from words elsewhere in it: `GM=gmake` builds nothing).
_step_watch() {
    local c=$1 w prog
    local -a words
    case $c in _step_*|trap\ *) return 0 ;; esac
    read -r -d '' -a words <<<"$c" || true
    set -- "${words[@]}"
    while [ $# -gt 0 ]; do   # leading VAR=value assignments, and the wrappers that run the real program
        case $1 in
            [A-Za-z_]*=*|env|nice|exec|command|time|sh|bash|'!'|'(') shift ;;
            *) break ;;
        esac
    done
    [ $# -gt 0 ] || return 0
    w=${1//\"/}
    w=${w//\'/}
    prog=${w##*/}
    shift
    case $w in '$GM'|'${GM}'|'$MAKE'|'${MAKE}') prog=make ;; esac
    case $prog in
        gmake|make|ninja)
            case " $* " in *" install "*|*" install-"*) _step_emit install ;; *) _step_emit build ;; esac ;;
        cmake)
            case " $* " in
                *" --install "*) _step_emit install ;;
                *" --build "*) case " $* " in *" --target install "*) _step_emit install ;; *) _step_emit build ;; esac ;;
                *" -E "*) ;;
                *) _step_emit configure ;;
            esac ;;
        meson)
            case ${1:-} in setup) _step_emit configure ;; compile) _step_emit build ;; install) _step_emit install ;; esac ;;
        build.sh) _step_emit build ;;
        install) if [ "$_step_now" = build ]; then _step_emit install; fi ;;
        cargo|go) case ${1:-} in build|cbuild) _step_emit build ;; install|cinstall) _step_emit install ;; esac ;;
        configure|autogen.sh|autoreconf|bootstrap) _step_emit configure ;;
        patch) _step_emit patch ;;
        patchelf|strip) if [ "$_step_now" = install ]; then _step_emit package; fi ;;
    esac
    return 0
}

if { : >>"$_step_events" && : >>"$_step_out"; } 2>/dev/null; then
    _step_tmp=$(mktemp -d "${TMPDIR:-/tmp}/steps.XXXXXX") && export TMPDIR="$_step_tmp"
    _step_emit prepare
    # what the recipe prints itself
    exec > >(while IFS= read -r _l || [ -n "$_l" ]; do printf '%s\n' "$_l"; printf '%s| %s\n' "$_step_label" "$_l" >>"$_step_out"; done) 2>&1
    # and what it writes to its own log files: each is followed from the moment it appears, so removing it afterwards loses nothing
    (
        set +eu
        declare -A seen
        while kill -0 $$ 2>/dev/null; do
            while IFS= read -r f; do
                [ -n "${seen[$f]:-}" ] && continue
                seen[$f]=1
                tail -n +1 -f "$f" 2>/dev/null | awk -v p="$_step_label| " '{ print p $0; fflush() }' >>"$_step_out" &
            done < <(find "$_step_tmp" -type f -name '*.log' 2>/dev/null)
            sleep 1
        done
        sleep 1
        kill $(jobs -p) 2>/dev/null
    ) >/dev/null 2>&1 </dev/null &
    set -T
    trap '_step_watch "$BASH_COMMAND"' DEBUG
fi
