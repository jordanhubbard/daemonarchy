#!/usr/bin/env bash
# Exercise the early console recovery boundary; real native boot is separate.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
service_file=$here/overlay/usr/local/libexec/daemonarchy-installer/console-service
eval "$(sed -n '/^daemonarchy_console_start()$/,/^}$/p' "$service_file" | sed "s|/dev/ttyv0|$work/ttyv0|g")"
kldstat() { [[ $loaded == YES ]]; }
devinfo() { printf '%s\n' "$devices"; }
pciconf() { printf '%s\n' "$pci"; }
devctl() {
  echo "$*" >>"$work/calls"
  if [[ $1 == attach ]]; then
    [[ $attach_ok == YES ]] || return 1
    [[ $attaches == YES ]] && devices='    virtio_gpu_drm0' || true
  fi
}
reset_case() {
  loaded=YES attaches=YES attach_ok=YES
  devices='    vtnet0'
  pci='virtio_pci0@pci0:0:1:0: class=0x038000 vendor=0x1af4 device=0x1050'
  : >"$work/calls"
  rm -f "$work/ttyv0"
  ln -s /dev/null "$work/ttyv0"
}
refuses() { if daemonarchy_console_start; then echo 'Unexpected console recovery success' >&2; exit 1; fi; }
reset_case
daemonarchy_console_start
printf 'detach virtio_pci0\nattach pci0:0:1:0\n' >"$work/expected"
cmp "$work/expected" "$work/calls"
reset_case; loaded=NO
daemonarchy_console_start
[[ ! -s $work/calls ]]
reset_case; devices='    virtio_gpu_drm0'
daemonarchy_console_start
[[ ! -s $work/calls ]]
reset_case; pci='vgapci0@pci0:0:2:0: vendor=0x8086 device=0x1234'
daemonarchy_console_start
[[ ! -s $work/calls ]]
reset_case; pci=''
daemonarchy_console_start
[[ ! -s $work/calls ]]
reset_case; devices='    vtgpu0'
refuses
[[ ! -s $work/calls ]]
for bad_pci in \
  'vtgpu0@pci0:0:1:0: vendor=0x1af4 device=0x1050' \
  'virtio_pci0@pci0:0:1:0:bad: vendor=0x1af4 device=0x1050' \
  $'virtio_pci0@pci0:0:1:0: vendor=0x1af4 device=0x1050\nvirtio_pci1@pci0:0:2:0: vendor=0x1af4 device=0x1050'; do
  reset_case; pci=$bad_pci; refuses; [[ ! -s $work/calls ]]
done
reset_case; attach_ok=NO; refuses
reset_case; attaches=NO; refuses
reset_case; rm "$work/ttyv0"; touch "$work/ttyv0"; refuses
# A detached/suspended device is not an attached console.
reset_case; devices='    virtio_gpu_drm0 (detached)'
daemonarchy_console_start
cmp "$work/expected" "$work/calls"
grep -qx '# REQUIRE: FILESYSTEMS devmatch' "$service_file"
grep -qx '# BEFORE: LOGIN' "$service_file"
grep -Fq 'install -m 0555 "$world/usr/local/libexec/daemonarchy-installer/console-service" "$world/etc/rc.d/daemonarchy_console"' "$here/live-post.sh"
echo 'PASS: console retry before login, exact transport selection, active-console protection and failed-attach refusal'
