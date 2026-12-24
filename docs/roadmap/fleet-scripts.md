# Fleet scripts: what each one in scripts/fleet does (1.7)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals BUILD-002 and CACHE-001
- **Completion / archival evidence:** each script has a docstring and, where the table names one, a test in `scripts/fleet/`; the farm drivers are C++ in `farmctl` and are tested in `system/farmd-cpp` (`fanout_test`, `farm_driver_test`, `scrape_test`, `farm_env_test`). This page is an index read from those docstrings on 2026-12-24; it was not re-run script by script.
- **Related:** [farm service](farm-service.md), [build farm](build-farm.md), [farm submission and collection](farm-submission-collection.md), [farm source distribution](farm-source-distribution.md), [shared caches](shared-caches.md)

These scripts run on the controlling host, not in a product image. The ones still listed below are Python (standard library only) by the rule recorded in
[farm service](farm-service.md#the-fleet-scripts-are-python-operator-2026-12-23); `fleetlib.py` holds the shared ssh helpers. Host names, jump hosts and key paths
come from an untracked local config (examples in `fleet/farm.example.json`, `fleet/farmd-fleet.example.lua`), never from the repository.

| Script | What it does | Test |
|---|---|---|
| `farmctl farm` (was `farm.py`) | Static partition of the monorepo targets over workers sharing a Bazel cache: `sync`, `targets`, `plan`, `run` (`fill`, `topup`, `proof`; `--farmd-only` submits each share as a farmd task and reassigns a lost worker's share), `stop`. C++ in `system/farmd-cpp/farm_driver.cpp`; no longer a script. | `farm_driver_test`, `farm_env_test` |
| `farmctl fanout` (was `fanout.py`) | 1:n fan-out: cuts a target list into chunks, places each on the worker with the most room that is accepting, retries infrastructure deaths elsewhere, reports one result. See [submission and collection](farm-submission-collection.md). C++ in `system/farmd-cpp/fanout.cpp`. | `fanout_test` |
| `srcsync.py` | `publish`, `fetch`, `serve`: the tree as content-addressed shards from an S3 store or peers. See [source distribution](farm-source-distribution.md). | `srcsync_test.py` |
| `farmd-deploy.py` | Install or refresh farmd on one worker as the ssh user (no sudo), bound to `127.0.0.1:7391`; a running task survives the restart (`shutdown_tasks=keep`). | `fleet_scripts_test.py` (against a fake ssh) |
| `farmd-rc-install.py` | Make a deployed farmd start at boot through the rc.d script (needs `sudo -n`). | none found |
| `farmd-tune.py` | Change keys of a worker's farmd config in place (`--max-running`, `--per-cpu`, `--metrics`, `--start-settle`, `--backlog-ratio`) and restart it. | none found |
| `farmd-monitor.py` | One read-only web page for the whole farm over ssh tunnels (`--controls` adds drain and cancel); default `http://127.0.0.1:8099/`. | none found |
| `farmd-fleet-service-install.py` | Install, remove or report the fleet page as a persistent systemd user service (`farmctl fleet monitor --supervise`), announced over mDNS. | `fleet_scripts_test.py` (the unit text) |
| `farmctl scrape` (was `o13y-scrape.py`) | Append every worker's `/v1/metrics` and the shared cache's status to per-source `.prom` files every interval. C++ in `system/farmd-cpp/scrape.cpp`. | `scrape_test` |
| `safe-reboot.py` | Replaces a bare cron `reboot` on a coordinator host: defers while an agent session or a farm job is active, reboots anyway after `MAX_DEFER_MINUTES`. Cron entry: `etc/fleet-safe-reboot.cron`. | `safe_reboot_test.py` |
| `cache-relay.py` | TCP relay so FreeBSD VMs on QEMU user networking (host is `10.0.2.2`) reach the shared Bazel cache. A byte pipe: no caching, no authentication. | none found |
| `bazel-cache-server.py` | Throwaway unauthenticated HTTP Bazel cache (`/ac/<sha256>`, `/cas/<sha256>`) for trials. Not the shared cache, which is bazel-remote over an S3 bucket ([run record](farm-world-build-2026-12-23.md#the-shared-bazel-cache-is-s3-backed-2026-12-23-after-run-6)). | none found |
| `prototypes/` | The first chunk/collect/tally scripts that `farmctl fanout` replaced; not the product. | none |

## Open

- The scripts depend on an untracked config and on ssh to each worker; the replacement for that registry is `farmctl fleet join` and the mesh ([farm mesh](farm-mesh.md)), which the scripts do not use yet (unverified: check how `farmctl farm` loads its config).
- `farmd-deploy.py` and `farmd-rc-install.py` push a bundle by ssh; `farmctl update push` ([farm mesh](farm-mesh.md#rolling-updates-that-keep-a-build-running)) is the in-band path once a worker runs a farmd that has it.
