#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Branch coverage for safe-reboot.sh with a fake home, fake farmd probe and fake reboot command. Touches nothing real.
set -u
here=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d) && trap 'rm -rf "$T"' EXIT
fail=0
ok()  { echo "ok   $1"; }
bad() { echo "FAIL $1"; fail=1; }
check() { desc=$1; shift; if "$@"; then ok "$desc"; else bad "$desc"; fi; }

mkdir -p "$T/home/u/.claude/projects/p" "$T/state"
run() {   # run MODE-ARG...: env for an isolated run; REBOOT_CMD drops a marker file
  rm -f "$T/rebooted"
  env USERS=u HOMES_ROOT="$T/home" STATE_DIR="$T/state" SAFE_REBOOT_CONF=/nonexistent LOCAL_SOCK="$T/none.sock" \
      REBOOT_CMD="touch $T/rebooted" MIN_UPTIME_MINUTES=0 MAX_DEFER_MINUTES=${MAXD:-360} FARMD_PROBE_CMD="${PROBE:-true}" \
      "$here/safe-reboot.sh" "$@" >"$T/out" 2>&1
}
fresh() { touch "$T/home/u/.claude/projects/p/s.jsonl"; }
stale() { touch -d '2 hours ago' "$T/home/u/.claude/projects/p/s.jsonl"; }

stale
PROBE=true; run --check;                     check "idle host is free (exit 0)"            test $? = 0
fresh; run --check;                          check "a transcript written now is busy"      test $? = 1
check "  ...and says why" grep -q 'agent transcript' "$T/out"
stale; PROBE='echo w1 1 0'; run --check;     check "a running farmd job is busy"           test $? = 1
check "  ...and names the worker" grep -q 'farmd w1: 1 running' "$T/out"
PROBE='echo w2 0 3'; run --check;            check "a queued farmd job is busy"            test $? = 1
PROBE='echo w3 0 0'; run --check;            check "idle workers are free"                 test $? = 0

# real run, free: reboots and leaves a note
stale; PROBE=true; run;                      check "free host reboots"                     test -e "$T/rebooted"
check "  ...writes the note" test -s "$T/state/last-reboot.json"

# real run, busy: defers, does not reboot, records when it started deferring
rm -f "$T/state/"*; fresh; PROBE=true; run;  check "busy host defers (exit 75)"            test $? = 75
check "  ...no reboot" test ! -e "$T/rebooted"
check "  ...remembers when it began" test -s "$T/state/first-deferred"

# busy for longer than the cap: reboots anyway and records what it interrupted
echo $(( $(date +%s) - 7 * 3600 )) > "$T/state/first-deferred"; fresh; run
check "deferred past the cap: reboots anyway" test -e "$T/rebooted"
check "  ...note says forced" grep -q '"forced":1' "$T/state/last-reboot.json"
check "  ...note names the reason" grep -q 'agent transcript' "$T/state/last-reboot.json"
check "  ...clears the deferral clock" test ! -e "$T/state/first-deferred"

# a host that just booted is left alone
stale; rm -f "$T/state/"*; MIN_UPTIME_MINUTES=99999999 run 2>/dev/null
env USERS=u HOMES_ROOT="$T/home" STATE_DIR="$T/state" SAFE_REBOOT_CONF=/nonexistent REBOOT_CMD="touch $T/rebooted2" \
    MIN_UPTIME_MINUTES=99999999 FARMD_PROBE_CMD=true "$here/safe-reboot.sh" >/dev/null 2>&1
check "freshly booted host is not rebooted again" test ! -e "$T/rebooted2"

# dry run never reboots
rm -f "$T/state/"*; stale; PROBE=true; run --dry-run
check "dry run does not reboot" test ! -e "$T/rebooted"
check "  ...says what it would do" grep -q 'would run' "$T/out"

[ $fail = 0 ] && echo "PASS" || { echo "FAILED"; exit 1; }
