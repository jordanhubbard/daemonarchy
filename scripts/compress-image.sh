#!/bin/sh
# Budget preset-9 compression within the native builder's CPU and RAM allocation.
set -eu

if [ "$#" -ne 1 ] || [ ! -f "$1" ] || [ -L "$1" ]; then
    echo "usage: compress-image.sh regular-image" >&2
    exit 64
fi

image_xz_threads=0
if image_xz_cpus=$(sysctl -n hw.ncpu 2>/dev/null) &&
    image_xz_memory=$(sysctl -n hw.physmem 2>/dev/null); then
    case "$image_xz_cpus:$image_xz_memory" in
        *[!0-9:]*|:*|*:) ;;
        *)
            if [ "$image_xz_cpus" -gt 0 ]; then
                # Preset 9 needs about 1.25 GiB per threaded encoder. Allow
                # four GiB of physical RAM per worker and cap actual encoder
                # memory at 40%, leaving room for the OS and filesystem cache.
                image_xz_threads=$((image_xz_memory / 4294967296))
                if [ "$image_xz_threads" -gt "$image_xz_cpus" ]; then
                    image_xz_threads=$image_xz_cpus
                fi
            fi
            ;;
    esac
fi

if [ "$image_xz_threads" -gt 1 ]; then
    # An explicit count avoids xz's conservative memory ceiling for -T0.
    # Refuse dictionary reduction if the selected preset cannot fit.
    exec xz -T"$image_xz_threads" -9 --memlimit-compress=40% --no-adjust -k -- "$1"
fi

# Keep the existing behavior when hardware is unknown or the host is small.
exec xz -T0 -9 -k -- "$1"
