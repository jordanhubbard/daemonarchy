#!/usr/local/bin/bash
# Desktop selection policy; native acceptance separately reads actual archives
# and runs the original pkg solver against the signed dependency repositories.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
source "$here/overlay/usr/local/libexec/daemonarchy-installer/gpu-config"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir "$work/All"
pkg() {
  [[ $# == 4 && $1 == query && $2 == -F && $4 == '%n %v %q' ]] || return 1
  cat "$3"
}
reset_repo() {
  rm -f "$work/All/"*
  printf 'aquamarine 0.15.1_4 FreeBSD:16:aarch64\n' >"$work/All/aquamarine-0.15.1_4.pkg"
  printf 'hyprland 0.56.2_3 FreeBSD:16:aarch64\n' >"$work/All/hyprland-0.56.2_3.pkg"
  printf 'hyprland-preview-share-picker 0.2.1 FreeBSD:16:aarch64\n' >"$work/All/hyprland-preview-share-picker-0.2.1.pkg"
}
refuses() {
  if gpu_resolve_desktop_packages "$work" FreeBSD:16:aarch64 2>/dev/null; then
    echo 'Accepted an invalid desktop package selection' >&2; exit 1
  fi
}
reset_repo
gpu_resolve_desktop_packages "$work" FreeBSD:16:aarch64
[[ ${gpu_desktop_exact_packages[*]} == 'aquamarine-0.15.1_4 hyprland-0.56.2_3' ]]
[[ ${gpu_desktop_versions[*]} == '0.15.1_4 0.56.2_3' ]]
rm "$work/All/aquamarine-0.15.1_4.pkg"; refuses
reset_repo
printf 'aquamarine 0.15.1_2 FreeBSD:16:aarch64\n' >"$work/All/aquamarine-0.15.1_2.pkg"; refuses
reset_repo
printf 'aquamarine 0.15.1_4 FreeBSD:16:amd64\n' >"$work/All/aquamarine-0.15.1_4.pkg"; refuses
reset_repo
printf 'aquamarine 0.15.1_2 FreeBSD:16:aarch64\n' >"$work/All/aquamarine-0.15.1_4.pkg"; refuses
reset_repo
printf 'aquamarine 0.15.1_4 FreeBSD:16:aarch64 extra\n' >"$work/All/aquamarine-0.15.1_4.pkg"; refuses
reset_repo
printf 'aquamarine 0.15.1_4 FreeBSD:16:aarch64\nsecond line\n' >"$work/All/aquamarine-0.15.1_4.pkg"; refuses
reset_repo
mv "$work/All/aquamarine-0.15.1_4.pkg" "$work/archive"
ln -s "$work/archive" "$work/All/aquamarine-0.15.1_4.pkg"; refuses
reset_repo
gpu_resolve_desktop_packages "$work" FreeBSD:16:aarch64
aq=0.15.1_4 hypr=0.56.2_3 files_valid=yes
target_pkg() {
  case "$*" in
    'query %v aquamarine') printf '%s\n' "$aq" ;;
    'query %v hyprland') printf '%s\n' "$hypr" ;;
    'check -s aquamarine hyprland') [[ $files_valid == yes ]] ;;
    *) return 1 ;;
  esac
}
gpu_verify_desktop_packages target_pkg
aq=0.15.1_2
if gpu_verify_desktop_packages target_pkg 2>/dev/null; then exit 1; fi
aq=0.15.1_4 hypr=0.56.2_2
if gpu_verify_desktop_packages target_pkg 2>/dev/null; then exit 1; fi
hypr=0.56.2_3 files_valid=no
if gpu_verify_desktop_packages target_pkg 2>/dev/null; then exit 1; fi
echo 'PASS: exact image desktop roots, archive identity refusal and installed version/file checks'
