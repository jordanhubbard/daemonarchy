#!/usr/bin/env python3
"""Tests for scripts/peer-serve.py: it serves only catalogue-listed, intact files, by digest, read-only (CACHE-001, phase 3)."""
import hashlib
import http.client
import importlib.util
import os
import pathlib
import tempfile
import threading
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


def load(name, file):
    spec = importlib.util.spec_from_file_location(name, ROOT / "scripts" / file)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


ps, pf = load("peer_serve", "peer-serve.py"), load("peer_fetch", "peer-fetch.py")
FAMILY = "packages-16-amd64-1.7"
GOOD = b"a package " * 3000
GOOD_D = hashlib.sha256(GOOD).hexdigest()
UNLISTED = b"on disk but not in the catalogue " * 100
UNLISTED_D = hashlib.sha256(UNLISTED).hexdigest()
DAMAGED_D = hashlib.sha256(b"what the catalogue promised").hexdigest()


class PeerServeTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.store = pathlib.Path(self.tmp.name) / "store"
        (self.store / FAMILY).mkdir(parents=True)
        (self.store / FAMILY / GOOD_D).write_bytes(GOOD)
        (self.store / FAMILY / UNLISTED_D).write_bytes(UNLISTED)
        (self.store / FAMILY / DAMAGED_D).write_bytes(b"bit rot")           # name says one thing, bytes another
        (pathlib.Path(self.tmp.name) / "secret").write_bytes(b"outside the store")
        self.catalogue = {FAMILY: {GOOD_D, DAMAGED_D}}

    def start(self, **kw):
        server = ps.make_server(self.store, self.catalogue, **kw)
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(lambda: (server.shutdown(), server.server_close()))
        self.port = server.server_address[1]
        return server

    def raw(self, method, path):
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        conn.request(method, path)
        response = conn.getresponse()
        body = response.read()
        conn.close()
        return response.status, body

    def test_a_listed_intact_file_is_served(self):
        self.start()
        self.assertEqual(self.raw("GET", f"/{FAMILY}/{GOOD_D}"), (200, GOOD))

    def test_a_file_on_disk_but_not_in_the_catalogue_is_not_served(self):
        self.start()
        self.assertEqual(self.raw("GET", f"/{FAMILY}/{UNLISTED_D}")[0], 404)

    def test_a_listed_file_whose_bytes_no_longer_match_is_not_served(self):
        self.start()
        self.assertEqual(self.raw("GET", f"/{FAMILY}/{DAMAGED_D}")[0], 404)

    def test_an_unknown_family_is_not_served(self):
        self.start()
        self.assertEqual(self.raw("GET", f"/other-family/{GOOD_D}")[0], 404)

    def test_paths_that_are_not_family_and_digest_are_refused_and_reach_nothing_else(self):
        self.start()
        for path in ["/", f"/{FAMILY}", f"/{FAMILY}/", f"/{FAMILY}/../secret", f"/../secret", f"/{FAMILY}/{GOOD_D}/x",
                     f"/{FAMILY}/{GOOD_D.upper()}", f"/%2e%2e/secret", f"/{FAMILY}/..%2fsecret",
                     "/" + "a" * 5000, f"/{FAMILY}/{GOOD_D}?x=1"]:
            status, body = self.raw("GET", path)
            self.assertEqual(status, 404, path)
            self.assertNotIn(b"outside the store", body, path)

    def test_leading_slashes_collapse_to_the_same_listed_file_and_nothing_more(self):
        self.start()            # http.server rewrites //x to /x; that is the same catalogue-listed resource, not a way out
        self.assertEqual(self.raw("GET", f"//{FAMILY}/{GOOD_D}"), (200, GOOD))
        self.assertEqual(self.raw("GET", f"//{FAMILY}/{UNLISTED_D}")[0], 404)

    def test_there_is_no_listing_and_no_write(self):
        self.start()
        for method in ["POST", "PUT", "DELETE", "PATCH"]:
            self.assertEqual(self.raw(method, f"/{FAMILY}/{GOOD_D}")[0], 405, method)
        self.assertEqual((self.store / FAMILY / GOOD_D).read_bytes(), GOOD)

    def test_a_symlink_in_the_store_is_not_followed(self):
        link = self.store / FAMILY / hashlib.sha256(b"outside the store").hexdigest()
        os.symlink(pathlib.Path(self.tmp.name) / "secret", link)
        self.catalogue[FAMILY].add(link.name)
        self.start()
        self.assertEqual(self.raw("GET", f"/{FAMILY}/{link.name}")[0], 404)

    def test_too_many_simultaneous_transfers_get_503_not_a_queue(self):
        self.start(max_clients=1, rate=len(GOOD) / 1.5)             # one transfer takes about 1.5 s
        results = []
        first = threading.Thread(target=lambda: results.append(self.raw("GET", f"/{FAMILY}/{GOOD_D}")[0]))
        first.start()
        time.sleep(0.4)
        second = self.raw("GET", f"/{FAMILY}/{GOOD_D}")[0]
        first.join()
        self.assertEqual((results, second), ([200], 503))

    def test_a_client_that_disconnects_midway_does_not_wedge_the_server(self):
        self.start(rate=len(GOOD) / 2)
        conn = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        conn.request("GET", f"/{FAMILY}/{GOOD_D}")
        conn.getresponse().read(10)
        conn.close()
        time.sleep(2.5)
        self.assertEqual(self.raw("GET", f"/{FAMILY}/{GOOD_D}")[0], 200)

    def test_the_fetch_client_gets_verified_bytes_from_the_server(self):
        self.start()
        origin_hits = []
        got = pf.fetch(FAMILY, GOOD_D, [f"http://127.0.0.1:{self.port}"], "http://127.0.0.1:9")
        self.assertEqual((got.data, got.source), (GOOD, f"http://127.0.0.1:{self.port}"))
        self.assertEqual(origin_hits, [])

    def test_the_fetch_client_falls_back_when_the_server_refuses(self):
        self.start()
        origin = ps.make_server(self.store, {FAMILY: {UNLISTED_D}})   # a second server that does list it
        threading.Thread(target=origin.serve_forever, daemon=True).start()
        self.addCleanup(lambda: (origin.shutdown(), origin.server_close()))
        got = pf.fetch(FAMILY, UNLISTED_D, [f"http://127.0.0.1:{self.port}"], f"http://127.0.0.1:{origin.server_address[1]}")
        self.assertEqual((got.data, got.dropped[0][1]), (UNLISTED, "HTTP 404"))


if __name__ == "__main__":
    unittest.main()
