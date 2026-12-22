#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# One web page for the whole farm. Reads the untracked fleet/farm.local.json (the file farm.py uses), opens an ssh tunnel to
# each worker's farmd (jump hosts and the worker key come from that file and are only passed to ssh, never read or printed),
# and serves the fleet page; Ctrl-C closes the tunnels and the server it started, by pid. A worker whose tunnel or farmd
# does not come up is skipped with a warning. Read-only; pass --controls for drain and cancel buttons.
#
#   farmd-monitor.sh [--farm-config FILE] [--listen HOST:PORT] [--controls]     (default page: http://127.0.0.1:8099/)
set -eu
here=$(cd "$(dirname "$0")/../.." && pwd)
cfg=$here/fleet/farm.local.json
ctl=${FARMCTL:-farmctl}
while [ $# -gt 0 ]; do
  case $1 in
    --farm-config) cfg=$2; shift 2 ;;
    *) break ;;
  esac
done
[ -r "$cfg" ] || { echo "farmd-monitor: cannot read $cfg (copy fleet/farm.example.json to fleet/farm.local.json and fill it in)" >&2; exit 2; }
exec "$ctl" fleet monitor --farm-config "$cfg" "$@"
