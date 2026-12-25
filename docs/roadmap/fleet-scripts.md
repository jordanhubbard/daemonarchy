# Fleet scripts: what each one in scripts/fleet does (1.7)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goals BUILD-002 and CACHE-001
- **Completion / archival evidence:** each remaining script has a docstring and, where the table names one, a test in `scripts/fleet/`; the `farmctl` operations, including the farm drivers (`farm`, `fanout`, `scrape`), have the C++ tests named in the table. This page is an index read from those docstrings on 2026-12-24; it was not re-run script by script.
- **Related:** [farm service](farm-service.md), [build farm](build-farm.md), [farm submission and collection](farm-submission-collection.md), [farm source distribution](farm-source-distribution.md), [shared caches](shared-caches.md)

These scripts run on the controlling host, not in a product image. The farm operations are `farmctl` subcommands in C++ (operator, 2026-12-24: Python is not a base build-time or runtime requirement; the Python deploy, tune, rc-install, monitor, service-install, safe-reboot, cache-relay and bazel-cache-server scripts were removed). What remains here is Python (standard library only) and is being converted the same way; `fleetlib.py` was removed when nothing imported it. Host names, jump hosts and key paths
come from an untracked local config (examples in `fleet/farm.example.json`, `fleet/farmd-fleet.example.lua`), never from the repository.

| Script | What it does | Test |
|---|---|---|
| `farmctl farm` (was `farm.py`) | Static partition of the monorepo targets over workers sharing a Bazel cache: `sync`, `targets`, `plan`, `run` (`fill`, `topup`, `proof`; `--farmd-only` submits each share as a farmd task and reassigns a lost worker's share), `stop`. C++ in `system/farmd-cpp/farm_driver.cpp`; no longer a script. | `farm_driver_test`, `farm_env_test` |
| `farmctl fanout` (was `fanout.py`) | 1:n fan-out: cuts a target list into chunks, places each on the worker with the most room that is accepting, retries infrastructure deaths elsewhere, reports one result. See [submission and collection](farm-submission-collection.md). C++ in `system/farmd-cpp/fanout.cpp`. | `fanout_test` |
| `farmctl srcsync publish\|fetch\|gc` and `farmd` `/v1/srcsync/*` (was `srcsync.py`, removed) | The tree as content-addressed shards from an S3 store or peers. See [source distribution](farm-source-distribution.md). | `system/farmd-cpp/srcsync_test.cpp` |
| `farmctl fleet deploy [--install-only] NODE MAXRUN BINDIR -- SSH...` (was `farmd-deploy.py`, removed) | Install or refresh farmd on one worker as the ssh user (no sudo), bound to `127.0.0.1:7391`; a running task survives the restart (`shutdown_tasks=keep`). | `system/farmd-cpp/fleet_ops_test.cpp` (fake ssh) |
| `farmctl fleet rc-install -- SSH...` (was `farmd-rc-install.py`, removed) | Make a deployed farmd start at boot through the rc.d script (needs `sudo -n`). | `system/farmd-cpp/fleet_ops_test.cpp` (refusal without sudo) |
| `farmctl fleet tune [--max-running N \| --per-cpu K] [--metrics ..] [--start-settle S] [--backlog-ratio R] [--mesh-src-dir DIR] [--no-restart] NODE -- SSH...` (was `farmd-tune.py`, removed) | Change keys of a worker's farmd config in place (`--max-running`, `--per-cpu`, `--metrics`, `--start-settle`, `--backlog-ratio`) and restart it. | `system/farmd-cpp/fleet_ops_test.cpp` (edit in place, nested keys) |
| `farmctl fleet monitor` (was `farmd-monitor.py`, removed) | One read-only web page for the whole farm over ssh tunnels (`--controls` adds drain and cancel); default `http://127.0.0.1:8099/`. | `system/farmd-cpp/monitor_test.cpp` |
| `farmctl fleet service install\|uninstall\|status` (was `farmd-fleet-service-install.py`, removed) | Install, remove or report the fleet page as a persistent systemd user service (`farmctl fleet monitor --supervise`), announced over mDNS. | `system/farmd-cpp/fleet_ops_test.cpp` (the unit text) |
| `farmctl scrape` (was `o13y-scrape.py`, removed) | Append every worker's `/v1/metrics` and the shared cache's status to per-source `.prom` files every interval. C++ in `system/farmd-cpp/scrape.cpp`. | `scrape_test` |
| `farmctl safe-reboot [--check\|--dry-run]` (was `safe-reboot.py`, removed) | Replaces a bare cron `reboot` on a coordinator host: defers while an agent session or a farm job is active, reboots anyway after `MAX_DEFER_MINUTES`. Cron entry: `etc/fleet-safe-reboot.cron`. | `system/farmd-cpp/safe_reboot_test.cpp` |
| `farmctl cache relay DEST:PORT [LPORT] [LHOST]` (was `cache-relay.py`, removed) | TCP relay so FreeBSD VMs on QEMU user networking (host is `10.0.2.2`) reach the shared Bazel cache. A byte pipe: no caching, no authentication. | `system/farmd-cpp/cache_tools_test.cpp` |
| `farmctl cache serve DIR PORT [HOST]` (was `bazel-cache-server.py`, removed) | Throwaway unauthenticated HTTP Bazel cache (`/ac/<sha256>`, `/cas/<sha256>`) for trials. Not the shared cache, which is bazel-remote over an S3 bucket ([run record](farm-world-build-2026-12-23.md#the-shared-bazel-cache-is-s3-backed-2026-12-23-after-run-6)). | `system/farmd-cpp/cache_tools_test.cpp` |
| `prototypes/` | The first chunk/collect/tally scripts that `farmctl fanout` replaced; not the product. | none |

## Open

- The scripts depend on an untracked config and on ssh to each worker; the replacement for that registry is `farmctl fleet join` and the mesh ([farm mesh](farm-mesh.md)), which the scripts do not use yet (unverified: check how `farmctl farm` loads its config).
- `farmctl fleet deploy` and `fleet rc-install` push a bundle by ssh; `farmctl update push` ([farm mesh](farm-mesh.md#rolling-updates-that-keep-a-build-running)) is the in-band path once a worker runs a farmd that has it.
