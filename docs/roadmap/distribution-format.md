# Distribution format for 1.7: content-addressed chunks of Nix store paths (DIST-001)

- **Status:** decision recorded, not implemented. No chunker, manifest writer or fetcher exists yet; nothing in this document has been run.
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy), goals NIX-001 and CACHE-001
- **Completion / archival evidence:** pending
- **Operator direction (2026-12-20):** 1.7 is 100% Nix based with a different delivery model. Old-style BSD distributions (`base.txz`, `kernel.txz`, `MANIFEST`, distribution sets, `bsdinstall`'s fetch and extract steps, release set builds) are retired in `src` and in the installer; no compatibility with 1.6 is required. Installation bits come from local peers that already have them, from S3 cache servers, or from GitHub, which is the source of truth (SOT) for every distribution. The format must be friendly to sharding and caching. `bsddialog` stays as a UI library.

## The pick

**A distribution is a signed set manifest over per-store-path manifests, and each store path is stored as content-defined chunks addressed by SHA-256.**

| Layer | What it is | Addressed by |
|---|---|---|
| Chunk | a slice of a store path's NAR cut by content-defined chunking (FastCDC, 256 KiB min, 1 MiB average, 4 MiB max), compressed with zstd | SHA-256 of the uncompressed bytes |
| Path manifest | JSON: store path, `narHash`, `narSize`, references, the ordered list of `(chunk digest, size)`, the ABI id, the stratum, the signature over the Nix fingerprint | SHA-256 of the manifest |
| Set manifest | JSON: name, version, the list of path-manifest digests that make up a closure root, signature | SHA-256 of the manifest; the digest is the distribution's identity |

The NAR is Nix's own deterministic archive, so a path's `narHash` and signature carry over unchanged and a stock Nix substituter can still be served from the same data through an optional `.narinfo` plus whole-NAR view. That view is a convenience, not a compatibility promise.

### Why chunks and not whole NARs, tarballs or OCI layers

- **Sharding.** Every object is a small file named by its digest. Any node holding a chunk can serve it. Ownership across S3 servers and peers is chosen by rendezvous hashing of the digest, so adding a node moves only its share and a loss of one node needs no rebuild of an index. A whole-NAR format makes LLVM or the kernel one multi-gigabyte object that cannot be spread.
- **Caching.** A digest never changes meaning, so chunks are cacheable forever by any HTTP cache, CDN, S3 or peer. The same chunk is shared by every release, ABI and package that contains the same bytes; a point update downloads only the chunks that changed.
- **Verification from any source.** The fetcher checks each chunk's SHA-256 and then the path's `narHash` and the signature, so a chunk from an untrusted peer is as safe as one from GitHub. Mixed sources and parallel and resumable downloads need no special handling.
- **No set layering.** OCI layers and tarball sets force a package into a layer or set. Here a distribution is only a list of digests, so a profile (`rescue`, `base`, `worker`, `desktop`) is a different list over the same chunks.

## Sources

All three sources serve the same names, so the fetcher treats them as interchangeable and tries them in the order peers, S3, GitHub.

- **Peers (local network).** `scripts/peer-serve.py` and `peer-fetch.py` already serve digest-addressed objects over HTTP with discovery on the local link (CACHE-001 phases 1 to 3). They extend to `GET /chunks/<sha256>`, `/paths/<sha256>` and `/sets/<sha256>`, and a node that has installed or built a set serves it.
- **S3 cache servers.** Chunks are independent of the ABI, so one bucket holds them (`chunks/<aa>/<sha256>.zst`); only manifests are written per ABI id. This replaces the per-ABI NFS partitions.
- **GitHub, the SOT.** Chunks are published to GitHub's OCI registry as blobs, which are already `sha256:` addressed, with the path manifests and set manifest as OCI manifests. To keep the object count manageable, publication groups chunks into packs of about 64 to 256 MiB, each with an index of chunk offsets, and readers use range requests; a pack is a transport detail and S3 and peers still hold individual chunks. The signed set manifest is also attached to the release as an asset. Anyone can mirror from GitHub; S3 and peers are caches of it and may be rebuilt from it.

## Signing

Unchanged from `SIGN-001` and `remote-signing-design.md`: build hosts make unsigned artifacts, and the set manifest (and the path signatures for a release) are signed at the final remote-signing step with keys that stay where they live. Dev caches stay unsigned and are marked as such in their set manifest.

## Installing

The installer reads a set manifest (by digest, from a URL, a peer or a file), resolves the closure, asks each source for the chunks it lacks (a path already in `/nix/store` is skipped), verifies, reassembles each NAR into the store and links the profile generation. This is the `package_backend=nix` path of [the Nix installer](nix-installer.md) with the fetch step replaced; the set reader there reads the new set manifest.

## What this retires

In `daemonarchy-src` (left behind on `release/1.6.x` only; not migrated):

- `usr.sbin/bsdinstall/*` (`distextract`, `distfetch`, `partedit`, `runconsoles`; the four world members) and the rest of `bsdinstall`.
- `release/` (the set, image and mirror builds: `release.sh`, `Makefile.*`, `MANIFEST` handling, `pkg_repos`, the per-architecture directories), `packages/` (the pkgbase package definitions) and `targets/`. Image assembly is done from the profiles and the set manifest, not from distribution sets.
- `usr.sbin/pkg` (bootstrap), already a drop candidate.

In the installer (`daemonarchy`): the 1.6 distribution-set and `pkg` backend code paths, `package_backend=pkg`, and any step that downloads or unpacks `base.txz`/`kernel.txz`; `build-iso.sh`, `pkg-repo.sh` and the poudriere image path stay on the 1.6.x branch.

Kept: `bsddialog` (a UI library), `libfetch`/`fetch` as ordinary tools, `tar`/`libarchive`, `makefs` and `mkimg` where the image builders still need them, and `mtree` as a tool.

## Open questions

- **Chunk parameters and pack size** need measurement on real closures (a full world, the kernel, LLVM) before they are fixed; the figures above are starting values.
- **Manifest encoding.** JSON is easy to read and sign; a binary form (CBOR) would be smaller for large closures. Decide with the first implementation.
- **GitHub limits.** Rate limits and per-blob size limits on the OCI registry decide the pack size; check before the first publication.
- **Privacy on shared networks** is the open question already in [the cache design](package-cache-design.md).
