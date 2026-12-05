#!/usr/bin/env bash
# Variables below are read by the service function loaded dynamically.
# shellcheck disable=SC2034
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# Exercise the service function without loading a real kernel module. Redirect
# only its state/log paths; native rc ordering is checked separately.
eval "$(sed -n '/^daemonarchy_graphics_start()$/,/^}$/p' "$here/overlay/usr/local/libexec/daemonarchy-installer/graphics-service" |
  sed -e "s|ready=/var/run/daemonarchy-graphics.ready|ready=$work/ready|" \
      -e "s|nodriver=/var/run/daemonarchy-graphics.nodriver|nodriver=$work/nodriver|" \
      -e "s|full_redraw=/var/run/daemonarchy-graphics.full-redraw|full_redraw=$work/full-redraw|" \
      -e "s|log=/var/log/daemonarchy-graphics.log|log=$work/log|" \
      -e "s|/dev/dri/|$work/dri/|g" \
      -e 's|/usr/sbin/devinfo|devinfo|g' -e 's|/usr/sbin/pciconf|pciconf|g' -e 's|/usr/sbin/devctl|devctl|g')"
kenv() { [[ $1 != -q ]] || shift; [[ $1 != boot_safe || $safe != YES ]] || echo YES; }
checkyesno() { [[ ${!1} == YES ]]; }
service() { [[ $ssh_ready == YES ]]; }
kldstat() { [[ $already_loaded == YES ]]; }
kldload() { echo "$1" >>"$work/loaded"; [[ $fail_module != "$1" ]]; }
devinfo() { printf '%s\n' "$attached_devices"; [[ $devinfo_ok == YES ]]; }
# A VirtIO GPU the loader-preloaded DRM driver failed to attach at boot: attaching it again works.
pciconf() { printf '%s\n' "$pci_listing"; }
devctl() { echo "$*" >>"$work/devctl"; [[ $1 != attach || $devctl_attach != fail ]] || return 1; [[ $1 != attach ]] || attached_devices='    virtio_gpu_drm0'; }
reset_case() {
  : >"$work/loaded"
  # Every start must clear an earlier boot's policy, including failure paths.
  printf '%s\n' efifb_drm >"$work/full-redraw"
  rm -rf "$work/dri"
  mkdir "$work/dri"
  # Symlinks to an actual character device exercise test -c portably, without
  # privileged mknod or a GPU. Regular files must never satisfy the guard.
  ln -s /dev/null "$work/dri/card0"
  ln -s /dev/null "$work/dri/renderD128"
  safe=NO ssh_ready=YES sddm_enable=YES sshd_enable=YES fail_module=''
  already_loaded=NO devinfo_ok=YES attached_devices='    nvidia0'
  daemonarchy_graphics_modules='linux linux64 nvidia-drm'
}
reset_case
daemonarchy_graphics_start
printf 'linux\nlinux64\nnvidia-drm\n' >"$work/expected"
cmp "$work/expected" "$work/loaded"
[[ -f $work/ready ]]
[[ ! -e $work/full-redraw ]]
reset_case
daemonarchy_graphics_modules=virtio_gpu_drm
attached_devices='    virtio_gpu_drm0'
daemonarchy_graphics_start
grep -qx virtio_gpu_drm "$work/loaded"
[[ -f $work/ready ]]
reset_case
daemonarchy_graphics_modules=virtio_gpu_drm
attached_devices='    vtnet0'
pci_listing=$'hostb0@pci0:0:0:0:\tclass=0x060000 rev=0x00 hdr=0x00 vendor=0x1b36 device=0x0008\nvirtio_pci0@pci0:0:1:0:\tclass=0x038000 rev=0x01 hdr=0x00 vendor=0x1af4 device=0x1050 subvendor=0x1af4 subdevice=0x1100'
devctl_attach=ok
: >"$work/devctl"
daemonarchy_graphics_start
printf 'detach virtio_pci0\nattach pci0:0:1:0\n' >"$work/expected"
cmp "$work/expected" "$work/devctl"
[[ -f $work/ready ]]
# The device is claimed by no driver at all (vtgpu absent from the kernel): name none0, attach only.
reset_case
daemonarchy_graphics_modules=virtio_gpu_drm
attached_devices='    vtnet0'
pci_listing=$'none0@pci0:0:1:0:\tclass=0x038000 rev=0x01 hdr=0x00 vendor=0x1af4 device=0x1050 subvendor=0x1af4 subdevice=0x1100'
: >"$work/devctl"
daemonarchy_graphics_start
[[ -f $work/ready ]]
# No VirtIO GPU on the bus, or the attach is refused: graphics stays unready.
reset_case
daemonarchy_graphics_modules=virtio_gpu_drm
attached_devices='    vtnet0'
pci_listing=$'hostb0@pci0:0:0:0:\tclass=0x060000 vendor=0x1b36 device=0x0008'
if daemonarchy_graphics_start; then echo 'Graphics ready with no VirtIO GPU' >&2; exit 1; fi
grep -q 'No VirtIO GPU PCI device' "$work/log"
reset_case
daemonarchy_graphics_modules=virtio_gpu_drm
attached_devices='    vtnet0'
pci_listing=$'virtio_pci0@pci0:0:1:0:\tclass=0x038000 vendor=0x1af4 device=0x1050'
devctl_attach=fail
if daemonarchy_graphics_start; then echo 'Graphics ready after a refused attach' >&2; exit 1; fi
grep -q 'Cannot attach pci0:0:1:0' "$work/log"
devctl_attach=ok
for module in amdgpu radeonkms i915kms; do
  reset_case
  daemonarchy_graphics_modules=$module
  attached_devices='    drmn0'
  daemonarchy_graphics_start
  [[ -f $work/ready ]]
done
# Hybrid machines require both driver families to have attached devices.
reset_case
daemonarchy_graphics_modules='linux linux64 i915kms nvidia-drm'
attached_devices=$'    drmn0\n    nvidia0'
daemonarchy_graphics_start
[[ -f $work/ready ]]
# No desktop driver (VirtualBox, QEMU standard VGA or QXL; Linux ABI only):
# the desktop cannot run, so graphics stays unready and SDDM stays off rather
# than holding a black screen (#88, #89). The marker lets the rescue console
# say why; a later run with a driver clears it.
for modules in '' 'linux linux64'; do
  reset_case
  daemonarchy_graphics_modules=$modules
  devinfo_ok=NO attached_devices=''
  rm -rf "$work/dri"
  daemonarchy_graphics_start
  [[ ! -e $work/ready && -e $work/nodriver ]]
  grep -q 'No supported desktop graphics driver' "$work/log"
done
reset_case
daemonarchy_graphics_modules=nvidia-drm
daemonarchy_graphics_start
[[ -f $work/ready && ! -e $work/nodriver ]]
for disabled in safe sddm ssh; do
  reset_case
  case $disabled in safe) safe=YES ;; sddm) sddm_enable=NO ;; ssh) ssh_ready=NO ;; esac
  if [[ $disabled == ssh ]]; then
    if daemonarchy_graphics_start; then echo 'Graphics started without requested SSH' >&2; exit 1; fi
  else
    daemonarchy_graphics_start
  fi
  [[ ! -s $work/loaded && ! -e $work/ready ]]
  [[ ! -e $work/full-redraw ]]
done
reset_case
fail_module=nvidia-drm
if daemonarchy_graphics_start; then echo 'Failed driver marked ready' >&2; exit 1; fi
[[ ! -e $work/ready ]]
reset_case
daemonarchy_graphics_modules=unreviewed
if daemonarchy_graphics_start; then echo 'Unknown module accepted' >&2; exit 1; fi
[[ ! -s $work/loaded && ! -e $work/ready ]]
for failure in absent disabled suspended wrong-family devinfo card render regular; do
  reset_case
  daemonarchy_graphics_modules=amdgpu
  attached_devices='    drmn0'
  # Reproduce the Mac failure: kldstat succeeds, kldload is never retried,
  # card/render nodes exist, but the failed drmn attach is absent in devinfo.
  already_loaded=YES
  touch "$work/ready"
  case $failure in
    absent) attached_devices='    vgapci0' ;;
    disabled) attached_devices='    drmn0 (disabled)' ;;
    suspended) attached_devices='    drmn0 (suspended)' ;;
    wrong-family) attached_devices='    nvidia0' ;;
    devinfo) devinfo_ok=NO ;;
    card) rm "$work/dri/card0" ;;
    render) rm "$work/dri/renderD128" ;;
    regular) rm "$work/dri/card0"; touch "$work/dri/card0" ;;
  esac
  if daemonarchy_graphics_start; then echo "Unready graphics accepted: $failure" >&2; exit 1; fi
  [[ ! -s $work/loaded && ! -e $work/ready ]]
done
grep -q 'Missing DRM card/render character devices' "$work/log"
grep -q 'No attached active drmn device' "$work/log"
echo 'PASS: SSH/recovery ordering and DRM attachment/device prerequisites, including failed attach with surviving nodes'

# EFI exposes KMS on its primary node and deliberately has no render node.
reset_case
daemonarchy_graphics_modules=efifb_drm
attached_devices='    efifb_drm0'
rm "$work/dri/renderD128"
daemonarchy_graphics_start
[[ -f $work/ready ]]
grep -qx efifb_drm "$work/loaded"
printf '%s\n' efifb_drm >"$work/expected"
cmp "$work/expected" "$work/full-redraw"
[[ ! -e $work/full-redraw.tmp ]]
for failure in card regular absent disabled mixed; do
  reset_case
  daemonarchy_graphics_modules=efifb_drm
  attached_devices='    efifb_drm0'
  rm "$work/dri/renderD128"
  case $failure in
    card) rm "$work/dri/card0" ;;
    regular) rm "$work/dri/card0"; touch "$work/dri/card0" ;;
    absent) attached_devices='    vtnet0' ;;
    disabled) attached_devices='    efifb_drm0 (disabled)' ;;
    mixed) daemonarchy_graphics_modules='efifb_drm amdgpu'; attached_devices=$'    efifb_drm0\n    drmn0' ;;
  esac
  if daemonarchy_graphics_start; then echo "Unready EFI graphics accepted: $failure" >&2; exit 1; fi
  [[ ! -e $work/ready ]]
  [[ ! -e $work/full-redraw ]]
done
# A valid mixed-driver desktop keeps normal damage tracking.
reset_case
daemonarchy_graphics_modules='efifb_drm amdgpu'
attached_devices=$'    efifb_drm0\n    drmn0'
daemonarchy_graphics_start
[[ -f $work/ready && ! -e $work/full-redraw ]]
# Publication must finish before readiness; a failed rename cannot start SDDM.
reset_case
daemonarchy_graphics_modules=efifb_drm
attached_devices='    efifb_drm0'
# shellcheck disable=SC2317 # Called indirectly by the extracted rc function.
mv() { return 1; }
if daemonarchy_graphics_start; then echo 'Graphics ready without redraw policy' >&2; exit 1; fi
unset -f mv
[[ ! -e $work/ready && ! -e $work/full-redraw && ! -e $work/full-redraw.tmp ]]
echo 'PASS: EFI primary-only readiness and failed attachment/device guards'
