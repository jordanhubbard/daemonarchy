# Fleet and farm scripts

Operator tooling for the 1.7 build farm. The farm itself is the C++ service `farmd` and its client `farmctl`
([system/farmd-cpp](../../system/farmd-cpp/README.md)); these scripts drive and maintain it. Python is acceptable here
(fleet and build tooling, not shipped); all of them use only the standard library. Hosts, jump hosts, users and keys
never live in the repository: they come from untracked local files made from the templates in [fleet/](../../fleet/README.md).

| Script | Purpose |
|---|---|
| `srcsync.py publish\|fetch\|gc` | Distribute a commit to workers as content-addressed shards ([farm-source-distribution](../../docs/roadmap/farm-source-distribution.md)). |
| `farmd-deploy.py`, `farmd-tune.py` | Install or refresh farmd on a worker over ssh; change its limits (`--per-cpu`, `--max-running`) and restart it. |
| `farmd-rc-install.py`, `farmd-fleet-service-install.py` | Make a deployed farmd start at boot through its rc.d script; install the fleet web UI as a persistent systemd user service on this host. |
| `farmd-monitor.py` | One web page for the whole farm over ssh tunnels (`farmctl fleet monitor` is the C++ equivalent). |
| `cache-relay.py`, `bazel-cache-server.py` | A TCP relay so a worker's VMs reach the shared cache; a throwaway HTTP cache for trials. The shared caches are bazel-remote and MinIO ([shared-caches](../../docs/roadmap/shared-caches.md)). |
| `safe-reboot.py`, `etc/fleet-safe-reboot.cron` | Reboot a coordinator host only when no agent session or farm job would be killed. |
| `fleetlib.py` | Shared ssh helpers (used by the deploy, tune and rc-install scripts). `prototypes/` holds the fanout experiments (`submit_chunks.py`, `collect.py`, `tally.py`, `errs.py`). |

The build farm drivers are no longer scripts: `farm.py`, `fanout.py` and `o13y-scrape.py` are now `farmctl farm sync|targets|plan|run|stop`, `farmctl fanout` and `farmctl scrape` (C++, [system/farmd-cpp](../../system/farmd-cpp/README.md); usage in [docs/farm-usage.md](../../docs/farm-usage.md)), tested by `fanout_test`, `farm_driver_test`, `scrape_test` and `farm_env_test`. The one Python they still call is `srcsync.py`, through the marked adapter `system/farmd-cpp/srcsync_adapter.cpp`, until srcsync is converted.

Run any script with `--help` or read its header for exact arguments. Larger picture: [build farm](../../docs/roadmap/build-farm.md),
[farm service](../../docs/roadmap/farm-service.md), [farm world build](../../docs/roadmap/farm-world-build-2026-12-23.md).

## Test

These tests are plain Python and are not wired into Bazel; run them directly:

    for t in scripts/fleet/*_test.py; do python3 "$t"; done

`tests/fleet-config.py` is a Bazel target (`bazel test //tests:fleet_config_py`); the farm driver tests are C++ (`bazel test //system/farmd-cpp:fanout_test //system/farmd-cpp:farm_driver_test //system/farmd-cpp:scrape_test`).
