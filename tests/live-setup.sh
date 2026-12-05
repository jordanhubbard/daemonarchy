#!/usr/bin/env bash
# Execute the live preflight against recorded devices/network and a private
# state directory; installation/account entry points are deliberate failures.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/libexec" "$work/share"
cat >"$work/libexec/configurator" <<'EOF'
ISO_SHARE=$work/share
keyboard_form() { echo keyboard >>"$work/calls"; keyboard=us; }
omarchy_prompt_timezone() { echo timezone >>"$work/calls"; timezone=UTC; }
network_bringup_auto() { echo network-validation >>"$work/calls"; }
network_has_address() { return 0; }
nb_get() { :; }
user_step() { echo 'Unexpected account setup' >&2; exit 99; }
disk_form() { echo 'Unexpected disk selection' >&2; exit 99; }
write_install_conf() { echo 'Unexpected install configuration' >&2; exit 99; }
EOF
printf '#!/bin/sh\necho us\n' >"$work/share/keymap"
chmod +x "$work/share/keymap"
ISO_LIBEXEC=$work/libexec LIVE_STATE=$work/state
source "$here/overlay/usr/local/libexec/daemonarchy-installer/live-setup"
id() { echo 0; }
mount() { printf '%s / ufs ro 0 0\n' "$root_device"; }
mdconfig() { printf 'md0 %s 512M\n' "$memory_type"; }
libinput() {
  printf 'Device: Keyboard\nCapabilities: keyboard\n'
  [[ $pointer == yes ]] && printf 'Device: Mouse\nCapabilities: pointer\n'
  return 0
}
ln() { [[ $* == '-sf /usr/share/zoneinfo/UTC /etc/localtime' ]]; echo localization >>"$work/calls"; }
locale() { printf 'C\nC.UTF-8\n'; }
gum() { cat >/dev/null; echo C.UTF-8; }
root_device=/dev/da0p2 memory_type=preload pointer=yes
if live_setup 2>"$work/error"; then echo 'Physical-media root accepted' >&2; exit 1; fi
[[ ! -e $work/calls ]]
root_device=/dev/md0.uzip memory_type=vnode
if live_setup 2>"$work/error"; then echo 'File-backed md root accepted' >&2; exit 1; fi
[[ ! -e $work/calls ]]
memory_type=preload pointer=no
if live_setup 2>"$work/error"; then echo 'Missing pointer accepted' >&2; exit 1; fi
[[ ! -e $work/calls && ! -e $LIVE_STATE/setup.ready ]]
pointer=yes
live_setup
printf 'keyboard\ntimezone\nlocalization\nnetwork-validation\n' >"$work/expected"
cmp "$work/expected" "$work/calls"
[[ -f $LIVE_STATE/setup.ready ]]
grep -qx 'LANG=C.UTF-8' "$LIVE_STATE/session.env"
grep -q 'kb_layout = "us"' "$LIVE_STATE/keyboard.lua"
live_setup
echo network-validation >>"$work/expected"
cmp "$work/expected" "$work/calls"
pointer=no
if live_setup 2>"$work/error"; then echo 'Ready marker bypassed input validation' >&2; exit 1; fi
echo 'PASS: root RAM/input validation, keyboard/localization/network only, no account or install path'
