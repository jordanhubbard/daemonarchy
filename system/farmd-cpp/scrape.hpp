// SPDX-License-Identifier: BSD-2-Clause
// `farmctl scrape`: append every farmd worker's /v1/metrics, and the shared cache's, to per-source files, every INTERVAL seconds
// (was scripts/fleet/o13y-scrape.py).
//
//   farmctl scrape [--interval S] [--count N] OUTDIR ENDPOINT... [-- CACHE-URL]
//
// ENDPOINT is http://host:port of a farmd (an ssh tunnel end is fine). Each source gets OUTDIR/NAME.prom, where NAME is the node name farmd reports
// (the cache: OUTDIR/cache.prom). A scrape is the Prometheus text preceded by one "# scrape EPOCH" line, so a file is easy to cut by time. An
// unreachable source is recorded as "# scrape EPOCH unreachable", which is itself data. A cache without Prometheus metrics (bazel-remote without
// --enable_endpoint_metrics) is recorded from its /status JSON as gauges named bazel_remote_status_*. --count N stops after N rounds (tests);
// the default runs until it is killed. INTERVAL defaults to $INTERVAL or 30.
#pragma once
#include <string>
#include <vector>

namespace farmd {

int scrape_main(const std::vector<std::string>& args);

// The pieces, for the tests.
std::string scrape_node_name(const std::string& endpoint);                                 // the node name farmd reports, "unknown" when it does not say
bool scrape_status_gauges(const std::string& json_body, std::string* out);                 // bazel-remote's /status as gauges; false when it is not JSON
bool scrape_cache_text(const std::string& url, std::string* out);                          // false when the cache gives neither metrics nor status

}  // namespace farmd
