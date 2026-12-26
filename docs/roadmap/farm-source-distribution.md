# Farm source distribution: content-addressed shards, any source, no git on the workers (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** `system/farmd-cpp/srcsync_test.cpp` (`bazel test //system/farmd-cpp:srcsync_test`; ported from the removed `scripts/fleet/srcsync_test.py`) and the `farm_driver_test` sync cases; measured numbers are in the run record ([farm-world-build-2026-12-23.md](farm-world-build-2026-12-23.md))
- **Related:** [farm submission and collection](farm-submission-collection.md), [farm mesh](farm-mesh.md)

## The problem

Every worker needs the source tree of the commit it builds. The first design sent `git archive` of the whole tree to each worker over ssh: 5.4 GB per worker, for every commit,
through jump hosts. It took over an hour for five workers while the farm idled, and the VMs behind a laptop dropped the transfer. Workers never touched github.com (that is
the slow path to avoid), but each worker got its own full copy from one dispatcher, with nothing shared and nothing reused.

## Design

A commit is a **manifest of shards**; a shard is an immutable, content-addressed archive.

- **Shards.** The tree is cut by directory: one shard per package (`pkgs/<category>/<name>`), one per other top-level directory, one for loose files. A shard is a deterministic
  `git archive` (fixed mtime) compressed with `gzip -n`, named by its SHA-256. Two commits that leave a package alone share that package's shard.
- **Manifest.** `manifests/<commit>.json`: the commit and `[{path, sha256, size}]`. A few hundred small entries.
- **Store.** Shards and manifests live in an S3 bucket (`farm-src`, configured, not hard-wired: endpoint, bucket and key files are data). The dispatcher publishes only the shards the
  bucket lacks, so a new commit uploads the packages that changed.
- **Workers pull; nobody pushes.** The dispatcher hands a worker the manifest with short-lived presigned URLs, so no credential leaves the dispatcher. The worker keeps a shard cache
  (`~/bz/shards/<sha256>`), takes what it lacks, verifies every SHA-256, and assembles the tree.
- **From the nearest source.** Per shard, in order: its own cache, **peers** (mesh members that announced the shard; farmd itself serves the cache at `/v1/src/<sha256>`, see [the mesh](farm-mesh.md)), the object store. A peer that
  is away or slow costs a short timeout, never correctness: the digest decides.
- **Reuse the last tree.** Assembly starts from the closest tree the worker already has (hard links) and replaces only the shards whose digest changed.
- **Checked before use.** `farmctl fanout` asks each worker whether it has the commit's tree (`has_tree`, which reads the `.synced` marker `farmctl farm` writes last), does not place work on one that lacks it, and drops one that loses it mid-run (#1148).
- **Fallbacks.** If the shard path is not configured or fails, the sync falls back to a diff against the closest tree the worker has, then to the full archive.

Git is needed only on the dispatcher. A worker needs its `farmd` (1.7.4 or later) and nothing else: the fetch, the digest checks, the gzip and tar reading, the hard-link reuse and the gc are `system/farmd-cpp/srcsync.cpp`, run by `farmd` on request (`POST /v1/srcsync/assemble`, a job). The dispatcher half (cutting shards, uploading, per-worker presigned URLs) is the same code in `farmctl farm` and `farmctl srcsync publish`. Python is not involved on either side (it was until 2026-12-24: `srcsync.py`, copied to each worker). The shard bytes are unchanged, so the shards already in the store remain valid (see [source shards](../source-shards.md) for the one gzip header byte that depends on which Python cut them).

## Properties

- A new commit moves the changed packages once into the store and then to each worker once, from whichever source is nearest; a worker added to the farm gets the whole tree from
  peers and the store in parallel, not from one machine over one ssh pipe.
- Integrity is by content: a corrupted or substituted shard fails its digest.
- The same shards are the unit the mesh can later gossip ("who has shard X"), and the same store holds the Bazel cache.

## Measured (2026-12-24, the whole monorepo: 5.4 GB, 2,142 shards, 1.39 GB compressed)

| | before | now |
|---|---|---|
| publish the tree (first time / a later commit) | n/a | 23 s / 6 s (only changed shards upload) |
| a worker with no tree, from the store (msibsd, LAN) | about 1 hour for five workers, serial through ssh | 133 s |
| a NAT'd arm64 VM (yowza), from the store through its host | dropped transfers | 175 s |
| three workers pulling at once from one store | | 247 to 278 s |
| a new commit on a worker that has the previous tree | the whole tree again | **6.3 s** (1 shard fetched, 2,141 reused by hard link) |
| the same, from a peer instead of the store | | store untouched (fetched 1, peer 1, store 0) |

Disk is part of the design: a worker keeps the two newest trees and the shards they use; the first sync on a worker that had accumulated old full trees removed over a dozen of them
(lyf had filled its 31 GB disk with six, and every sync failed with "Disc quota exceeded").

## Not done

- Shard holders are announced through the mesh (built; verified over loopback in `mesh_test`); the static `peer_url` list remains as a fallback until farmd 1.7.15 with `mesh.src_dir` is on every LAN worker. NAT'd VMs are not mesh members yet.
- Workers behind NAT (the arm64 VMs) fetch from the store and from peers that can be reached outbound, but cannot themselves be peers.
- Bazel remote execution would remove the tree from workers altogether (inputs by digest); this is the step before it.
