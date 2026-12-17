#!/usr/bin/env bash
# The MacBook firmware download is its own network step: the screen says it is
# downloading, shows how far it has got, and allows more time than a check.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
configurator=$here/overlay/usr/local/libexec/daemonarchy-installer/configurator
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
fail() { echo "FAIL: $*" >&2; cat "$work/said" >&2 2>/dev/null || true; exit 1; }

for fn in network_step_title network_step_bound nb_hook_run nb_hook_run_progress; do
  eval "$(sed -n "/^$fn() {\$/,/^}\$/p" "$configurator")"
  declare -F "$fn" >/dev/null || fail "$fn not found"
done
NB_DHCP_TIMEOUT=20 NB_LINK_WAIT=4 NB_DNS_NAME=pkg.FreeBSD.org
NB_STATE=$work/state NB_LOG=$work/state/log
mkdir -p "$NB_STATE"
say() { printf '%s\n' "${@: -1}" >>"$work/said"; }
gum() { echo "gum $*" >>"$work/said"; }
timeout() { echo "$1" >"$work/bound"; shift; "$@"; }

# An earlier attempt's progress must not be shown again.
echo 'Apple recovery image: 704 of 753 MiB downloaded' >"$NB_LOG"
NB_EXEC=$work/step
cat >"$NB_EXEC" <<EOF
#!/bin/sh
[ "\$1" = apple-download ] || exit 9
# The installer samples the log every 2 s and shows the newest line, so hold each line for longer than
# one sample: then both lines are seen however the start of the first sample falls.
for n in 64 192; do echo "Apple recovery image: \$n of 753 MiB downloaded" >>"$NB_LOG"; sleep 3; done
exit 0
EOF
chmod +x "$NB_EXEC"

[[ $(network_step_title firmware) == 'Checking device firmware...' ]] || fail 'firmware check title changed'
[[ $(network_step_title apple-download) == Downloading* ]] || fail 'download not described as a download'
[[ $(network_step_bound apple-download) -ge 3600 ]] || fail 'download bound too short for a slow link'

nb_hook_run apple-download || fail 'download step failed'
grep -q '^gum spin' "$work/said" && fail 'download shown as a bare spinner'
grep -q "^Downloading the MacBook Wi-Fi firmware" "$work/said" || fail 'download title not shown'
grep -q '704 of 753' "$work/said" && fail 'stale progress from an earlier attempt shown'
grep -q '64 of 753 MiB downloaded' "$work/said" || fail 'progress not shown'
grep -q '192 of 753 MiB downloaded' "$work/said" || fail 'last progress not shown'
[[ $(cat "$work/bound") == 3600 ]] || fail 'download not bounded'

printf '#!/bin/sh\nexit 4\n' >"$NB_EXEC"
if nb_hook_run apple-download; then fail 'failed download reported success'; fi

: >"$work/said"
nb_hook_run firmware || true
grep -q '^gum spin .*Checking device firmware' "$work/said" || fail 'firmware check lost its spinner'

echo 'PASS: the MacBook firmware download is shown as a download with progress'
