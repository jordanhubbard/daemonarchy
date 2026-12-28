# The fleet web page and farm metrics

One page shows the whole farm: every worker's load and every running or queued job. Every farmd also exports Prometheus metrics, and a small scraper records them over time. This is the observability (o13y) side of [the farm](farm-usage.md); details are in [farm-service](roadmap/farm-service.md#fleet-web-ui-as-a-lan-service) and [farm-mesh](roadmap/farm-mesh.md#observability-v1metrics).

## Prerequisites

- `farmctl` and one or more reachable farmd nodes (see [the farm guide](farm-usage.md)).
- A registry file (`--registry FILE`, JSON or Lua, or `~/.config/farmctl/fleet.json`) or a farm config as used by `farmctl farm`.
- `farmctl scrape` (part of `farmctl`; no other tool is needed).

## Open the page

```sh
farmctl fleet serve --registry FILE --listen 127.0.0.1:8099        # from a registry
farmctl fleet monitor --farm-config fleet/farm.local.json          # poll each worker at its farmd URL, then serve
farmctl fleet monitor --farm-config FILE --supervise --listen 0.0.0.0:8099 --mdns   # a long-running service
farmctl fleet monitor                                              # the one-command form (reads fleet/farm.local.json)
```

Then open <http://127.0.0.1:8099/>. `/` lists every worker (version, OS, CPU, memory and disk bars, running jobs against the limit, backlog, accepting or draining) and every job; `/worker/NAME` shows one worker. `/api/fleet` and `/api/fleet/worker/NAME` are the JSON behind it. Each farmd also serves its own page at `/ui`. `--cache-url URL` adds the shared Bazel cache's disk and S3-tier use; `monitor` reads `cache_url` from the farm config. A worker that is down stays in the list as unreachable (with a note, `--note NAME=TEXT`) and does not fail the page.

To run it as a systemd user service with mDNS announcement (`_farmd-fleet._tcp`): `farmctl fleet service install FARMCTL FARM-CONFIG [--listen LAN-ADDRESS:8099]` (and `uninstall`, `status`).

**Exposure.** On a LAN the page is an unauthenticated, read-only view: anyone who can reach the port sees worker names, load and the job list (kinds, redacted arguments, labels). Bind it to one interface. `--controls` (drain and cancel buttons) is refused unless the listener is loopback and `--controls-token-file FILE` is given. The page does not terminate TLS.

## Metrics

Each farmd serves Prometheus text at `/v1/metrics`: per task kind run and wait histograms, finished counts by state, CPU seconds, what is running or waiting now and how old it is, lease/adoption/loss counters, and, with the mesh, member, job, replication and checkpoint series (names listed in [farm-mesh](roadmap/farm-mesh.md#observability-v1metrics)). Counters are per process and restart at zero.

```sh
curl http://127.0.0.1:LOCALPORT/v1/metrics | head
farmctl scrape --interval 30 OUTDIR http://127.0.0.1:17391 http://127.0.0.1:17392 -- http://CACHE-HOST:9200
```

The scraper appends one `# scrape EPOCH` line and the Prometheus text to `OUTDIR/NAME.prom` per source (NAME is the node name farmd reports; the cache is `cache.prom`). An unreachable source is recorded as `# scrape EPOCH unreachable`, which is itself data. A cache without Prometheus metrics is recorded from its `/status` JSON as `bazel_remote_status_*` gauges. `--count N` stops after N rounds. Whether a Prometheus server or dashboard is deployed in your farm is not documented in this repository.

## What the page shows (and how tolerant it is)

The CPU, memory and disk bars chart the worker's **1-minute rolling mean** (`status.utilization.mean_1m`; an older farmd that does not report it is charted by its instantaneous value). A thin white marker on the bar is the peak *now*, and the tooltip gives both and the 5-minute mean. A compile burst therefore no longer paints a red bar.

The monitor is tolerant of delays. Each worker is polled with a 10 s timeout and retried once at once. A failed poll keeps the **last good data**, dimmed and marked `stale Ns`; the row is never blanked. A worker is shown `unreachable` only after **3 consecutive failed polls and more than 30 s without a success**; the next success clears it silently. A worker that has not answered yet is `connecting`. The JSON (`/api/fleet`) carries per worker `stale` (seconds, 0 when fresh), `stale_error`, `fail_polls`, `refusing_for` and `state`, and top-level `policy`.

States of the last column:

| State | Meaning |
| --- | --- |
| `accepting` | takes new work; the 1-minute mean of cpu, mem and disk I/O is at most 80% |
| `busy` (neutral colour) | still accepting, but that mean is above 80% |
| `overloaded (503)` | the worker has refused new work (`accepting` = `reject`) continuously for 60 s or more: sustained refusal, not merely high CPU. A shorter refusal shows `accepting` or `busy` with a dim `(refusing Ns)` |
| `full (429)` | the bounded backlog is full |
| `draining` | preparing for an update |
| `unreachable` | see above |

The farmd's own refusal uses the same idea: it decides on a rolling mean (`reject_window`, default 60 s) for cpu and disk I/O, so a short spike does not turn work away; see [farm-service.md](roadmap/farm-service.md#scheduler-and-back-pressure).

## Troubleshooting

- A worker shows `stale Ns` (dimmed): polls are failing or slow but it was fine within the last 30 s; it turns `unreachable` after 3 failed polls and 30 s. If it is unreachable: farmd stopped or the host is off (`farmctl --endpoint URL status` shows which); a worker that is a mesh member but shows `dead` to its peers is probably advertising a NAT address (see [Adding a worker](roadmap/farm-service.md#adding-a-worker-direct-lan-access)). The only tunnelled workers are unbridged VMs (loopback `farmd` URL plus `ssh` in the config); `--supervise` restarts such a tunnel after 10 s.
- `fleet monitor` says it needs `--farm-config`: pass the `farmctl farm` config.
- Port clash among fallback tunnels (unbridged VMs only): `--tunnel-base PORT` picks other local tunnel ports.
- Secrets in job arguments are redacted only heuristically; keep them out of arguments.
