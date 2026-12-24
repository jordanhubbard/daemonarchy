# Fleet and farm scripts

Operator tooling for the 1.7 build farm. The farm itself is the C++ service `farmd` and its client `farmctl`
([system/farmd-cpp](../../system/farmd-cpp/README.md)); these scripts drive and maintain it. The farm operations (deploy, tune, rc-install, fleet page, cache relay, safe reboot) are `farmctl` subcommands in C++;
what remains below is Python (standard library only), being converted to `farmctl` as well. Hosts, jump hosts, users and keys
never live in the repository: they come from untracked local files made from the templates in [fleet/](../../fleet/README.md).

| Script | Purpose |
|---|---|
| `farm.py CONFIG sync\|targets\|plan\|run\|stop COMMIT` | The earlier static driver: partition the Bazel targets over workers sharing a cache; modes `fill`, `topup`, `proof`. |
| `fanout.py --config FARM.json --commit REF --targets FILE` | 1:n submit and collect: chunks a target list, places each chunk on the worker with most room, retries elsewhere, exits 0 only when every chunk built on every ABI. This is what `make buildworld` and all-ports builds map onto ([farm-submission-collection](../../docs/roadmap/farm-submission-collection.md)). |
| `srcsync.py publish\|fetch\|gc` | Distribute a commit to workers as content-addressed shards ([farm-source-distribution](../../docs/roadmap/farm-source-distribution.md)). |
| `o13y-scrape.py OUTDIR ENDPOINT...` | Append every farmd's `/v1/metrics`, and the shared cache's status, to per-source `.prom` files. |
| `etc/fleet-safe-reboot.cron` | Cron entry for `farmctl safe-reboot`. |
| `fleetlib.py` | Shared ssh helpers. `prototypes/` holds fanout experiments (`submit_chunks.py`, `collect.py`, `tally.py`, `errs.py`). |

## Now `farmctl` (C++, `system/farmd-cpp`)

| Was | Is |
|---|---|
| `farmd-deploy.py [--install-only] NODE MAXRUN BINDIR -- SSH...` | `farmctl fleet deploy [--install-only] [--etc DIR] NODE MAXRUN BINDIR -- SSH...` |
| `farmd-tune.py [flags] NODE -- SSH...` | `farmctl fleet tune [flags] NODE -- SSH...` (same flags) |
| `farmd-rc-install.py -- SSH...` | `farmctl fleet rc-install [--etc DIR] -- SSH...` |
| `farmd-monitor.py [--farm-config F] [--listen H:P] [--controls]` | `farmctl fleet monitor [--farm-config F] ...` (default `fleet/farm.local.json`) |
| `farmd-fleet-service-install.py install\|uninstall\|status ...` | `farmctl fleet service install\|uninstall\|status ...` |
| `cache-relay.py DEST:PORT [LPORT] [LHOST]` | `farmctl cache relay DEST:PORT [LPORT] [LHOST]` |
| `bazel-cache-server.py DIR PORT [HOST]` | `farmctl cache serve DIR PORT [HOST]` |
| `safe-reboot.py [--check\|--dry-run]` | `farmctl safe-reboot [--check\|--dry-run]` |

Tests: `system/farmd-cpp/{fleet_ops,safe_reboot,cache_tools}_test.cpp` (`bazel test //system/farmd-cpp:fleet_ops_test` and so on).
`fleetlib.py` stays while `farm.py`, `fanout.py` and `o13y-scrape.py` import it; whoever converts the last of them deletes it.

Run any remaining script with `--help` or read its header for exact arguments. Larger picture: [build farm](../../docs/roadmap/build-farm.md),
[farm service](../../docs/roadmap/farm-service.md), [farm world build](../../docs/roadmap/farm-world-build-2026-12-23.md).

## Test

The remaining Python tests are not wired into Bazel; run them directly:

    for t in scripts/fleet/*_test.py; do python3 "$t"; done

`tests/farm.py` and `tests/fleet-config.py` are Bazel targets (`bazel test //tests:farm_py //tests:fleet_config_py`).
