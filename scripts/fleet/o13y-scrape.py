#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Append every farmd worker's /v1/metrics, and the shared cache's, to per-source files, every INTERVAL seconds.

    o13y-scrape.py [--interval S] [--count N] OUTDIR ENDPOINT... [-- CACHE-URL]

ENDPOINT is http://host:port of a farmd (an ssh tunnel end is fine). Each source gets OUTDIR/NAME.prom, where NAME is the node name farmd reports
(the cache: OUTDIR/cache.prom). A scrape is the Prometheus text preceded by one "# scrape EPOCH" line, so a file is easy to cut by time. An
unreachable source is recorded as "# scrape EPOCH unreachable", which is itself data. A cache without Prometheus metrics (bazel-remote without
--enable_endpoint_metrics) is recorded from its /status JSON as gauges named bazel_remote_status_*. --count N stops after N rounds (tests);
the default runs until it is killed. Standard library only.
"""
import argparse
import json
import os
import sys
import time
import urllib.request


def get(url, timeout=8):
    try:
        with urllib.request.urlopen(url, timeout=timeout) as r:
            return r.read().decode("utf-8", "replace")
    except Exception:
        return None


def node_name(endpoint):
    body = get(endpoint + "/v1/capabilities", 5)
    try:
        return json.loads(body).get("node") or "unknown"
    except Exception:
        return "unknown"


def status_gauges(body):
    """bazel-remote's /status JSON as Prometheus gauges: the numeric top-level fields."""
    try:
        j = json.loads(body)
    except Exception:
        return None
    return "\n".join("bazel_remote_status_%s %s" % (k, v) for k, v in j.items() if isinstance(v, (int, float)) and not isinstance(v, bool))


def cache_text(url):
    body = get(url + "/metrics")
    if body and body.lstrip().startswith("# TYPE") or (body and "\n# TYPE" in body):
        return body
    body = get(url + "/status")
    return status_gauges(body) if body else None


def append(path, now, body):
    with open(path, "a", encoding="utf-8") as f:
        if body is None:
            f.write("# scrape %d unreachable\n" % now)
        else:
            f.write("# scrape %d\n%s\n" % (now, body.rstrip("\n")))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--interval", type=float, default=float(os.environ.get("INTERVAL", "30")))
    ap.add_argument("--count", type=int, default=0)
    ap.add_argument("outdir")
    ap.add_argument("rest", nargs="*")
    argv = list(sys.argv[1:] if argv is None else argv)
    cache = None
    if "--" in argv:                      # argparse would swallow the separator, so split before it sees the arguments
        i = argv.index("--")
        argv, tail = argv[:i], argv[i + 1:]
        cache = tail[0] if tail else None
    a = ap.parse_args(argv)
    eps = list(a.rest)
    os.makedirs(a.outdir, exist_ok=True)
    names = [(node_name(e), e) for e in eps]
    n = 0
    while True:
        now = int(time.time())
        for name, e in names:
            body = get(e + "/v1/metrics")
            append(os.path.join(a.outdir, name + ".prom"), now, body if body else None)
        if cache:
            append(os.path.join(a.outdir, "cache.prom"), now, cache_text(cache))
        n += 1
        if a.count and n >= a.count:
            return 0
        time.sleep(a.interval)


if __name__ == "__main__":
    sys.exit(main())
