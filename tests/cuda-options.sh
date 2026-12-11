#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
lib=$here/overlay/usr/local/libexec/daemonarchy-installer
source "$lib/gpu-config"
source "$lib/cuda-options"
source "$lib/checkout-options"
eval "$(sed -n '/^cuda_step() {$/,/^}$/p' "$lib/configurator")"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ISO_SHARE=$here/overlay/usr/local/share/daemonarchy-installer
pciconf() { cat "$work/pci"; }
step() { printf '%s\n' "$*"; }
say() { printf '%s\n' "$*"; }
abort() { echo "$*" >&2; exit 1; }
gum() { printf '%s\n' "$*" >>"$work/prompts"; return "$answer"; }

for hardware in intel amd nvidia mixed legacy audio unknown; do
  case $hardware in
    intel) vendor=8086 device=3e9b ;;
    amd) vendor=1002 device=7340 ;;
    nvidia|mixed) vendor=10de device=2684 ;;
    legacy) vendor=10de device=0393 ;;
    audio) vendor=10de device=2684 ;;
    unknown) vendor=1234 device=ffff ;;
  esac
  class=030000
  [[ $hardware != audio ]] || class=040300
  printf 'vgapci0: class=0x%s vendor=0x%s device=0x%s\n' "$class" "$vendor" "$device" >"$work/pci"
  [[ $hardware != mixed ]] || echo 'vgapci1: class=0x030000 vendor=0x8086 device=0x3e9b' >>"$work/pci"
  for answer in 0 1; do
    : >"$work/prompts"
    cuda_step >"$work/messages" 2>&1
    expected=false
    if [[ $hardware == nvidia || $hardware == mixed ]]; then
      # Offered with a yes default; only an explicit decline turns it off.
      [[ -s $work/prompts ]]
      grep -q 'CUDA and cudalab' "$work/prompts"
      [[ $answer != 0 ]] || expected=true
    else
      [[ ! -s $work/prompts ]]
    fi
    [[ $install_cuda == "$expected" ]]
    checkout_options_prepare "$work/absent"
    bytes=21474836480
    [[ $expected != true ]] || bytes=$((bytes + 16 * 1024 * 1024 * 1024))
    [[ $MIN_INSTALL_BYTES == "$bytes" ]]
    target=$work/$hardware-$answer
    mkdir -p "$target/usr/local/"{bin,sbin,share/applications,share/daemonarchy-installer}
    cuda_install_support "$target" "$ISO_SHARE" "$here/overlay"
    if [[ $expected == true ]]; then
      [[ -x $target/usr/local/bin/daemonarchy-cudalab ]]
      [[ -f $target/usr/local/share/applications/cudalab.desktop ]]
      grep -q 'system.freebsd.cudalab' "$target/usr/local/share/omarchy/vendor/omarchy-menu.jsonc"
      # Opened as an app (no terminal), through the stable launcher that builds on first use.
      grep -q 'uwsm-app -- daemonarchy-cudalab' "$target/usr/local/share/omarchy/vendor/omarchy-menu.jsonc"
      grep -qx 'Exec=daemonarchy-cudalab' "$target/usr/local/share/applications/cudalab.desktop"
      grep -qx 'Terminal=false' "$target/usr/local/share/applications/cudalab.desktop"
      # The Apps entry names an icon, and the image ships it where the icon theme looks.
      grep -qx 'Icon=cudalab' "$target/usr/local/share/applications/cudalab.desktop"
      grep -q '<svg' "$target/usr/local/share/icons/hicolor/scalable/apps/cudalab.svg"
    else
      [[ ! -e $target/usr/local/bin/daemonarchy-cudalab ]]
      [[ ! -e $target/usr/local/share/applications/cudalab.desktop ]]
      [[ ! -e $target/usr/local/share/icons/hicolor/scalable/apps/cudalab.svg ]]
      ! grep -Ei 'nvidia|cuda' "$target/usr/local/share/omarchy/vendor/omarchy-menu.jsonc"
    fi
  done
done

# A fresh install already has the desktop package's current menu. Optional
# CUDA setup must preserve its package-manager selection and other entries.
target=$work/packaged-menu
mkdir -p "$target/usr/local/"{bin,sbin,share/omarchy/vendor,share/applications,share/daemonarchy-installer}
menu=$target/usr/local/share/omarchy/vendor/omarchy-menu.jsonc
cat >"$menu" <<'MENU'
{
  "install.package": {"action":"uwsm-app -- daemonarchy-pkg gui"},
  "remove.package": {"action":"uwsm-app -- daemonarchy-pkg gui"},
  "install.package-octopkg": {"action":"uwsm-app -- octopkg"},
  "system.package-owned": {"action":"preserve-me"},
}
MENU
cp "$menu" "$work/packaged-menu.before"
install_cuda=false gpu_nvidia=false
cuda_install_support "$target" "$ISO_SHARE" "$here/overlay"
cmp "$work/packaged-menu.before" "$menu"
install_cuda=true gpu_nvidia=true
cuda_install_support "$target" "$ISO_SHARE" "$here/overlay"
grep -q 'uwsm-app -- daemonarchy-pkg gui' "$menu"
grep -q 'system.package-owned' "$menu"
[[ $(grep -c '"system.freebsd.cudalab":' "$menu") == 1 ]]
cuda_install_support "$target" "$ISO_SHARE" "$here/overlay"
[[ $(grep -c '"system.freebsd.cudalab":' "$menu") == 1 ]]
install_cuda=false gpu_nvidia=false
cuda_install_support "$target" "$ISO_SHARE" "$here/overlay"
cmp "$work/packaged-menu.before" "$menu"

# A malformed menu is retained, with no partial replacement or temporary file.
printf '%s\n' '{' '  "custom": {"action":"preserve-me"},' >"$menu"
cp "$menu" "$work/malformed-menu.before"
install_cuda=true gpu_nvidia=true
! cuda_install_menu "$target" "$ISO_SHARE"
cmp "$work/malformed-menu.before" "$menu"
(( $(find "$(dirname "$menu")" -type f | wc -l) == 1 ))

unset install_cuda gpu_nvidia
cuda_options_prepare
[[ $install_cuda == false ]]
install_cuda=true gpu_nvidia=false
! cuda_options_prepare
# An unattended install takes the default (yes) with an NVIDIA GPU, and honours an explicit no.
unset install_cuda; gpu_nvidia=true
cuda_options_prepare
[[ $install_cuda == true ]]
install_cuda=false gpu_nvidia=true
cuda_options_prepare
[[ $install_cuda == false ]]
gpu_nvidia=false
install_cuda=invalid
! cuda_options_prepare

# Preserve the opt-in in the answers passed to the installer.
eval "$(sed -n '/^write_install_conf() {$/,/^}$/p' "$lib/configurator")"
DAEMONARCHY_INSTALL_CONF=$work/answers
for selected in true false; do
  (set +u; install_cuda=$selected; write_install_conf)
  (source "$work/answers"; [[ $install_cuda == "$selected" ]])
done

# Cleanup must never touch the host or sibling targets, and children precede parents.
mount() {
  printf '%s\n' 'devfs /dev devfs rw 0 0' 'devfs /mnt/compat/linux/dev devfs rw 0 0' \
    'tmpfs /mnt/compat/linux/dev/shm tmpfs rw 0 0' '/home /mnt/compat/linux/home nullfs rw 0 0' \
    'devfs /other/compat/linux/dev devfs rw 0 0'
}
umount() { echo "$1" >>"$work/unmounted"; }
cuda_unmount_target /mnt
printf '%s\n' /mnt/compat/linux/home /mnt/compat/linux/dev/shm /mnt/compat/linux/dev >"$work/expected"
cmp "$work/expected" "$work/unmounted"
echo 'PASS: CUDA offered (default yes) with an NVIDIA GPU and refused without, menu, space and mount cleanup'
