# Peer-to-peer package caches (CACHE-001 design)

- **Status:** active
- **Owning queue item:** [REL170-001](active-work.md#rel170-001-plan-17-bazel-nix-and-docker-and-a-departure-from-freebsd), goal CACHE-001
- **Completion / archival evidence:** pending. Written as a design on 2026-12-16 when no cache code existed. Verified 2026-12-24: phases 1 to 3 below exist as `scripts/peer-fetch.py`, `scripts/peer-serve.py` and `scripts/peer-discover.py` (tests `tests/peer-*.py`, `//tests:peer_{fetch,serve,discover}_py`), and `build/dist/dist.py` serves chunks over the peer routes; farmd's mesh (`system/farmd-cpp/mesh.cpp`, [farm mesh](farm-mesh.md)) now announces and serves source shards (#1156). `bin/echo` and the SHA-256 `87cab035...` in the receipts refer to the `bin/echo` of the pre-monorepo tree, now `pkgs/core/echo`. Whether the discovery code runs on the shipped image (avahi dependence) is unverified. **Update 2026-12-24:** `build/dist/dist.py` (the packer and the Python reader this design names) was replaced by the C++ `//build/tools:disttool` (`pack`, `stat`, `measure`; `unpack` and `verify` call the dnix reader); the text below names `dist.py` as the design was written. `scripts/peer-serve.py`, `peer-discover.py` and `peer-fetch.py` and `tests/peer-*.py` are replaced too: `disttool serve` and `disttool discover` (`build/tools/peers.cc`, tests in `//build/tools:disttool_test`; the installer runs `daemonarchy-peer-discover`), and the verified fetcher is the dnix HTTP source. The text below names the Python files as the design was written.
- **Method:** read of the product repository on 2026-12-16 (`ROADMAP.md`, `build-iso.sh`, the installer's `package-repository` script). The threat model and protocol are proposals, not tested behaviour.

## What exists today

- `ROADMAP.md` already lists "package caches that find each other with mDNS for peer-to-peer caching".
- Avahi is installed in the image for hostname discovery (CHANGELOG; the installed-system checks in `HACKING.md`).
- Packages and checkouts come from signed release feeds (`packages-16-<arch>-<version>` on GitHub). The image carries the feed's public key (`daemonarchy.pub`) and an optional `package-mirror` list; the installer prefers those mirrors to `pkg.FreeBSD.org` and falls back when one does not answer (`build-iso.sh`).
- There is no cache service and no peer discovery.

## Goal

A machine that already has package content serves it to others on the same network, and a machine that needs content asks its neighbours before the internet. Package caching is a normal part of the system, not an add-on, and it must keep working when the package manager changes from `pkg` to Nix (NIX-001).

## Design

**Trust rests on signatures, not on peers.** Every package is already identified by a digest that a signed catalogue (today the feed's `packagesite` or `checkouts.json`; under Nix, a signed `narinfo`) commits to. A peer is only a transport. The client:

1. Gets the signed catalogue from the origin feed, never from a peer, and verifies its signature with the pinned key.
2. Asks peers for a file by digest. Whatever a peer returns is hashed and compared with the catalogue entry; a mismatch drops the peer for that run and the client falls back to the next peer, then the origin.

A hostile or broken peer can therefore only waste time. It cannot change what gets installed.

**Discovery.** Each cache advertises a DNS-SD service, `_daemonarchy-cache._tcp`, through Avahi, with TXT records for the protocol version, the feed families it holds (for example `packages-16-aarch64-1.7`) and its port. Clients browse the service, keep a short list, and prefer the nearest answers. Browsing and advertising are limited to the local link; nothing is registered with an outside service.

**Serving.** A small read-only HTTP service serves files addressed by digest from the local package store: `GET /<family>/<digest>`. It has no write, list-all or proxy mode, and serves only content that is already in the store and listed in a verified catalogue. It runs unprivileged and in its own jail.

**Policy.** On by default, because the goal is a first-class service, with a documented off switch and bandwidth and disk limits. A machine on a metered link, or one the operator marks untrusted, neither serves nor asks.

**Failure behaviour.** No peers, a slow peer or a bad peer must never make an install slower than going straight to the origin by more than a short fixed timeout, and must never fail an install.

## Phases

1. **Protocol and verifier, package-manager independent.** A fetch function that takes a verified catalogue and a peer list and returns verified bytes, with tests that include a peer serving wrong bytes, a slow peer and no peers.
2. **Discovery.** Advertise and browse `_daemonarchy-cache._tcp`; test with two hosts, and with Avahi absent.
3. **Serving** from the local store, in a jail, with limits.
4. **Wire into the installer and `pkg`**, preferring peers to `pkg.FreeBSD.org` and the release feeds, and keeping the existing mirror list as the fallback.
5. **Repeat on Nix** once NIX-001 lands: the same service over `narinfo` and NAR digests.

## Status

- **Phase 1 (protocol and verifier): implemented as a library**, `scripts/peer-fetch.py` (retired; see [the C++ distribution tools](../../build/README.md)), with 12 tests
  (`tests/peer-fetch.py`, Bazel target `//tests:peer_fetch_py`) that pass on Linux and natively on FreeBSD (amd64). The tests cover a good peer, no
  peers, wrong bytes, every peer wrong, a missing and an unreachable peer, a slow peer, a peer that trickles bytes, many slow peers against the total
  budget, an oversized answer, a peer dropped for the run, nothing matching anywhere, and malformed input. Writing them found one bug in the first
  version, a read that blocked past the deadline; it is fixed. Peers are passed in; nothing discovers them, serves anything or is wired into the
  installer or `pkg`.
- **Phase 3 (serving): implemented as a library and a command**, `scripts/peer-serve.py` (retired; see [the C++ distribution tools](../../build/README.md)), with 12 tests
  (`tests/peer-serve.py`, `//tests:peer_serve_py`). It serves `GET /<family>/<digest>` only when the digest is in a catalogue the caller passes in, the
  file exists and its SHA-256 still matches; it refuses listing, writes, symlinks and any other path, and answers 503 beyond a client limit. A
  test fetches through it with the phase 1 client. Not done: running it in a jail, disk and bandwidth policy beyond a per-transfer rate, the off
  switch, and anything that loads or verifies a catalogue (the caller must).
- **Phase 2 (discovery): implemented as a library**, `scripts/peer-discover.py` (retired; see [the C++ distribution tools](../../build/README.md)), with 14 tests
  (`tests/peer-discover.py`, `//tests:peer_discover_py`). `discover(family)` browses `_daemonarchy-cache._tcp` with `avahi-browse`, keeps peers that
  speak `v=1` and list the family, and returns base URLs for the phase 1 client; no Avahi, a hang or a failure gives no peers, never an exception.
  `advertise_command` builds the `avahi-publish` line. The parsing and filtering are tested on fixtures. The one live test (advertise, find, withdraw)
  ran and passed on msibsd.local (amd64, FreeBSD, with `avahi-daemon`) and is skipped where Avahi is not usable, so **two machines finding each
  other across the network was then shown by hand (below).
- **Cross-host run (2026-12-17, by hand, not a repeatable test).** On `msibsd.local` (amd64) `peer-serve.py` served a 300,000-byte random file from a
  store, listed in a one-entry catalogue, on port 18731, and `avahi-publish` advertised `_daemonarchy-cache._tcp` with `v=1` and a throwaway family. On
  `freebsd.local` (amd64, same /23 subnet) `discover` returned `http://10.11.100.55:18731` and `fetch`, with the origin set to a dead address, returned
  the 300,000 bytes with a matching SHA-256 from that peer; a digest not in the catalogue was refused with HTTP 404 and, with the origin also dead,
  raised `FetchError`. Both processes were stopped by their process IDs and the test files removed afterwards. Both hosts run FreeBSD 16.0-CURRENT with
  `avahi-daemon`; this was one pair on one link, with random bytes rather than a signed package set, and nothing was installed from it.
- **Nix NAR over the same service (2026-12-18, by hand, phase 5 evidence).** Nix's `narHash` for a store path is the SHA-256 of its NAR, so the digest-addressed
  scheme carries Nix content with no change to the scripts: the catalogue entry is the `narHash` from `nix path-info --json` (checked equal to the hash of
  `nix nar pack` output, `b07a6c9a…09f8`). On `msibsd.local` `peer-serve.py` served the NAR of the Bazel-built `echo` package (8,872 bytes) under family
  `nix-x86_64-freebsd`, advertised by `avahi-publish`. On `freebsd.local`, `discover` found the peer, `fetch` with a dead origin returned the verified bytes, an
  unlisted digest raised `FetchError`, and `nix-store --restore` gave a `bin/echo` with the same SHA-256 as the Bazel binary (`87cab035…e5`), which ran. Both
  processes were stopped by PID and the files removed. **Not done:** importing the path into the second host's store with registration (`nix-store --import`
  or `nix copy`), a signed `narinfo` as the catalogue, closures with references, and any of it in the installer or a Nix substituter.
- **DIST-001 routes (2026-12-20): implemented and tested, not wired into the installer.** `peer-serve.py` also serves the distribution objects of
  [the distribution format](distribution-format.md) from an object store (`chunks/<aa>/<sha256>.zst`, `paths/<sha256>.json`, `sets/<sha256>.json`, what
  `build/dist/dist.py pack` writes): `peer-serve.py STORE --dist DIR --set DIGEST [--set DIGEST ...]` answers `GET /chunks/<sha256>`, `/paths/<sha256>` and
  `/sets/<sha256>`. The operator names the set manifests (the catalogue, which the caller must have verified); the server reads them and the path
  manifests they list, checks each against its digest and serves only the manifests and chunks reachable from them. A chunk is sent only after it
  decompresses to the size and SHA-256 its path manifest records, and a manifest only if it still hashes to its name; anything else, including a
  damaged file, is a 404. Paths other than `/<family>/<digest>` with 64 lowercase hex characters, symlinks, listing, writes and a request over the client
  limit are refused as before (404, 405, 503). Discovery is unchanged (`_daemonarchy-cache._tcp`, `v=1`, family list). The client side is
  `build/dist/dist.py`: `unpack`, `verify` and `stat` take several `--from` sources (a directory or an http(s) base URL) tried in order for every object,
  so peers come first and a base URL last; an http source asks the route and, on a 404, the object-store name (`chunks/<aa>/<sha256>.zst`, which S3
  serves), and remembers which answered. The read itself is `peer-fetch.py`'s new `read_url` (bounded size, wall-clock limit); the verification is done
  by `dist.py` against the manifests, because a chunk is named by the digest of its uncompressed bytes (`peer-fetch.fetch` also takes a `verify`
  callback for that). A source that is unreachable, too slow or returns wrong bytes three times is skipped for the rest of the run; a source that simply
  lacks an object (404) is not penalised, and that object is taken from the next source. `dist.py unpack --discover FAMILY` puts the peers found by
  `peer-discover.py` ahead of the `--from` sources. Tests: `build/tests/test_dist_peer.py` (19 tests, `//build/tests:dist_peer_test`): the three routes,
  objects outside the listed sets, path traversal and malformed requests, read-only, a damaged or misnamed chunk on the server's disk, a tampered manifest,
  a first source that lacks chunks with the second providing them, a peer then a static base URL in the S3 layout, a corrupted chunk, a chunk under the wrong digest, a
  manifest under the wrong digest, an oversized answer, a decompression bomb, an unreachable peer, the `verify` callback and the command line.
  **Not done:** signing, a catalogue loader that verifies a signature, parallel or resumable fetching, bandwidth policy, and use in the installer.
- Phases 4 and 5 are not started as product work. The acceptance list below is not met: no two machines have exchanged package bytes.

## Acceptance

- Two machines on one network: the second installs a package set without contacting the origin for package bytes, while still fetching and verifying the catalogue from the origin.
- A peer that serves corrupted bytes is rejected and the install still succeeds.
- Removing Avahi, or all peers, leaves installs working with the same result as today.
- The cache does not serve a file outside a verified catalogue.

## Open questions

- **Which catalogue.** Phase 4 depends on what NIX-001 and the 1.7 base decide; the design above is the same for `pkg` and Nix but the catalogue differs.
- **Privacy.** Browsing tells neighbours what a machine wants; digests are per package and are not secret. Whether that is acceptable on shared networks is an operator decision.
- **Scope beyond one link.** Only the local link is proposed; routed or wide-area peering is not.

## Operator direction on testing (2026-12-17)

The installer's cache discovery is to be tested against a full Nix package cache generated on a
builder host by the Bazel rules (see [the release engineering plan](releng-bazel-nix-plan.md)). Three
cases are in scope: discovering caches on the local network, being pointed at an upstream cache
explicitly, and both together. Nothing is implemented or tested yet.
