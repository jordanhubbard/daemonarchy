#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""o13y-scrape.py against local stand-in servers: a farmd, a cache with Prometheus metrics, a cache with only /status, and a dead endpoint."""
import http.server
import importlib.machinery
import importlib.util
import os
import tempfile
import threading
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_loader("o13y_scrape", importlib.machinery.SourceFileLoader("o13y_scrape", os.path.join(HERE, "o13y-scrape.py")))
scrape = importlib.util.module_from_spec(spec)
spec.loader.exec_module(scrape)


def serve(routes):
    class H(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            body = routes.get(self.path)
            if body is None:
                self.send_response(404); self.end_headers(); self.wfile.write(b"Endpoint metrics are not enabled on this server."); return
            self.send_response(200); self.end_headers(); self.wfile.write(body.encode())

        def log_message(self, *a):
            pass
    s = http.server.HTTPServer(("127.0.0.1", 0), H)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    return s, "http://127.0.0.1:%d" % s.server_address[1]


class Scrape(unittest.TestCase):
    def test_farmd_cache_with_metrics_cache_with_status_and_a_dead_endpoint(self):
        farmd, fe = serve({"/v1/capabilities": '{"node":"w1"}', "/v1/metrics": "# TYPE farmd_x gauge\nfarmd_x 1\n"})
        mcache, me = serve({"/metrics": "# TYPE bazel_remote_x counter\nbazel_remote_x 7\n"})
        scache, se = serve({"/status": '{"NumFiles": 12, "MaxSize": 99, "GitTags": null, "Name": "x", "Up": true}'})
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(scrape.main(["--count", "2", "--interval", "0", d + "/a", fe, "http://127.0.0.1:1", "--", me]), 0)
            self.assertEqual(scrape.main(["--count", "1", "--interval", "0", d + "/b", fe, "--", se]), 0)
            w1 = open(d + "/a/w1.prom").read()
            self.assertEqual(w1.count("# scrape"), 2)
            self.assertIn("farmd_x 1", w1)
            dead = open(d + "/a/unknown.prom").read()
            self.assertEqual(dead.count("unreachable"), 2)               # an unreachable source is data too
            self.assertIn("bazel_remote_x 7", open(d + "/a/cache.prom").read())
            st = open(d + "/b/cache.prom").read()
            self.assertIn("bazel_remote_status_NumFiles 12", st)
            self.assertIn("bazel_remote_status_MaxSize 99", st)
            self.assertNotIn("GitTags", st)                              # only numbers become gauges
            self.assertNotIn("Up", st)
        for s in (farmd, mcache, scache):
            s.shutdown()


if __name__ == "__main__":
    unittest.main()
