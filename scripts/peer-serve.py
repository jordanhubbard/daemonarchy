#!/usr/bin/env python3
"""Serve package content by digest to LAN peers: read-only, catalogue-bound (CACHE-001, phase 3).

``GET /<family>/<digest>`` returns the file ``<store>/<family>/<digest>`` and nothing else. It answers only when
the digest is in the verified catalogue the operator loaded for that family AND the file exists AND its SHA-256
still matches (a corrupted store file is never sent). There is no listing, no write, no proxy, and no path other
than family/digest, so a request cannot reach anything outside the store. At most ``max_clients`` transfers run at
once; further requests get 503 rather than queueing. This module serves what it is told to; it does not fetch a
catalogue or check a signature, so the caller must pass only a catalogue it has verified.
Design: docs/roadmap/package-cache-design.md.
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


def make_server(store, catalogue, host="127.0.0.1", port=0, max_clients=8, rate=None):
    """Return an HTTPServer. ``catalogue`` maps family -> set of allowed digests. ``rate`` is bytes per second or None."""
    store = os.path.realpath(store)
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

        def do_GET(self):
            parts = self.path.split("/")
            if len(parts) != 3 or parts[0] != "" or not FAMILY.match(parts[1]) or not DIGEST.match(parts[2]):
                return self.refuse(404)
            family, digest = parts[1], parts[2]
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
    parser.add_argument("catalogue", help="JSON file: {family: [digest, ...]} from a catalogue the caller has verified")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=0)
    parser.add_argument("--max-clients", type=int, default=8)
    parser.add_argument("--rate", type=int, default=None, help="bytes per second per transfer")
    args = parser.parse_args()
    with open(args.catalogue) as f:
        catalogue = {k: set(v) for k, v in json.load(f).items()}
    server = make_server(args.store, catalogue, args.host, args.port, args.max_clients, args.rate)
    print(f"serving on http://{args.host}:{server.server_address[1]}", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        sys.exit(0)
