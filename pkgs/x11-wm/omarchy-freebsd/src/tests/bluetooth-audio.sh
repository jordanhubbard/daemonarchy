#!/usr/bin/env bash
# Backend policy tests; these do not claim a real Bluetooth audio exchange.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/prefix/libexec/omarchy"
sed -e '/^case ${1:-}/,$d' -e "s|%%PREFIX%%|$work/prefix|g" \
  "$here/freebsd-bin/omarchy-bluetooth" >"$work/functions"
eval "$(cat "$work/functions")"
STATE_DIR=$work/state RUN_DIR=$work/run
mkdir -p "$STATE_DIR" "$RUN_DIR"
addr=00:11:22:33:44:55
ngctl() {
  cat <<'NODES'
There are 3 total nodes:
  Name: ubt0 Type: ubt ID: 00000001 Num hooks: 1
  Name: ubt0hci Type: hci ID: 00000002 Num hooks: 3
  Name: ubt0l2cap Type: l2cap ID: 00000003 Num hooks: 3
NODES
}
[[ $(hci_node) == ubt0hci ]]
hccontrol() { printf '%s\n' "$*" >"$work/hccontrol"; }
node=ubt0hci
hcc read_bd_addr
[[ $(cat "$work/hccontrol") == '-N -n ubt0hci read_bd_addr' ]]
unset -f hccontrol
acl_failure=false existing_link=false
hcc() {
  printf '%s\n' "$*" >>"$work/hcc"
  case $1 in
    create_connection) if $acl_failure; then return 1; fi ;;
    read_connection_list) if $existing_link; then printf '%s 42\n' "$addr"; fi ;;
    inquiry) printf 'BD_ADDR: 00:11:22:33:44:55\nBD_ADDR: AA:BB:CC:DD:EE:FF\n' ;;
    remote_name_request) : ;;
  esac
}
service() { printf '%s\n' "$*" >>"$work/service"; }
record_state() { touch "$work/recorded"; }
timeout() { shift; "$@"; }
sdpcontrol() {
  [[ $* == "-a $addr search 110b" ]]
  if $audio_device; then echo 'Audio Sink (0x110b)'; else echo 'Human Interface Device (0x1124)'; fi
}
audio_start() { printf '%s\n' "$1" >>"$work/started"; return "$start_status"; }
audio_stop() { touch "$work/audio_stopped"; }
audio_device=false start_status=0
connect "$addr"
[[ ! -f $work/started && -f $work/recorded ]]
rm "$work/recorded"
acl_failure=true
if connect "$addr"; then echo 'FAIL: link failure was masked'; exit 1; fi
[[ ! -f $work/recorded ]]
existing_link=true
connect "$addr"
[[ -f $work/recorded && ! -f $work/started ]]
acl_failure=false
audio_device=true
connect "$addr"
[[ $(cat "$work/started") == "$addr" ]]
rm "$work/recorded"
start_status=1
if connect "$addr"; then echo 'FAIL: audio failure was masked'; exit 1; fi
[[ ! -f $work/recorded ]]

# Exercise routing as the desktop user; root intentionally never owns its node.
if ((EUID == 0)); then echo 'Run this portable test as a non-root desktop user.' >&2; exit 1; fi
printf '%s\n' "$addr" >"$RUN_DIR/audio-address"
printf '[]\n' >"$work/nodes"
pw-dump() { cat "$work/nodes"; }
pactl() {
  [[ $* == info || $* == 'set-default-sink daemonarchy.bluetooth' || $* == 'list short sinks' ]]
  printf '%s\n' "$*" >>"$work/pactl"
  if [[ $* == 'list short sinks' ]]; then printf '42\tdaemonarchy.bluetooth\tPipeWire\n'; fi
}
pw-cli() {
  case $1 in
    create-node)
      [[ $2 == adapter ]]
      jq -e '."factory.name" == "freebsd-oss.sink" and
        ."api.freebsd-oss.dsp-path" == "/dev/dsp.daemonarchy_bt" and
        ."media.class" == "Audio/Sink" and ."object.linger" == true' <<<"$3" >/dev/null
      echo create >>"$work/node-operations"
      printf '%s\n' '[{"id":42,"type":"PipeWire:Interface:Node","info":{"props":{"node.name":"daemonarchy.bluetooth"}}},{"id":43,"type":"PipeWire:Interface:Node","info":{"props":{"node.name":"other-output"}}}]' >"$work/nodes"
      ;;
    destroy) [[ $2 == 42 ]]; echo destroy >>"$work/node-operations" ;;
    *) exit 1 ;;
  esac
}
audio_route "$addr"
audio_route "$addr"
audio_route "$addr" false
[[ $(grep -c '^set-default-sink ' "$work/pactl") == 2 ]]
[[ $(grep -c '^create$' "$work/node-operations") == 1 ]]
audio_unroute 'AA:BB:CC:DD:EE:FF'
(( $(wc -l <"$work/node-operations") == 1 ))
audio_unroute "$addr"
grep -qx destroy "$work/node-operations"
grep -qx 'set-default-sink daemonarchy.bluetooth' "$work/pactl"

# Discovery uses the GIAC inquiry parameters, runs the BLE helper and merges
# current names with the cache and paired devices.
cat >"$work/prefix/libexec/omarchy/omarchy-bluetooth-le" <<HELPER
#!/bin/sh
printf '%s\n' "\$*" >"$work/le-args"
printf '%s\t%s\n' 'CC:DD:EE:FF:00:11' 'BLE Synthetic'
printf '%s\t%s\n' 'AA:BB:CC:DD:EE:FF' 'BLE Speaker'
HELPER
chmod +x "$work/prefix/libexec/omarchy/omarchy-bluetooth-le"
printf '00:11:22:33:44:55\tCached Speaker\n' >"$STATE_DIR/names"
printf 'AA:BB:CC:DD:EE:FF\tOld Name\n' >"$STATE_DIR/known"
: >"$work/hcc"
discover
grep -qx 'inquiry 9e:8b:33 8 20' "$work/hcc"
grep -qx 'write_le_host_support 1 1' "$work/hcc"
grep -qx 'le_enable enable' "$work/hcc"
grep -qx 'le_set_scan_enable disable' "$work/hcc"
grep -qx 'le_enable disable' "$work/hcc"
[[ $(cat "$work/le-args") == 'ubt0hci 8' ]]
printf '00:11:22:33:44:55\tCached Speaker\nAA:BB:CC:DD:EE:FF\tBLE Speaker\nCC:DD:EE:FF:00:11\tBLE Synthetic\n' >"$work/expected-discovered"
diff -u "$work/expected-discovered" "$RUN_DIR/discovered"
printf '00:11:22:33:44:55\tCached Speaker\nAA:BB:CC:DD:EE:FF\tBLE Speaker\nCC:DD:EE:FF:00:11\tBLE Synthetic\n' >"$work/expected-names"
diff -u <(sort "$work/expected-names") <(sort "$STATE_DIR/names")
[[ ! -e $RUN_DIR/discovering ]]

# Unnamed devices get a stable fallback, while paired/connected flags still
# come from the known list and connection state.
printf 'AA:BB:CC:DD:EE:FF\t\n' >"$RUN_DIR/discovered"
: >"$STATE_DIR/known"
rm -f "$RUN_DIR/connected"
json_devices | jq -e 'length == 1 and .[0].address == "AA:BB:CC:DD:EE:FF" and
  .[0].name == "Bluetooth AA:BB:CC:DD:EE:FF" and .[0].paired == false and
  .[0].connected == false' >/dev/null
printf '00:11:22:33:44:55\tSynthetic Speaker\n' >"$STATE_DIR/known"
printf '00:11:22:33:44:55\t\n' >"$RUN_DIR/discovered"
printf '00:11:22:33:44:55\n' >"$RUN_DIR/connected"
json_devices | jq -e 'length == 1 and .[0].name == "Synthetic Speaker" and
  .[0].paired == true and .[0].connected == true' >/dev/null

# Both argument spellings accepted by the panel and the command line.
address=
set_address connect -- aa:bb:cc:dd:ee:ff
[[ $address == AA:BB:CC:DD:EE:FF ]]
set_address pair 00:11:22:33:44:55
[[ $address == 00:11:22:33:44:55 ]]

# Power finds ubt nodes without a trailing colon and supports top-level and
# toggled forms used by the panel and omarchy-bluetooth-power.
: >"$work/service"
rm -f "$work/audio_stopped"
power on
grep -qx 'bluetooth start ubt0' "$work/service"
power off
grep -qx 'bluetooth stop ubt0' "$work/service"
[[ -f $work/audio_stopped ]]
require_root() { :; }
audio_unroute() { :; }
: >"$work/service"
rm -f "$RUN_DIR/on"
power_command toggle
grep -qx 'bluetooth start ubt0' "$work/service"
: >"$work/service"
touch "$RUN_DIR/on"
power_command toggle
grep -qx 'bluetooth stop ubt0' "$work/service"

echo 'PASS: HID isolation, A2DP detection, startup failure, user routing, reconnect reuse, targeted removal, discovery merging, fallback names, address parsing and power control'
