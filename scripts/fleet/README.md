# Fleet and farm scripts

Operator tooling for the 1.7 build farm. The farm itself is the C++ service `farmd` and its client `farmctl`
([system/farmd-cpp](../../system/farmd-cpp/README.md)); these scripts drive and maintain it. Python is acceptable here
(fleet and build tooling, not shipped); all of them use only the standard library. Hosts, jump hosts, users and keys
never live in the repository: they come from untracked local files made from the templates in [fleet/](../../fleet/README.md).

| Script | Purpose |
|---|---|
| `farm.py CONFIG sync\|targets\|plan\|run\|stop COMMIT` | The earlier static driver: partition the Bazel targets over workers sharing a cache; modes `fill`, `topup`, `proof`. |
| `fanout.py --config FARM.json --commit REF --targets FILE` | 1:n submit and collect: chunks a target list, places each chunk on the worker with most room, retries elsewhere, exits 0 only when every chunk built on every ABI. This is what `make buildworld` and all-ports builds map onto ([farm-submission-collection](../../docs/roadmap/farm-submission-collection.md)). |
| `srcsync.py publish\|fetch\|serve` | Distribute a commit to workers as content-addressed shards ([farm-source-distribution](../../docs/roadmap/farm-source-distribution.md)). |
| `farmd-deploy.py`, `farmd-tune.py` | Install or refresh farmd on a worker over ssh; change its limits (`--per-cpu`, `--max-running`) and restart it. |
| `farmd-rc-install.py`, `farmd-fleet-service-install.py` | Make a deployed farmd start at boot through its rc.d script; install the fleet web UI as a persistent systemd user service on this host. |
| `farmd-monitor.py` | One web page for the whole farm over ssh tunnels (`farmctl fleet monitor` is the C++ equivalent). |
| `o13y-scrape.py OUTDIR ENDPOINT...` | Append every farmd's `/v1/metrics`, and the shared cache's status, to per-source `.prom` files. |
| `cache-relay.py`, `bazel-cache-server.py` | A TCP relay so a worker's VMs reach the shared cache; a throwaway HTTP cache for trials. The shared caches are bazel-remote and MinIO ([shared-caches](../../docs/roadmap/shared-caches.md)). |
| `safe-reboot.py`, `etc/fleet-safe-reboot.cron` | Reboot a coordinator host only when no agent session or farm job would be killed. |
| `fleetlib.py` | Shared ssh helpers. `prototypes/` holds fanout experiments (`submit_chunks.py`, `collect.py`, `tally.py`, `errs.py`). |

Run any script with `--help` or read its header for exact arguments. Larger picture: [build farm](../../docs/roadmap/build-farm.md),
[farm service](../../docs/roadmap/farm-service.md), [farm world build](../../docs/roadmap/farm-world-build-2026-12-23.md).

## Test

These tests are plain Python and are not wired into Bazel; run them directly:

    for t in scripts/fleet/*_test.py; do python3 "$t"; done

`tests/farm.py` and `tests/fleet-config.py` are Bazel targets (`bazel test //tests:farm_py //tests:fleet_config_py`).
