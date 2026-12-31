# The fleet web page and farm metrics

The fleet page is a small service, `farmd-fleet`, that **subscribes** to the farm. Workers push their state as events ([the event stream](roadmap/farm-service.md#event-stream-get-v1events)); the service follows the dynamic registry, keeps a live model and serves it read-only. It does not poll workers (except a farmd that has no stream yet), read files or tunnel. Every farmd also exports Prometheus metrics, and a small scraper records them over time. This is the observability (o13y) side of [the farm](farm-usage.md); the principles are in [farm-service](roadmap/farm-service.md#design-principles).

## Prerequisites

- `farmd-fleet` (built from `//system/farmd-cpp:farmd-fleet`) or `farmctl`, and one or more reachable farmd nodes (see [the farm guide](farm-usage.md)).
- A registry file (`--registry FILE`, JSON or Lua; default `~/.config/farmctl/fleet.json`, which `farmctl fleet join`, `leave` and `discover` maintain). No farm config is read.
- `farmctl scrape` (part of `farmctl`; no other tool is needed).

## The fleet service (`farmd-fleet`)

`farmd-fleet` is a small service that **subscribes** to the farm instead of polling files. It follows the dynamic fleet registry (`~/.config/farmctl/fleet.json` or `--registry FILE`, JSON or Lua, re-read within seconds of a change: a worker that joins, leaves or moves to another endpoint appears, disappears or follows without a restart; the registry is the authority for the endpoints it lists) and the mesh membership (alive members the registry does not list are added, dead ones leave), opens `GET /v1/events` (Server-Sent Events, [the contract](roadmap/farm-service.md), section "Event stream") on every node and keeps an in-memory model of workers, tasks and builds. A node that disconnects is reconnected with backoff and replayed from the last sequence it applied (`after=SEQ`); a `stream.gap`, a restarted farmd (new `epoch`) or a reconnect takes a fresh snapshot (`/v1/status`, `/v1/tasks`). Whether a node has the stream is decided by its answer: a farmd that serves `events-sse` (see `GET /v1/capabilities`) answers `Accept: text/event-stream` with SSE; one that predates it answers plain JSON, is polled every `--poll` seconds and is marked `polling` on the page. There are no ssh tunnels and no file reads.

```sh
farmd-fleet --listen 127.0.0.1:8099                                  # registry ~/.config/farmctl/fleet.json
farmd-fleet --registry FILE --listen LAN-ADDRESS:8099 --mdns --name NAME
farmctl fleet service install-events FARMD-FLEET [REGISTRY] [--listen LAN-ADDRESS:8099] [-- --allow-publish]   # systemd user unit farmd-fleet.service, mDNS _farmd-fleet._tcp
```

Open <http://127.0.0.1:8099/>. The page is plain HTML, CSS and JS embedded in the binary (no CDN, no framework), light or dark, and works on a phone. It has three views and updates from the service's own SSE (`/events`):

- **Workers**: one card per node with its health (below), CPU, memory and disk I/O bars (1-minute mean, a marker for the peak now), running against the limit, backlog, admission (`accepting`, `busy`, `overloaded`, `full`, `draining`) and a sparkline; a running build summary underneath. A card opens the **worker page** (`#/worker/NAME`): the same card, a chart of the last samples (one per `node.status`, about 30 minutes), stream counters (events, reconnects, restarts seen, gaps, snapshots) and the node's tasks.
- **Tasks**: running, queued and recently finished tasks of every node (kind, redacted arguments, labels, error, duration or time waiting), with filters for state, worker, kind and a text search.
- **Builds**: a build is a first-class object (below) with per-ABI progress bars and its failed roots.

JSON for scripts: `/api/fleet`, `/api/worker/NAME` (adds `samples` and `tasks`), `/api/tasks?state=active|finished|queued|running|failed&worker=&kind=&label=K=V&build=&q=&limit=`, `/api/builds`, `/api/builds/NAME`, `/healthz`, `/.well-known/farmd-fleet`. `/events` is an SSE stream of `snapshot` messages (`{fleet, builds, tasks}`, at most one per second, a `: ping` every 15 s).

**Health of a worker row.** `connecting`: nothing heard yet. `live`: the event stream is up and news arrived within 15 s. `polling`: no stream (an older farmd, or the stream is down and the node still answers snapshots). `stale`: no news for 15 s or a request failed; the row keeps its last good data, dimmed, with `stale Ns`. `unreachable`: 3 failed requests and no success for 30 s; the row stays, with the last error and when it was last seen. One success clears it. The admission word is separate and means what it did on the old page: `overloaded` is a refusal (`accepting` = `reject`) that has lasted 60 s, `busy` is a 1-minute mean above 80%.

**Builds.** Tasks that carry the label `build=NAME` (optionally `abi=amd64|aarch64`, `root=//label`) are grouped into the build `NAME`: counts by state, per-ABI progress (the label's ABI, else the worker's), failed roots with their error. A driver that knows the total publishes progress to the service instead of leaving a snapshot file:

```sh
curl -X POST http://FLEET:8099/v1/builds/ports-2026-12-29 -d '{"state":"running","title":"ports run","abis":{"amd64":{"total":1200,"done":640,"running":24,"failed_count":3}},"failed":["//pkgs/x11/xterm"]}'
curl -X DELETE http://FLEET:8099/v1/builds/ports-2026-12-29
```

Body keys, all optional and merged into what was sent before: `state` (`running`, `done`, `failed`, `cancelled`), `title`, `abi` with `total`/`done`/`running`/`queued`/`failed_count` for a single ABI, or `abis` (an object of those counts per ABI), `failed` (up to 200 root labels, redacted), `started` (epoch seconds), `note`. Published numbers override what the tasks alone show; a build nobody updated for 24 hours is dropped. Publishing is **off** unless the service is started with `--allow-publish` (open, like a farm in open mode) or `--publish-token-file FILE` (bearer token); it only changes what the page shows.

**Exposure.** On a LAN the page is an unauthenticated, read-only view: anyone who can reach the port sees worker names, load and the task list (kinds, redacted arguments, labels). Bind it to one interface. `--controls` (drain and cancel buttons, `POST /api/action`) is refused unless the listener is loopback and `--controls-token-file FILE` (mode 0600) is given. The page does not terminate TLS. A node whose farmd needs a token uses the registry entry's `token_file`.

The service's own Prometheus text is at `/metrics`: `farmd_fleet_workers{health=}`, `farmd_fleet_tasks{state=}`, `farmd_fleet_builds`, counters for events, duplicate and malformed events, stream reconnects, resyncs, gaps and snapshots, `farmd_fleet_sse_clients`.

### The earlier page

`farmctl fleet monitor` and `fleet serve` (a page that polled every worker over ssh tunnels and read a farm config and progress snapshot files) are superseded by this service and are being removed; the per-farmd page `/ui` is unaffected. Its `--cache-url` panel (the shared Bazel cache's disk and S3-tier use) is not part of the service: the cache serves its own `/metrics` and `/status`.

## Metrics

Each farmd serves Prometheus text at `/v1/metrics`: per task kind run and wait histograms, finished counts by state, CPU seconds, what is running or waiting now and how old it is, lease/adoption/loss counters, and, with the mesh, member, job, replication and checkpoint series (names listed in [farm-mesh](roadmap/farm-mesh.md#observability-v1metrics)). Counters are per process and restart at zero.

```sh
curl http://127.0.0.1:LOCALPORT/v1/metrics | head
farmctl scrape --interval 30 OUTDIR http://127.0.0.1:17391 http://127.0.0.1:17392 -- http://CACHE-HOST:9200
```

The scraper appends one `# scrape EPOCH` line and the Prometheus text to `OUTDIR/NAME.prom` per source (NAME is the node name farmd reports; the cache is `cache.prom`). An unreachable source is recorded as `# scrape EPOCH unreachable`, which is itself data. A cache without Prometheus metrics is recorded from its `/status` JSON as `bazel_remote_status_*` gauges. `--count N` stops after N rounds. Whether a Prometheus server or dashboard is deployed in your farm is not documented in this repository.

## Troubleshooting

- A worker shows `polling`: its farmd has no event stream yet (it answers `/v1/events` with JSON); it is updated every `--poll` seconds. It becomes `live` after its farmd is updated; the service looks again every ten minutes.
- A worker shows `stale Ns` (dimmed): requests fail or it has said nothing for 15 s but it was fine within the last 30 s; it turns `unreachable` after 3 failed requests and 30 s. If it stays unreachable: farmd stopped or the host is off (`farmctl --endpoint URL status` shows which); a worker that is a mesh member but shows `dead` to its peers is probably advertising a NAT address (see [Adding a worker](roadmap/farm-service.md#adding-a-worker-direct-lan-access)).
- A worker is missing: it is not in the registry file and no reachable mesh member lists it as alive. Add it to the registry (the file is re-read within seconds) or check `farmctl fleet status --registry FILE`.
- `503` on `/events` from a node's farmd (too many streams): the service retries after 30 s.
- Secrets in job arguments are redacted only heuristically; keep them out of arguments.
