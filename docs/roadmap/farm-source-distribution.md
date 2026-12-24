# Farm source distribution: content-addressed shards, any source, no git on the workers (MONO-001)

- **Status:** active
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** `scripts/fleet/srcsync_test.py`; measured numbers are in the run record ([farm-world-build-2026-12-23.md](farm-world-build-2026-12-23.md))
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
- **From the nearest source.** Per shard, in order: its own cache, **peers** (workers on the LAN serve their shard cache over HTTP; `srcsync.py serve`), the object store. A peer that
  is away or slow costs a short timeout, never correctness: the digest decides.
- **Reuse the last tree.** Assembly starts from the closest tree the worker already has (hard links) and replaces only the shards whose digest changed.
- **Fallbacks.** If the shard path is not configured or fails, the sync falls back to a diff against the closest tree the worker has, then to the full archive.

Git is needed only on the dispatcher. A worker needs python3 and a plain HTTP client.

## Properties

- A new commit moves the changed packages once into the store and then to each worker once, from whichever source is nearest; a worker added to the farm gets the whole tree from
  peers and the store in parallel, not from one machine over one ssh pipe.
- Integrity is by content: a corrupted or substituted shard fails its digest.
- The same shards are the unit the mesh can later gossip ("who has shard X"), and the same store holds the Bazel cache.

## Not done

- Peers are configured per worker (`peer_url`); the mesh does not yet announce shard holders.
- Workers behind NAT (the arm64 VMs) fetch from the store and from peers that can be reached outbound, but cannot themselves be peers.
- Bazel remote execution would remove the tree from workers altogether (inputs by digest); this is the step before it.
