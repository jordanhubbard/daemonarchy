# fleet/

Templates and the worker profile for the build farm. Nothing here names a real host, address, user or key; the operator
copies a template to an untracked `*.local.*` file and fills it in. Never commit the filled-in copy.

| File | Purpose |
|---|---|
| `config.json` | Worker profile (`daemonarchy-fleet-config@1`): the packages and system links a FreeBSD build worker needs. Read by the `fleet-workers` skill and checked by `tests/fleet-config.py`. |
| `farm.example.json` | Template for `fleet/farm.local.json`, read by `scripts/fleet/farm.py`, `fanout.py` and `farmctl fleet monitor`: `cache_url`, `farmctl`, `workdir`, `out_root` and per-worker `abi`, `cpus`, `jobs`, optional `farmd` endpoint and `ssh` invocation. |
| `farm.costs.json` | Relative cost by Bazel label prefix (for example the LLVM libraries); `farm.py` reads it by default (`--costs`) to balance the partition. This one is tracked: it names no hosts. |
| `farmd-fleet.example.lua` | Template for `fleet/farmd-fleet.local.lua`, the farmd fleet registry used by `farmctl fleet ...`. |

See [scripts/fleet](../scripts/fleet/README.md) for the tools that read these and [farm-service](../docs/roadmap/farm-service.md)
for the agent quick start.
