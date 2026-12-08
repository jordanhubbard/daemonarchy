#!/bin/sh
# Collect runtime GPU name/version metadata; this does not certify the packages.
set -eu
packages=$1
manifest=$(mktemp)
trap 'rm -f "$manifest"' EXIT HUP INT TERM
for file in "$packages"/*.pkg; do
    [ -f "$file" ] || continue
    row=$(pkg query -F "$file" '%n %v')
    case "${row%% *}" in
        drm-*-kmod|gpu-firmware-*|nvidia-*|linux-nvidia-libs)
            printf '%s\n' "$row" >>"$manifest" ;;
    esac
done
sort "$manifest"
