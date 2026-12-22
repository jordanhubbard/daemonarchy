#!/bin/sh
# Build daemonarchy-pkg-gui against the GTK 4 of the host (pkg-config gtk4), until GTK 4 has a root in the tree
# (//pkgs/x11-toolkits/gtk4). Usage: build-host.sh REPO_ROOT OUTPUT [CXX]
# The window is plain GTK 4 C API; the rest is the dnix library (no TLS here: file and http sources only).
set -eu
repo=$1 out=$2 cxx=${3:-c++}
d=$repo/pkgs/sysutils/daemonarchy-pkg/dnix
z=$repo/pkgs/kernel/core/contrib/zstd/lib
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for f in common/debug common/entropy_common common/error_private common/fse_decompress common/xxhash common/zstd_common \
         decompress/huf_decompress decompress/zstd_ddict decompress/zstd_decompress decompress/zstd_decompress_block; do
  cc -c -w -I"$z" -I"$z/common" -DXXH_NAMESPACE=ZSTD_ -DZSTD_DISABLE_ASM -DZSTD_LEGACY_SUPPORT=0 \
     "$z/$f.c" -o "$tmp/$(echo "$f" | tr / _).o"
done
$cxx -std=c++20 -Wall -I"$d" $(pkg-config --cflags gtk4) \
  "$d"/gui/window.cc "$d"/pkgui.cc "$d"/apps.cc "$d"/plan.cc "$d"/pkgcmd.cc "$d"/repo.cc "$d"/hash.cc "$d"/ed25519.cc \
  "$d"/json.cc "$d"/dist.cc "$d"/http.cc "$d"/layout.cc "$d"/generation.cc "$tmp"/*.o \
  $(pkg-config --libs gtk4) -o "$out"
