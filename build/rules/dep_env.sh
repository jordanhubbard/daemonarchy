# Sourced by upstream_build recipes: derive the build environment of a component from its dependency roots (MONO-001).
#
#     . build/rules/dep_env.sh      # needs DEP_ROOTS and TOOL_ROOTS (set by upstream_build), PREFIX (default usr), a writable TMPDIR
#
# Every root is a staged package tree ($root/$PREFIX/{bin,include,lib,libdata,share}); nothing under /usr/local or the host's /usr
# is consulted for dependencies. Sets:
#   PATH               the tool roots' bin directories first
#   PKG_CONFIG_PATH    a private directory with the dependencies' .pc files, `prefix=` rewritten to the absolute root (so -I/-L
#                      point into the roots, whatever prefix the file was installed with); PKG_CONFIG_LIBDIR is set to it too,
#                      so the host's pkg-config database is never read
#   CMAKE_PREFIX_PATH  the roots' $PREFIX directories
#   CPPFLAGS, LDFLAGS  -I / -L of every root (appended to what the recipe already set)
#   LD_LIBRARY_PATH    the roots' lib directories, so programs a build runs (generators) find the dependencies' shared libraries
#   PYTHONPATH         the roots' lib/python3.12/site-packages directories (pure-Python modules a build imports, e.g. mako for mesa)
#   DEP_ROOT_DIRS      the absolute $root/$PREFIX directories, for recipes that need them
# Backward compatible: with empty DEP_ROOTS and TOOL_ROOTS it changes nothing but creating the empty pkg-config directory.
set -eu
_dep_prefix="${PREFIX:-usr}"
_dep_here="$(pwd)"
_dep_pc="${TMPDIR:-/tmp}/dep-pc.$$"
mkdir -p "$_dep_pc"
_dep_abs() { case "$1" in /*) printf '%s' "$1" ;; *) printf '%s/%s' "$_dep_here" "$1" ;; esac; }
DEP_ROOT_DIRS=""
_dep_cmake=""
_dep_cpp=""
_dep_ld=""
_dep_llp=""
_dep_py=""
_old_ifs="$IFS"
IFS=:
for _r in ${DEP_ROOTS:-}; do
    [ -n "$_r" ] || continue
    _a="$(_dep_abs "$_r")/$_dep_prefix"
    DEP_ROOT_DIRS="${DEP_ROOT_DIRS:+$DEP_ROOT_DIRS:}$_a"
    _dep_cmake="${_dep_cmake:+$_dep_cmake:}$_a"
    _dep_cpp="$_dep_cpp -I$_a/include"
    _dep_ld="$_dep_ld -L$_a/lib"
    _dep_llp="${_dep_llp:+$_dep_llp:}$_a/lib"
    [ ! -d "$_a/lib/python3.12/site-packages" ] || _dep_py="${_dep_py:+$_dep_py:}$_a/lib/python3.12/site-packages"
    for _d in lib/pkgconfig libdata/pkgconfig share/pkgconfig; do
        [ -d "$_a/$_d" ] || continue
        for _f in "$_a/$_d"/*.pc; do
            [ -f "$_f" ] || continue
            sed -e "s|^prefix=.*|prefix=$_a|" -e "s|^libdir=.*|libdir=$_a/lib|" -e "s|^includedir=.*|includedir=$_a/include|" "$_f" > "$_dep_pc/$(basename "$_f")"
        done
    done
done
# PC_ROOTS: the roots of the dependencies' own dependencies. Only their .pc files are used (a Requires: of a direct dependency), and
# a direct dependency's file of the same name wins.
for _r in ${PC_ROOTS:-}; do
    [ -n "$_r" ] || continue
    _a="$(_dep_abs "$_r")/$_dep_prefix"
    for _d in lib/pkgconfig libdata/pkgconfig share/pkgconfig; do
        [ -d "$_a/$_d" ] || continue
        for _f in "$_a/$_d"/*.pc; do
            [ -f "$_f" ] || continue
            [ ! -e "$_dep_pc/$(basename "$_f")" ] || continue
            sed -e "s|^prefix=.*|prefix=$_a|" -e "s|^libdir=.*|libdir=$_a/lib|" -e "s|^includedir=.*|includedir=$_a/include|" "$_f" > "$_dep_pc/$(basename "$_f")"
        done
    done
done
# zlib is in the base system (/usr/lib/libz) and ships no zlib.pc; pkgconf 3 resolves Requires.private eagerly, so freetype2, libpng and gio-2.0 fail
# without one. A dependency root's own zlib.pc wins.
[ -f "$_dep_pc/zlib.pc" ] || printf 'prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\nName: zlib\nDescription: zlib (base system)\nVersion: 1.3.1\nLibs: -L${libdir} -lz\nCflags: -I${includedir}\n' > "$_dep_pc/zlib.pc"
_dep_tools=""
for _t in ${TOOL_ROOTS:-}; do
    [ -n "$_t" ] || continue
    _dep_tools="${_dep_tools:+$_dep_tools:}$(_dep_abs "$_t")/$_dep_prefix/bin"
done
IFS="$_old_ifs"
[ -z "$_dep_tools" ] || PATH="$_dep_tools:$PATH"
PKG_CONFIG_PATH="$_dep_pc"
PKG_CONFIG_LIBDIR="$_dep_pc"
[ -z "$_dep_cmake" ] || CMAKE_PREFIX_PATH="$_dep_cmake"
CPPFLAGS="${CPPFLAGS:-}$_dep_cpp"
LDFLAGS="${LDFLAGS:-}$_dep_ld"
[ -z "$_dep_llp" ] || LD_LIBRARY_PATH="$_dep_llp${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
[ -z "$_dep_py" ] || { PYTHONPATH="$_dep_py${PYTHONPATH:+:$PYTHONPATH}"; export PYTHONPATH; }
export PATH PKG_CONFIG_PATH PKG_CONFIG_LIBDIR CPPFLAGS LDFLAGS DEP_ROOT_DIRS
[ -z "${CMAKE_PREFIX_PATH:-}" ] || export CMAKE_PREFIX_PATH
[ -z "${LD_LIBRARY_PATH:-}" ] || export LD_LIBRARY_PATH
