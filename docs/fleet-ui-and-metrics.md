# The fleet web page and farm metrics

One page shows the whole farm: every worker's load and every running or queued job. Every farmd also exports Prometheus metrics, and a small scraper records them over time. This is the observability (o13y) side of [the farm](farm-usage.md); details are in [farm-service](roadmap/farm-service.md#fleet-web-ui-as-a-lan-service) and [farm-mesh](roadmap/farm-mesh.md#observability-v1metrics).

## Prerequisites

- `farmctl` and one or more reachable farmd nodes (see [the farm guide](farm-usage.md)).
- A registry file (`--registry FILE`, JSON or Lua, or `~/.config/farmctl/fleet.json`) or a farm config as used by `farm.py`.
- Python 3 for `scripts/fleet/o13y-scrape.py` (standard library only).

## Open the page

```sh
farmctl fleet serve --registry FILE --listen 127.0.0.1:8099        # from a registry
farmctl fleet monitor --farm-config fleet/farm.local.json          # open ssh tunnels to each worker, then serve
farmctl fleet monitor --farm-config FILE --supervise --listen 0.0.0.0:8099 --mdns   # a long-running service
scripts/fleet/farmd-monitor.py                                     # the one-command wrapper (reads fleet/farm.local.json)
```

Then open <http://127.0.0.1:8099/>. `/` lists every worker (version, OS, CPU, memory and disk bars, running jobs against the limit, backlog, accepting or draining) and every job; `/worker/NAME` shows one worker. `/api/fleet` and `/api/fleet/worker/NAME` are the JSON behind it. Each farmd also serves its own page at `/ui`. `--cache-url URL` adds the shared Bazel cache's disk and S3-tier use; `monitor` reads `cache_url` from the farm config. A worker that is down stays in the list as unreachable (with a note, `--note NAME=TEXT`) and does not fail the page.

To run it as a systemd user service with mDNS announcement (`_farmd-fleet._tcp`): `scripts/fleet/farmd-fleet-service-install.py install FARMCTL FARM-CONFIG [--listen LAN-ADDRESS:8099]` (and `uninstall`).

**Exposure.** On a LAN the page is an unauthenticated, read-only view: anyone who can reach the port sees worker names, load and the job list (kinds, redacted arguments, labels). Bind it to one interface or keep it behind an ssh tunnel. `--controls` (drain and cancel buttons) is refused unless the listener is loopback and `--controls-token-file FILE` is given. The page does not terminate TLS.

## Metrics

Each farmd serves Prometheus text at `/v1/metrics`: per task kind run and wait histograms, finished counts by state, CPU seconds, what is running or waiting now and how old it is, lease/adoption/loss counters, and, with the mesh, member, job, replication and checkpoint series (names listed in [farm-mesh](roadmap/farm-mesh.md#observability-v1metrics)). Counters are per process and restart at zero.

```sh
curl http://127.0.0.1:LOCALPORT/v1/metrics | head
python3 scripts/fleet/o13y-scrape.py --interval 30 OUTDIR http://127.0.0.1:17391 http://127.0.0.1:17392 -- http://CACHE-HOST:9200
```

The scraper appends one `# scrape EPOCH` line and the Prometheus text to `OUTDIR/NAME.prom` per source (NAME is the node name farmd reports; the cache is `cache.prom`). An unreachable source is recorded as `# scrape EPOCH unreachable`, which is itself data. A cache without Prometheus metrics is recorded from its `/status` JSON as `bazel_remote_status_*` gauges. `--count N` stops after N rounds. Whether a Prometheus server or dashboard is deployed in your farm is not documented in this repository.

## Troubleshooting

- A worker shows unreachable: its tunnel is down or farmd stopped. `farmctl --endpoint URL status` shows which; `--supervise` restarts a dead tunnel after 10 s.
- `fleet monitor` says it needs `--farm-config`: pass the `farm.py` config.
- Port clash: `--tunnel-base PORT` picks other local tunnel ports.
- Secrets in job arguments are redacted only heuristically; keep them out of arguments.
