#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""The fleet worker profile is valid and holds no private address, and the shared-cache server behaves."""
import hashlib, http.client, importlib.util, json, re, socket, threading, tempfile, unittest
from http.server import ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def load_server():
    spec = importlib.util.spec_from_file_location("bcs", ROOT / "scripts/fleet/bazel-cache-server.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class ConfigTests(unittest.TestCase):
    def setUp(self):
        self.text = (ROOT / "fleet/config.json").read_text()
        self.cfg = json.loads(self.text)

    def test_shape(self):
        self.assertEqual(self.cfg["schema"], "daemonarchy-fleet-config@1")
        for key in ("packages", "private_bin", "bazel", "vm", "cache"):
            self.assertIn(key, self.cfg)
        self.assertIn("bazel9", self.cfg["packages"])
        for target in self.cfg["bazel"]["excluded_tests"] + self.cfg["bazel"]["verify_tests"]:
            self.assertRegex(target, r"^//tests:[a-z0-9_]+$")

    def test_no_private_addresses_or_secrets(self):
        addresses = [a for a in re.findall(r"\b\d{1,3}(?:\.\d{1,3}){3}\b", self.text) if a != "127.0.0.1"]
        self.assertEqual(addresses, [], "address in config")
        self.assertFalse(re.search(r"\.local\b", self.text), "host name in config")
        self.assertFalse(re.search(r"BEGIN [A-Z ]*PRIVATE|ssh-(rsa|ed25519)|ecdsa-sha2", self.text))

    def test_cache_binds_loopback_by_default(self):
        self.assertEqual(self.cfg["cache"]["bind"], "127.0.0.1")

    def test_skill_names_the_config(self):
        skill = (ROOT / ".claude/skills/fleet-workers/SKILL.md").read_text()
        self.assertIn("fleet/config.json", skill)
        self.assertTrue(skill.startswith("---\nname: fleet-workers\n"))


class CacheServerTests(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        mod = load_server()
        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), mod.make_handler(self.dir.name))
        self.port = self.httpd.server_address[1]
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()

    def tearDown(self):
        self.httpd.shutdown()
        self.httpd.server_close()
        self.dir.cleanup()

    def request(self, method, path, body=None):
        c = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        c.request(method, path, body=body)
        r = c.getresponse()
        data = r.read()
        c.close()
        return r.status, data, r.version

    def test_http11_put_get_head_and_miss(self):
        body = b"cached result"
        digest = hashlib.sha256(body).hexdigest()
        self.assertEqual(self.request("GET", "/cas/" + digest)[0], 404)
        status, _, version = self.request("PUT", "/cas/" + digest, body)
        self.assertEqual((status, version), (200, 11), "Bazel's client needs HTTP/1.1")
        self.assertEqual(self.request("GET", "/cas/" + digest)[:2], (200, body))
        self.assertEqual(self.request("HEAD", "/cas/" + digest)[:2], (200, b""))

    def test_rejects_wrong_digest_and_bad_paths(self):
        self.assertEqual(self.request("PUT", "/cas/" + "0" * 64, b"x")[0], 400)
        self.assertEqual(self.request("GET", "/etc/passwd")[0], 404)
        self.assertEqual(self.request("GET", "/ac/../../x")[0], 404)

    def test_action_cache_entries_need_no_content_match(self):
        digest = "a" * 64
        self.assertEqual(self.request("PUT", "/ac/" + digest, b"result")[0], 200)
        self.assertEqual(self.request("GET", "/ac/" + digest)[:2], (200, b"result"))


if __name__ == "__main__":
    unittest.main()
