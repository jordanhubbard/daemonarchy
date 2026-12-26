# Shard and build-product I/O audit: where a node is sent more than it needs (2026-12-25)

- **Status:** partial
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd)
- **Completion / archival evidence:** items 1, 2 and 6's streaming are fixed; the remaining work is listed under "Not done" below. See [source distribution](farm-source-distribution.md) for the wider scope.
- **Related:** [farm source distribution](farm-source-distribution.md), [source shards](../source-shards.md), [release builds](../release-builds.md), [farm mesh](farm-mesh.md), [shared caches](shared-caches.md)

The rule applied: network I/O is expensive, so a node should receive what a task it has been given needs, when it is given it, and the design should still let a driver fetch ahead for work that is queued. Everything below was measured read-only against the tree of `87998af1b6` (main on 2026-12-25) and with Bazel run locally on sparky; nothing was run on a worker, in farmd or in the release driver.

## Method

- **Shards**: `farmctl srcsync publish --store DIR` into a scratch directory gave the real shard list and compressed sizes (2,172 shards, 1,505,078,739 bytes compressed, 58.8 s on sparky at `nice 15`); `git ls-tree -r -l` gave the raw sizes (5,461 MB, 97% of it under `pkgs/`).
- **Working set per label**: for each of the 937 `upstream_build`, `daemonarchy_pkg` and `nix_pkg` labels of `//pkgs/...`, `bazel query 'deps(LABEL)' --output=package` (the packages of everything the label reaches, source files included), mapped to shards (`shard_of`), plus the five baseline shards below. For curl, `bazel cquery` under the Linux configuration returned the same main-repository packages as `query`.
- **Files actually read**: `bazel aquery 'deps(LABEL)'` input lists of the actions (source files only), summed from the checkout, for curl, glib20, python312 and nss.
- **Chunks**: the 937 labels cut into chunks (100 and 25 per chunk, in label order and in random order) and dealt round-robin to six workers. The real scheduler cuts READY nodes with shared dependents kept together, so locality is somewhere between the two orders.

## Findings, ranked by bytes

### 1. Every worker pulls the whole tree before any chunk (1.5 GB compressed, 5.5 GB unpacked, per worker)

`sync_one` -> `shard_sync` asks every worker's farmd to assemble all 2,172 shards. For the seven-worker farm that is **10.5 GB** moved per cold commit (store, then peers), **5.46 GB** written per fresh tree and about 12 GB of disk per worker with the shard cache and a second tree. Measured in the earlier record: 133 s from the store on a LAN worker, 175 s for a NAT'd arm64 VM, 247 to 278 s with three workers at once. A worker cannot start its first chunk until it is done.

What a chunk needs is small:

| | compressed shard bytes | of the tree |
|---|---|---|
| baseline (loose files, `build/`, `third_party/`, `tools/`) | 16.8 MB | 1.1% |
| one label, median | 18 MB | 1.2% |
| one label, mean / p90 / max | 89 / 225 / 661 MB | 5.9 / 15 / 44% |
| curl (30 shards) | 233 MB | 15.5% |
| glib20 (34 shards) | 275 MB | 18.3% |
| python312 (28 shards) | 252 MB | 16.8% |
| nss (7 shards) | 101 MB | 6.7% |
| a chunk of 100 labels, mean (label order / random) | 540 / 666 MB | 36 / 44% |
| a chunk of 25 labels, mean (label order / random) | 321 / 426 MB | 21 / 28% |
| a worker after taking its share of every chunk (6 workers, 100 per chunk) | 626 to 823 MB | 42 to 55% |

So on demand saves about **45 to 58% of the bytes per worker over a whole run** at 100 labels per chunk (3.8 to 4.9 GB instead of 9.0 GB for six workers), and, more important for the idle time, a worker can start after the 17 MB baseline plus its first chunk's shards (about 0.5 GB) instead of 1.5 GB. The saving grows with smaller chunks and with placement that keeps a chunk where its shards already are. **Fixed**: on demand is now the default of `farmctl build` (`"lazy": false` is the escape hatch), see "What changed" and "Follow-up: on demand by default, finer shards".

Verified on a real partial tree: the 30 shards the query names for curl (233,444,917 bytes fetched, 25 s from a local store) were assembled into a 1.1 GB tree, `bazel build --nobuild //pkgs/ftp/curl:curl` analysed 10,254 targets in it, and the `bazel aquery` input list of curl's actions (9,670 source files) was identical to the full tree's, with none missing.

### 2. Shards are coarser than what is read (two shards are 12% of the tree)

Shards are per component, but a component can be large and used in small part:

| shard | compressed | raw | read by curl's actions | needed by (of 937 labels) |
|---|---|---|---|---|
| `pkgs/kernel/core` | 129.6 MB | 510 MB | 5.5 MB (150 files) | 279 (30%) |
| `pkgs/toolchain/llvm-project` | 54.8 MB | 263 MB | 1.1 MB (224 files) | 273 (29%) |
| `pkgs/core/share` | 13.5 MB | 80 MB | 1 file | many |

Every C component pulls about 198 MB compressed (13% of the tree) to read under 10 MB. Lazy fetch cannot help here, because the unit is the shard. **Fixed** by manifest version 2, which cuts large components by subdirectory: `pkgs/kernel/core` is 93 shards (largest 5.6 MB) and `pkgs/toolchain/llvm-project` 44; curl's working set is 28.5 MB instead of 233.5 MB. Numbers, the choice of sizes and the compatibility rules are in [source shards](../source-shards.md#manifest-version-2-finer-shards).

### 3. The mesh holder list is re-sent whole on every change (about 148 KB per pull, N(N-1) pulls)

`Mesh::refresh_holdings` pulled `GET /v1/src/index` (every digest, 68 bytes each, 148 KB for 2,172 shards) from every peer whose generation moved, at most once per 3 s per peer. During a cold sync each node's cache grows continuously, so its generation moves every round. For seven nodes that is 42 pairs x 148 KB / 3 s = 2 MB/s of control traffic for the 130 to 280 s of a sync: **about 260 to 580 MB** on top of the 10.5 GB (a computed bound, not a capture; the farmd metrics did not count it). **Fixed**: `?since=GEN&inst=ID` returns only the shards added and removed since GEN (a few dozen bytes), and the puller applies it only against the same peer incarnation (`inst`) and the generation it holds; otherwise the full list. New metrics `farmd_src_index_deltas_total` and `farmd_src_index_bytes_total`.

### 4. The assemble request carries every shard with its URLs (about 1.2 KB x 2,172 = 2.6 MB per worker, stored with the job)

`with_urls` presigns the store URL and lists every static peer for every shard, for every worker, whether or not the worker will take the shard (about 400 bytes of presigned URL plus about 110 bytes per peer; an estimate from the URL formats, not a capture). farmd records the whole request in the job file and keeps 32 jobs. About 18 MB across seven workers per sync, plus the disk writes. **Fixed for the on-demand path**: an extend request names only the entries it needs and the commit's shard count (`total`), and `with_urls` takes an `only` set. The full-tree path is unchanged.

### 5. Bazel remote cache: uploads and top-level downloads

- Every chunk runs with `--remote_upload_local_results`. That is right for a node whose outputs a later chunk on another worker needs, and for the warm rebuild that makes a world build 9 to 13 minutes; it is not removable without data on which outputs are never read again. The cache holds 16.6 GiB in 1.59 million objects (about 11 KB each); every upload goes to bazel-remote and through to the S3 tier, so a build output is stored twice. The cache is small next to the trees (16.6 GiB against 10.5 GB per cold commit for seven workers), so it is not the first bottleneck. I could not measure per-chunk upload bytes without running builds on workers, which was out of bounds.
- Bazel's default `--remote_download_outputs=toplevel` downloads the outputs of every label a chunk names, even when the action was a cache hit (86 to 96% of actions in the recorded runs) and nobody reads the file on that worker. `--remote_download_minimal` avoids that and still fetches the inputs of any action that does run locally. **Not changed by default** (behaviour of every release build): `farm.chunk_flags` (a list in the farm config) now appends flags to every chunk's Bazel command, so the operator can try `--remote_download_minimal` or `--remote_cache_compression` on one run and compare the cache's metrics.
- The action inputs, as above: curl reads 77.6 MB of the 995 MB of shards it needs (7.8%), glib20 254 of 1,174 (22%), python312 136 of 1,056 (13%), nss 221 of 274 (81%). The first three are the coarse-shard problem of item 2.

### 6. Peers and NAT

NAT'd arm64 VMs cannot be mesh holders, so four VMs behind one host each pull 1.5 GB from the store instead of one pulling and three copying from it (the record's 175 s for yowza). A same-host holder (the host's own shard cache, reached on the VM bridge) is the fix; **not done**.

A peer serving a shard read the whole file into memory before it sent it (`Mesh::src_read`: up to 130 MB for `pkgs/kernel/core`, eight fetchers at once = about 1 GB peak on the holder), and a fetcher held the whole body, then the whole file, again to unpack it. **Fixed**: the holder streams the file (`Response::body_file`), the fetcher writes the body to a file while hashing it and unpacks from the file; no shard is held whole in farmd, and none is over 59 MB anyway.

### 7. Checkpoints / S3 sink: not a bottleneck

The sink stores job records of mesh jobs only (`Mesh::persist_locked`), and `farmctl build` chunks are plain farmd tasks, not mesh jobs, so a release build writes none. A mesh job's record is its spec (a script of about 5 KB for 100 labels) plus its attempts, written whole at each state change (about four writes, plus one DELETE of the superseded epoch each): under 100 KB per job, replicated to R peers. Nothing to change.

### 8. Smaller items

- The dispatcher publish does 2,172 existence checks and cuts only shards whose tree id it has not seen (6 s for a new commit in the record, 58.8 s cold here): fine.
- Shards are `gzip -6` already (27.6% of raw); a second compression layer on the wire gains nothing, and a different codec would change every digest.
- A worker that has a shard in its cache and no base tree re-extracts it (disk, not network); the cache check hashes each cached shard again (1.5 GB read, a few seconds): not network.
- The fallback path (`git archive` of the whole tree over ssh, 5.4 GB per worker) is used only when the shard path fails; unchanged.
- The query worker (one per run) needs the whole tree for `bazel query`; with `lazy` it is the only worker given everything before the run, and the package closures are cached next to the graph.

## What changed in this change

All in `system/farmd-cpp`; shard bytes and digests are unchanged.

- `srcsync.cpp`/`.hpp`: `FetchOptions::only` (assemble just those shards; the tree is partial, marked `.synced-partial`, and `.shards.json` lists what it has) and `FetchOptions::extend` (add the missing shards of `only` to the tree at `dest`, each by one rename, serialized by a lock file, `.synced` when complete); `shard_of_package`, `package_of_label`, `working_set`; `with_urls(..., only)`; `fetched_bytes` in the result. `POST /v1/srcsync/assemble` takes `only` and `extend`; `farmctl srcsync fetch` takes `--only` and `--extend`.
- `release_graph.cpp`: `package_closures` (per node, the packages of every target it reaches, from the raw query graph that was already being read) cached in `graph-*.tsv.pkgs`, computed only when `srcsync.lazy` is on.
- `farm_shards.cpp`, `farm_driver.hpp`: `LazyTrees` (baseline, `shards_for`, `ensure`, `prefetch`, `missing_bytes`; what each worker is known to hold, so nothing is sent twice) and `FarmConfig::lazy_shards` (`"srcsync": {"lazy": true, "lazy_base": [...]}`).
- `fanout.cpp`: when `lazy` and the run has a `closure_packages` hook: placement by fewest missing bytes, `ensure` before a chunk is placed, prefetch of the next two queued chunks when one is placed (one job in flight per worker, at most 512 MiB, not on a worker low on disk), and a chunk whose log says `no such package` is given the whole tree once. `has_tree` accepts `.synced-partial` only in lazy mode. `farm.chunk_flags`.
- `release_build.cpp`: about 25 lines: the closure hook from the graph, and the whole tree on every worker when there is no closure (`--resume`, `--no-graph`, `--graph-from`).
- `mesh.cpp`, `api.cpp`: the delta index.

Tests (run directly): `srcsync_test` 22 of 22, `mesh_test` 13 of 13, `farm_driver_test` 24 of 24, `fanout_test` 24 of 24, `release_build_test` 27 of 27.

## Not done, and why

1. ~~Version-2 manifest~~ done; see the follow-up below.
2. A host-local holder for NAT'd VMs (item 6).
3. ~~Streaming~~ done.
4. Which outputs are never consumed (item 5): needs per-chunk upload bytes from a real run; the graph (a node with no dependents) tells which, `--remote_upload_local_results` cannot be set per target, so it would take a separate `bazel build` for the leaves.
5. On demand has not been run on a FreeBSD worker or in a release by the author of this change (the release machinery was stopped): before the next release run one `farmctl build --only` on two workers and compare the report with a `"lazy": false` run.

## Follow-up: on demand by default, finer shards

- `farmctl build` gives workers a baseline tree and each chunk its shards unless `"srcsync": {"lazy": false}`. `farm sync` and `fanout` still give whole trees (no graph).
- The working set is by file, not by package: the graph query's source files and the `.bzl` files each BUILD loads (`buildfiles(...) --output=xml`). The package-level closure of the first change would have missed a `load()` of a `.bzl` in another package (`//pkgs/kernel/core/conf:kernel.bzl`: "is not a package" in a partial tree); the test is in `release_build_test`.
- Manifest version 2 (`kManifestVersion`), `SplitPlan` (32 MiB / 1 MiB raw), `ShardMap`, nested shards assembled file by file, `.nested/` lists. A tree from version 2 shards equals one from version 1 shards (`diff -r` over 336,872 files). One pitfall found while measuring: a piece cut from its own directory lost the `.gitattributes` of the directories above it (eol conversion changed some mesa `.csv` files); pieces are now cut from the component's tree with pathspecs.
- Measured on a random sample of 60 labels: median working set 19 -> 3 MB, mean 89 -> 24 MB, a chunk of about 90 labels 298 -> 134 MB (-55%), of about 45 labels 185 -> 62 MB (-66%).
- Prefetch: up to four queued chunks, in queue order, within 256 MiB per worker and 1 GiB in flight over the farm.
- The full holder index is sent packed.
- Verified: curl `bazel aquery` identical to the whole tree (4,901 actions, 9,670 source inputs); llvm headers and kernel headers `bazel query` closures identical in partial trees; manifests byte-for-byte equal from two fresh stores.
