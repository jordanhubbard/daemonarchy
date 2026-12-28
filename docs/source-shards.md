# Source shards: distributing the tree to workers

Before a farm worker can build a commit it needs that commit's tree. Git is not required on the workers: the dispatcher cuts the commit into content-addressed shards, uploads the ones the object store lacks, and each worker pulls what it lacks (from its own cache, then peers, then the store), verifies every SHA-256 and assembles the tree. The design and measurements (whole monorepo, 2,142 shards, a new commit on a worker that already had the previous tree in about 6 s) are in [farm-source-distribution](roadmap/farm-source-distribution.md).

You normally do not run this by hand: `farmctl farm ... sync` and `farmctl fanout` do it. This guide is for operators and for debugging.

## What a shard is

One shard per component (`pkgs/<category>/<name>`), one per other top-level directory, one for the loose files of the root (`.`) and one for those of `pkgs/` (`pkgs/.`). A component that is large is cut further, by subdirectory (manifest version 2, below). A shard is a deterministic `git archive` (fixed mtime), gzipped (level 6, no name or time in the header) and named by its SHA-256, so a commit that leaves a directory alone shares its shard with the previous commit. The manifest of a commit lists `{path, sha256, size}` per shard, and `"nested": true` on a shard whose directory holds the directory of another shard.

### Manifest version 2: finer shards

A component whose files add up to more than 32 MiB (uncompressed) is cut: its own files (the files of its directory and of every subdirectory too small to have a shard) are one shard, and each subdirectory of 1 MiB or more is a shard of its own, cut again the same way when it is itself above 32 MiB. `pkgs/kernel/core` (130 MB compressed) becomes 93 shards, the largest 5.6 MB at the time of writing; `pkgs/toolchain/llvm-project` (55 MB) becomes 44. The rule is a pure function of the file list and the two sizes (`split` in the manifest records them), so the same commit always gives byte-for-byte the same manifest and the same digests, on any host. A shard is the part of the component's `git archive` below its directory minus the directories of the shards nested in it, cut from the component's tree so that the `.gitattributes` files above the piece (eol conversion, `export-ignore`) apply to it as they would to the whole component: a tree assembled from version 2 shards is identical, file for file, to one from version 1 shards (checked on the whole monorepo).

Why these sizes, measured on 2,172 version 1 shards of `b54ed61f80` against 2,579 version 2 ones (scratch store, `farmctl srcsync publish`; nothing was published to `farm-src`):

| | version 1 | version 2 |
|---|---|---|
| shards | 2,172 | 2,579 (+407) |
| compressed bytes of all shards | 1,505,141,133 | 1,505,201,741 (+0.004%: gzip of the pieces costs nothing) |
| manifest | 263 KB | 320 KB (+22%) |
| largest shard | 129.6 MB | 59.0 MB (a directory of test data; 7 shards are over 16 MB, all data directories no build reads) |
| shards over 8 MB | 29 | 26 |
| digests that survive from version 1 | | 2,139 of 2,579; 33 version 1 shards are gone (the large components) |

A working set is now computed from the files a build reads, not the packages it touches (the graph query lists source files, and the `.bzl` files each BUILD file loads, which `deps()` does not). What a node needs to build, from `bazel query` on the same tree (compressed shard bytes, with the baseline):

| label | version 1 | version 2 |
|---|---|---|
| `//pkgs/ftp/curl:curl` | 30 shards, 233.5 MB | 35 shards, 28.5 MB (-88%) |
| `//pkgs/devel/glib20:glib20` | 34 shards, 275.4 MB | 61 shards, 69.6 MB (-75%) |
| `//pkgs/lang/python312:python312` | 28 shards, 252.4 MB | 48 shards, 46.5 MB (-82%) |
| `//pkgs/security/nss:nss` | 7 shards, 101.4 MB | 43 shards, 86.1 MB (-15%: nss reads most of itself) |
| `//pkgs/toolchain/clang:clang_hdrs` (llvm) | 7 shards, 71.6 MB | 40 shards, 40.7 MB (-43%) |
| kernel headers (`stand_hdrs`, `bhyve_hdrs`, `sound_hdrs`) | 6 shards, 146.4 MB | 18 shards, 20.7 MB (-86%) |

Over a random sample of 60 of the 937 package labels (each label's own query, `farmctl srcsync shards` on both manifests): a label's working set has a median of 19 MB in version 1 and 3 MB in version 2, a mean of 89 and 24 MB, a 90th percentile of 281 and 87 MB; a chunk of about 90 labels (the union of 6 random ones, 200 draws) needs 298 MB on average in version 1 and 134 MB in version 2 (-55%), a chunk of about 45 needs 185 and 62 MB (-66%). Version 1 here is the package-granular closure the first change measured; version 2 adds the files and the loaded `.bzl` files, which is why a few labels (nss) gain less.

The cost of a shard is a request (a few ms on the LAN, once per shard, 8 at a time), a file in the cache, an entry (about 125 bytes) in the manifest and the mesh index, and 70 bytes of gossip when a node gains it. The saving is the bytes a shard holds that nobody reads. Below about 1 MiB raw (250 KB gzipped) the per-shard costs are as large as the bytes saved, and above about 32 MiB raw a typical read wastes more than the request costs; between 8 and 64 MiB the working sets above differ by under 5%, 4 MiB raw adds 1,000 more shards for under 10% fewer bytes, so 32 / 1 MiB is the point where the curve is flat. A farm can change it (`"srcsync": {"split": {"max_raw_mib": 32, "min_raw_mib": 1}}`, or `"split": false` for version 1 shards, `--no-split` on the command line): digests then change for the components affected, never correctness.

A worker reads versions 1 and 2 (`check_manifest`); a farmd that does not know a manifest's version refuses it with "update farmd on this node first". A farmd from before version 2 does not look at the version and would mis-assemble a nested shard: update the workers first (`farmctl fleet update`, one at a time), or publish with `"split": false` while they are old. A shard whose directory holds the directory of another shard owns its files one by one: the names are in `<tree>/.nested/<shard>.txt`, a changed one is replaced file by file (its BUILD files last) and the shards inside its directory are never touched.

## Prerequisites

- Dispatcher: git, `farmctl`, a checkout containing the commit, and an S3-compatible store (bucket `farm-src` by default; endpoint, bucket and key files are options, with keys in `~/.config/farmd/farm-src-access-key` and `farm-src-secret-key`). Do not commit keys. Nothing else: no Python.
- Workers: a `farmd` of version `1.7.4` or later (it has the `srcsync` feature in `GET /v1/capabilities`), reachable through the worker's `farmd` endpoint in the farm config, and a writable `~/bz`. The worker does the fetching, the checking and the unpacking itself, in `farmd`; it needs no `python3`, `tar`, `gzip` or `git`, and nothing is copied to it.
- Optional peers: workers on the same LAN can serve their shard cache.

## Commands

```sh
farmctl srcsync publish --commit REF [--store s3|DIR] [--endpoint URL] [--bucket B] [--gzip-os N] [--no-split] [--split-max-mib N] [--split-min-mib N]   # dispatcher: upload missing shards, write the manifest
farmctl srcsync fetch --dest TREE --cache DIR [--base TREE] [--jobs 8] [--mesh URL]                # reads a manifest (with URLs) on stdin, assembles TREE here
farmctl srcsync shards --manifest FILE [--loads FILE] < labels   # which shards (and how many bytes) a build of those labels needs
farmctl srcsync gc --farm-dir DIR --cache DIR [--keep 2] [--min-age 1800]                           # drop old trees and unused shards here
farmctl farm sync COMMIT --config FARM.json                                                          # the normal entry point: publish, then sync every worker
```

`farmctl srcsync fetch` and `gc` do on the machine they run on what `farmd` does for a worker: `farmctl farm sync` publishes, then asks each worker's own `farmd` to assemble the tree (`POST /v1/srcsync/assemble {manifest, tree, base, cache, mesh}`, answered at once with a job; `GET /v1/srcsync/jobs/<id>` reports it) after a `POST /v1/srcsync/gc {farm_dir, cache, keep}`. `farmd` asks its own mesh holder table first, so a worker in the mesh needs no extra endpoint. `gc` keeps the two newest trees, every tree a running or queued task of that `farmd` names as a path component in any argument (`cd $HOME/bz/farm/<tree> && bazel ...` in one script argument counts, in any spelling of the home directory; a build's workspace is never pulled from under it), every tree newer than `--min-age` seconds (default 1800), the shards those trees use, and any shard younger than `--min-age` seconds (a fetch in flight).

The tree a sync writes is the one `git archive` writes, plus three markers that the farm drivers rely on: `.synced` (written last; `has_tree` reads it), `.shards.json` (`{path: sha256}` of the shards the tree was assembled from, which the next sync and `gc` read) and `.loose-*.txt` (the files of the loose-file shards, so a changed one is replaced file by file). A job is recorded under the node's state directory (`srcsync/<id>.json`, with a log of where it has got to) and kept after it ends, so a failed one stays queryable with its error. If farmd restarts while one runs, the new farmd runs it again under the same id; the cache keeps what was fetched, so it goes on. A job found running after a crash (not after an orderly shutdown) is run again once; if farmd dies under it a second time it is marked failed (`crashed during assemble (2 restarts)`), so a job cannot crash-loop the node. Files carried over from the base tree are hard links, and a changed file is replaced, never written into, so the base tree stays as it was.

The shard bytes are the ones `srcsync.py` cut, so shards already in a store stay valid. The one thing that varies is the OS byte of the gzip header, which is part of a shard's digest: Python 3.13 and later write 255 (the default here), Python 3.12 and `gzip -n` write 3. A farm whose store holds shards cut with 3 sets `"srcsync": {"gzip_os": 3}` in its config (or `--gzip-os 3`) to find them again; a wrong guess costs one re-upload, never correctness.

`--store DIR` uses a directory instead of S3 (useful for a trial). Peers come from the farm mesh: set `mesh.src_dir` in a worker's farmd config to its shard cache (`~/bz/shards`) and farmd announces which shards it holds (gossip: a count and a generation; peers pull the digest list when the generation moves) and serves them at `GET /v1/src/<sha256>`. `fetch --mesh URL` (repeatable; `farmctl farm` passes the worker's own `mesh` endpoint and any `srcsync.mesh` endpoints, and a `farmd` also uses its own table) asks `POST /v1/mesh/src` which live members hold the shards it lacks and tries them first, then the static peers (`peer_url`, `srcsync_peers`), then the store. A peer that is away or slow costs a short timeout, never correctness, because the digest decides. The farmd metrics `farmd_src_shards`, `farmd_src_peer_shards` and `farmd_src_served_bytes_total` (at `/v1/metrics`) show it working. Enabling it on a worker is in [Operating the farm](farm-usage.md#operating-the-farm).

If the shard path is not configured or fails, `farmctl farm` falls back to a diff against the closest tree the worker has, then to the full archive. That includes a worker whose `farmd` is older than version `1.7.4` and answers 404 to `/v1/srcsync/assemble`: update its `farmd` first (`farmctl fleet update`, one worker at a time) and the shard path takes over on its own. A worker keeps its two newest trees.

## On-demand trees (the default of `farmctl build`)

A build does not pull the whole tree (2,579 shards, 1.5 GB compressed, 5.4 GB unpacked) to every worker before any chunk, although a chunk reads a few percent of it (see [the shard I/O audit](roadmap/shard-io-audit-2026-12-25.md)). `farmctl build` works like this unless the farm config's `srcsync` section says `"lazy": false` (the escape hatch: every worker then gets the whole tree first, as before; `farm sync` and `fanout`, which have no dependency graph, always do):

- **A worker is first given a baseline**: the loose-file shards, `build/`, `third_party/` and `tools/` (17 MB compressed), plus any shard named in `srcsync.lazy_base`. The tree is *partial*: it carries `.synced-partial` instead of `.synced` and its `.shards.json` lists only the shards it has, so nothing that wants a whole tree takes it for one (a later full sync uses it as a base and fetches only what it lacks).
- **A chunk brings its shards**: the dependency query that already runs once per commit also records, per node, the shards of everything the node reads (`graph-*.tsv.shards-<hash>` next to the graph file; the hash is of the manifest's shard paths, so another plan has its own file). A node's shards are those of the BUILD file of every package it reaches, of every source file it reads (the query lists them, and `glob()` results are source files too), and of the `.bzl` files those packages load (`buildfiles()`, which `deps()` does not include). Before a chunk is placed on a worker, the driver asks that worker's farmd to extend its tree with the shards of the chunk's closure (`POST /v1/srcsync/assemble` with `only` and `extend`; one job, only what is missing, from the mesh holders first, then the store). A shard becomes visible by one rename, and a nested one file by file with its BUILD files last, so a build that starts meanwhile never sees half a package; extensions of one tree take turns (a lock file next to it).
- **Placement and prefetch**: among workers with room, the one missing the fewest bytes of the chunk's shards goes first (in 256 MiB steps, then by room). When a chunk is placed, what the next four queued chunks of its ABI need is fetched in the background, in queue order, as long as what the worker still lacks stays within 256 MiB compressed (the first chunk that does not fit stops it: a chunk further back is less likely to run on this worker, so it is the first left out), one job in flight per worker, never on a worker that is short of disk, and nothing starts while prefetches in flight on all workers carry 1 GiB or more. `LazyTrees::prefetch_bytes` and `inflight_cap` are the limits.

Safety nets, in order: a label the query did not know, a run with `--resume`, `--no-graph` or `--graph-from`, or a query worker (it is given the whole tree, because the query reads every package) fall back to the whole tree; a shard the graph names that the commit does not have is ignored (the build then finds out); and a chunk whose log says `no such package`, `BUILD file not found`, `missing input file` or `not declared in package` (a glob that did not see a file) is given the whole tree and built again, once. `farmctl srcsync fetch --only SHARD... [--extend]` does the same by hand, and `farmctl srcsync shards --manifest FILE [--loads FILE] < labels` prints what a build of the labels would be given, with the bytes: the labels are those of `bazel query 'deps(L)' --output=label`, the loads those of `bazel query 'buildfiles(deps(L))' --output=xml` reduced to `B <BUILD label>` and `L <loaded label>` lines (what the release query prints).

Checked on the monorepo with `bazel aquery` and `bazel query`: the working set of `//pkgs/ftp/curl:curl` (35 shards, 28.5 MB, a 169 MB partial tree) gives the same 4,901 actions and the same 9,670 source inputs as the whole tree; the label closure of the llvm headers (5,204 labels) and of the kernel headers (426) is the same in the partial tree as in the whole one. The compile actions of FreeBSD targets cannot be analysed on a Linux host (the sysroot repository runs FreeBSD tools), so those two were compared by `query`.

The mesh holder list is also cheaper: a peer asked for `GET /v1/src/index?since=GEN&inst=ID` answers with the shards added and removed since GEN (a few dozen bytes) instead of the whole list (175 KB for 2,579 shards); `inst` changes when the peer restarts, which forces a full list, and a full list is sent packed (`&packed=1`: the digests as one string, 64 bytes each instead of 68 in a JSON array). `farmd_src_index_deltas_total` and `farmd_src_index_bytes_total` show it.

Shards are streamed everywhere in farmd: a mesh holder sends the file in 64 KiB pieces (`Response::body_file`: it no longer reads a shard of 100 MB into memory, once per fetcher), a worker downloads into a file while hashing (`http_request` with a body sink, `Sha256`), and unpacks from the file in pieces. A farmd holds no shard whole. (`farmctl srcsync publish` still holds one shard at a time to upload it; none is over 60 MB.)

`farm.chunk_flags` (farm config, a list) adds Bazel flags to every chunk of `fanout` and `build`, for example `--remote_download_minimal`, which keeps a chunk from downloading its own build outputs to a worker where nobody reads them.

## Troubleshooting

- **"shard publish failed; using diffs and archives"**: the store is unreachable or keys are missing. Check the endpoint and key files.
- **Digest mismatch**: a peer or the store served wrong bytes; the worker rejects it and tries the next source.
- **"Disc quota exceeded" during sync**: the worker's disk is full of old trees; run `farmctl srcsync gc --farm-dir ~/bz/farm --cache ~/bz/shards` there (the next sync does it too).
- **NAT'd workers** can fetch but cannot be peers: they can ask a mesh member (`mesh`) who holds a shard, but other nodes cannot reach them.
