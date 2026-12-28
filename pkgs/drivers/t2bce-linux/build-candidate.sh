#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Run on a Linux amd64 worker through farmd, with two retained input files.
# Nothing is installed or loaded. The output directory must not exist.
set -eu
if [ "$#" -ne 2 ]; then
    echo "usage: $0 INPUT_DIRECTORY NEW_OUTPUT_DIRECTORY" >&2
    exit 2
fi
[ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ] || {
    echo 'candidate build requires Linux amd64' >&2; exit 1;
}
inputs=$(cd "$1" && pwd -P)
recipe=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
# Feed the exact identities without changing the caller's working directory.
(cd "$inputs" && sha256sum -c -) <<'HASHES'
94f85c3c07cc9ba8e3c31a59e251ee737ed6ff3d37061e9820ebfb015e3f091d  linux-t2-patches.tar.gz
18e982bbe7983a4d432d9128e8e9094a113f5a1e9452c297a0597cb88bff9e2e  headers.deb
HASHES
mkdir -- "$2"
output=$(cd "$2" && pwd -P)
mkdir "$output/patches" "$output/headers" "$output/source"
tar -xzf "$inputs/linux-t2-patches.tar.gz" -C "$output/patches" --strip-components=1
echo '4d578bc58d40d2c521f90e8aa9eb3d941e0ad3339e8df584f3795cd36ae2fa6c  1001-Add-t2bce-driver-stack.patch' |
    (cd "$output/patches" && sha256sum -c -)
ar p "$inputs/headers.deb" data.tar.xz > "$output/header-data.tar.xz"
tar -xJf "$output/header-data.tar.xz" -C "$output/headers"
rm "$output/header-data.tar.xz"
cd "$output/source"
patch --batch --fuzz=0 -p1 < "$output/patches/1001-Add-t2bce-driver-stack.patch"
patch --batch --fuzz=0 -p1 < "$recipe/patches/0001-linux-6.12-bound-workqueue.patch"
headers="$output/headers/usr/src/linux-headers-6.12.6-1-t2-bookworm"
modules="$output/source/drivers/staging/t2bce"
export KBUILD_BUILD_TIMESTAMP='2026-12-26 00:00:00 UTC'
export KBUILD_BUILD_USER=daemonarchy KBUILD_BUILD_HOST=linux-driver-builder
# Normalize embedded paths without disabling compiler/kernel hardening.
make -C "$headers" M="$modules" CC=gcc HOSTCC=gcc \
    "KCFLAGS=-ffile-prefix-map=$output=/build/t2bce" \
    CONFIG_T2BCE_DMA=m CONFIG_T2BCE_CORE=m CONFIG_T2BCE_VHCI=m \
    CONFIG_T2BCE_AUDIO=m CONFIG_T2BCE_AVE= -j2 modules
cd "$modules"
sha256sum t2bce_dma/t2bce_dma.ko t2bce_core/t2bce_core.ko \
    t2bce_vhci/t2bce_vhci.ko t2bce_audio/t2bce_audio.ko > "$output/modules.sha256"
gcc --version > "$output/compiler.txt"
sha256sum "$headers/Module.symvers" "$headers/include/config/auto.conf" \
    "$headers/include/generated/autoconf.h" \
    "$recipe/patches/0001-linux-6.12-bound-workqueue.patch" > "$output/profile.sha256"
cat "$output/modules.sha256"
