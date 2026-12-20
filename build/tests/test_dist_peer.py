#!/usr/bin/env python3
"""Tests for the DIST-001 peer routes: scripts/peer-serve.py serves /chunks, /paths and /sets, and build/dist/dist.py reads
them from a list of sources (peers first, then a base URL), verifying every object whichever source answered.

Run: python3 build/tests/test_dist_peer.py   (also registered as //build/tests:dist_peer_test)."""
import functools
import hashlib
import http.client
import http.server
import importlib.util
import json
import os
import pathlib
import random
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import unittest

ROOT = pathlib.Path(__file__).absolute().parents[2]     # not resolve(): under Bazel the runfiles tree holds the files


def load(name, *parts):
    spec = importlib.util.spec_from_file_location(name, ROOT.joinpath(*parts))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


dist = load("dist", "build", "dist", "dist.py")
ps = load("peer_serve", "scripts", "peer-serve.py")
pf = load("peer_fetch", "scripts", "peer-fetch.py")
STORE = {"min": 8192, "avg": 32768, "max": 131072}
HASHES = ["0" * 32, "1" * 32]


def make_tree(root):
    os.makedirs(root / "lib")
    (root / "lib" / "data.bin").write_bytes(random.Random(7).randbytes(400_000))
    (root / "README").write_text("peer routes\n")
    return root


def serve_http(handler):
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server, "http://127.0.0.1:%d" % server.server_address[1]


def evil(responder):
    """A server that answers every GET with ``responder(path) -> (status, body)``."""
    class Handler(http.server.BaseHTTPRequestHandler):
        def log_message(self, *a):
            pass

        def do_GET(self):
            status, body = responder(self.path)
            self.send_response(status)
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
    return Handler


def raw_get(base, path):
    host, port = base[len("http://"):].split(":")
    conn = http.client.HTTPConnection(host, int(port), timeout=5)
    conn.request("GET", path)
    response = conn.getresponse()
    body = response.read()
    conn.close()
    return response.status, body


class PeerRoutes(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = pathlib.Path(tempfile.mkdtemp(prefix="dist-peer-"))
        cls.tree = make_tree(cls.tmp / (HASHES[0] + "-demo-1.0"))
        cls.full = cls.tmp / "full"
        cls.digest = dist.pack(dist.ChunkStore(cls.full, dist.Zstd()), [str(cls.tree)], "demo", "1.0", params=STORE)
        cls.set = json.loads((cls.full / "sets" / (cls.digest + ".json")).read_bytes())
        cls.path_digest = cls.set["paths"][0]
        cls.path = json.loads((cls.full / "paths" / (cls.path_digest + ".json")).read_bytes())
        cls.chunks = [c[0] for c in cls.path["chunks"]]
        assert len(cls.chunks) >= 4

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, ignore_errors=True)

    def setUp(self):
        self.work = pathlib.Path(tempfile.mkdtemp(dir=self.tmp))
        self.servers = []

    def tearDown(self):
        for server in self.servers:
            server.shutdown()
            server.server_close()

    def peer(self, store, **kw):
        server = ps.make_server(store, {}, dist_store=store, dist_sets=[self.digest], **kw)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.servers.append(server)
        return "http://127.0.0.1:%d" % server.server_address[1]

    def serve(self, handler):
        server, base = serve_http(handler)
        self.servers.append(server)
        return base

    def copy_store(self, name, drop=()):
        dest = self.work / name
        shutil.copytree(self.full, dest)
        for digest in drop:
            (dest / "chunks" / digest[:2] / (digest + ".zst")).unlink()
        return dest

    def assertInstalled(self, target):
        self.assertEqual((target / self.tree.name / "lib" / "data.bin").read_bytes(), (self.tree / "lib" / "data.bin").read_bytes())

    # ---- the server

    def test_routes_serve_the_stored_bytes(self):
        base = self.peer(self.full)
        for route, rel in (("sets/" + self.digest, "sets/%s.json" % self.digest),
                           ("paths/" + self.path_digest, "paths/%s.json" % self.path_digest),
                           ("chunks/" + self.chunks[0], "chunks/%s/%s.zst" % (self.chunks[0][:2], self.chunks[0]))):
            status, body = raw_get(base, "/" + route)
            self.assertEqual(status, 200)
            self.assertEqual(body, (self.full / rel).read_bytes())

    def test_only_what_the_listed_sets_reach_is_served(self):
        store = self.copy_store("extra")
        stray = b"on disk, in no listed set " * 50
        d = hashlib.sha256(stray).hexdigest()
        (store / "chunks" / d[:2]).mkdir(exist_ok=True)
        (store / "chunks" / d[:2] / (d + ".zst")).write_bytes(dist.Zstd().compress(stray))
        other = {"format": dist.FORMAT, "kind": "set", "name": "x", "version": "1", "paths": [], "signatures": []}
        other_digest = dist.ChunkStore(store).put_manifest("sets", other)
        base = self.peer(store)
        self.assertEqual(raw_get(base, "/chunks/" + d)[0], 404)
        self.assertEqual(raw_get(base, "/sets/" + other_digest)[0], 404)
        self.assertEqual(raw_get(base, "/chunks/" + "e" * 64)[0], 404)

    def test_traversal_and_malformed_requests_are_refused(self):
        (self.tmp / "secret").write_bytes(b"outside the store")
        base = self.peer(self.full)
        d = self.chunks[0]
        for path in ("/chunks/../secret", "/chunks/..%2fsecret", "/chunks/%2e%2e/secret", "/../secret",
                     "/chunks/" + d + "/../" + d, "/chunks//" + d, "/chunks/" + d.upper(), "/chunks/" + d[:-1],
                     "/chunks/" + d + ".zst", "/chunks/%s/%s.zst" % (d[:2], d), "/paths/" + self.path_digest + ".json",
                     "/sets", "/", "/chunks/", "/chunks/" + "0" * 63 + "/", "/sets/..", "/chunks/" + d + "%00"):
            status, body = raw_get(base, path)
            self.assertEqual(status, 404, path)
            self.assertNotIn(b"outside the store", body)

    def test_the_server_is_read_only(self):
        base = self.peer(self.full)
        host, port = base[len("http://"):].split(":")
        for method in ("POST", "PUT", "DELETE"):
            conn = http.client.HTTPConnection(host, int(port), timeout=5)
            conn.request(method, "/chunks/" + self.chunks[0], body=b"x")
            self.assertEqual(conn.getresponse().status, 405)
            conn.close()

    def test_a_damaged_chunk_on_disk_is_never_sent(self):
        store = self.copy_store("damaged")
        d = self.chunks[1]
        f = store / "chunks" / d[:2] / (d + ".zst")
        f.write_bytes(f.read_bytes()[:-9] + b"corrupted")            # damaged frame
        base = self.peer(store)
        self.assertEqual(raw_get(base, "/chunks/" + d)[0], 404)
        e = self.chunks[2]
        g = store / "chunks" / e[:2] / (e + ".zst")
        g.write_bytes(dist.Zstd().compress(b"valid zstd, wrong content"))   # a valid frame under the wrong name
        self.assertEqual(raw_get(base, "/chunks/" + e)[0], 404)
        self.assertEqual(raw_get(base, "/chunks/" + self.chunks[0])[0], 200)

    def test_a_tampered_manifest_stops_the_server_at_start(self):
        store = self.copy_store("tampered")
        f = store / "paths" / (self.path_digest + ".json")
        f.write_bytes(f.read_bytes().replace(b"demo-1.0", b"demo-1.1"))
        with self.assertRaisesRegex(Exception, "digest mismatch"):       # the server's copy of dist.py has its own DistError
            ps.make_server(store, {}, dist_store=store, dist_sets=[self.digest])

    # ---- the client

    def test_unpack_from_a_peer(self):
        base = self.peer(self.full)
        sources = dist.Sources([base])
        dist.unpack(self.digest, sources, str(self.work / "t"))
        self.assertInstalled(self.work / "t")
        self.assertEqual(sources.served, {base: 1 + 1 + len(self.chunks)})
        self.assertEqual(sources.sources[0].layout, "route")

    def test_a_chunk_the_first_source_lacks_comes_from_the_second(self):
        missing = {self.chunks[0], self.chunks[3]}
        first = self.peer(self.copy_store("lacks", drop=missing))
        second = self.peer(self.full)
        sources = dist.Sources([first, second])
        dist.unpack(self.digest, sources, str(self.work / "t"))
        self.assertInstalled(self.work / "t")
        self.assertEqual(sources.served[second], len(missing))
        self.assertEqual(sources.served[first], 2 + len(self.chunks) - len(missing))

    def test_peers_first_then_a_base_url_in_the_object_store_layout(self):
        peer = self.peer(self.copy_store("lacks2", drop=[self.chunks[1]]))
        handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(self.full))
        handler.log_message = lambda *a: None
        static = self.serve(handler)                              # what S3 serves: chunks/<aa>/<sha>.zst only
        sources = dist.Sources([peer, static])
        dist.unpack(self.digest, sources, str(self.work / "t"))
        self.assertInstalled(self.work / "t")
        self.assertEqual(sources.served[static], 1)
        self.assertEqual(sources.sources[1].layout, "store")

    def test_a_corrupted_chunk_from_a_peer_is_refused_and_the_next_source_used(self):
        bad = self.chunks[0]
        good_blob = (self.full / "chunks" / bad[:2] / (bad + ".zst")).read_bytes()
        liar = self.serve(evil(lambda p: (200, good_blob[:-5] + b"XXXXX") if p == "/chunks/" + bad else (404, b"")))
        sources = dist.Sources([liar, self.peer(self.full)])
        dist.unpack(self.digest, sources, str(self.work / "t"))
        self.assertInstalled(self.work / "t")
        self.assertTrue(any(liar in f and ("mismatch" in f or "damaged" in f or "Zstd" in f) for f in sources.failures), sources.failures)

    def test_only_a_corrupting_source_installs_nothing(self):
        def respond(path):
            for kind, d in (("sets", self.digest), ("paths", self.path_digest)):
                if path == "/%s/%s" % (kind, d):
                    return 200, (self.full / kind / (d + ".json")).read_bytes()
            if path.startswith("/chunks/"):
                return 200, dist.Zstd().compress(b"not the chunk you asked for")
            return 404, b""
        target = self.work / "t"
        with self.assertRaisesRegex(dist.DistError, "no source delivered"):
            dist.unpack(self.digest, [self.serve(evil(respond))], str(target))
        self.assertEqual(list(target.iterdir()) if target.exists() else [], [])

    def test_a_chunk_served_under_the_wrong_digest_is_refused(self):
        a, b = self.chunks[0], self.chunks[1]
        blob_b = (self.full / "chunks" / b[:2] / (b + ".zst")).read_bytes()      # b's bytes offered as a
        sources = dist.Sources([self.serve(evil(lambda p: (200, blob_b) if p == "/chunks/" + a else (404, b"")))])
        with self.assertRaisesRegex(dist.DistError, "digest or size mismatch"):
            sources.chunk(a, self.path["chunks"][0][1])

    def test_a_manifest_under_the_wrong_digest_is_refused(self):
        other = {"format": dist.FORMAT, "kind": "set", "name": "x", "version": "1", "paths": [], "signatures": []}
        wrong = dist.canonical(other)                                # a well-formed set, but not the one asked for
        sources = dist.Sources([self.serve(evil(lambda p: (200, wrong)))])
        with self.assertRaisesRegex(dist.DistError, "digest mismatch"):
            sources.manifest("sets", self.digest)
        self.assertEqual(self.digest != self.path_digest, True)

    def test_an_oversized_answer_is_cut_off(self):
        size = self.path["chunks"][0][1]
        sources = dist.Sources([self.serve(evil(lambda p: (200, b"A" * (size * 3))))])
        with self.assertRaisesRegex(dist.DistError, "more than"):
            sources.chunk(self.chunks[0], size)

    def test_a_decompression_bomb_is_bounded(self):
        size = self.path["chunks"][0][1]
        bomb = dist.Zstd().compress(b"\0" * (64 << 20))
        self.assertLess(len(bomb), size)
        sources = dist.Sources([self.serve(evil(lambda p: (200, bomb)))])
        with self.assertRaisesRegex(dist.DistError, "mismatch"):
            sources.chunk(self.chunks[0], size)

    def test_object_names_cannot_leave_the_store(self):
        for rel in ("chunks/../secret", "chunks/ab/../../secret", "paths/../x.json", "chunks/" + "a" * 64):
            with self.assertRaises(dist.DistError):
                dist.route_of(rel)
        self.assertEqual(dist.route_of("chunks/%s/%s.zst" % (self.chunks[0][:2], self.chunks[0])), "chunks/" + self.chunks[0])
        self.assertEqual(dist.route_of("sets/%s.json" % self.digest), "sets/" + self.digest)
        sources = dist.Sources([str(self.full)])
        with self.assertRaises(dist.DistError):
            sources.manifest("sets", "../../" + "a" * 60)

    def test_an_unreachable_peer_is_dropped_after_a_few_failures(self):
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        dead = "http://127.0.0.1:%d" % s.getsockname()[1]
        s.close()                                                  # nothing listens there
        sources = dist.Sources([dead, self.peer(self.full)])
        dist.unpack(self.digest, sources, str(self.work / "t"))
        self.assertInstalled(self.work / "t")
        self.assertEqual(sources.strikes[dead], dist.Sources.STRIKES)
        self.assertNotIn(dead, sources.served)

    def test_peer_fetch_verify_callback(self):
        base = self.peer(self.full)
        d = self.chunks[0]
        size = self.path["chunks"][0][1]
        check = lambda blob: hashlib.sha256(dist.Zstd().decompress(blob, size)).hexdigest() == d
        got = pf.fetch("chunks", d, [base], "http://127.0.0.1:9", verify=check)
        self.assertEqual(got.source, base)
        with self.assertRaises(pf.FetchError):
            pf.fetch("chunks", self.chunks[1], [base], "http://127.0.0.1:9", verify=check)    # wrong chunk for this check

    def test_cli_serve_and_unpack_with_two_sources(self):
        store = self.copy_store("cli", drop=[self.chunks[2]])
        proc = subprocess.Popen([sys.executable, str(ROOT / "scripts" / "peer-serve.py"), str(store), "--dist", str(store),
                                 "--set", self.digest, "--port", "0"], stdout=subprocess.PIPE, text=True)
        try:
            url = re.search(r"http://\S+", proc.stdout.readline()).group(0)
            out = subprocess.run([sys.executable, str(ROOT / "build" / "dist" / "dist.py"), "unpack", self.digest,
                                  "--from", url, "--from", str(self.full), "--target", str(self.work / "t")],
                                 capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stderr)
            self.assertIn("objects served by", out.stderr)
            self.assertInstalled(self.work / "t")
        finally:
            proc.terminate()
            proc.wait()
            proc.stdout.close()


if __name__ == "__main__":
    unittest.main()
