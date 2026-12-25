# Source shards: distributing the tree to workers

Before a farm worker can build a commit it needs that commit's tree. Git is not required on the workers: the dispatcher cuts the commit into content-addressed shards, uploads the ones the object store lacks, and each worker pulls what it lacks (from its own cache, then peers, then the store), verifies every SHA-256 and assembles the tree. The design and measurements (whole monorepo, 2,142 shards, a new commit on a worker that already had the previous tree in about 6 s) are in [farm-source-distribution](roadmap/farm-source-distribution.md).

You normally do not run this by hand: `farmctl farm ... sync` and `farmctl fanout` do it. This guide is for operators and for debugging.

## What a shard is

One shard per component (`pkgs/<category>/<name>`), one per other top-level directory, one for loose files. A shard is a deterministic `git archive` (fixed mtime), gzipped (level 6, no name or time in the header) and named by its SHA-256, so a commit that leaves a component alone shares its shard with the previous commit. The manifest of a commit lists `{path, sha256, size}`.

## Prerequisites

- Dispatcher: git, `farmctl`, a checkout containing the commit, and an S3-compatible store (bucket `farm-src` by default; endpoint, bucket and key files are options, with keys in `~/.config/farmd/farm-src-access-key` and `farm-src-secret-key`). Do not commit keys. Nothing else: no Python.
- Workers: a `farmd` of 1.7.4 or later (it has the `srcsync` feature in `GET /v1/capabilities`), reachable through the worker's `farmd` endpoint in the farm config, and a writable `~/bz`. The worker does the fetching, the checking and the unpacking itself, in `farmd`; it needs no `python3`, `tar`, `gzip` or `git`, and nothing is copied to it.
- Optional peers: workers on the same LAN can serve their shard cache.

## Commands

```sh
farmctl srcsync publish --commit REF [--store s3|DIR] [--endpoint URL] [--bucket B] [--gzip-os N]   # dispatcher: upload missing shards, write the manifest
farmctl srcsync fetch --dest TREE --cache DIR [--base TREE] [--jobs 8] [--mesh URL]                # reads a manifest (with URLs) on stdin, assembles TREE here
farmctl srcsync gc --farm-dir DIR --cache DIR [--keep 2] [--min-age 1800]                           # drop old trees and unused shards here
farmctl farm sync COMMIT --config FARM.json                                                          # the normal entry point: publish, then sync every worker
```

`farmctl srcsync fetch` and `gc` do on the machine they run on what `farmd` does for a worker: `farmctl farm sync` publishes, then asks each worker's own `farmd` to assemble the tree (`POST /v1/srcsync/assemble {manifest, tree, base, cache, mesh}`, answered at once with a job; `GET /v1/srcsync/jobs/<id>` reports it) after a `POST /v1/srcsync/gc {farm_dir, cache, keep}`. `farmd` asks its own mesh holder table first, so a worker in the mesh needs no extra endpoint. `gc` keeps the two newest trees, every tree a running or queued task of that `farmd` names as a path component in any argument (`cd $HOME/bz/farm/<tree> && bazel ...` in one script argument counts, in any spelling of the home directory; a build's workspace is never pulled from under it), every tree newer than `--min-age` seconds (default 1800), the shards those trees use, and any shard younger than `--min-age` seconds (a fetch in flight).

The tree a sync writes is the one `git archive` writes, plus three markers that the farm drivers rely on: `.synced` (written last; `has_tree` reads it), `.shards.json` (`{path: sha256}` of the shards the tree was assembled from, which the next sync and `gc` read) and `.loose-*.txt` (the files of the loose-file shards, so a changed one is replaced file by file). A job is recorded under the node's state directory (`srcsync/<id>.json`, with a log of where it has got to) and kept after it ends, so a failed one stays queryable with its error. If farmd restarts while one runs, the new farmd runs it again under the same id; the cache keeps what was fetched, so it goes on. A job found running after a crash (not after an orderly shutdown) is run again once; if farmd dies under it a second time it is marked failed (`crashed during assemble (2 restarts)`), so a job cannot crash-loop the node. Files carried over from the base tree are hard links, and a changed file is replaced, never written into, so the base tree stays as it was.

The shard bytes are the ones `srcsync.py` cut, so shards already in a store stay valid. The one thing that varies is the OS byte of the gzip header, which is part of a shard's digest: Python 3.13 and later write 255 (the default here), Python 3.12 and `gzip -n` write 3. A farm whose store holds shards cut with 3 sets `"srcsync": {"gzip_os": 3}` in its config (or `--gzip-os 3`) to find them again; a wrong guess costs one re-upload, never correctness.

`--store DIR` uses a directory instead of S3 (useful for a trial). Peers come from the farm mesh: set `mesh.src_dir` in a worker's farmd config to its shard cache (`~/bz/shards`) and farmd announces which shards it holds (gossip: a count and a generation; peers pull the digest list when the generation moves) and serves them at `GET /v1/src/<sha256>`. `fetch --mesh URL` (repeatable; `farmctl farm` passes the worker's own `mesh` endpoint and any `srcsync.mesh` endpoints, and a `farmd` also uses its own table) asks `POST /v1/mesh/src` which live members hold the shards it lacks and tries them first, then the static peers (`peer_url`, `srcsync_peers`), then the store. A peer that is away or slow costs a short timeout, never correctness, because the digest decides. The farmd metrics `farmd_src_shards`, `farmd_src_peer_shards` and `farmd_src_served_bytes_total` (at `/v1/metrics`) show it working. Enabling it on a worker is in [Operating the farm](farm-usage.md#operating-the-farm).

If the shard path is not configured or fails, `farmctl farm` falls back to a diff against the closest tree the worker has, then to the full archive. That includes a worker whose `farmd` is older than 1.7.4 and answers 404 to `/v1/srcsync/assemble`: update its `farmd` first (`farmctl fleet update`, one worker at a time) and the shard path takes over on its own. A worker keeps its two newest trees.

## On-demand trees (`"srcsync": {"lazy": true}`)

By default every worker pulls the whole tree (2,172 shards, 1.5 GB compressed, 5.4 GB unpacked) before any chunk, although a chunk reads a few percent of it (a median label needs 17 MB of shards, a 100-label chunk about 420 MB; see [the shard I/O audit](roadmap/shard-io-audit-2026-12-25.md)). With `lazy` set in the farm config's `srcsync` section, `farmctl build` changes three things (nothing changes without it):

- **A worker is first given a baseline**: the loose-file shards, `build/`, `third_party/` and `tools/` (17 MB compressed), plus any shard named in `srcsync.lazy_base`. The tree is *partial*: it carries `.synced-partial` instead of `.synced` and its `.shards.json` lists only the shards it has, so nothing that wants a whole tree takes it for one (a later full sync uses it as a base and fetches only what it lacks).
- **A chunk brings its shards**: the dependency query that already runs once per commit also records, per node, the packages of everything the node reaches (`graph-*.tsv.pkgs` next to the graph file). Before a chunk is placed on a worker, the driver asks that worker's farmd to extend its tree with the shards of the chunk's packages (`POST /v1/srcsync/assemble` with `only` and `extend`; one job, only what is missing, from the mesh holders first, then the store). Each shard becomes visible by one rename, so a build that starts meanwhile never sees half a package; extensions of one tree take turns (a lock file next to it).
- **Placement and prefetch**: among workers with room, the one missing the fewest bytes of the chunk's shards goes first (in 256 MiB steps, then by room), and when a chunk is placed the shards of the next two queued chunks are fetched in the background (one job in flight per worker, at most 512 MiB, never on a worker that is short of disk).

Safety nets: a label the query did not know, a run with `--resume`, `--no-graph` or `--graph-from`, or a query worker (it is given the whole tree, because the query reads every package) fall back to the whole tree, and a chunk whose log says `no such package` or `BUILD file not found` is given the whole tree and built again, once. `farmctl srcsync fetch --only SHARD... [--extend]` does the same by hand. The shard bytes and digests are unchanged.

The mesh holder list is also cheaper: a peer asked for `GET /v1/src/index?since=GEN&inst=ID` answers with the shards added and removed since GEN (a few dozen bytes) instead of the whole list (148 KB for 2,172 shards); `inst` changes when the peer restarts, which forces a full list. `farmd_src_index_deltas_total` and `farmd_src_index_bytes_total` show it.

`farm.chunk_flags` (farm config, a list) adds Bazel flags to every chunk of `fanout` and `build`, for example `--remote_download_minimal`, which keeps a chunk from downloading its own build outputs to a worker where nobody reads them.

## Troubleshooting

- **"shard publish failed; using diffs and archives"**: the store is unreachable or keys are missing. Check the endpoint and key files.
- **Digest mismatch**: a peer or the store served wrong bytes; the worker rejects it and tries the next source.
- **"Disc quota exceeded" during sync**: the worker's disk is full of old trees; run `farmctl srcsync gc --farm-dir ~/bz/farm --cache ~/bz/shards` there (the next sync does it too).
- **NAT'd workers** can fetch but cannot be peers: they can ask a mesh member (`mesh`) who holds a shard, but other nodes cannot reach them.
