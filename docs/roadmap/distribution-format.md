# Distribution format for 1.7: content-addressed chunks of Nix store paths (DIST-001)

- **Status:** partial
- **Scope / notes:** decision recorded; first working version implemented in `build/dist/` (PR #667): NAR writer, chunker, manifests, chunk store, reassembler and verifier with tests. The peer routes (`/chunks`, `/paths`, `/sets`) and a multi-source reader were added in PR #678, and the chunk sizes were measured on real old/new pairs (2026-12-20, below). Not implemented: signing, GitHub packs, an S3 server, a compiled chunker. See [Implementation status and evidence](#implementation-status-and-evidence).
- **Owning queue item:** [MONO-001](active-work.md#mono-001-merge-src-and-ports-into-a-unified-modular-monorepo-in-daemonarchy)
- **Completion / archival evidence:** pending
- **Verification (2026-12-24):** the builder side is C++ since the operator decision of 2026-12-24 (Python is not a build-time requirement of `//:world`): `build/tools/distlib.cc` (NAR writer, FastCDC, zstd encoder, chunk store, pack), `distindex.cc` (mkindex), `manifest.cc` and `mkdist.cc` (manifest to set), built as `//build/tools:disttool` (`pack`, `stat`, `measure`, `mkindex`, `resolve`, `closure`, `set`, `apps`, `restricted`, `catalog`, `dist-set`), tested by `//build/tools:disttool_test`. `build/dist/{dist.py,measure.py,mkindex.py}`, `build/closure/mkdist.py` and the tests `test_dist_format.py` and `test_dist_peer.py` are removed; the reader is the dnix library (`unpack` and `verify` verbs of `disttool` call it), so the Python reader, its peer/strike logic and `scripts/peer-*.py` consumers of `dist.py` are for the scripts and tests waves to move to dnix. The packer was checked against the Python one: same chunks, manifests, set digest and, with the same zstd, the same compressed chunk bytes (evidence in the PR of 2026-12-24). The text below describes the format and was written for `dist.py`; where it names Python, the C++ tool does the same. `scripts/peer-{serve,fetch,discover}.py` and `tests/peer-*.py` still exist. Build-time Python tools are outside the shipped-software language rule. The measurement sections below are a dated record (2026-12-20 to 2026-12-21) made in the pre-monorepo trees: `//sys:kernel` is `//pkgs/kernel/core:kernel` in the monorepo, `sys/conf/kgen.sh`, `sys/conf/kplan.py` and `sys/conf/kplan_amd64.bzl` are `pkgs/kernel/core/conf/{kgen.sh,kplan.py,kplan_amd64.bzl}`, and `Tools/bazel/mk2bazel.py` was a `daemonarchy-ports` tool and is not in this repository. `release/1.6.x`, `usr.sbin/pkg`, `release/`, `packages/` and `targets/` named in the retired-components list are paths and a branch of the sibling `daemonarchy-src` repository. Package names such as `archivers/zstd` and `x11-fonts/noto-serif` are ports origins. The `/chunks`, `/paths` and `/sets` strings are HTTP routes, not directories. The installer behind `package_backend=nix` is now the C++ `pkgs/sysutils/daemonarchy-install/cc/` (the Python engine was removed in #912; `distlib.py`, `ed25519.py`, `mkset.py` and `verify.py` remain as builder tools).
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

## Implementation status and evidence

Everything here was run on 2026-12-20; "not done" items were not run.

### What exists

`build/tools/distlib.cc` and `disttool.cc` (originally `build/dist/dist.py`, standard library only; run `disttool` without arguments for the verbs). The bullets below keep their first wording for the Python implementation, which the C++ one reproduces byte for byte:

- **NAR writer and restorer in pure Python.** Streaming, deterministic, entries sorted bytewise. The restorer refuses unsafe names (`..`, `/`), unsorted entries, truncation and non-zero padding, and sets modes as Nix does (files 0444 or 0555, directories 0555).
- **Chunker.** FastCDC with a 64-bit gear hash (table derived from SHA-256 of a fixed string), normalized chunking (stricter mask below the average, looser above, level 2), min/avg/max configurable, default 256 KiB / 1 MiB / 4 MiB. The hash is a pure function of the 64 bytes before a position, so a cut depends only on local content; nothing is hashed before `min`. The pure-Python function is the reference; when numpy is importable a vectorised path is used and the tests check it gives the same cuts. Cut points are part of the format only as far as they decide which chunks exist: any chunker may be used to write, readers never chunk.
- **Codec.** zstd through `compression.zstd` (3.14), `zstandard`, or the `zstd` command, in that order; the manifest records `"codec": "zstd"` (the frame format is the same for all three). Where each was found: this Linux host has `compression.zstd`; the FreeBSD workers (python3.12) have only the base `zstd` command; none of the three hosts has the `zstandard` module. The `zstd` command costs one process per chunk.
- **Chunk store.** `chunks/<aa>/<sha256>.zst`, `paths/<sha256>.json`, `sets/<sha256>.json`; writes are idempotent (an existing digest is not rewritten) and atomic (temp file in the same directory, then rename).
- **Manifests.** Canonical JSON (sorted keys, no whitespace, UTF-8). The digest is SHA-256 of the canonical body **without `signatures`**, so adding a signature later does not change a manifest's identity; this is an interpretation of "digest of the manifest" made here because the alternative (signatures inside the digest) makes the identity unstable under signing. A reader recomputes the digest, and refuses a file that is not byte-for-byte canonical. Path manifest fields: `format`, `kind`, `storePath`, `narHash` (`sha256:<nix base32>`), `narSize`, `references` (found by scanning the NAR for the hash parts of the other paths in the same `pack`, as Nix does), `chunks` (`[digest, size]`, ordered), `chunker`, `codec`, `abi`, `stratum`, `signatures`. Set manifest: `format`, `kind`, `name`, `version`, `paths` (sorted digests), `signatures`. An unsigned (dev) set is one whose `signatures` list is empty.
- **Reader, verifier, reassembler.** `unpack` and `verify` take a set digest and one or more sources (directory or http(s) base URL) tried in order for every object. Every manifest digest, every chunk SHA-256 and size, then the path's `narHash` and `narSize` are checked, whichever source answered; a failing source is skipped for that object. A path is rebuilt in a temporary directory and renamed into place only after the `narHash` matches, and a path already present in the target is skipped.
- **Signatures.** `fingerprint()` computes the Nix path-info fingerprint (`1;path;narHash;narSize;refs`); manifests carry a `signatures` list, and `unpack(..., signature_hook=f)` calls `f(fingerprint, signatures)` and refuses on false. No signing, no key is read or written, no hook is wired into the CLI (SIGN-001 is untouched).
- **CLI.** `pack`, `unpack`, `verify`, `stat` (also `stat --tree PATH`, which chunks without storing). `disttool measure` (was `build/dist/measure.py`) produces the numbers below; it uses one chunker, so the old pure/numpy throughput columns are not reproduced.
- **Tests.** `//build/tools:disttool_test` (C++; golden values from the Python packer: cut points, narHash, set digest) took over `build/tests/test_dist_format.py` (21 tests, `//build/tests:dist_format_test`, removed 2026-12-24); the Python tests covered: NAR byte vectors and against `nix-store --dump`; chunker determinism, min/avg/max bounds, numpy equals reference, boundary stability after an insertion; canonical JSON and digest rules; wrong digest and non-canonical manifest refused; corrupted chunk refused and nothing installed; a valid chunk under the wrong name refused; a wrong `narHash` refused even with valid chunks; a missing or corrupt chunk fetched from the second source; the same through an HTTP source; reassembly equals the original tree; idempotent packing and dedupe; the CLI.

### Where it was run

| Host | Python | zstd | numpy | Result |
|---|---|---|---|---|
| Linux x86_64 (development host) | 3.15.2 | `compression.zstd` | no | 21 tests, OK, 2 skipped (numpy, `nix-store`) |
| FreeBSD amd64 (`msibsd`, with a Nix 2.32.4 store) | 3.12 | `zstd` command | yes | 21 tests OK, none skipped; again with `DIST_NO_NUMPY=1`: OK, 1 skipped |
| FreeBSD aarch64 VM | 3.12 | `zstd` command | no | 21 tests, OK, 2 skipped (numpy, `nix-store`) |

Peer routes (`build/tests/test_dist_peer.py`, 19 tests, and the existing `tests/peer-fetch.py`, `tests/peer-serve.py`, `tests/peer-discover.py`, run again after the change; 2026-12-20): Linux x86_64 (Python 3.15.2): 19 OK; 21 `test_dist_format` OK (2 skipped); peer-fetch 12 OK, peer-serve 12 OK, peer-discover 14 OK (1 skipped). msibsd (Python 3.12, `zstd` command): 19 OK, also with `DIST_NO_NUMPY=1`; 21 `test_dist_format` OK; peer-fetch 12, peer-serve 12, peer-discover 14 OK. **The FreeBSD aarch64 VM was not reached**: the jump host named for it does not resolve from this host or from msibsd and the local forwarded port refused the connection, so the peer tests have not run on aarch64. Not run under Bazel.

Cross-host run (by hand, 2026-12-20): `peer-serve.py --dist` on msibsd (bound to its default 127.0.0.1), reached from the Linux host through an `ssh -L` forward, with a second source that was a local directory. Three real store paths from msibsd's `/nix/store` (two jq builds and zstd 1.5.7_4, 142 chunks at 8/32/128 KiB) were packed there; three chunks were removed from the served copy. `dist.py unpack DIGEST --from http://127.0.0.1:PORT --from DIR --target T` on the Linux host rebuilt all three paths (each `narHash` checked), took 143 objects (set, three path manifests, 139 chunks) from the peer and the three missing chunks from the directory. The server and the forward were stopped by process ID and the copies removed.

NAR writer against Nix on real store paths (msibsd): for 12 store paths (xz, jq, ripgrep, zstd, openssl, setuptools and others, 50 KB to 5.6 MB) the SHA-256 of `b"".join(nar_stream(path))` equals that of `nix-store --dump PATH` with the same byte count, and the base32 form equals `nix hash path --type sha256 --base32 PATH`. `nix path-info --json` could not be used: the Nix database on that host is readable only by root, and no privileges were used. The base32 encoder matches `nix hash convert` on the SHA-256 of the empty string. End to end on three real paths there (jq, ripgrep, zstd; 9.9 MB): `pack` (1.0 s with the `zstd` command), `stat`, `verify`, `unpack` (0.35 s), a second `unpack` skipping all three, and `nix hash path` of each unpacked copy equals the original's.

### Measurements

All on msibsd (FreeBSD amd64, 24 cores, Nix store on ZFS), read-only on the paths, Python 3.12 with numpy, zstd level 3 through the `zstd` command; xz is `xz -6`. Commands (run as `python3.12 build/dist/measure.py` then, `disttool measure` since 2026-12-24), from the repository root, with `S=/nix/store`:

```
disttool measure single --params 65536,262144,1048576 --params 131072,524288,2097152 \
    --params 262144,1048576,4194304 --params 524288,2097152,8388608 $S/*-math-z3-5.4.1.0 \
    $S/*-x11-fonts-noto-serif-2.015 $S/*-graphics-spirv-tools-2026.4 $S/*-deskutils-pueue-4.0.5 $S/*-textproc-ripgrep-16.0.0
disttool measure single --xz-threads 24 --params 262144,1048576,4194304 --params 65536,262144,1048576 \
    ~/bz/ag-pt2/nixlay
disttool measure pair --params ... OLD NEW        # same four parameter sets
```

(The store has several paths with the same name and version and different hashes; the ripgrep and pueue lines used the first of such a pair.)

**Chunks and compression at the decided parameters (256 KiB / 1 MiB / 4 MiB):**

| Path | NAR | chunks | mean chunk | xz -6 | zstd -3, whole NAR | zstd -3, per chunk |
|---|---|---|---|---|---|---|
| z3 (libz3 and headers) | 69.3 MB | 56 | 1.24 MB | 17.7 MB (25.6%) | 24.7 MB (35.7%) | 25.3 MB (36.5%) |
| noto serif fonts | 54.0 MB | 44 | 1.23 MB | 12.1 MB (22.5%) | 21.5 MB (39.8%) | 24.4 MB (45.1%) |
| spirv-tools | 53.6 MB | 41 | 1.31 MB | 5.0 MB (9.4%) | 12.1 MB (22.6%) | 12.6 MB (23.6%) |
| pueue | 14.5 MB | 12 | 1.21 MB | 3.2 MB (22.4%) | 6.4 MB (44.4%) | 6.6 MB (45.2%) |
| ripgrep | 5.6 MB | 5 | 1.12 MB | 1.4 MB (25.6%) | 1.9 MB (34.0%) | 1.9 MB (34.6%) |
| merged ports tree (`nixlay`, one NAR, many files) | 4.17 GB | 3112 | 1.34 MB | 678 MB (16.3%, `-T24`) | 945 MB (22.7%) | 994 MB (23.8%) |

Observed chunk sizes stayed inside the bounds except for the last chunk of a path. The mean is above the nominal 1 MiB (1.1 to 1.3 MiB) because normalized chunking lets chunks run to the looser mask after the average. Per-chunk zstd-3 costs 2 to 13% more bytes than zstd-3 of the whole NAR (the fonts are the worst case: the whole-NAR window finds repeats across files that separate chunks cannot), and **xz -6 of the whole NAR is smaller than the per-chunk result by 1.3 to 2.5 times** on these samples. Choosing zstd was a decision for speed and for chunk independence; the cost in bytes is real. At zstd level 19 (same command with `--level 19 --params 262144,1048576,4194304` on z3, fonts and spirv-tools) the gap widens: per chunk 21.2 MB (30.6%), 21.0 MB (38.8%) and 10.3 MB (19.3%), against 19.2 MB (27.7%), 13.4 MB (24.8%) and 5.5 MB (10.3%) for whole-NAR zstd-19 and 17.7, 12.1 and 5.0 MB for xz. A higher level does not close the gap; what is lost is redundancy between chunks (and between files that land in different chunks), which independent chunks cannot use.

**Parameter sweep (same paths; chunk count at 256 KiB / 512 KiB / 1 MiB / 2 MiB average):** z3 234 / 119 / 56 / 31 chunks, and per-chunk zstd-3 size 38.4 / 37.3 / 36.5 / 36.1% of the NAR; spirv-tools 161 / 76 / 41 / 21 chunks, 25.5 / 24.4 / 23.6 / 22.9%. Each halving of the average costs about 1 percentage point of compression and doubles the object count. On the 4.17 GB tree, 256 KiB (64 KiB / 256 KiB / 1 MiB) gave 12747 chunks (mean 327 KB) and 1062 MB (25.5%) against 3112 chunks and 994 MB (23.8%) at 1 MiB.

**Chunker throughput (msibsd, one core, input already in memory for paths up to 600 MB):**

| Chunker | 256 KiB avg | 512 KiB avg | 1 MiB avg | 2 MiB avg |
|---|---|---|---|---|
| pure Python (reference) | 9 to 14 MB/s | 11.5 to 12.5 MB/s | 12 to 13 MB/s | 11 to 13 MB/s |
| numpy path | 13 to 32 MB/s | 33 to 42 MB/s | 41 to 48 MB/s | 41 to 59 MB/s |

The NAR writer plus SHA-256 ran at 500 to 670 MB/s when the files were cached (and 1 to 54 MB/s on a cold disk), so the chunker dominates `pack`. At 12 MB/s the pure chunker needs about 5 minutes per 4 GB, which is **usable for a package but not for a full release**; numpy gives roughly three to four times that and is optional. The 4.17 GB ports tree took 43.7 MB/s end to end with numpy (about 95 seconds, including reading and archiving the files). A compiled chunker (C or Rust, hundreds of MB/s) is the obvious next step and has not been written. Reading and reassembling is not affected: `unpack` of 9.9 MB took 0.35 s, dominated by `zstd` processes.

**Dedupe between two builds of one package.** The store has pairs of paths with the same name and version and different hashes (builds with different inputs). It does not hold an old and a new version of one package, and no controlled "one source line changed" pair was built; what differs between the members of each pair was not examined. For each pair, the share of the second path's bytes already present as chunks of the first, and the bytes to ship the second as chunks against the whole zstd-3 NAR:

| Pair (NAR) | 256 KiB avg | 512 KiB | 1 MiB (decided) | 2 MiB |
|---|---|---|---|---|
| pueue (14.5 MB) | 10.8% shared, 91% of the whole-NAR cost | 6.7%, 94% | 0%, 102% | 0%, 101% |
| ripgrep (5.6 MB) | 29.7%, 76% | 16.6%, 87% | 4.1%, 97% | 4.1%, 96% |
| setuptools (11.6 MB) | 4.6%, 112% | 0%, 112% | 0%, 104% | 0%, 100% |
| zstd (3.1 MB) | 48.7%, 107% | 23.2%, 152% | 0%, 168% | 0%, 100% |

(Percentages after the comma: bytes to ship the second path as unshared chunks, zstd-3, over the whole zstd-3 NAR.) These pairs show very little reuse at 1 MiB, because compiled binaries move when anything changes, and most paths are only 1 to 12 chunks long. They are the pessimistic case, not a measurement of a point release.

The property the format relies on was checked separately on a copy held in memory (`libz3.so`, 34.7 MB, 100 bytes inserted in the middle; read-only on the store): FastCDC at 256 KiB average reused 99.0% of the bytes (120 of 121 chunks) and at the decided 1 MiB average 96.1% (27 of 28), while fixed 1 MiB blocks reused 48.4%. So content-defined cuts do what they should when bytes move without changing; whether real updates look like that is the open question.

### Chunk sizes on real old/new pairs (2026-12-20)

The earlier pairs were two builds of one version. These are two versions, built from sources that really differ. Every figure is per-chunk zstd level 3 (`zstd` command), chunks of the new version only counted once; "download" is the compressed bytes of the new version's distinct chunks that are not in the old version's set (what a node holding the old version must fetch); "both kept" is the compressed size of every distinct chunk of both versions stored once; "raw reuse" is the share of the new version's uncompressed bytes whose chunk is in the old version. The NAR column is the new version's NAR; the next column is whole-NAR zstd-3 and xz-6 of the new version alone. Triples are min/avg/max in KiB (M is MiB), min = avg/4 and max = avg*4, chunk counts are chunks of the new version (distinct in brackets), sizes are MB (10^6).

**The pairs.**

- **Kernel, kernel debug file and modules.** `daemonarchy-src` main at `a786410005ea` (2026-10-27, an upstream merge) against `13cef3b5936` (2026-12-20, `#376`). The sources differ a lot: 1777 files in `sys/` outside the build files changed (+98,689 -45,549 lines), 550 of them in `sys/amd64`, `kern`, `net`, `netinet`, `dev`, `vm` and `fs` (+32,015 -8,766); `contrib/llvm-project` differs in only 16 files and the rest of userland was not compared. Both are `//sys:kernel` for amd64 GENERIC, built on msibsd with the same host compiler, in the same `freebsd-fastbuild` configuration. The old kernel image, `kernel.debug` and the 894 `.ko` modules that both builds produce (the new tree has 902) were built from the 2026-10-27 sources.
- **Ports at two upstream versions**, built with the Bazel ports rules on msibsd: `archivers/zstd` 1.5.6 to 1.5.7, `x11-fonts/noto-serif` 2.014 to 2.015 (fonts, data) and `graphics/spirv-tools` 2026.3 to 2026.4. The old port is the port's `Makefile`, `distinfo`, `pkg-plist` and `pkg-descr` of the commit before the update (`b594c775ed`, `06388c9cf9`, `21c46c70d1` of `daemonarchy-ports`), the BUILD file regenerated with `Tools/bazel/mk2bazel.py`, in a copy of the 2026-12-20 ports tree. The measured tree is the package root (`pkg.root`), dereferenced.

| Pair | NAR | whole NAR zstd-3 / xz-6 | triple | chunks | mean KiB | new alone | download (of new alone) | raw reuse | both kept (dedupe) |
|---|---|---|---|---|---|---|---|---|---|
| kernel (stripped `kernel`) | 31.6 | 12.4 / 10.0 | 16/64/256 | 392 (386) | 78 | 13.2 | 12.6 (95.8%) | 10.3% | 25.7 (2.1%) |
|  |  |  | 32/128/512 | 201 (199) | 153 | 13.0 | 12.5 (95.9%) | 9.2% | 25.4 (2.1%) |
|  |  |  | 64/256/1M | 98 (98) | 314 | 12.8 | 12.5 (97.3%) | 6.3% | 25.2 (1.3%) |
|  |  |  | 128/512/2M | 53 (53) | 581 | 12.7 | 12.3 (96.8%) | 3.7% | 24.9 (1.6%) |
|  |  |  | 256/1M/4M | 25 (25) | 1232 | 12.5 | 12.5 (100.0%) | 0.0% | 25.0 (0.0%) |
| `kernel.debug` | 119.3 | 43.4 / 29.9 | 16/64/256 | 1571 (1562) | 74 | 49.8 | 47.1 (94.6%) | 11.8% | 96.5 (2.7%) |
|  |  |  | 32/128/512 | 780 (777) | 149 | 48.2 | 46.4 (96.2%) | 8.1% | 94.1 (1.9%) |
|  |  |  | 64/256/1M | 390 (390) | 298 | 46.7 | 45.6 (97.7%) | 4.5% | 91.6 (1.1%) |
|  |  |  | 128/512/2M | 197 (197) | 591 | 45.3 | 44.8 (98.8%) | 1.5% | 89.6 (0.6%) |
|  |  |  | 256/1M/4M | 96 (96) | 1213 | 44.4 | 44.4 (100.0%) | 0.0% | 88.3 (0.0%) |
| 894 kernel modules | 126.6 | 43.0 / 34.5 | 16/64/256 | 1575 (1522) | 78 | 48.7 | 31.9 (65.6%) | 40.3% | 80.5 (17.2%) |
|  |  |  | 32/128/512 | 818 (795) | 151 | 48.4 | 35.6 (73.5%) | 32.3% | 83.9 (13.3%) |
|  |  |  | 64/256/1M | 399 (389) | 309 | 47.0 | 39.1 (83.0%) | 24.2% | 86.0 (8.5%) |
|  |  |  | 128/512/2M | 196 (195) | 630 | 45.6 | 39.3 (86.2%) | 18.3% | 84.8 (6.9%) |
|  |  |  | 256/1M/4M | 95 (95) | 1300 | 44.3 | 40.8 (92.1%) | 9.2% | 85.0 (4.0%) |
| archivers/zstd 1.5.6 to 1.5.7 | 7.7 | 0.9 / 0.5 | 16/64/256 | 98 (45) | 77 | 1.6 | 1.6 (98.8%) | 0.4% | 3.0 (0.6%) |
|  |  |  | 32/128/512 | 47 (26) | 160 | 1.8 | 1.8 (100.0%) | 0.0% | 3.6 (0.0%) |
|  |  |  | 64/256/1M | 23 (17) | 328 | 2.4 | 2.4 (100.0%) | 0.0% | 4.9 (0.0%) |
|  |  |  | 128/512/2M | 11 (10) | 687 | 3.0 | 3.0 (100.0%) | 0.0% | 6.2 (0.0%) |
|  |  |  | 256/1M/4M | 6 (6) | 1260 | 2.3 | 2.3 (100.0%) | 0.0% | 4.6 (0.0%) |
| x11-fonts/noto-serif 2.014 to 2.015 | 54.0 | 21.5 / 12.7 | 16/64/256 | 704 (704) | 74 | 28.2 | 23.6 (83.5%) | 16.6% | 51.9 (8.2%) |
|  |  |  | 32/128/512 | 378 (378) | 139 | 27.7 | 27.0 (97.6%) | 2.3% | 54.7 (1.2%) |
|  |  |  | 64/256/1M | 188 (188) | 280 | 27.0 | 26.9 (99.6%) | 0.4% | 54.0 (0.2%) |
|  |  |  | 128/512/2M | 92 (92) | 573 | 26.3 | 26.3 (100.0%) | 0.0% | 52.6 (0.0%) |
|  |  |  | 256/1M/4M | 44 (44) | 1198 | 24.4 | 24.4 (100.0%) | 0.0% | 48.8 (0.0%) |
| graphics/spirv-tools 2026.3 to 2026.4 | 53.6 | 12.1 / 5.9 | 16/64/256 | 658 (622) | 79 | 14.2 | 13.0 (91.7%) | 11.7% | 27.1 (4.2%) |
|  |  |  | 32/128/512 | 330 (323) | 158 | 14.0 | 13.5 (96.4%) | 4.8% | 27.4 (1.8%) |
|  |  |  | 64/256/1M | 161 (161) | 325 | 13.6 | 13.5 (99.0%) | 1.3% | 27.0 (0.5%) |
|  |  |  | 128/512/2M | 76 (76) | 688 | 13.1 | 13.1 (100.0%) | 0.0% | 26.1 (0.0%) |
|  |  |  | 256/1M/4M | 41 (41) | 1276 | 12.6 | 12.6 (100.0%) | 0.0% | 25.1 (0.0%) |

Commands (msibsd, `python3.12`, numpy present; the trees are dereferenced copies, `OLD` and `NEW` side by side):

```
disttool measure versions --xz-threads 12 --label NAME \
    --params 16384,65536,262144 --params 32768,131072,524288 --params 65536,262144,1048576 \
    --params 131072,524288,2097152 --params 262144,1048576,4194304 OLD NEW
bz --output_user_root=ROOT build --config=freebsd //sys:kernel <the members of //:world that build in both>   # src, in each tree
bz --output_user_root=ROOT build --config=freebsd //archivers/zstd:pkg //x11-fonts/noto-serif:pkg //graphics/spirv-tools:pkg   # ports
```

**How the old kernel was built, and what that changes.** The 2026-12-20 BUILD files do not build the 2026-10-27 sources as they are: they name source files that did not exist then. Only enough was adapted for `//sys:kernel` and the modules, and no kernel source was edited: the files added or changed between 2026-12-01 and 2026-12-20, except five arm64 and netlink sources (about 3,280 files: BUILD files, `.bzl` files and generators), were copied onto the old tree; `sys/conf/kplan_amd64.bzl` was regenerated from the old sources with `config(8)` from the new tree and `sys/conf/kplan.py`; references to files that did not exist yet were removed (`libspl` `kmem_cache.c`, with `atomic.c` added back, `libzpool` `vdev_anyraid.c`, `libucl` `ucl_cbor.c`, `libssh` `kexmlkem768ecdh.c`, `libthr` `thr_query`, `libcrypto` `compat.c`, the `chaltroot` and `fchaltroot` stubs of `libsys`); `sys/conf/kgen.sh` skips the `sched_ns.h` step when that file is absent; `contrib/lutok/config.h` was copied in. These are build-tool dependencies of the kernel (`ctfconvert`, `config`), not kernel sources. That 2217-action build and the new one are both `//sys:kernel`.

**What the pairs are not.** There is no old/new pair for `//:world`, the LLVM libraries or a full closure: with the 2026-12-20 build files the old userland did not build (2177 of the 3128 requested targets, the world members plus the kernel and two LLVM libraries, failed, mostly on source files named in the lists that did not exist in October), and no attempt was made to adapt it further; the 16-file difference in LLVM would not have made a useful pair anyway. The kernel pair is two commits 54 days apart, so it is a larger change than one point release and a smaller one than a release (no userland). Only amd64 was built. The ports are three packages of 8 to 54 MB, built by one toolchain. The pairs say nothing about aarch64, about how real updates are spaced, or about S3 or peer behaviour. None of the 894 old and new modules is byte-identical, nor is any font, the kernel image or `kernel.debug` (spirv-tools has 27 of 49 files and zstd 4 of 23 identical, 0.7 MB and 10 KB), so the reuse figures are the chunker finding matching runs inside files that changed.

**What the data shows.**

- At 1 MiB average (256 KiB / 1 MiB / 4 MiB, the decision), reuse is 0% for the kernel image, `kernel.debug`, zstd, the fonts and spirv-tools, and 9.2% for the modules. At 64 KiB average (16 / 64 / 256) it is 10.3%, 11.8%, 0.4%, 16.6%, 11.7% and 40.3%. 256 KiB average (64 / 256 / 1M) gives 6.3%, 4.5%, 0%, 0.4%, 1.3% and 24.2%. Reuse falls monotonically as the average grows in every pair.
- Even at 64 KiB, the download with the old version present is 66% (modules) to 99% (zstd) of the new version's chunked size, and 92 to 96% for the kernel image, `kernel.debug` and spirv-tools. **Chunk reuse alone does not make a point update cheap** for compiled code changed over 54 days.
- Per-chunk zstd-3 costs more bytes than xz-6 of the whole NAR in every pair: 1.3 times (kernel, 13.2 against 10.0 MB at 16 / 64 / 256), 1.7 (`kernel.debug`), 1.4 (modules), 2.2 (fonts), 2.4 (spirv-tools) and 3.4 (zstd). So for five of the six pairs **downloading the whole new NAR as xz is smaller than the changed chunks**, even at 64 KiB: kernel 10.0 against 12.6 MB, `kernel.debug` 29.9 against 47.1, fonts 12.7 against 23.6, spirv-tools 5.9 against 13.0, zstd 0.5 against 1.6. Only the modules beat it (31.9 against 34.5 MB). Smaller chunks also cost a few points of compression (modules 38.5% of the NAR at 64 KiB against 35.0% at 1 MiB, fonts 52.3% against 45.1%).
- Duplicate files inside one package are only shared when the cuts resynchronise: the zstd package holds the same 1 MB program four times (`zstd`, `unzstd`, `zstdcat`, `zstdmt`) and the same 830 KB library three times, which is 98 chunks (45 distinct) at 64 KiB, 23 (17) at 256 KiB and 6 (6, no sharing at all) at 1 MiB.
- Chunk counts: the modules (126.6 MB) are 1575 chunks at 64 KiB, 399 at 256 KiB and 95 at 1 MiB.

### Proposal (not applied): chunk parameters

The numbers in the decision stay as they are until the operator accepts a change. The evidence supports this change: **average 64 KiB, minimum 16 KiB, maximum 256 KiB** (4 times the object count of the 256 KiB average and 16 times that of the decision, with a gain of 0.4 to 40 points of raw reuse that the decision's 1 MiB does not give), with 256 KiB average (64 KiB / 1 MiB) as the compromise if the object count of a full world matters more than reuse. Neither makes the download of a changed compiled path smaller than xz of the whole path, so the codec question below matters at least as much as the size. The GitHub pack size is a transport detail and absorbs the object count.

### Reading of the evidence

- The 256 KiB minimum, 4 MiB maximum and the FastCDC choice hold up: chunks respect the bounds, and cuts survive insertions.
- **1 MiB average looks too coarse; the real pairs above confirm it** (the earlier note follows). **1 MiB average looks too coarse for rebuilds of ordinary packages in these samples** (0 to 4% reuse at 1 MiB against 5 to 49% at 256 KiB on all four pairs), and a 256 KiB average costs only about 2 points of compression (1.7 on the 4.17 GB tree) in exchange for four times the object count (3112 against 12747 chunks for that tree). Do not change the decision on this alone: the samples are four 3 to 14 MB pairs of unknown difference and no kernel, LLVM or world closure. A candidate to measure next is 64 KiB / 256 KiB / 1 MiB, on a real old/new release pair of a world, the kernel and LLVM, which this work could not obtain.
- zstd per chunk is 1.3 to 2.5 times larger than xz of the whole NAR here (level 3), and still 1.2 to 2 times at level 19. The decision doc should say what the byte budget is; if installation size over the network matters more than CPU, a higher level does not fix it (see above); compressing a pack of chunks as one unit, a shared zstd dictionary, or a different codec per stratum would, and each trades away something the chunk design wants (independent objects). That needs deciding.

### Not done

Signing and signature verification beyond the hook (SIGN-001); an S3 server and the use of the peer routes by the installer; GitHub OCI publication and packs; parallel or resumable chunk fetching; a `.narinfo` view; hardlink preservation (NAR has none, as in Nix); a compiled chunker; measurements on a full world, LLVM and any closure (see "What the pairs are not"), on aarch64, and the effect of S3 or peers on a real install; the peer tests on the aarch64 VM (not reached); running the new tests under Bazel. The `unpack` target is a store-like directory: it does not register paths in a Nix database or create profile generations.

## Open questions

- **Chunk parameters and pack size** are measured on real old/new pairs for the kernel, its modules and three ports, not for a world or LLVM: see the evidence section, which proposes 64 KiB average. The figures above stay as the decision until the operator accepts a change.
- **Manifest encoding.** The first implementation uses canonical JSON; a path manifest costs about 80 bytes per chunk, small against 1 MiB chunks. Revisit with the size of a full-world set manifest, which has not been measured.
- **GitHub limits.** Rate limits and per-blob size limits on the OCI registry decide the pack size; check before the first publication.
- **Privacy on shared networks** is the open question already in [the cache design](package-cache-design.md).
