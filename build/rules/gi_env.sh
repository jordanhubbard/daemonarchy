# Sourced by upstream_build recipes (after dep_env.sh) that build GObject introspection data (MONO-001): put the in-tree
# gobject-introspection tools on the build's PATH, with the in-tree python312 (and its setuptools) behind them.
#
#     . build/rules/dep_env.sh
#     . build/rules/gi_env.sh       # tools = [gobject-introspection, python312, py312-setuptools]; deps include glib20 (the introspection build)
#
# Sets PATH, PYTHONPATH, LD_LIBRARY_PATH (tool libraries), PKG_CONFIG_PATH (gobject-introspection-1.0.pc relocated to the tool root),
# XDG_DATA_DIRS and GI_TYPELIB_PATH (the dependency roots' .gir and .typelib files), GIR (the tool root) and PYR (the python312 root).
_gi_tmp="${TMPDIR:-/tmp}"
GIR=""; PYR=""; _gi_pp=""; _gi_ll=""
for _d in $(echo "$TOOL_ROOTS" | tr ':' ' '); do
  _r="$(cd "$_d" && pwd)"
  [ -x "$_r/usr/bin/g-ir-scanner" ] && GIR="$_r/usr"
  [ -x "$_r/usr/bin/python3" ] && PYR="$_r/usr"
  [ -d "$_r/usr/lib/python3.12/site-packages" ] && _gi_pp="$_gi_pp:$_r/usr/lib/python3.12/site-packages"
  [ -d "$_r/usr/lib" ] && _gi_ll="$_gi_ll:$_r/usr/lib"
done
[ -n "$GIR" ] && [ -n "$PYR" ] || { echo "gobject-introspection or python312 tool root missing" >&2; exit 1; }
mkdir -p "$_gi_tmp/pyshim" && printf '%s\n' "import _distutils_hack; _distutils_hack.add_shim()" > "$_gi_tmp/pyshim/sitecustomize.py"  # what setuptools' distutils-precedence.pth does, which only site-packages directories process
mkdir -p "$_gi_tmp/gipc" && for _f in "$GIR"/libdata/pkgconfig/gobject-introspection*.pc; do sed "s|^prefix=.*|prefix=$GIR|" "$_f" > "$_gi_tmp/gipc/$(basename "$_f")"; done
_gi_x=""; _gi_t=""
_old_ifs="$IFS"; IFS=:
for _a in $DEP_ROOT_DIRS; do
  [ -n "$_a" ] || continue
  _gi_x="$_gi_x:$_a/share"
  [ -d "$_a/lib/girepository-1.0" ] && _gi_t="$_gi_t:$_a/lib/girepository-1.0"
done
IFS="$_old_ifs"
export PATH="$GIR/bin:$PYR/bin:$PATH" PYTHONPATH="$_gi_tmp/pyshim:$GIR/lib/gobject-introspection${_gi_pp}" LD_LIBRARY_PATH="${_gi_ll#:}:${LD_LIBRARY_PATH:-}" PYTHONDONTWRITEBYTECODE=1
export PKG_CONFIG_PATH="$_gi_tmp/gipc:${PKG_CONFIG_PATH:-}"
export XDG_DATA_DIRS="$GIR/share${_gi_x}:/usr/local/share:/usr/share" GI_TYPELIB_PATH="${_gi_t#:}"
