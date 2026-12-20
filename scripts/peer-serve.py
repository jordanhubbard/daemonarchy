#!/usr/bin/env python3
"""Serve package content by digest to LAN peers: read-only, catalogue-bound (CACHE-001, phase 3).

``GET /<family>/<digest>`` returns the file ``<store>/<family>/<digest>`` and nothing else. It answers only when
the digest is in the verified catalogue the operator loaded for that family AND the file exists AND its SHA-256
still matches (a corrupted store file is never sent). There is no listing, no write, no proxy, and no path other
than family/digest, so a request cannot reach anything outside the store. At most ``max_clients`` transfers run at
once; further requests get 503 rather than queueing. This module serves what it is told to; it does not fetch a
catalogue or check a signature, so the caller must pass only a catalogue it has verified.
Design: docs/roadmap/package-cache-design.md.

DIST-001 objects (docs/roadmap/distribution-format.md) are served from an object store laid out as
``chunks/<aa>/<sha256>.zst``, ``paths/<sha256>.json``, ``sets/<sha256>.json`` (what ``build/dist/dist.py pack`` writes)
under ``GET /chunks/<sha256>``, ``/paths/<sha256>`` and ``/sets/<sha256>``. The operator names the set digests to serve; the
server reads those set manifests and the path manifests they list (each checked against its digest), and serves only the
manifests and chunks reachable from them. A chunk is sent only after it decompresses to bytes with the digest and size its
path manifest records; a manifest only if it still hashes to its name. Same limits as above: no listing, read-only, a
fixed number of transfers.
"""
import hashlib
import http.server
import os
import re
import threading
import time

FAMILY = re.compile(r"[A-Za-z0-9][A-Za-z0-9._-]{0,127}\Z")
DIGEST = re.compile(r"[0-9a-f]{64}\Z")
CHUNK = 1 << 16


def file_digest(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for block in iter(lambda: f.read(CHUNK), b""):
            h.update(block)
    return h.hexdigest()


def load_dist():
    """The DIST-001 module, found next to this repository's scripts/ (the reader and the server share one definition)."""
    import importlib.util
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "dist", "dist.py")
    spec = importlib.util.spec_from_file_location("dist_format", path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def dist_catalogue(dist_store, set_digests):
    """Read ``set_digests`` and what they list from ``dist_store``; return (manifest digests, {chunk digest: size}).

    Every manifest is checked against its digest and canonical form, so a tampered manifest stops the server at start."""
    dist = load_dist()
    source = dist.DirSource(dist_store)
    sets, paths, chunks = set(), set(), {}
    for set_digest in set_digests:
        if not DIGEST.match(set_digest):
            raise ValueError(f"bad set digest {set_digest!r}")
        manifest = dist.parse_manifest(source.get(f"sets/{set_digest}.json", 64 << 20), set_digest, "set")
        sets.add(set_digest)
        for path_digest in manifest["paths"]:
            path_manifest = dist.parse_manifest(source.get(f"paths/{path_digest}.json", 64 << 20), path_digest, "path")
            paths.add(path_digest)
            for digest, size in path_manifest["chunks"]:
                chunks[digest] = size
    return {"sets": sets, "paths": paths}, chunks


def make_server(store, catalogue, host="127.0.0.1", port=0, max_clients=8, rate=None, dist_store=None, dist_sets=()):
    """Return an HTTPServer. ``catalogue`` maps family -> set of allowed digests. ``rate`` is bytes per second or None.

    With ``dist_store`` and ``dist_sets`` it also serves the DIST-001 objects reachable from those set manifests."""
    store = os.path.realpath(store)
    dist = dist_root = dist_ok = chunk_size = codec = None
    if dist_store is not None:
        dist, dist_root = load_dist(), os.path.realpath(dist_store)
        dist_ok, chunk_size = dist_catalogue(dist_root, dist_sets)
        codec = dist.Zstd()
    allowed = {family: frozenset(digests) for family, digests in catalogue.items()}
    slots = threading.BoundedSemaphore(max_clients)

    class Handler(http.server.BaseHTTPRequestHandler):
        server_version = "daemonarchy-cache"
        sys_version = ""

        def log_message(self, *args):
            pass

        def refuse(self, code):
            self.send_response(code)
            self.send_header("Content-Length", "0")
            self.end_headers()

        def dist_body(self, family, digest):
            """The verified bytes of a DIST-001 object, or None. Never reads outside ``dist_root``."""
            if family == "chunks":
                if digest not in chunk_size:
                    return None
                rel = f"chunks/{digest[:2]}/{digest}.zst"
            elif digest in dist_ok[family]:
                rel = f"{family}/{digest}.json"
            else:
                return None
            path = os.path.join(dist_root, rel)
            if os.path.realpath(path) != path or not os.path.isfile(path):
                return None
            limit = (chunk_size[digest] + (chunk_size[digest] >> 3) + 4096) if family == "chunks" else 64 << 20
            if os.path.getsize(path) > limit:
                return None
            with open(path, "rb") as f:
                body = f.read()
            try:
                if family == "chunks":
                    raw = codec.decompress(body, chunk_size[digest])
                    if len(raw) != chunk_size[digest] or hashlib.sha256(raw).hexdigest() != digest:
                        return None
                else:
                    dist.parse_manifest(body, digest, family[:-1])      # raises unless digest and canonical form hold
            except Exception:
                return None                                      # damaged on disk: not passed on
            return body

        def serve_dist(self, family, digest):
            if not slots.acquire(blocking=False):
                return self.refuse(503)
            try:
                body = self.dist_body(family, digest)
                if body is None:
                    return self.refuse(404)
                try:
                    self.send_response(200)
                    self.send_header("Content-Type", "application/octet-stream")
                    self.send_header("Content-Length", str(len(body)))
                    self.end_headers()
                    for i in range(0, len(body), CHUNK):
                        self.wfile.write(body[i:i + CHUNK])
                        if rate:
                            time.sleep(min(CHUNK, len(body) - i) / rate)
                except OSError:
                    pass
            finally:
                slots.release()

        def do_GET(self):
            parts = self.path.split("/")
            if len(parts) != 3 or parts[0] != "" or not FAMILY.match(parts[1]) or not DIGEST.match(parts[2]):
                return self.refuse(404)
            family, digest = parts[1], parts[2]
            if dist is not None and family in ("chunks", "paths", "sets"):
                return self.serve_dist(family, digest)
            if digest not in allowed.get(family, ()):
                return self.refuse(404)                          # not in a verified catalogue: never served
            path = os.path.join(store, family, digest)
            if os.path.realpath(path) != path or not os.path.isfile(path):   # a symlink or a missing file
                return self.refuse(404)
            if not slots.acquire(blocking=False):
                return self.refuse(503)
            try:
                try:
                    if file_digest(path) != digest:
                        return self.refuse(404)                  # the store file is damaged: do not pass it on
                    size = os.path.getsize(path)
                    self.send_response(200)
                    self.send_header("Content-Type", "application/octet-stream")
                    self.send_header("Content-Length", str(size))
                    self.end_headers()
                    with open(path, "rb") as f:
                        for block in iter(lambda: f.read(CHUNK), b""):
                            self.wfile.write(block)
                            if rate:
                                time.sleep(len(block) / rate)
                except OSError:
                    pass
            finally:
                slots.release()

        def _no(self):
            self.refuse(405)

        do_POST = do_PUT = do_DELETE = do_PATCH = _no

    return http.server.ThreadingHTTPServer((host, port), Handler)


if __name__ == "__main__":
    import argparse
    import json
    import sys
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("store")
    parser.add_argument("catalogue", nargs="?", default=None,
                        help="JSON file: {family: [digest, ...]} from a catalogue the caller has verified")
    parser.add_argument("--dist", help="DIST-001 object store to serve under /chunks, /paths and /sets")
    parser.add_argument("--set", action="append", default=[], help="a set manifest digest to serve (repeatable)")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=0)
    parser.add_argument("--max-clients", type=int, default=8)
    parser.add_argument("--rate", type=int, default=None, help="bytes per second per transfer")
    args = parser.parse_args()
    catalogue = {}
    if args.catalogue:
        with open(args.catalogue) as f:
            catalogue = {k: set(v) for k, v in json.load(f).items()}
    if bool(args.dist) != bool(args.set):
        parser.error("--dist and --set go together")
    server = make_server(args.store, catalogue, args.host, args.port, args.max_clients, args.rate, args.dist, args.set)
    print(f"serving on http://{args.host}:{server.server_address[1]}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        sys.exit(0)
