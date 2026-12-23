#!/bin/sh
# Append every farmd worker's /v1/metrics, and the shared cache's, to per-source files, every INTERVAL seconds.
#
#   o13y-scrape.sh OUTDIR ENDPOINT... [-- CACHE-URL]      ENDPOINT is http://host:port of a farmd (an ssh tunnel end is fine)
#
# Each source gets OUTDIR/NAME.prom, where NAME is the node name farmd reports (cache: OUTDIR/cache.prom). A scrape is the
# Prometheus text preceded by one "# scrape EPOCH" line, so a file is easy to cut by time. An unreachable source is
# recorded as "# scrape EPOCH unreachable", which is itself data. Stop it by its process id. INTERVAL defaults to 30.
set -u
out=$1; shift
eps=""; cache=""
while [ $# -gt 0 ]; do
    if [ "$1" = "--" ]; then cache=${2:-}; break; fi
    eps="$eps $1"; shift
done
mkdir -p "$out"
interval=${INTERVAL:-30}
names=""
for e in $eps; do
    n=$(curl -s -m 5 "$e/v1/capabilities" | sed -n 's/.*"node":"\([^"]*\)".*/\1/p')
    names="$names ${n:-unknown}=$e"
done
while :; do
    now=$(date +%s)
    for pair in $names; do
        n=${pair%%=*}; e=${pair#*=}
        if body=$(curl -s -m 8 "$e/v1/metrics") && [ -n "$body" ]; then
            { echo "# scrape $now"; echo "$body"; } >>"$out/$n.prom"
        else
            echo "# scrape $now unreachable" >>"$out/$n.prom"
        fi
    done
    if [ -n "$cache" ]; then
        if body=$(curl -s -m 8 "$cache/metrics") && [ -n "$body" ] && echo "$body" | grep -q '^# TYPE'; then
            { echo "# scrape $now"; echo "$body"; } >>"$out/cache.prom"
        elif body=$(curl -s -m 8 "$cache/status") && [ -n "$body" ]; then
            # a bazel-remote without --enable_endpoint_metrics: its /status JSON (size, files, uncompressed size) as gauges
            { echo "# scrape $now"; echo "$body" | tr -d ' \n' | sed 's/[{}"]//g' | tr ',' '\n' | sed -n 's/^\([A-Za-z]*\):\([0-9]*\)$/bazel_remote_status_\1 \2/p'; } >>"$out/cache.prom"
        else
            echo "# scrape $now unreachable" >>"$out/cache.prom"
        fi
    fi
    sleep "$interval"
done
