#!/bin/sh
# Complete Poudriere roots for the ISO, live session and installed system.
# Printing this selection does not qualify a package closure or publish a feed.
set -eu
[ "$#" -le 1 ] || { echo 'usage: image-build-origins.sh [amd64|aarch64]' >&2; exit 1; }
arch=${1:-${ARCH:-amd64}}
case "$arch" in
    amd64) browser_origins='www/chromium x11-servers/xwayland' ;;
    aarch64) browser_origins=www/epiphany ;;
    *) echo "Unsupported image architecture: $arch" >&2; exit 1 ;;
esac
here=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
. "$here/origins.sh"
# Installer fixed roots plus the userspace graphics selections in gpu-config.
# Kernel and firmware selections are covered by ISO_ORIGINS' metaports.
install_origins='ports-mgmt/pkg shells/bash security/sudo x11-wm/daemonarchy
ports-mgmt/octopkg net/wifi-firmware-kmod graphics/vulkan-loader graphics/mesa-dri'
for origin in $ISO_ORIGINS $LIVE_ORIGINS $install_origins $browser_origins; do
    if [ "$arch" = aarch64 ]; then
        case " $(echo $ISO_ORIGINS_AMD64_ONLY) " in *" $origin "*) continue ;; esac
    fi
    printf '%s\n' "$origin"
done | LC_ALL=C sort -u
