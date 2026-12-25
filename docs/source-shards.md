# Source shards: distributing the tree to workers

Before a farm worker can build a commit it needs that commit's tree. Git is not required on the workers: the dispatcher cuts the commit into content-addressed shards, uploads the ones the object store lacks, and each worker pulls what it lacks (from its own cache, then peers, then the store), verifies every SHA-256 and assembles the tree. The design and measurements (whole monorepo, 2,142 shards, a new commit on a worker that already had the previous tree in about 6 s) are in [farm-source-distribution](roadmap/farm-source-distribution.md).

You normally do not run this by hand: `farmctl farm ... sync` and `farmctl fanout` do it. This guide is for operators and for debugging.

## What a shard is

One shard per component (`pkgs/<category>/<name>`), one per other top-level directory, one for loose files. A shard is a deterministic `git archive` (fixed mtime), gzipped with `gzip -n` and named by its SHA-256, so a commit that leaves a component alone shares its shard with the previous commit. The manifest of a commit lists `{path, sha256, size}`.

## Prerequisites

- Dispatcher: git, Python 3, a checkout containing the commit, and an S3-compatible store (bucket `farm-src` by default; endpoint, bucket and key files are options, with keys in `~/.config/farmd/farm-src-access-key` and `farm-src-secret-key`). Do not commit keys.
- Workers: `python3` and a writable `~/bz`. `srcsync.py` is copied to the worker for you.
- Optional peers: workers on the same LAN can serve their shard cache.

## Commands

```sh
python3 scripts/fleet/srcsync.py publish --commit REF [--store s3|DIR] [--endpoint URL] [--bucket B]   # dispatcher: upload missing shards, write the manifest
python3 scripts/fleet/srcsync.py fetch --dest TREE --cache DIR [--base TREE] [--jobs 8] [--mesh URL]  # worker: reads a manifest (with URLs) on stdin
python3 scripts/fleet/srcsync.py gc --farm-dir DIR --cache DIR [--keep 2] [--min-age 1800]            # worker: drop old trees and unused shards
farmctl farm FARM-CONFIG sync COMMIT                                                  # the normal entry point: publish, then sync every worker
```

`--store DIR` uses a directory instead of S3 (useful for a trial). Peers come from the farm mesh: set `mesh.src_dir` in a worker's farmd config to its shard cache (`~/bz/shards`) and farmd announces which shards it holds (gossip: a count and a generation; peers pull the digest list when the generation moves) and serves them at `GET /v1/src/<sha256>`. `fetch --mesh URL` (repeatable; `farmctl farm` passes the worker's own `mesh` endpoint and any `srcsync.mesh` endpoints) asks `POST /v1/mesh/src` which live members hold the shards it lacks and tries them first, then the static peers (`peer_url`, `srcsync_peers`), then the store. A peer that is away or slow costs a short timeout, never correctness, because the digest decides. The farmd metrics `farmd_src_shards`, `farmd_src_peer_shards` and `farmd_src_served_bytes_total` (at `/v1/metrics`) show it working. Enabling it on a worker is in [Operating the farm](farm-usage.md#operating-the-farm).

If the shard path is not configured or fails, `farmctl farm` falls back to a diff against the closest tree the worker has, then to the full archive. A worker keeps its two newest trees.

## Troubleshooting

- **"shard publish failed; using diffs and archives"**: the store is unreachable or keys are missing. Check the endpoint and key files.
- **Digest mismatch**: a peer or the store served wrong bytes; the worker rejects it and tries the next source.
- **"Disc quota exceeded" during sync**: the worker's disk is full of old trees; run `srcsync.py gc` there.
- **NAT'd workers** can fetch but cannot be peers: they can ask a mesh member (`--mesh`) who holds a shard, but other nodes cannot reach them.
