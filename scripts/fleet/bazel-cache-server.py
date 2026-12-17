#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Throwaway Bazel HTTP remote cache for a trial: GET/HEAD/PUT /ac/<sha256> and /cas/<sha256> in a directory.

    bazel-cache-server.py DIR PORT [HOST]

Unauthenticated and plain HTTP.  Bind to HOST (default 127.0.0.1); pass 0.0.0.0 only on a trusted network, and stop
it by its process id when the trial ends.  It speaks HTTP/1.1, which Bazel's client requires.
"""
import hashlib, http.server, os, re, sys

PAT = re.compile(r"/(ac|cas)/([0-9a-f]{64})\Z")


def make_handler(root):
    for sub in ("ac", "cas"):
        os.makedirs(os.path.join(root, sub), exist_ok=True)

    class H(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *a):
            pass

        def path_for(self):
            m = PAT.match(self.path)
            return (m.group(1), m.group(2), os.path.join(root, m.group(1), m.group(2))) if m else None

        def reply(self, code, body=b"", head=False):
            self.send_response(code)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            if body and not head:
                self.wfile.write(body)

        def do_GET(self, head=False):
            p = self.path_for()
            if not p or not os.path.isfile(p[2]):
                return self.reply(404)
            with open(p[2], "rb") as f:
                self.reply(200, f.read(), head)

        def do_HEAD(self):
            self.do_GET(head=True)

        def do_PUT(self):
            p = self.path_for()
            body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
            if not p or (p[0] == "cas" and hashlib.sha256(body).hexdigest() != p[1]):
                return self.reply(400)
            tmp = p[2] + ".tmp"
            with open(tmp, "wb") as f:
                f.write(body)
            os.replace(tmp, p[2])
            self.reply(200)

    return H


if __name__ == "__main__":
    root, port = os.path.abspath(sys.argv[1]), int(sys.argv[2])
    host = sys.argv[3] if len(sys.argv) > 3 else "127.0.0.1"
    http.server.ThreadingHTTPServer((host, port), make_handler(root)).serve_forever()
