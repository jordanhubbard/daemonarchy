#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Thin launcher for the C++ mkviews tool (//tools/mkviews:mkviews, installed at /usr/libexec/daemonarchy/mkviews).
# Kept at tools/mkviews/mkviews.sh so daemonarchy-install's source-views step and standalone source checkouts have a stable entry point.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)

for candidate in "${MKVIEWS_BIN:-}" "$here/mkviews" "/usr/libexec/daemonarchy/mkviews"; do
  if [ -n "$candidate" ] && [ -x "$candidate" ]; then
    exec "$candidate" --root "$root" "$@"
  fi
done

# Standalone git-checkout fallback when neither Bazel nor the system package has built mkviews yet: compile mkviews.cc once in TMPDIR.
cache_bin="${TMPDIR:-/tmp}/daemonarchy-mkviews-$(id -u)"
if [ ! -x "$cache_bin" ] || [ "$here/mkviews.cc" -nt "$cache_bin" ]; then
  cxx=${CXX:-c++}
  command -v "$cxx" >/dev/null 2>&1 || cxx=clang++
  command -v "$cxx" >/dev/null 2>&1 || cxx=g++
  tmp_bin="$cache_bin.$$"
  "$cxx" -std=c++17 -O2 "$here/mkviews.cc" -o "$tmp_bin" && mv -f "$tmp_bin" "$cache_bin"
fi
exec "$cache_bin" --root "$root" "$@"
