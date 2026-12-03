#!/usr/bin/env bash
# Copy the image-owned packages and admit the exact desktop pair before assembly.
set -euo pipefail
[[ $# == 3 ]] || { echo 'usage: collect-iso-packages.sh INPUT_REPO OUTPUT_REPO ABI' >&2; exit 1; }
input=$1 output=$2 abi=$3
[[ -d $input/All ]] || { echo 'Missing input package repository' >&2; exit 1; }
here=$(cd "$(dirname "$0")/.." && pwd)
source "$here/origins.sh"
source "$here/overlay/usr/local/libexec/daemonarchy-installer/gpu-config"
mkdir -p "$output/All"
for file in "$input"/All/*.pkg; do
    origin=$(pkg query -F "$file" '%o')
    case " $(echo $ISO_ORIGINS) " in
        *" $origin "*) ;;
        *) case "$origin" in
            graphics/gpu-firmware-*-kmod|net/wifi-firmware-*-kmod|net/wifi-firmware-kmod) ;;
            *) continue ;;
        esac ;;
    esac
    destination=$output/All/${file##*/}
    [[ ! -e $destination && ! -L $destination ]] || {
        echo "Refusing existing ISO package: ${file##*/}" >&2; exit 1;
    }
    cp "$file" "$destination"
done
gpu_resolve_desktop_packages "$output" "$abi"
