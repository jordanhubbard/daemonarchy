#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
source "$here/overlay/usr/local/sbin/daemonarchy-rescue" --library
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
state_dir=$work/state
debug_state=$work/debug-session
debug_command=$work/debug-command
printf '#!/bin/sh\ncase "$1" in\nstatus) [ -f "$0.live" ] ;;\nresume) echo resume >>"$0.calls" ;;\n*) exit 1 ;;\nesac\n' >"$debug_command"
chmod +x "$debug_command"
mkdir "$state_dir"
echo in-progress >"$state_dir/status"
echo install >"$state_dir/phase"
desktop_ready() { echo 'unexpected GUI probe' >&2; exit 99; }
monitor_desktop >"$work/incomplete"
grep -q 'Installation did not complete.*install' "$work/incomplete"
rescue_log=$work/rescue.log
dmesg() { echo 'current boot kernel output'; }
rescue_record
grep -q 'Installation did not complete.*install' "$rescue_log"
grep -qx 'current boot kernel output' "$state_dir/rescue-kernel.log"
echo complete >"$state_dir/status"
startup_wait=3 failure_wait=2 poll_seconds=1 ticks=0
sleep() { ticks=$((ticks + 1)); }
desktop_ready() { return 1; }
monitor_desktop >"$work/failed"
[[ $ticks == 3 ]]
grep -q 'graphical login or desktop is not running' "$work/failed"
# No supported desktop driver: the menu says why at once, without waiting.
graphics_nodriver=$work/nodriver
touch "$graphics_nodriver"
ticks=0
monitor_desktop >"$work/nodriver.out"
[[ $ticks == 0 ]]
grep -q 'No supported desktop graphics driver' "$work/nodriver.out"
# The menu clears ttyv0; the reason must be redrawn with it, and the logs
# view must include the rescue log.
(
  tty() { echo /dev/ttyv0; }
  rescue_font() { :; }
  rescue_menu no </dev/null >"$work/nodriver-menu"
)
grep -q 'No supported desktop graphics driver' "$work/nodriver-menu"
echo 'rescue log line' >"$rescue_log"
(dmesg() { :; }; rescue_logs) >"$work/logs.out"
grep -qx 'rescue log line' "$work/logs.out"
rm "$graphics_nodriver"
# A session that starts successfully and later crashes gets a fresh grace period.
ticks=0
desktop_ready() { [[ $ticks -lt 4 ]]; }
monitor_desktop >"$work/crashed"
[[ $ticks == 6 ]]
grep -q 'graphical login or desktop is not running' "$work/crashed"
# Retrying the desktop bounds rc's SDDM restart without stopping SDDM or
# switching the console; a hung or failed restart returns to the menu.
(
  calls=$work/desktop-retry
  graphics_rc=/nonexistent   # do not let the host's own rc script change the call log
  timeout() {
    [[ $1 == -f && $2 == -k && $3 == 2 && $4 == 15 ]] || return 99
    shift 4
    echo "timeout $*" >>"$calls"
    "$@"
  }
  service() { echo "service $*" >>"$calls"; [[ ! -e $work/restart-fails ]]; }
  vidcontrol() { echo 'unexpected console switch' >&2; exit 99; }
  monitor_desktop() { echo monitor >>"$calls"; }
  rescue_action desktop
  [[ $(cat "$calls") == $'timeout service sddm restart\nservice sddm restart\nmonitor' ]]
  : >"$calls"
  touch "$work/restart-fails"
  ! rescue_action desktop
  [[ $(cat "$calls") == $'timeout service sddm restart\nservice sddm restart' ]]
)
# Public menu never calls a privileged action directly; it executes login.
(
  rescue_action() { echo 'UNAUTHENTICATED ACTION' >&2; exit 99; }
  exec() {
    [[ $* == '/usr/bin/login -p root' ]]
    [[ $DAEMONARCHY_RESCUE_ACTION == remote ]]
    exit 0
  }
  rescue_menu no <<<'2'
) >"$work/pairing"
grep -q 'password chosen during installation' "$work/pairing"
grep -q '2. Pair a remote debugging agent' "$work/pairing"
# A stale session resumes without deleting the previous approval.
mkdir "$debug_state"
(
  exec() {
    [[ $* == '/usr/bin/login -p root' ]]
    [[ $DAEMONARCHY_RESCUE_ACTION == remote ]]
    exit 0
  }
  rescue_menu no <<<'2'
) >"$work/resuming"
grep -q '2. Resume remote debugging agent' "$work/resuming"
# A running listener still offers explicit revocation.
touch "$debug_command.live"
(
  rescue_action() { echo 'UNAUTHENTICATED ACTION' >&2; exit 99; }
  exec() {
    [[ $* == '/usr/bin/login -p root' ]]
    [[ $DAEMONARCHY_RESCUE_ACTION == unpair ]]
    exit 0
  }
  rescue_menu no <<<'2'
) >"$work/unpairing"
grep -q '2. Unpair remote debugging agent' "$work/unpairing"
# Returning to the menu after unpairing offers pairing again.
rescue_action() {
  echo "$1" >>"$work/toggle-actions"
  case $1 in
    unpair) rmdir "$debug_state"; rm -f "$debug_command.live" ;;
    remote) mkdir "$debug_state"; touch "$debug_command.live" ;;
  esac
}
rescue_menu yes <<<$'2\n2' >"$work/toggle-menu"
[[ $(cat "$work/toggle-actions") == $'unpair\nremote' ]]
grep -q '2. Unpair remote debugging agent' "$work/toggle-menu"
grep -q '2. Pair a remote debugging agent' "$work/toggle-menu"
# An authenticated root can use the menu directly.
rescue_action() { echo "$1" >"$work/action"; }
rescue_menu yes <<<'3' >/dev/null
[[ $(cat "$work/action") == logs ]]
# Late device probes must settle before the first console menu is drawn.
# No input is supplied to either the settling step or the initial menu render.
(
  tty() { echo /dev/ttyv0; }
  boot_quiet_wait=6 boot_quiet_seconds=2 ticks=0
  dmesg() { if ((ticks < 3)); then echo "probe $ticks"; else echo 'probe 3'; fi; }
  rescue_wait_boot_output </dev/null
  [[ $ticks == 5 ]]
  ticks=0
  dmesg() { echo "probe $ticks"; }
  rescue_wait_boot_output </dev/null
  [[ $ticks == 6 ]] # Continuous logging cannot postpone recovery indefinitely.
  ticks=0
  tty() { echo /dev/pts/1; }
  rescue_wait_boot_output </dev/null
  [[ $ticks == 0 ]]
  tty() { echo /dev/ttyv0; }
  rescue_font() { echo 'font sized'; }
  rescue_menu no </dev/null >"$work/first-menu"
  grep -q $'\033\\[2J\033\\[H' "$work/first-menu"
  grep -q 'Daemonarchy rescue' "$work/first-menu"
)
# Late DHCP readiness is retried without input; an absent grant does nothing.
(
  touch "$debug_state/active"
  rm -f "$debug_command.live" "$debug_command.calls"
  cat >"$debug_command" <<'MOCK'
#!/bin/sh
case $1 in
  resume) echo resume >>"$0.calls" ;;
  status) [ "$(wc -l <"$0.calls")" -ge 3 ] ;;
esac
MOCK
  ticks=0
  sleep() { ticks=$((ticks + 1)); [[ $ticks != 3 ]] || rm "$debug_state/active"; }
  rescue_resume_debug </dev/null
  [[ $(wc -l <"$debug_command.calls") -eq 3 && $ticks == 3 ]]
  rm "$debug_command.calls"
  rescue_resume_debug </dev/null
  [[ ! -e $debug_command.calls ]]
)
# Every step of a boot resume is logged with a timestamp, so a boot where the
# listener never came back leaves evidence (the caller appends this to the rescue log).
(
  touch "$debug_state/active"
  rm -f "$debug_command.calls"
  cat >"$debug_command" <<'MOCK'
#!/bin/sh
case $1 in
  resume) echo resume >>"$0.calls" ;;
  status) [ "$(wc -l <"$0.calls" 2>/dev/null || echo 0)" -ge 3 ] ;;
esac
MOCK
  ticks=0
  sleep() { ticks=$((ticks + 1)); [[ $ticks != 4 ]] || rm "$debug_state/active"; }
  rescue_resume_debug </dev/null >"$work/resume.log" 2>&1
  grep -Eq '^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9:]{8}Z rescue-debug: approved grant found' "$work/resume.log"
  grep -q 'resume attempt 1: no listener yet' "$work/resume.log"
  grep -q 'resume attempt 2: no listener yet' "$work/resume.log"
  grep -q 'resume attempt 3 succeeded' "$work/resume.log"
  grep -q 'grant removed (explicit stop or Unpair); not resuming' "$work/resume.log"
  rm -f "$debug_command.calls"
  # No grant: one line says so and nothing runs.
  rescue_resume_debug </dev/null >"$work/nogrant.log" 2>&1
  grep -q 'no approved grant; nothing to resume' "$work/nogrant.log"
  ! grep -q 'grant removed' "$work/nogrant.log"
  # A missing debug command is logged, not silent.
  mv "$debug_command" "$debug_command.away"
  rescue_resume_debug </dev/null >"$work/nocmd.log" 2>&1
  grep -q 'remote debugging cannot resume' "$work/nocmd.log"
  mv "$debug_command.away" "$debug_command"
)
# The same approved grant also resumes when network readiness exceeds a minute.
(
  touch "$debug_state/active"
  rm -f "$debug_command.calls"
  cat >"$debug_command" <<'MOCK'
#!/bin/sh
case $1 in
  resume) echo resume >>"$0.calls" ;;
  status) [ "$(wc -l <"$0.calls")" -ge 62 ] ;;
esac
MOCK
  ticks=0
  sleep() { ticks=$((ticks + 1)); [[ $ticks != 62 ]] || rm "$debug_state/active"; }
  rescue_resume_debug </dev/null
  [[ $(wc -l <"$debug_command.calls") -eq 62 && $ticks == 62 ]]
  rm "$debug_command.calls"
)
# A listener that exits after a successful start is resumed with the old grant.
(
  touch "$debug_state/active"
  rm -f "$debug_command.calls" "$debug_command.live"
  cat >"$debug_command" <<'MOCK'
#!/bin/sh
case $1 in
  resume) echo resume >>"$0.calls"; touch "$0.live" ;;
  status) [ -f "$0.live" ] ;;
esac
MOCK
  ticks=0
  sleep() {
    ticks=$((ticks + 1))
    case $ticks in
      1) rm "$debug_command.live" ;; # Unexpected listener exit.
      2) rm "$debug_state/active" ;; # Explicit stop prevents another restart.
    esac
  }
  rescue_resume_debug </dev/null
  [[ $(wc -l <"$debug_command.calls") -eq 2 && $ticks == 2 ]]
  rm "$debug_command.calls" "$debug_command.live"
  rescue_resume_debug </dev/null
  [[ ! -e $debug_command.calls ]]
)
printf '#!/bin/sh\ncase "$1" in\nstatus) [ -f "$0.live" ] ;;\nresume) echo resume >>"$0.calls"; touch "$0.live" ;;\nesac\n' >"$debug_command"
touch "$debug_state/active"
rm -f "$debug_command.live" "$debug_command.calls"
# Boot resumption happens before desktop monitoring, including a healthy desktop.
(
  id() { echo 0; }
  sleep() { rm -f "$debug_state/active"; }
  monitor_desktop() { wait ${!-}; grep -qx resume "$debug_command.calls"; }
  rescue_wait_boot_output() { :; }
  rescue_record() { :; }
  rescue_menu() { :; }
  # The watchdog never ends by design; its own test follows.
  rescue_watch_debug() { :; }
  rescue_main monitor
)
# The watchdog reconciles on every pass, survives a failed pass and never ends on its own.
(
  debug_watch_seconds=0
  ticks=0
  printf '#!/bin/sh\ncase "$1" in\nreconcile) echo reconcile >>"$0.calls"; [ "$(wc -l <"$0.calls")" -ne 2 ] ;;\nesac\n' >"$debug_command"
  rm -f "$debug_command.calls"
  sleep() { ticks=$((ticks + 1)); [[ $ticks -lt 4 ]] || exit 0; }
  # The loop only stops by this stub ending its own subshell.
  (rescue_watch_debug >"$work/watch.log" 2>&1) || true
  [[ $(wc -l <"$debug_command.calls") -eq 4 ]]
  grep -q 'reconcile failed' "$work/watch.log"
  # No debugger installed: nothing to watch, and no error.
  mv "$debug_command" "$debug_command.away"
  rescue_watch_debug
)
# When the daemonarchy_debug rc service already watches the grant (always so on
# boards without ttyv0, such as the Pi 5), the console monitor adds no second loop.
(
  id() { echo 0; }
  rescue_watch_running() { return 0; }
  rescue_watch_debug() { echo watch >>"$work/monitor-loops"; }
  rescue_resume_debug() { echo resume >>"$work/monitor-loops"; }
  monitor_desktop() { :; }
  rescue_wait_boot_output() { :; }
  rescue_record() { :; }
  rescue_menu() { :; }
  rescue_main monitor
  wait
  [[ ! -e $work/monitor-loops ]]
)
# The rc service's watch mode runs both loops itself, logged, with no console.
(
  id() { echo 0; }
  rescue_log=$work/watch-mode.log
  rescue_watch_debug() { echo watch; }
  rescue_resume_debug() { echo resume; }
  rescue_main watch </dev/null
  grep -qx watch "$work/watch-mode.log"
  grep -qx resume "$work/watch-mode.log"
)
grep -q '/usr/local/sbin/daemonarchy-rescue watch' "$here/overlay/usr/local/etc/rc.d/daemonarchy_debug"
grep -q 'REQUIRE: NETWORKING' "$here/overlay/usr/local/etc/rc.d/daemonarchy_debug"
grep -q 'daemonarchy_debug_enable="YES"' "$here/overlay/usr/local/libexec/daemonarchy-installer/rescue-setup"
echo 'PASS: interrupted install, GUI timeout/crash, authenticated pairing/unpairing, menu toggle and boot-to-menu without input'
echo 'PASS: boot resume runs from the rc service without a ttyv0 console, with no duplicate console loops'
