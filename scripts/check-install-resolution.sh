#!/usr/local/bin/bash
# Prove the installer's package selections resolve from the repositories an image ships
# with, and from nothing else: the ISO's own repository, the application feed and the
# closure feed (pkg.FreeBSD.org is deliberately NOT configured). Dry run only:
# `pkg install -n` into a scratch root; nothing is installed.
#
#   check-install-resolution.sh ISO_PACKAGES_DIR APP_FEED_DIR CLOSURE_DIR [msi|macbook|aarch64|all]
#
#   ISO_PACKAGES_DIR  the poudriere package directory the ISO is built from (All/*.pkg)
#   APP_FEED_DIR      the application feed: a staged directory, or the https URL of the published
#                     release (only its catalogue is fetched; nothing is installed)
#   CLOSURE_DIR       the closure shard: a staged directory or its published release URL
#
# Run on a FreeBSD host with pkg. ARCH/ABI select the image target; without
# either, use the host architecture. amd64 checks MSI and MacBookPro16,1;
# aarch64 checks the firmware-framebuffer/VirtIO desktop package selection.
# This is package resolution, not driver, graphics or hardware acceptance.
set -euo pipefail

[[ $# == 3 || $# == 4 ]] || { echo 'Expected three repository paths and an optional profile' >&2; exit 2; }

iso=${1:?ISO_PACKAGES_DIR}
app=${2:?APP_FEED_DIR}
closure=${3:?CLOSURE_DIR}
which=${4:-all}
here=$(cd "$(dirname "$0")/.." && pwd)
ABI=${ABI:-}
ARCH=${ARCH:-${ABI##*:}}
ARCH=${ARCH:-$(uname -p)}
# shellcheck disable=SC1091
. "$here/origins.sh"
. "$here/scripts/image-architecture.sh"
image_architecture_select "$ARCH"
[[ -z $ABI || $ABI == "$image_abi" ]] || {
  echo "ABI $ABI does not match image architecture $ARCH ($image_abi)" >&2; exit 2;
}
ABI=$image_abi
case "$ARCH:$which" in
  amd64:all) profiles=(msi macbook) ;;
  amd64:msi|amd64:macbook) profiles=("$which") ;;
  aarch64:all|aarch64:aarch64) profiles=(aarch64) ;;
  *) echo "Unsupported $ARCH install profile: $which" >&2; exit 2 ;;
esac
[[ -d $iso/All ]] || { echo 'Missing input package repository' >&2; exit 1; }
gpu_arch=$ARCH
. "$here/overlay/usr/local/libexec/daemonarchy-installer/gpu-config"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/repos"

# The ISO's own repository: what build-iso.sh copies from the package directory.
bash "$here/scripts/collect-iso-packages.sh" "$iso" "$work/iso" "$ABI"
gpu_resolve_desktop_packages "$work/iso" "$ABI"
# Use the installer's exact image GPU aliases. Kernel/FreeBSD_version admission
# remains the separate check-gpu-packages.sh image gate, not this solver check.
gpu_manifest=$work/gpu-packages
: >"$gpu_manifest"
for f in "$work/iso/All"/*.pkg; do
  metadata=$(pkg query -F "$f" '%n %v')
  [[ $metadata != *$'\n'* ]] || { echo 'Multiline package identity' >&2; exit 1; }
  read -r name version extra <<<"$metadata"
  [[ -z $extra ]] || { echo 'Invalid package identity' >&2; exit 1; }
  case "$name" in
    drm-612-kmod|gpu-firmware-*|nvidia-driver|nvidia-kmod|nvidia-drm-612-kmod|linux-nvidia-libs)
      printf '%s %s\n' "$name" "$version" >>"$gpu_manifest" ;;
  esac
done
pkg repo -q "$work/iso" >/dev/null
echo "ISO repository: $(ls "$work/iso/All" | wc -l | tr -d ' ') packages"

# A directory is a staged feed; an http(s) URL is a published release.
repo_url() { case $1 in http://* | https://*) echo "$1" ;; *) echo "file://$1" ;; esac; }

cat >"$work/repos/repos.conf" <<EOF
Daemonarchy: { url: "file://$work/iso", signature_type: "none", priority: 10, enabled: yes }
Daemonarchy-Dependencies: { url: "$(repo_url "$app")", signature_type: "none", priority: 9, enabled: yes }
Daemonarchy-Closure: { url: "$(repo_url "$closure")", signature_type: "none", priority: 5, enabled: yes }
EOF

resolve() {
  local label=$1
  shift
  local root=$work/root-$label out=$work/$label.out status=0
  mkdir -p "$root"
  if ! ASSUME_ALWAYS_YES=yes IGNORE_OSVERSION=yes pkg -r "$root" -o REPOS_DIR="$work/repos" -o ABI="$ABI" \
      -o PKG_DBDIR="$root/db" -o PKG_CACHEDIR="$work/cache" update -f >"$out" 2>&1; then
    echo "$label: catalogue update failed" >&2
    sed -n '1,12p' "$out" >&2
    return 1
  fi
  ASSUME_ALWAYS_YES=yes IGNORE_OSVERSION=yes pkg -r "$root" -o REPOS_DIR="$work/repos" -o ABI="$ABI" \
      -o PKG_DBDIR="$root/db" -o PKG_CACHEDIR="$work/cache" install -n -y "$@" >>"$out" 2>&1 || status=$?
  if [ "$status" -ne 0 ]; then
    echo "$label: NOT RESOLVED"
    sed -n '1,12p' "$out"
    return 1
  fi
  echo "$label: resolved"
  grep -E 'Number of packages to be installed' "$out" | head -1 || true
  # Everything must come from the three repositories; a package from nowhere would have failed above.
  grep -E '\[(Daemonarchy|Daemonarchy-Dependencies|Daemonarchy-Closure)\]' "$out" | sed 's/.*\[\(.*\)\]/\1/' | sort | uniq -c | sed 's/^/    from /' || true
}

status=0
for profile in "${profiles[@]}"; do
  gpu_nvidia=false
  gpu_packages=()
  gpu_userspace_packages=(vulkan-loader mesa-dri)
  case $profile in
    msi) gpu_nvidia=true; gpu_packages=(nvidia-driver nvidia-kmod nvidia-drm-612-kmod linux-nvidia-libs) ;;
    macbook) gpu_packages=(gpu-firmware-amd-kmod-navi14) ;;
    aarch64) gpu_userspace_packages=(mesa-dri) ;;
  esac
  if ! gpu_resolve_packages "$gpu_manifest" "$work/iso"; then status=1; continue; fi
  packages=(pkg bash sudo daemonarchy octopkg wifi-firmware-kmod "${gpu_exact_packages[@]}" "${gpu_userspace_packages[@]}" "${gpu_desktop_exact_packages[@]}")
  if [[ $ARCH == aarch64 ]]; then packages+=(epiphany); else packages+=(chromium); fi
  [[ $profile != macbook ]] || packages+=(if_brcmfmac-kmod)
  [[ $profile != msi ]] || packages+=(xwayland)
  resolve "$profile" "${packages[@]}" || status=1
done
exit "$status"
