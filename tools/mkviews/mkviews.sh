#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Build the optional /usr/src and /usr/ports views of the monorepo: trees of symlinks into the single source tree, for users who
# are used to the old layouts. The monorepo is the source of truth; the views are disposable and rebuilt from the import provenance.
#
#   mkviews.sh [--root MONOREPO] [--as INSTALLED-PATH] [--src DIR] [--ports DIR]
#
# --as: where the monorepo will be when the views are used (default: --root); the links, and the shims, point there. An installer builds the
# views in a target root and gives the path as the installed system will see it.
#
# DIR is never defaulted (there is no implicit write to /usr/src or /usr/ports). It must be absent, empty, or a view this script made
# earlier (it carries a .daemonarchy-view marker); anything else is refused. The new view is built beside DIR and swapped in, so a
# reader never sees a half-built tree.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
src="" ports="" linkroot=""
while [ $# -gt 0 ]; do
  case "$1" in
    --root) root=$2; shift 2 ;;
    --as) linkroot=$2; shift 2 ;;
    --src) src=$2; shift 2 ;;
    --ports) ports=$2; shift 2 ;;
    *) echo "usage: $0 [--root MONOREPO] [--as INSTALLED-PATH] [--src DIR] [--ports DIR]" >&2; exit 2 ;;
  esac
done
[ -n "$src$ports" ] || { echo "mkviews: give --src DIR and/or --ports DIR" >&2; exit 2; }
# FreeBSD names the interpreter by version (lua54, lua53) and the base system has flua, which an install medium carries; take LUA from the environment, else the first one found.
lua=${LUA:-}
if [ -z "$lua" ]; then
  for c in lua lua5.4 lua54 lua5.3 lua53 flua /usr/libexec/flua; do command -v "$c" >/dev/null 2>&1 && { lua=$c; break; }; done
fi
[ -n "$lua" ] || { echo "mkviews: a Lua interpreter is required (lua, lua5.4, lua54, ...; or set LUA)" >&2; exit 1; }
root=$(cd "$root" && pwd)
[ -n "$linkroot" ] || linkroot=$root

build() {   # build KIND DIR
  kind=$1; dest=${2%/}
  if [ -e "$dest" ] || [ -L "$dest" ]; then
    if [ -f "$dest/.daemonarchy-view" ]; then :
    elif [ -d "$dest" ] && [ -z "$(ls -A "$dest")" ]; then :
    else echo "mkviews: $dest exists and is not empty or a previous view; refusing" >&2; return 1; fi
  fi
  parent=$(dirname "$dest")
  mkdir -p "$parent"
  tmp="$dest.new.$$"
  rm -rf "$tmp"; mkdir "$tmp"
  script=$(mktemp)
  "$lua" "$here/mkviews.lua" "$root" "$kind" "$linkroot" > "$script" || { rm -rf "$tmp" "$script"; return 1; }
  ( cd "$tmp" && sh "$script" )
  printf 'daemonarchy %s view of %s, made %s\n' "$kind" "$root" "$(date -u +%FT%TZ)" > "$tmp/.daemonarchy-view"
  if [ -e "$dest" ]; then mv "$dest" "$dest.old.$$"; fi
  mv "$tmp" "$dest"
  rm -rf "$dest.old.$$" "$script"      # rm -rf removes symlinks, never what they point at
  echo "mkviews: $kind view at $dest: $(find "$dest" -type l | wc -l) links"
}

[ -z "$src" ] || build src "$src"
[ -z "$ports" ] || build ports "$ports"
