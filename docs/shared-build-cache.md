# Using the shared build cache

A shared cache stores build results by content so that a second build of the same inputs, on any worker, is a download instead of a compile. In the unreleased 1.7 series the cache is a Bazel remote cache (HTTP, `bazel-remote`, with an S3 tier behind it); it is not remote execution: a worker still runs its own actions on a miss. The design and measurements are in [shared caches](roadmap/shared-caches.md) and [the world-build record](roadmap/farm-world-build-2026-12-23.md#the-shared-bazel-cache-is-s3-backed-2026-12-23-after-run-6).

## Prerequisites

- The URL of a cache, from your operator (`http://HOST:9200` in the example config; `cache_url` in your `fleet/farm.local.json`). The address is a per-run choice, so it is not in `.bazelrc`.
- The cache is plain HTTP and unauthenticated, for development on a trusted network only. Results in it are unsigned and are not release inputs.
- Only builds with the same inputs and ABI produce hits. Use `--config=freebsd-amd64` or `--config=freebsd-aarch64` so the two CPUs are kept apart.

## Read from the cache, and write to it

```sh
# read only (the default of --config=fleet)
bazel build --config=freebsd-amd64 --config=fleet --remote_cache=http://CACHE-HOST:9200 //:world
# also upload what this host built
bazel build --config=freebsd-amd64 --config=fleet --remote_cache=http://CACHE-HOST:9200 --remote_upload_local_results //:world
```

`--config=fleet` turns uploads off and sets a 30 s remote timeout (`.bazelrc`); `--remote_upload_local_results` is the explicit opt-in to write. `farmctl farm CONFIG run COMMIT --mode fill|topup|proof` drives this across workers: `fill` builds and uploads, ignoring cached results; `topup` also reads the cache and uploads only what is missing; `proof` builds on one worker with no uploads, where every action should be a hit.

A local disk cache works the same way: `--disk_cache=DIR`.

## Reaching the cache from a VM or another network

- A QEMU user-network VM sees its host as `10.0.2.2`. `farmctl cache relay DEST_HOST:PORT [LISTEN_PORT] [LISTEN_HOST]` runs a dumb TCP relay on the host; point the VM at `http://10.0.2.2:LISTEN_PORT`. A worker can have its own `cache_url` in the farm config.
- For a trial without a real server, `farmctl cache serve DIR PORT [HOST]` is a throwaway HTTP cache (`/ac/` and `/cas/`). It binds to 127.0.0.1 by default; use `0.0.0.0` only on a trusted network and stop it when the trial ends.

- A cloud worker cannot reach the LAN cache. `farmctl cache proxy UPSTREAM PORT [HOST]` is a read-only (GET/HEAD; writes answer 405) proxy of it, and `farmcache serve DIR PORT HOST --upstream URL --s3-bucket BUCKET` is a local-disk cache that reads through to the release cache and keeps a bucket behind it with the instance role's credentials. Layout, units, measurements and limits: [cloud cache](roadmap/cloud-cache.md).

## Troubleshooting

- **No hits**: the inputs differ (another commit, another ABI id, another `--action_env`), or you read without `--config=fleet`. Compare the Bazel summary line.
- **Timeouts**: the default remote timeout is 30 s. Check the relay and the cache's `/status`; the cache's disk and S3-tier use are shown on [the fleet page](fleet-ui-and-metrics.md).
- **Uploads fail with HTTP 500**: on the operator side, the cache process must run as the owner of its data directory (a past incident is recorded in the world-build record). Run as a non-owner and writes fail.
- **Nix packages**: `shared-caches.md` also describes a Nix binary cache and helper scripts `build/cache/bz`, `nix-push` and `nix-pull`; those paths are not present on `main` at the time of writing (unverified whether they moved), so this guide does not document them.
