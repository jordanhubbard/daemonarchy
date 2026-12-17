#!/usr/bin/env python3
"""Tests for scripts/peer-fetch.py: only verified bytes come back, whatever the peers do (CACHE-001, phase 1)."""
import hashlib
import http.server
import importlib.util
import pathlib
import threading
import time
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("peer_fetch", ROOT / "scripts" / "peer-fetch.py")
pf = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pf)

PAYLOAD = b"package bytes " * 5000
DIGEST = hashlib.sha256(PAYLOAD).hexdigest()
FAMILY = "packages-16-amd64-1.7"


class Server:
    """A one-behaviour HTTP server on a free loopback port. ``body`` is what GET returns for any path."""

    def __init__(self, body=PAYLOAD, status=200, delay=0.0, drip=False):
        outer = self
        self.hits = []

        class Handler(http.server.BaseHTTPRequestHandler):
            def log_message(self, *args):
                pass

            def do_GET(self):
                outer.hits.append(self.path)
                time.sleep(delay)
                self.send_response(status)
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                try:
                    if drip:                                   # a trickle that never finishes inside any budget
                        for i in range(0, len(body), 64):
                            self.wfile.write(body[i:i + 64])
                            self.wfile.flush()
                            time.sleep(0.05)
                    else:
                        self.wfile.write(body)
                except OSError:
                    pass

        self.httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        self.url = f"http://127.0.0.1:{self.httpd.server_address[1]}"
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def close(self):
        self.httpd.shutdown()
        self.httpd.server_close()


class PeerFetchTests(unittest.TestCase):
    def serve(self, **kw):
        server = Server(**kw)
        self.addCleanup(server.close)
        return server

    def test_a_good_peer_serves_and_the_origin_is_never_touched(self):
        peer, origin = self.serve(), self.serve()
        got = pf.fetch(FAMILY, DIGEST, [peer.url], origin.url)
        self.assertEqual((got.data, got.source, got.dropped), (PAYLOAD, peer.url, []))
        self.assertEqual(origin.hits, [])
        self.assertEqual(peer.hits, [f"/{FAMILY}/{DIGEST}"])

    def test_no_peers_goes_straight_to_the_origin(self):
        origin = self.serve()
        got = pf.fetch(FAMILY, DIGEST, [], origin.url)
        self.assertEqual((got.data, got.source), (PAYLOAD, origin.url))

    def test_a_peer_serving_wrong_bytes_is_rejected_and_the_next_source_is_used(self):
        bad, good, origin = self.serve(body=b"tampered" * 100), self.serve(), self.serve()
        got = pf.fetch(FAMILY, DIGEST, [bad.url, good.url], origin.url)
        self.assertEqual((got.data, got.source), (PAYLOAD, good.url))
        self.assertEqual(got.dropped, [(bad.url, "digest mismatch")])

    def test_every_peer_wrong_falls_back_to_the_origin(self):
        bad1, bad2, origin = self.serve(body=b"x"), self.serve(body=PAYLOAD[:-1]), self.serve()
        got = pf.fetch(FAMILY, DIGEST, [bad1.url, bad2.url], origin.url)
        self.assertEqual((got.data, got.source), (PAYLOAD, origin.url))
        self.assertEqual([peer for peer, _ in got.dropped], [bad1.url, bad2.url])

    def test_a_missing_and_an_unreachable_peer_are_skipped(self):
        missing = self.serve(status=404, body=b"no")
        dead = self.serve()
        dead_url = dead.url
        dead.close()                                           # nothing listens here any more
        origin = self.serve()
        got = pf.fetch(FAMILY, DIGEST, [missing.url, dead_url], origin.url)
        self.assertEqual(got.source, origin.url)
        reasons = dict(got.dropped)
        self.assertEqual(reasons[missing.url], "HTTP 404")
        self.assertIn(dead_url, reasons)

    def test_a_slow_peer_costs_only_the_timeout(self):
        slow, origin = self.serve(delay=3.0), self.serve()
        start = time.monotonic()
        got = pf.fetch(FAMILY, DIGEST, [slow.url], origin.url, timeout=0.3)
        self.assertEqual(got.source, origin.url)
        self.assertLess(time.monotonic() - start, 2.0)

    def test_a_trickling_peer_is_cut_off_by_the_total_peer_budget(self):
        trickle, origin = self.serve(drip=True), self.serve()
        start = time.monotonic()
        got = pf.fetch(FAMILY, DIGEST, [trickle.url], origin.url, timeout=5.0, peer_budget=0.5)
        self.assertEqual(got.source, origin.url)
        self.assertLess(time.monotonic() - start, 3.0)
        self.assertEqual(dict(got.dropped)[trickle.url], "too slow")

    def test_many_bad_peers_cannot_exceed_the_peer_budget(self):
        peers = [self.serve(delay=0.4) for _ in range(6)]
        origin = self.serve()
        start = time.monotonic()
        got = pf.fetch(FAMILY, DIGEST, [p.url for p in peers], origin.url, timeout=0.3, peer_budget=0.8)
        self.assertEqual(got.source, origin.url)
        self.assertLess(time.monotonic() - start, 3.0)

    def test_an_oversized_answer_is_refused(self):
        big, origin = self.serve(body=PAYLOAD * 4), self.serve()
        got = pf.fetch(FAMILY, DIGEST, [big.url], origin.url, limit=len(PAYLOAD))
        self.assertEqual(got.source, origin.url)
        self.assertIn("more than", dict(got.dropped)[big.url])

    def test_a_dropped_peer_is_not_asked_again_in_the_same_run(self):
        bad, origin = self.serve(body=b"nope"), self.serve()
        skip = set()
        pf.fetch(FAMILY, DIGEST, [bad.url], origin.url, skip=skip)
        pf.fetch(FAMILY, DIGEST, [bad.url], origin.url, skip=skip)
        self.assertEqual(len(bad.hits), 1)

    def test_nothing_matching_anywhere_is_an_error_not_wrong_bytes(self):
        bad_peer, bad_origin = self.serve(body=b"a"), self.serve(body=b"b")
        with self.assertRaises(pf.FetchError) as raised:
            pf.fetch(FAMILY, DIGEST, [bad_peer.url], bad_origin.url)
        self.assertEqual([r for _, r in raised.exception.dropped], ["digest mismatch", "digest mismatch"])

    def test_a_malformed_digest_or_family_is_refused_before_any_request(self):
        peer = self.serve()
        for family, digest in [(FAMILY, "short"), (FAMILY, DIGEST.upper()), ("../etc", DIGEST), ("", DIGEST),
                               (FAMILY + "/x", DIGEST)]:
            with self.assertRaises(ValueError):
                pf.fetch(family, digest, [peer.url], peer.url)
        self.assertEqual(peer.hits, [])


if __name__ == "__main__":
    unittest.main()
