#!/usr/bin/env bash
# The MacBook firmware screen must never offer a download before the network
# is up: the network check runs first, and the download choice sets up a
# connection when there is none.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
configurator=$here/overlay/usr/local/libexec/daemonarchy-installer/configurator
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
log=$work/log

eval "$(sed -n '/^apple_firmware_step() {$/,/^}$/p' "$configurator")"
declare -F apple_firmware_step >/dev/null || { echo 'FAIL: apple_firmware_step not found' >&2; exit 1; }

fail() { echo "FAIL: $*" >&2; cat "$log" >&2; exit 1; }
event() { echo "$*" >>"$log"; }
kenv() { echo MacBookPro16,1; }
step() { :; }
say() { :; }
notice() { event "notice $1"; }
abort() { event abort; exit 1; }
CHARM=true
PADDING_LEFT=0
APPLE_FIRMWARE_STAGE=$work/stage
apple_firmware_hardware() { return 0; }
apple_firmware_preloaded() { return 1; }
apple_firmware_radio_attached() { [[ -e $work/staged ]]; }
apple_firmware_verify_live() { [[ -e $work/staged ]]; }
apple_firmware_prepare() { event "prepare $1"; [[ -e $work/online ]] && : >"$work/staged"; }
network_bringup_auto() {
  event bringup
  # The network check stages the firmware itself when a cable works.
  if [[ -e $work/cable ]]; then : >"$work/online"; mkdir -p "$APPLE_FIRMWARE_STAGE"; : >"$work/staged"; fi
}
online() { [[ -e $work/online ]]; }
network_step() { event "network_step $1"; : >"$work/online"; }
gum() {
  event "gum $1"
  # Runs inside $(...); count menus in a file so a retry loop cannot spin forever.
  (($(grep -c '^gum' "$log") <= 3)) || { echo 'FAIL: firmware menu kept repeating' >&2; cat "$log" >&2; kill -TERM $$; }
  echo "Download Apple's recovery image using Ethernet"
}

reset() { rm -f "$work/cable" "$work/online" "$work/staged" && rm -rf "$APPLE_FIRMWARE_STAGE" && : >"$log"; }

# Cable works: the network check fetches the firmware, no menu is shown.
reset; : >"$work/cable"
apple_firmware_step || fail 'step failed with a working cable'
[[ $(cat "$log") == bringup ]] || fail 'expected only the network check with a working cable'

# No network at first: the menu follows the network check, and the download
# choice sets up a connection before it fetches anything.
reset
apple_firmware_step || fail 'step failed after network setup'
[[ $(sed -n 1p "$log") == bringup ]] || fail 'menu offered before the network check'
order=$(grep -E '^(network_step|prepare)' "$log" | tr '\n' ' ')
[[ $order == 'network_step allow-offline prepare download ' ]] || fail "download ran before network setup: $order"

# Network already up: the download goes straight ahead.
reset; : >"$work/online"
apple_firmware_step || fail 'step failed online'
grep -q '^network_step' "$log" && fail 'asked for network setup while online'
grep -q '^prepare download' "$log" || fail 'download not attempted'

echo 'PASS: MacBook firmware sources are offered only after the network check'
