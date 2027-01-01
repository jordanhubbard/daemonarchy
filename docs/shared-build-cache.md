# Using the shared build cache

A shared cache stores build results by content, so a second build of the same inputs, on any worker, is a download instead of a compile. The cache is a Bazel remote cache (HTTP, `bazel-remote`, with an S3 tier behind it). It is not remote execution: a worker runs its own actions on a miss. The design is in [shared caches](roadmap/shared-caches.md), and the S3-backed cache is described in [the world-build record](roadmap/farm-world-build-2026-12-23.md#the-shared-bazel-cache-is-s3-backed-2026-12-23-after-run-6). The operator's view is in [Managing the build farm and its workers](handbook/farm.md#7-the-shared-build-cache).

## Prerequisites

- The URL of a cache, from your operator (`http://CACHE-HOST:9200` in the example config; `cache_url` in your `fleet/farm.local.json`). The address is a per-run choice, so it is not in `.bazelrc`.
- The cache is plain HTTP and unauthenticated. It is for use on a trusted network. Results in it are unsigned and are not release inputs.
- Only builds with the same inputs and ABI produce hits. Use `--config=freebsd-amd64` or `--config=freebsd-aarch64` so that the two CPUs stay apart.

## Read from the cache, and write to it

```sh
# read only (the default of --config=fleet)
bazel build --config=freebsd-amd64 --config=fleet --remote_cache=http://CACHE-HOST:9200 //:world
# also upload what this host built
bazel build --config=freebsd-amd64 --config=fleet --remote_cache=http://CACHE-HOST:9200 --remote_upload_local_results //:world
```

`--config=fleet` turns uploads off and sets a 30 s remote timeout (`.bazelrc`). `--remote_upload_local_results` is the explicit opt-in to write. `farmctl farm CONFIG run COMMIT --mode fill|topup|proof` drives this across the workers. `fill` builds and uploads, ignoring cached results. `topup` also reads the cache and uploads only what is missing. `proof` builds on one worker with no uploads, where every action should be a hit.

A local disk cache works the same way, with `--disk_cache=DIR`.

## Reaching the cache from a VM or another network

- A QEMU user-network VM sees its host as `10.0.2.2`. `farmctl cache relay DEST_HOST:PORT [LISTEN_PORT] [LISTEN_HOST]` runs a TCP relay on the host. Point the VM at `http://10.0.2.2:LISTEN_PORT`. A worker can have its own `cache_url` in the farm config.
- For a trial without a real server, `farmctl cache serve DIR PORT [HOST]` is a throwaway HTTP cache (`/ac/` and `/cas/`). It binds to 127.0.0.1 by default. Use `0.0.0.0` only on a trusted network, and stop it when the trial ends.
- A cloud worker that cannot reach the LAN cache uses `farmctl cache proxy UPSTREAM PORT [HOST]`, a read-only (GET and HEAD; writes answer 405) proxy of the cache. `farmcache serve DIR PORT HOST --upstream URL --s3-bucket BUCKET` runs a local-disk cache that reads through to the release cache and keeps a bucket behind it, using the instance role's credentials. The layout and limits are in [cloud cache](roadmap/cloud-cache.md).

## Troubleshooting

- **No hits**: the inputs differ (another commit, another ABI config, or another `--action_env`), or the build read without `--config=fleet`. Compare the Bazel summary line.
- **Timeouts**: the default remote timeout is 30 s. Check the relay and the cache's `/status`. The cache's disk and S3-tier use are shown on [the fleet page](fleet-ui-and-metrics.md).
- **Uploads fail with HTTP 500**: the cache process runs as a user that does not own its data directory. Run it as the owner of the directory.
