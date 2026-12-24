#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Reboot a coordinator host without killing the work it is driving.
#
# The bare `/sbin/reboot` in cron killed a coding session and the agents it was running at 03:00 on 2026-12-23: three agents were each
# watching a remote farmd job, and two of those jobs finished (and failed) with nobody left to read them. This guard replaces it.
#
#   safe-reboot.sh --check      print why the host is busy; exit 0 when free, 1 when busy. No side effects.
#   safe-reboot.sh --dry-run    run the whole decision, say what it would do, do not reboot
#   safe-reboot.sh              reboot when free; otherwise defer (exit 75) until MAX_DEFER_MINUTES, then reboot anyway
#
# Busy means any of: an agent transcript under a user's ~/.claude/projects written in the last ACTIVE_MINUTES (a live session or subagent),
# or a running or queued job on a worker of the fleet registry (or on the local farmd). Run it from cron every 15 minutes inside the
# maintenance window (see etc/fleet-safe-reboot.cron). Before a reboot it drains the local farmd and writes STATE_DIR/last-reboot.json
# naming what was interrupted, so the next session can resume it.
#
# Configuration: /etc/fleet-safe-reboot.conf (sourced) or the environment.
set -u

CONF=${SAFE_REBOOT_CONF:-/etc/fleet-safe-reboot.conf}
[ -r "$CONF" ] && . "$CONF"
USERS=${USERS:-jkh}                         # whose agent sessions and fleet registry count
ACTIVE_MINUTES=${ACTIVE_MINUTES:-10}        # a transcript written this recently is a live agent
MAX_DEFER_MINUTES=${MAX_DEFER_MINUTES:-360} # after this long of deferring, reboot anyway (patching must not wait for ever)
MIN_UPTIME_MINUTES=${MIN_UPTIME_MINUTES:-120} # a host that just rebooted is not rebooted again by the next cron run
DRAIN_GRACE=${DRAIN_GRACE:-120}             # seconds the local farmd gets to finish its running jobs after draining
STATE_DIR=${STATE_DIR:-/var/lib/fleet-safe-reboot}
REBOOT_CMD=${REBOOT_CMD:-/sbin/reboot}
LOCAL_SOCK=${LOCAL_SOCK:-/run/farmd/farmd.sock}
HOMES_ROOT=${HOMES_ROOT:-/home}
# FARMD_PROBE_CMD prints one "NAME RUNNING QUEUED" line per farmd to inspect; the default reads the registry and the local socket.
PROBE=${FARMD_PROBE_CMD:-}

mode=run
case "${1:-}" in
  --check) mode=check ;;
  --dry-run) mode=dry ;;
  "") ;;
  *) echo "usage: $0 [--check|--dry-run]" >&2; exit 2 ;;
esac

now=$(date +%s)
log() { logger -t fleet-safe-reboot "$*" 2>/dev/null || true; echo "safe-reboot: $*"; }

# ---- what is busy
reasons=""
add_reason() { reasons="${reasons}${reasons:+
}$1"; }

for u in $USERS; do
  proj="$HOMES_ROOT/$u/.claude/projects"
  [ -d "$proj" ] || continue
  # -L: subagent transcripts are symlinks into the session that started them.
  act=$(find -L "$proj" -name '*.jsonl' -mmin "-$ACTIVE_MINUTES" 2>/dev/null | head -3)
  [ -n "$act" ] && add_reason "agent transcript written in the last ${ACTIVE_MINUTES} min ($u): $(echo "$act" | head -1)"
done

# Every farmd the host can reach: the ssh -L forwards to a worker farmd (the supervised fleet tunnels), the registry urls, FLEET_ENDPOINTS.
fleet_endpoints() {
  { ps -eo args 2>/dev/null | sed -n 's/.* -L \([0-9][0-9]*\):127\.0\.0\.1:7391.*/http:\/\/127.0.0.1:\1/p'
    for u in $USERS; do jq -r '.workers[]? | .farmd // empty' "$HOMES_ROOT/$u/.config/farmd-fleet/farm.json" 2>/dev/null; done
    for e in ${FLEET_ENDPOINTS:-}; do echo "$e"; done; } | sort -u
}

farmd_counts() {   # "NAME RUNNING QUEUED" per reachable farmd
  if [ -n "$PROBE" ]; then sh -c "$PROBE"; return; fi
  if [ -S "$LOCAL_SOCK" ]; then
    j=$(curl -s -m 4 --unix-socket "$LOCAL_SOCK" 'http://localhost/v1/tasks?limit=400' 2>/dev/null)
    [ -n "$j" ] && echo "local $(echo "$j" | jq '[.tasks[]? | select(.state=="running")] | length') $(echo "$j" | jq '[.tasks[]? | select(.state=="queued")] | length')"
  fi
  eps=$(fleet_endpoints)
  for url in $eps; do
    j=$(curl -s -m 4 "$url/v1/tasks?limit=400" 2>/dev/null)
    if [ -n "$j" ]; then echo "$url $(echo "$j" | jq '[.tasks[]? | select(.state=="running")] | length') $(echo "$j" | jq '[.tasks[]? | select(.state=="queued")] | length')"
    else log "farmd $url unreachable; its jobs are not counted" >&2; fi
  done
}
counts=$(farmd_counts)
while read -r name r q; do
  [ -z "${name:-}" ] && continue
  [ "${r:-0}" -gt 0 ] || [ "${q:-0}" -gt 0 ] && add_reason "farmd $name: $r running, $q queued"
done <<EOF
$counts
EOF

if [ "$mode" = check ]; then
  if [ -n "$reasons" ]; then echo "busy"; echo "$reasons"; exit 1; fi
  echo "free"; exit 0
fi

# ---- do not reboot a host that has only just booted
up=$(cut -d. -f1 /proc/uptime 2>/dev/null || echo 999999)
if [ "$up" -lt $((MIN_UPTIME_MINUTES * 60)) ]; then log "up only $((up / 60)) min; nothing to do"; exit 0; fi

mkdir -p "$STATE_DIR" 2>/dev/null
first="$STATE_DIR/first-deferred"
force=0
if [ -n "$reasons" ]; then
  [ -f "$first" ] || echo "$now" > "$first"
  waited=$(( (now - $(cat "$first")) / 60 ))
  if [ "$waited" -lt "$MAX_DEFER_MINUTES" ]; then
    log "deferring reboot (busy for ${waited} of ${MAX_DEFER_MINUTES} min): $(echo "$reasons" | tr '\n' ';')"
    exit 75
  fi
  log "deferred ${waited} min, rebooting anyway; interrupted: $(echo "$reasons" | tr '\n' ';')"
  force=1
fi

# ---- drain the local farmd, give its jobs a chance to finish
if [ -S "$LOCAL_SOCK" ]; then
  [ "$mode" = dry ] && echo "would drain local farmd" || {
    curl -s -m 4 -X POST --unix-socket "$LOCAL_SOCK" http://localhost/v1/drain >/dev/null 2>&1
    end=$((now + DRAIN_GRACE))
    while [ "$(date +%s)" -lt "$end" ]; do
      n=$(curl -s -m 4 --unix-socket "$LOCAL_SOCK" 'http://localhost/v1/tasks?limit=400' 2>/dev/null | jq '[.tasks[]? | select(.state=="running")] | length' 2>/dev/null)
      [ "${n:-0}" = 0 ] && break
      sleep 5
    done
  }
fi

# ---- leave a note for the next session: what was interrupted
note="$STATE_DIR/last-reboot.json"
body=$(printf '{"at":%s,"forced":%s,"reasons":%s}\n' "$now" "$force" "$(printf '%s' "$reasons" | jq -Rs . 2>/dev/null || echo '""')")
if [ "$mode" = dry ]; then
  echo "would write $note: $body"
  echo "would run: $REBOOT_CMD"
  exit 0
fi
echo "$body" > "$note"
rm -f "$first"
log "rebooting now (forced=$force)"
exec $REBOOT_CMD
