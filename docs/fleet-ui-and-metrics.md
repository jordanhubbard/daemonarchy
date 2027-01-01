# The fleet web page and farm metrics

The fleet page is a small service, `farmd-fleet`, that **subscribes** to the farm. Workers push their state as events ([the event stream](roadmap/farm-service.md#event-stream-get-v1events)). The service follows the dynamic registry, keeps a live model and serves it read-only. It does not poll workers (except a farmd without a stream), read files or tunnel. Every farmd also exports Prometheus metrics, and `farmctl scrape` records them over time. This is the observability side of [the farm](farm-usage.md). The principles are in [farm-service](roadmap/farm-service.md#design-principles).

## Prerequisites

- `farmd-fleet` (built from `//system/farmd-cpp:farmd-fleet`) or `farmctl`, and one or more reachable farmd nodes (see [the farm guide](farm-usage.md)).
- A registry file (`--registry FILE`, JSON or Lua; default `~/.config/farmctl/fleet.json`, which `farmctl fleet join`, `leave` and `discover` maintain). The service does not read a farm config.
- `farmctl scrape`, which is part of `farmctl`.

## The fleet service (`farmd-fleet`)

`farmd-fleet` follows the dynamic fleet registry, re-read within seconds of a change. A worker that joins, leaves or moves to another endpoint appears, disappears or follows, without a restart. The registry is the authority for the endpoints it lists. The service also follows mesh membership: alive members that the registry does not list are added, and dead ones leave. It opens `GET /v1/events` (Server-Sent Events, see the [event stream contract](roadmap/farm-service.md#event-stream-get-v1events)) on every node, and keeps an in-memory model of workers, tasks and builds. A node that disconnects is reconnected with backoff and replayed from the last sequence it applied (`after=SEQ`). A `stream.gap`, a restarted farmd (new `epoch`) or a reconnect takes a fresh snapshot (`/v1/status`, `/v1/tasks`). A farmd that serves `events-sse` (see `GET /v1/capabilities`) answers `Accept: text/event-stream` with SSE. An older farmd answers plain JSON, is polled every `--poll` seconds and is marked `polling` on the page. There are no ssh tunnels and no file reads.

```sh
farmd-fleet --listen 127.0.0.1:8099                                  # registry ~/.config/farmctl/fleet.json
farmd-fleet --registry FILE --listen LAN-ADDRESS:8099 --mdns --name NAME
farmctl fleet service install-events FARMD-FLEET [REGISTRY] [--listen LAN-ADDRESS:8099] [-- --allow-publish]   # systemd user unit farmd-fleet.service, mDNS _farmd-fleet._tcp
```

Open <http://127.0.0.1:8099/>. The page is plain HTML, CSS and JS embedded in the binary, with no CDN and no framework. It is light or dark, and works on a phone. It updates from the service's own SSE stream (`/events`) and has four views:

- **Workers**: one card per node with its health (below), CPU, memory and disk I/O bars (1-minute mean, with a marker for the peak), running against the limit, backlog, admission (`accepting`, `busy`, `overloaded`, `full`, `draining`) and a sparkline. A running build summary sits underneath. A card opens the **worker page** (`#/worker/NAME`): the same card, a chart of the last samples (one per `node.status`, about 30 minutes), stream counters (events, reconnects, restarts seen, gaps, snapshots) and the node's tasks.
- **Tasks**: running, queued and recently finished tasks of every node (kind, redacted arguments, labels, error, duration or time waiting), with filters for state, worker, kind and a text search.
- **Builds**: see [Builds](#builds).
- **Components**: what can be built and packaged (the same list as `farmctl list`). Select components and start a build on the farm (`farmctl build --farm`). The page follows the steps of each build.

JSON for scripts: `/api/fleet`, `/api/worker/NAME` (adds `samples` and `tasks`), `/api/tasks?state=active|finished|queued|running|failed&worker=&kind=&label=K=V&build=&q=&limit=`, `/api/builds`, `/api/builds/NAME`, `/api/components`, `/healthz` and `/.well-known/farmd-fleet`. `/events` is an SSE stream of `snapshot` messages (`{fleet, builds, tasks}`, at most one per second, with a `: ping` every 15 s).

**Health of a worker row.** `connecting`: nothing heard yet. `live`: the event stream is up and news arrived within 15 s. `polling`: no stream (an older farmd, or the stream is down and the node still answers snapshots). `stale`: no news for 15 s, or a request failed. The row keeps its last good data, dimmed, with `stale Ns`. `unreachable`: 3 failed requests and no success for 30 s. The row stays, with the last error and when the node was last seen. One success clears it. The admission word is separate. `overloaded` is a refusal (`accepting` = `reject`) that has lasted 60 s. `busy` is a 1-minute mean above 80%.

### Builds

A build is a first-class object on the page. Tasks that carry the label `build=NAME` (optionally `abi=amd64|aarch64`, `root=//label`) are grouped into the build `NAME`. The page shows counts by state, per-ABI progress (the label's ABI, else the worker's) and the failed roots with their error. A driver that knows the total publishes progress to the service:

```sh
curl -X POST http://FLEET:8099/v1/builds/ports-RUN -d '{"state":"running","title":"ports run","abis":{"amd64":{"total":1200,"done":640,"running":24,"failed_count":3}},"failed":["//pkgs/x11/xterm"]}'
curl -X DELETE http://FLEET:8099/v1/builds/ports-RUN
```

The body keys are all optional and are merged into what was sent before: `state` (`running`, `done`, `failed`, `cancelled`), `title`, `abi` with `total`, `done`, `running`, `queued` and `failed_count` for one ABI, or `abis` (those counts per ABI), `failed` (up to 200 root labels, redacted), `started` (epoch seconds) and `note`. Published numbers override what the tasks alone show. A build that nobody has updated for 24 hours is dropped. Publishing needs the service to be started with `--allow-publish` (open, like a farm in open mode) or `--publish-token-file FILE` (bearer token). It changes only what the page shows.

**Controls.** Each worker row offers drain and undrain, and each task can be cancelled. Starting a build is a control too. `--controls` enables these (`POST /api/action`, `POST /api/build`). It is refused unless the listener is loopback and `--controls-token-file FILE` (mode 0600) is given.

**Exposure.** On a LAN the page is an unauthenticated, read-only view. Anyone who can reach its port sees worker names, load and the task list (kinds, redacted arguments, labels). Bind it to one interface. The page does not terminate TLS. A node whose farmd needs a token uses the registry entry's `token_file`.

The service's own Prometheus text is at `/metrics`: `farmd_fleet_workers{health=}`, `farmd_fleet_tasks{state=}`, `farmd_fleet_builds`, counters for events, duplicate and malformed events, stream reconnects, resyncs, gaps and snapshots, and `farmd_fleet_sse_clients`. The per-farmd page is at `/ui` on each node.

## Metrics

Each farmd serves Prometheus text at `/v1/metrics`. It has per-task-kind run and wait histograms, finished counts by state, CPU seconds, what is running or waiting now and how old it is, and lease, adoption and loss counters. With the mesh it adds member, job, replication and checkpoint series (names in [farm-mesh](roadmap/farm-mesh.md#observability-v1metrics)). Counters are per process and restart at zero.

```sh
curl http://127.0.0.1:LOCALPORT/v1/metrics | head
farmctl scrape --interval 30 OUTDIR http://127.0.0.1:17391 http://127.0.0.1:17392 -- http://CACHE-HOST:9200
```

The scraper appends one `# scrape EPOCH` line and the Prometheus text to `OUTDIR/NAME.prom` for each source. NAME is the node name that farmd reports, and the cache is `cache.prom`. An unreachable source is recorded as `# scrape EPOCH unreachable`, which is itself data. A cache without Prometheus metrics is recorded from its `/status` JSON as `bazel_remote_status_*` gauges. `--count N` stops after N rounds. The cache serves its own `/metrics` and `/status`, and the shared cache's disk and S3-tier use appear there, not on the fleet page.

## Troubleshooting

- **A worker shows `polling`**: its farmd has no event stream yet, and answers `/v1/events` with JSON. The service polls it every `--poll` seconds. It becomes `live` once its farmd serves the stream.
- **A worker shows `stale Ns` (dimmed)**: requests fail, or it has said nothing for 15 s. It turns `unreachable` after 3 failed requests and 30 s. If it stays unreachable, farmd is stopped or the host is off. `farmctl --endpoint URL status` shows which. A mesh member that shows `dead` to its peers is probably advertising a NAT address (see [Adding a worker](roadmap/farm-service.md#adding-a-worker-direct-lan-access)).
- **A worker is missing**: it is not in the registry file, and no reachable mesh member lists it as alive. Add it to the registry (the file is re-read within seconds) or check `farmctl fleet status --registry FILE`.
- **`503` on `/events` from a node's farmd**: too many streams are open. The service retries after 30 s.
- **Secrets in job arguments** are redacted only heuristically. Keep them out of arguments.
