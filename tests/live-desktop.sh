#!/usr/bin/env bash
# Live desktop controls (LIVE-001) without booting, mounting or loading
# anything: the rc service, GPU selection, session fallback and image wiring
# run against recorded command stubs. Native mount and boot behavior is
# qualified separately on FreeBSD (see HACKING.md).
# shellcheck disable=SC2034
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
lib=$here/overlay/usr/local/libexec/daemonarchy-installer
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# ---------------------------------------------------------------- no unionfs
# A unionfs probe over the ISO's /etc stopped a FreeBSD 16-CURRENT host during
# pw's password database rename. No live-path file may use unionfs.
if grep -n 'mount_unionfs\|-t unionfs\|unionfs\.ko\|kldload unionfs\|mount -o union\b' \
    "$lib"/live-* "$lib/launch" "$here/live-post.sh" "$here/build-iso.sh" | grep -v '^[^:]*:[0-9]*:[[:space:]]*#'; then
  echo 'The live desktop must not use unionfs' >&2; exit 1
fi

# ---------------------------------------------------------------- rc service
eval "$(sed -n '/^daemonarchy_live_unmount()$/,/^}$/p; /^daemonarchy_live_record()$/,/^}$/p;
  /^daemonarchy_live_mount()$/,/^}$/p; /^daemonarchy_live_start()$/,/^}$/p' "$lib/live-service")"
live_flag=YES fail_mount='' fail_copy=''
kenv() { [[ $1 != -q ]] || shift; [[ $1 != daemonarchy_live ]] || echo "$live_flag"; }
mount() {
  printf 'mount %s\n' "$*" >>"$work/calls"
  [[ " $* " != *unionfs* && " $* " != *' union'* && " $* " != *'union,'* ]] || { echo 'unionfs used' >&2; exit 1; }
  [[ -z $fail_mount || ${*: -1} != "$fail_mount" ]]
}
umount() { printf 'umount %s\n' "$*" >>"$work/calls"; }
mount_unionfs() { echo 'mount_unionfs called' >&2; exit 1; }
kldload() { [[ $1 != unionfs ]] || { echo 'unionfs loaded' >&2; exit 1; }; }
tar() {
  printf 'tar %s\n' "$*" >>"$work/calls"
  [[ -z $fail_copy || " $* " != *" $fail_copy "* ]]
}
stat() { case $2 in %Lp) echo 755 ;; %u|%g) echo 0 ;; esac; }
id() { [[ $1 == -u && $2 == live ]] && echo 1000; }
chown() { :; }
reset_service() {
  rm -rf "$work/live" "$work/state" "$work/calls"
  mkdir "$work/live"
  : >"$work/calls"
  daemonarchy_live_root=$work/live daemonarchy_live_state=$work/state daemonarchy_live_user=live
  daemonarchy_live_copies='/etc /usr/local/etc /root /home'
  live_flag=YES fail_mount='' fail_copy=''
}
# Default boot: nothing happens.
reset_service
live_flag=''
daemonarchy_live_start
[[ ! -s $work/calls && ! -e $work/state ]]
# Live boot: one tmpfs for the seeds, then a populated tmpfs per tree.
reset_service
for tree in /etc /usr/local/etc /root /home; do [[ -d $tree ]] || daemonarchy_live_copies=${daemonarchy_live_copies/$tree/}; done
mkdir() { command mkdir "$@" 2>/dev/null || [[ $* == *'/var/run/user/'* ]]; }
chmod() { [[ $* == *'/var/run/user/'* ]] || command chmod "$@"; }
daemonarchy_live_start >/dev/null
[[ -f $work/state/ready && ! -e $work/state/failed ]]
grep -qx "mount -t tmpfs -o mode=0755 tmpfs $work/live" "$work/calls"
for tree in $daemonarchy_live_copies; do
  grep -qx "mount -t tmpfs -o mode=755,uid=0,gid=0 tmpfs $tree" "$work/calls"
  # Copied out before the tmpfs hides the ISO tree, copied back after.
  copy_out=$(grep -n "^tar -cf - -C $tree \.\$" "$work/calls" | cut -d: -f1)
  mounted=$(grep -n "^mount -t tmpfs .* $tree\$" "$work/calls" | cut -d: -f1)
  copy_in=$(grep -n "^tar -xpf - -C $tree\$" "$work/calls" | cut -d: -f1)
  ((copy_out < mounted && mounted < copy_in))
done
grep -q '^tar ' "$work/calls"
! grep -q '^umount' "$work/calls"
# A failed copy unwinds every mount it made, newest first, and records why.
reset_service
fail_copy=/root
[[ -d /root ]] || fail_copy=/etc
daemonarchy_live_start >/dev/null
[[ ! -e $work/state/ready && -s $work/state/failed ]]
grep '^umount' "$work/calls" | head -n 1 | grep -q -v "$work/live\$"
grep '^umount' "$work/calls" | tail -n 1 | grep -qx "umount $work/live"
# Only the four configuration and home trees may be replaced.
reset_service
daemonarchy_live_copies='/usr/local'
daemonarchy_live_start >/dev/null
grep -q 'unexpected live copy' "$work/state/failed"
unset -f mkdir chmod

# ---------------------------------------------------------------- GPU payload
# Packages store absolute member names, as pkg writes them, plus metadata.
make_pkg() {
  local name=$1; shift
  python3 - "$work/repo/All/$name.pkg" "$@" <<'PY'
import io, sys, tarfile
with tarfile.open(sys.argv[1], 'w') as archive:
    for name, data in [('+COMPACT_MANIFEST', b'{}'), ('/usr/local/share/licenses/x/LICENSE', b'x')] + \
            [('/boot/modules/%s.ko' % module, b'ko') for module in sys.argv[2:]]:
        info = tarfile.TarInfo(name); info.size = len(data)
        archive.addfile(info, io.BytesIO(data))
PY
}
command mkdir -p "$work/repo/All" "$work/share" "$work/modules" "$work/gstate" "$work/dri"
make_pkg drm-612-kmod-6.12.110.1600029_7 amdgpu i915kms radeonkms virtio_gpu_drm efifb_drm drmn ttm
make_pkg gpu-firmware-kmod-20260519,1
make_pkg gpu-firmware-amd-kmod-navi14-20260519.1600029 amdgpu_navi14_gpu_info_bin
make_pkg gpu-firmware-intel-kmod-skylake-20260519.1600029 i915_skl_dmc_ver1_27_bin
make_pkg nvidia-kmod-595.104.02.1600029 nvidia nvidia-modeset
make_pkg nvidia-drm-612-kmod-595.104.02.1600029 nvidia-drm
make_pkg nvidia-driver-595.104.02
make_pkg linux-nvidia-libs-595.104.02
cat >"$work/share/gpu-packages" <<'EOF'
drm-612-kmod 6.12.110.1600029_7
gpu-firmware-amd-kmod-navi14 20260519.1600029
gpu-firmware-intel-kmod-skylake 20260519.1600029
gpu-firmware-kmod 20260519,1
linux-nvidia-libs 595.104.02
nvidia-driver 595.104.02
nvidia-drm-612-kmod 595.104.02.1600029
nvidia-kmod 595.104.02.1600029
EOF
cp "$here/overlay/usr/local/share/daemonarchy-installer/gpu-ids" "$work/share/gpu-ids"
echo FreeBSD:16:amd64 >"$work/share/ABI"
nvidia_device=$(awk '$1 == "10de" && $5 == "nvidia-drm" { print $2; exit }' "$work/share/gpu-ids")
ln -s /dev/null "$work/dri/card0"
ln -s /dev/null "$work/dri/renderD128"

run_gpu() (
  ISO_SHARE=$work/share REPO=$work/repo LIVE_STATE=$work/gstate LIVE_MODULES=$work/modules DRI_DIR=$work/dri
  LIVE_GPU_ROOT=$work/root
  # shellcheck source=/dev/null
  source "$lib/live-gpu"
  pciconf() { printf '%s\n' "$pci"; }
  # bsdtar semantics that matter here: names are listed as stored, and
  # extraction fails when a named member or pattern matches nothing.
  tar() {
    case $1 in
      -tf) python3 -c 'import sys, tarfile; print("\n".join(tarfile.open(sys.argv[1]).getnames()))' "$2" ;;
      -xf)
        local archive=$2 target=$4; shift 4
        python3 - "$archive" "$target" "$@" <<'PY'
import sys, tarfile
from pathlib import Path
archive, target, wanted = tarfile.open(sys.argv[1]), Path(sys.argv[2]), sys.argv[3:]
names = archive.getnames()
missing = [w for w in wanted if w not in names]
if missing or any(w.startswith('--') for w in wanted):
    sys.exit('tar: %s: Not found in archive' % ' '.join(missing or wanted))
for name in wanted:
    path = target / name.lstrip('/')
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(archive.extractfile(name).read())
PY
        ;;
    esac
  }
  kldxref() { echo "kldxref $*" >>"$work/gcalls"; }
  sysctl() {
    case $* in
      '-n kern.module_path') echo '/boot/kernel;/boot/modules' ;;
      kern.module_path=*) echo "sysctl $*" >>"$work/gcalls" ;;
      '-n kern.features.linux64') echo 1 ;;
    esac
  }
  kldstat() { return 1; }
  kldload() { echo "kldload $1" >>"$work/gcalls"; }
  kenv() {
    if [[ $* == '-q smbios.system.product' ]]; then printf '%s\n' "${product:-}"
    else echo "kenv $*" >>"$work/gcalls"; fi
  }
  devinfo() { printf '%s\n' "$attached"; }
  devctl() {
    echo "devctl $*" >>"$work/gcalls"
    case $1 in
      detach) return 0 ;;
      attach)
        [[ ${virtio_attach_result:-fail} == ok ]] || return 1
        attached='    virtio_gpu_drm0'
        ;;
      *) return 1 ;;
    esac
  }
  mount() { echo "mount $*" >>"$work/gcalls"; [[ $* != *unionfs* ]]; }
  stat() { case $2 in %Lp) echo 755 ;; *) echo 0 ;; esac; }
  pkg() {
    case $1 in
      query) printf '%s\n' "${nvidia_files[@]}" ;;
      add) echo "pkg $*" >>"$work/gcalls" ;;
    esac
  }
  main
)
reset_gpu() { rm -rf "$work/modules"/* "$work/gstate"/* "$work/gcalls" "$work/root"; command mkdir -p "$work/root/usr/local/lib" "$work/root/usr/local/share"; : >"$work/gcalls"; }

# AMD Navi 14: DRM and AMD firmware only, an additive module path, no mounts.
reset_gpu
pci='vgapci0@pci0:3:0:0: class=0x030000 rev=0xc5 hdr=0x00 vendor=0x1002 device=0x7340 subvendor=0x1002 subdevice=0x0b0c'
attached='    drmn0'
run_gpu 2>"$work/err" || { cat "$work/err" >&2; exit 1; }
[[ -f $work/modules/boot/modules/amdgpu.ko && -f $work/modules/boot/modules/amdgpu_navi14_gpu_info_bin.ko ]]
[[ ! -e $work/modules/boot/modules/i915_skl_dmc_ver1_27_bin.ko && ! -e $work/modules/boot/modules/nvidia.ko ]]
grep -qx "sysctl kern.module_path=/boot/kernel;/boot/modules;$work/modules/boot/modules" "$work/gcalls"
grep -qx "kldxref $work/modules/boot/modules" "$work/gcalls"
grep -qx 'kldload amdgpu' "$work/gcalls"
! grep -q '^mount\|^pkg' "$work/gcalls"
[[ ! -s $work/gstate/desktop.env ]]
grep -qx amdgpu "$work/gstate/gpu-modules"

# A loaded driver without an attached device is not ready.
reset_gpu
attached=''
if run_gpu 2>/dev/null; then echo 'Unattached GPU accepted' >&2; exit 1; fi

# No supported display device: the session falls back.
reset_gpu
pci='vgapci0@pci0:0:2:0: class=0x030000 vendor=0x1234 device=0x1111 subvendor=0x1af4 subdevice=0x1100'
if run_gpu 2>"$work/err"; then echo 'Unsupported GPU accepted' >&2; exit 1; fi
grep -q 'no supported desktop GPU' "$work/err"

# An aarch64 image packages no KMS driver: the session falls back.
reset_gpu
echo FreeBSD:16:aarch64 >"$work/share/ABI"
pci='vgapci0@pci0:3:0:0: class=0x030000 vendor=0x1002 device=0x7340 subvendor=0x1002 subdevice=0x0b0c'
if run_gpu 2>"$work/err"; then echo 'aarch64 KMS selection accepted' >&2; exit 1; fi
grep -q 'no supported desktop GPU' "$work/err"

# Pi4 firmware scanout needs the software renderer and full-monitor redraw.
# Exercise real selection and payload handling with a primary DRM node only.
reset_gpu
pci='' product='Raspberry Pi 4 Model B' attached='    efifb_drm0'
rm "$work/dri/renderD128"
run_gpu 2>"$work/err" || { cat "$work/err" >&2; exit 1; }
grep -qx efifb_drm "$work/gstate/gpu-modules"
printf 'LIBGL_ALWAYS_SOFTWARE=1\nDAEMONARCHY_EFIFB_DRM=1\n' >"$work/expected-efi-env"
cmp "$work/expected-efi-env" "$work/gstate/desktop.env"
product=''
ln -s /dev/null "$work/dri/renderD128"
echo FreeBSD:16:amd64 >"$work/share/ABI"

# VirtIO on either architecture: preloaded DRM's early failed probe can be
# attached after DRM initialization. A loaded module alone still cannot pass.
for arch in amd64 aarch64; do
  echo "FreeBSD:16:$arch" >"$work/share/ABI"
  reset_gpu
  pci='virtio_pci1@pci0:0:2:0: class=0x038000 vendor=0x1af4 device=0x1050 subvendor=0x1af4 subdevice=0x1100'
  attached='    virtio_pci1'
  virtio_attach_result=ok
  run_gpu 2>"$work/err" || { cat "$work/err" >&2; exit 1; }
  grep -qx 'devctl detach virtio_pci1' "$work/gcalls"
  grep -qx 'devctl attach pci0:0:2:0' "$work/gcalls"
  grep -qx virtio_gpu_drm "$work/gstate/gpu-modules"

  reset_gpu
  attached='    virtio_gpu_drm0'
  run_gpu 2>"$work/err" || { cat "$work/err" >&2; exit 1; }
  ! grep -q '^devctl' "$work/gcalls"

  reset_gpu
  attached='    vtgpu0'
  if run_gpu 2>"$work/err"; then echo 'Active vtgpu console detached' >&2; exit 1; fi
  grep -q 'Refusing console detach' "$work/err"
  ! grep -q '^devctl' "$work/gcalls"

  reset_gpu
  attached='    virtio_gpu_drm0 (not attached)'
  virtio_attach_result=fail
  if run_gpu 2>"$work/err"; then echo 'Failed VirtIO attach accepted' >&2; exit 1; fi
  grep -qx 'devctl attach pci0:0:2:0' "$work/gcalls"

  reset_gpu
  attached=''
  pci='unrelated0@pci0:0:2:0: class=0x038000 vendor=0x1af4 device=0x1050'
  virtio_attach_result=ok
  if run_gpu 2>"$work/err"; then echo 'Wrong VirtIO transport accepted' >&2; exit 1; fi
  ! grep -q '^devctl' "$work/gcalls"
done
unset virtio_attach_result
echo FreeBSD:16:amd64 >"$work/share/ABI"

# NVIDIA: kernel payload in RAM; userspace only adds files, on -o union tmpfs.
reset_gpu
pci="vgapci0@pci0:1:0:0: class=0x030000 vendor=0x10de device=0x$nvidia_device subvendor=0x10de subdevice=0x0000"
attached='    nvidia0'
nvidia_files=(/usr/local/lib/libnvidia-test.so.1 /usr/local/share/glvnd/egl_vendor.d/10_nvidia.json)
run_gpu 2>"$work/err" || { cat "$work/err" >&2; exit 1; }
[[ -f $work/modules/boot/modules/nvidia-drm.ko && ! -e $work/modules/boot/modules/amdgpu_navi14_gpu_info_bin.ko ]]
grep -qx 'kldload linux' "$work/gcalls"
grep -qx 'kldload nvidia-drm' "$work/gcalls"
grep -qx 'kenv hw.nvidiadrm.modeset=1' "$work/gcalls"
grep -qx "mount -t tmpfs -o union,mode=755,uid=0,gid=0 tmpfs $work/root/usr/local/lib" "$work/gcalls"
grep -qx "mount -t tmpfs -o union,mode=755,uid=0,gid=0 tmpfs $work/root/usr/local/share" "$work/gcalls"
grep -q "^pkg add -q -I -M $work/repo/All/nvidia-driver-595.104.02.pkg\$" "$work/gcalls"
! grep -q 'linux-nvidia-libs' "$work/gcalls"
grep -qx 'GBM_BACKEND=nvidia-drm' "$work/gstate/desktop.env"
# A package that would replace an ISO file is refused before any mount.
reset_gpu
printf 'iso\n' >"$work/root/usr/local/lib/libnvidia-test.so.1"
if run_gpu 2>"$work/err"; then echo 'Replacing an ISO file was accepted' >&2; exit 1; fi
grep -q 'would replace ISO files: /usr/local/lib/libnvidia-test.so.1' "$work/err"
! grep -q '^mount\|^pkg add' "$work/gcalls"

# ---------------------------------------------------------------- session
command mkdir -p "$work/session/libexec" "$work/session/state"
cat >"$work/session/libexec/live-gpu" <<'EOF'
#!/bin/sh
[ "${GPU_RESULT:-ok}" = ok ] || { echo 'live-gpu: no supported desktop GPU was detected' >&2; exit 1; }
EOF
printf '#!/bin/sh\nexit 0\n' >"$work/session/seatd"
printf '#!/bin/sh\nexit 0\n' >"$work/session/libexec/live-setup"
printf '#!/bin/sh\nprintf "root desktop\\n"\nexit "${SU_RESULT:-0}"\n' >"$work/session/libexec/live-desktop"
command chmod +x "$work/session/libexec/live-setup" "$work/session/libexec/live-desktop"
command chmod +x "$work/session/libexec/live-gpu" "$work/session/seatd"
run_session() (
  LIVE_STATE=$work/session/state ISO_LIBEXEC=$work/session/libexec SEATD_SERVICE=$work/session/seatd
  LIVE_LOG=$work/session/log LIVE_FALLBACK_PAUSE=0
  source "$lib/live-session"
  su() { echo "su $*" >>"$work/session/su"; return "${SU_RESULT:-0}"; }
  kenv() { [[ ${2:-} != daemonarchy_live_test ]] || echo "${LIVE_TEST:-}"; }
  live_session
)
reset_session() { rm -f "$work/session/state"/* "$work/session/su" "$work/session/log"; touch "$work/session/state/ready"; }
reset_session
run_session >"$work/out"
[[ ! -e $work/session/su ]]
grep -qx 'root desktop' "$work/session/log"
grep -qx Hyprland "$work/session/state/compositor"
reset_session
if SU_RESULT=1 run_session >"$work/out"; then echo 'Compositor failure not reported' >&2; exit 1; fi
grep -q 'compositor exited with status 1' "$work/out"
grep -q 'Returning to the live console. No installation has been started.' "$work/out"
reset_session
if GPU_RESULT=fail run_session >"$work/out"; then echo 'GPU failure not reported' >&2; exit 1; fi
grep -q 'could not start: no supported desktop GPU' "$work/out"
[[ ! -e $work/session/su ]]
reset_session
LIVE_TEST=compositor-failure run_session >/dev/null
grep -qx false "$work/session/state/compositor"
reset_session
echo 'Cannot mount a tmpfs on /etc.' >"$work/session/state/failed"
if run_session >"$work/out"; then echo 'Preparation failure not reported' >&2; exit 1; fi
grep -q 'could not start: Cannot mount a tmpfs on /etc.' "$work/out"
rm -f "$work/session/state/ready" "$work/session/state/failed"
if run_session >"$work/out"; then echo 'Missing preparation accepted' >&2; exit 1; fi

# The compositor selection the session writes is the only one the user side runs.
command mkdir -p "$work/desktop/run"
printf 'false\n' >"$work/desktop/compositor"
printf 'GBM_BACKEND=nvidia-drm\nLD_PRELOAD=/tmp/evil.so\n' >"$work/desktop/desktop.env"
if LIVE_STATE=$work/desktop sh -c "
  id() { echo 1000; }
  sed 's|/var/run/user/|$work/desktop/run/|' '$lib/live-desktop' >'$work/desktop/script'
  command mkdir -p '$work/desktop/run/1000'
  . '$work/desktop/script'"; then
  echo 'Forced compositor failure exited 0' >&2; exit 1
fi
printf 'nonsense\n' >"$work/desktop/compositor"
if LIVE_STATE=$work/desktop sh "$work/desktop/script" 2>/dev/null; then echo 'Unknown compositor ran' >&2; exit 1; fi
grep -q 'GBM_BACKEND|__GLX_VENDOR_LIBRARY_NAME) export' "$lib/live-desktop"

# ---------------------------------------------------------------- image wiring
post=$here/live-post.sh
grep -qx 'daemonarchy_live_media="YES"' "$post"
grep -qx 'daemonarchy_live_enable="YES"' "$post"
grep -qx 'dumpdev="NO"' "$post"
grep -qx 'zfs_enable="NO"' "$post"
! grep -q 'swapon\|_swap=\|zpool import' "$post" "$lib"/live-*
grep -q 'install -m 0555 "$world/usr/local/libexec/daemonarchy-installer/live-service" "$world/etc/rc.d/daemonarchy_live"' "$post"
! grep -qF "live ALL=(ALL) NOPASSWD: ALL" "$post"
# The live path returns to a shell before the separate installation path.
profile=$(sed -n '/^# Start the Daemonarchy installer once/,/^EOF$/p' "$post")
[[ $(grep -n 'exec /bin/sh' <<<"$profile" | cut -d: -f1) -lt $(grep -n 'exec /usr/local/libexec/daemonarchy-installer/launch' <<<"$profile" | cut -d: -f1) ]]
! grep -q 'exec /usr/local/libexec/daemonarchy-installer/live-session' <<<"$profile"
# The text installer default is unchanged, and the live fallback never starts
# an unattended CIDATA installation.
grep -q '^if \[\[ ${DAEMONARCHY_LIVE:-} != 1 \]\] && find_cidata; then' "$lib/launch"
grep -q 'hyprland seatd dbus sudo mesa-dri foot dejavu gtk3' "$here/build-iso.sh"
grep -q 'sh "$here/scripts/check-image-size.sh" "$iso" "$iso.xz"' "$here/build-iso.sh"
# The configurator still runs its screens when executed, and only defines them when sourced.
grep -q '^  configurator_main$' "$lib/configurator"

# Console messages stay off the installer's tmux screen (issue #244): syslog
# no longer writes to /dev/console on the live image, *.notice still reaches
# /var/log/messages, and ntpd survives a large clock jump.
eval "$(sed -n '/^live_quiet_console() {$/,/^}$/p; /^live_ntp_tolerate_jumps() {$/,/^}$/p' "$post")"
grep -qx 'live_quiet_console "$world" || exit 1' "$post"
grep -qx 'live_ntp_tolerate_jumps "$world" || exit 1' "$post"
world=$work/world
mkdir -p "$world/etc/syslog.d" "$world/usr/local/etc/syslog.d"
# FreeBSD's default lines (tab-separated), plus a package that logs to the console.
printf '%s\n' '# $FreeBSD$' \
  $'*.err;kern.warning;auth.notice;mail.crit\t\t/dev/console' \
  $'*.notice;authpriv.none;kern.debug;lpr.info;mail.crit;news.err\t/var/log/messages' \
  $'#*.*\t\t\t\t\t\t/var/log/all.log' \
  'include /etc/syslog.d' >"$world/etc/syslog.conf"
printf '%s\n' $'daemon.err\t/dev/console' >"$world/usr/local/etc/syslog.d/pkg.conf"
printf '%s\n' '# comment' 'server 0.freebsd.pool.ntp.org iburst' >"$world/etc/ntp.conf"
live_quiet_console "$world"
live_ntp_tolerate_jumps "$world"
live_ntp_tolerate_jumps "$world"
! grep -Eq '^[^#].*/dev/console' "$world/etc/syslog.conf" "$world/usr/local/etc/syslog.d/pkg.conf"
grep -qxF $'#*.err;kern.warning;auth.notice;mail.crit\t\t/dev/console' "$world/etc/syslog.conf"
grep -qxF $'*.notice;authpriv.none;kern.debug;lpr.info;mail.crit;news.err\t/var/log/messages' "$world/etc/syslog.conf"
grep -qx 'include /etc/syslog.d' "$world/etc/syslog.conf"
[[ $(grep -v '^#' "$world/etc/ntp.conf" | head -n 1) == 'tinker panic 0' ]]
[[ $(grep -c '^tinker panic 0' "$world/etc/ntp.conf") == 1 ]]
grep -qx 'server 0.freebsd.pool.ntp.org iburst' "$world/etc/ntp.conf"
echo 'PASS: live service, GPU payload, session fallback, no unionfs, image wiring and a quiet console'

# Pass the fixed EFI software choice through the actual unprivileged launcher;
# arbitrary environment names and values remain excluded.
command mkdir -p "$work/desktop/bin"
cat >"$work/desktop/bin/dbus-run-session" <<'LAUNCH'
#!/bin/sh
printf '%s\n' "${LIBGL_ALWAYS_SOFTWARE-unset}" "${DAEMONARCHY_EFIFB_DRM-unset}" "${LD_PRELOAD-unset}"
LAUNCH
chmod +x "$work/desktop/bin/dbus-run-session"
printf 'Hyprland\n' >"$work/desktop/compositor"
for choice in 1 0 arbitrary; do
  printf 'LIBGL_ALWAYS_SOFTWARE=%s\nDAEMONARCHY_EFIFB_DRM=%s\nLD_PRELOAD=/tmp/evil.so\n' "$choice" "$choice" >"$work/desktop/desktop.env"
  env -u LIBGL_ALWAYS_SOFTWARE -u DAEMONARCHY_EFIFB_DRM -u LD_PRELOAD PATH="$work/desktop/bin:$PATH" LIVE_STATE="$work/desktop" sh -c "id() { echo 1000; }; . '$work/desktop/script'" >"$work/desktop/actual-env"
  expected=unset
  [[ $choice != 1 ]] || expected=1
  printf '%s\n%s\nunset\n' "$expected" "$expected" >"$work/desktop/expected-env"
  cmp "$work/desktop/expected-env" "$work/desktop/actual-env"
done
echo 'PASS: actual live compositor launcher exports only the fixed EFI software-rendering choice'

# Root uses its own runtime/home, the explicit compositor root flag, and the
# locale prepared in RAM. This does not launch a real compositor.
command mkdir -p "$work/desktop/run/0"
cat >"$work/desktop/bin/dbus-run-session" <<'LAUNCH'
#!/bin/sh
printf '%s\n' "$HOME" "$LANG" "$@"
LAUNCH
printf 'LANG=C.UTF-8\n' >"$work/desktop/session.env"
env PATH="$work/desktop/bin:$PATH" LIVE_STATE="$work/desktop" sh -c "id() { echo 0; }; . '$work/desktop/script'" >"$work/desktop/root-launch"
printf '/root\nC.UTF-8\n--\nHyprland\n--i-am-really-stupid\n' >"$work/desktop/root-expected"
cmp "$work/desktop/root-expected" "$work/desktop/root-launch"
echo 'PASS: root compositor launch retains RAM locale and explicit root flag'
