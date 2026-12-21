# SPDX-License-Identifier: BSD-2-Clause
"""HTTP layer: authentication, authorization, back-pressure responses, capability schema, unix socket, client library."""
import json, os, shutil, stat, tempfile, threading, unittest, urllib.request
import testutil
from testutil import make_cfg, wait_for
from farmd import auth, client, config, server, service


class ApiBase(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.td, True)
        self.tf = os.path.join(self.td, "tokens.json")
        self.tok = {n: auth.create_token(self.tf, n, sc, kinds) for n, sc, kinds in (
            ("admin", ["admin"], ["*"]), ("alice", ["read", "submit"], ["echo", "sleep", "sh"]),
            ("reader", ["read"], ["*"]), ("echoer", ["submit"], ["echo"]), ("bob", ["submit"], ["*"]))}
        self.util = testutil.Util(0.0)
        self.start()

    def start(self, **over):
        over.setdefault("state_dir", os.path.join(self.td, "state"))
        self.cfg = make_cfg(over.pop("state_dir"), **over)
        self.farm = service.Farm(self.cfg, util_fn=self.util)
        self.srvs = server.make_servers(self.cfg, self.farm, auth.Tokens(self.tf))
        for s in self.srvs:
            threading.Thread(target=s.serve_forever, kwargs={"poll_interval": 0.05}, daemon=True).start()
        self.url = "http://127.0.0.1:%d" % self.srvs[0].server_address[1] if self.cfg["listen"] else None
        self.addCleanup(self.stop)

    def stop(self):
        for s in self.srvs:
            s.shutdown(); s.server_close()
        self.farm.shutdown()

    def c(self, who):
        return client.Client(self.url, token=self.tok[who])

    def raw(self, path, token=None, method="GET", data=None):
        req = urllib.request.Request(self.url + path, method=method, data=data)
        if token:
            req.add_header("Authorization", "Bearer " + token)
        try:
            with urllib.request.urlopen(req) as r:
                return r.status, r.read()
        except urllib.error.HTTPError as e:
            return e.code, e.read()


class AuthTests(ApiBase):
    def test_health_is_the_only_unauthenticated_endpoint(self):
        st, body = self.raw("/v1/health")
        self.assertEqual(st, 200)
        self.assertEqual(set(json.loads(body)), {"status", "farmd_version", "api_version"})
        for path, method in (("/v1/capabilities", "GET"), ("/v1/status", "GET"), ("/v1/tasks", "GET"), ("/v1/tasks", "POST"),
                             ("/v1/tasks/1000000000-00000000", "GET"), ("/v1/update", "GET"), ("/v1/nonexistent", "GET")):
            st, _ = self.raw(path, method=method, data=b"{}" if method == "POST" else None)
            self.assertEqual(st, 401, path)

    def test_bad_tokens_fail(self):
        for t in ("", "x", "A" * 43, self.tok["alice"][:-1], self.tok["alice"] + "x"):
            self.assertEqual(self.raw("/v1/status", token=t or None)[0], 401, t)
        req = urllib.request.Request(self.url + "/v1/status", headers={"Authorization": "Basic " + self.tok["alice"]})
        with self.assertRaises(urllib.error.HTTPError) as c:
            urllib.request.urlopen(req)
        self.assertEqual(c.exception.code, 401)
        self.assertEqual(c.exception.headers["WWW-Authenticate"], "Bearer")
        self.assertNotIn(self.tok["alice"], c.exception.read().decode())

    def test_tokens_are_stored_hashed_with_mode_0600(self):
        data = open(self.tf).read()
        for t in self.tok.values():
            self.assertNotIn(t, data)
        self.assertEqual(stat.S_IMODE(os.stat(self.tf).st_mode), 0o600)

    def test_loose_token_file_refused_and_fails_closed(self):
        self.assertEqual(self.raw("/v1/status", token=self.tok["alice"])[0], 200)
        os.chmod(self.tf, 0o644)
        self.assertEqual(self.raw("/v1/status", token=self.tok["alice"])[0], 401)     # became unsafe: fail closed
        with self.assertRaises(PermissionError):
            auth.Tokens(self.tf)
        os.chmod(self.tf, 0o600)
        self.assertEqual(self.raw("/v1/status", token=self.tok["alice"])[0], 200)

    def test_revocation_by_file_edit(self):
        d = json.load(open(self.tf))
        d["tokens"] = [r for r in d["tokens"] if r["name"] != "alice"]
        json.dump(d, open(self.tf, "w"))
        self.assertEqual(self.raw("/v1/status", token=self.tok["alice"])[0], 401)

    def test_scopes(self):
        self.assertEqual(self.c("reader").status()["accepting"], "run")
        with self.assertRaises(client.FarmError) as e:
            self.c("reader").submit("echo")
        self.assertEqual(e.exception.status, 403)
        with self.assertRaises(client.FarmError) as e:
            self.c("alice").request("GET", "/v1/update")
        self.assertEqual(e.exception.status, 403)

    def test_kind_restriction_per_token(self):
        with self.assertRaises(client.FarmError) as e:
            self.c("echoer").submit("sleep", ["1"])
        self.assertEqual(e.exception.status, 403)
        self.assertEqual([k["name"] for k in self.c("echoer").capabilities()["kinds"]], ["echo"])

    def test_cross_client_isolation_over_http(self):
        t = self.c("alice").submit("echo", ["x"])
        with self.assertRaises(client.FarmError) as e:
            self.c("bob").get(t["id"])
        self.assertEqual(e.exception.status, 404)
        self.assertEqual(self.c("admin").get(t["id"])["id"], t["id"])

    def test_nonloopback_plaintext_refused(self):
        cfg = make_cfg(os.path.join(self.td, "s9"), listen="0.0.0.0:0")
        with self.assertRaises(SystemExit):
            server.make_servers(cfg, self.farm, auth.Tokens(self.tf))

    def test_oversized_and_malformed_bodies(self):
        self.assertEqual(self.raw("/v1/tasks", self.tok["alice"], "POST", b"not json")[0], 400)
        self.assertEqual(self.raw("/v1/tasks", self.tok["alice"], "POST", b"[1]")[0], 400)
        self.assertEqual(self.raw("/v1/tasks/../../etc/passwd", self.tok["alice"])[0], 404)
        self.assertEqual(self.raw("/v1/tasks/1000000000-0000000a/artifacts/..%2f..%2fx", self.tok["alice"])[0], 404)


class BackPressureHttp(ApiBase):
    def test_503_with_retry_after_and_utilization(self):
        self.util.v = 0.99
        req = urllib.request.Request(self.url + "/v1/tasks", method="POST", data=json.dumps({"kind": "echo"}).encode(),
                                     headers={"Authorization": "Bearer " + self.tok["alice"]})
        with self.assertRaises(urllib.error.HTTPError) as e:
            urllib.request.urlopen(req)
        self.assertEqual(e.exception.code, 503)
        self.assertEqual(e.exception.headers["Retry-After"], "30")
        body = json.loads(e.exception.read())
        self.assertEqual((body["error"], body["state"]), ("overloaded", "rejected"))
        self.assertEqual(body["utilization"]["max"], 0.99)
        with self.assertRaises(client.BackPressure) as bp:
            self.c("alice").submit("echo")
        self.assertEqual((bp.exception.retry_after, bp.exception.code), (30, "overloaded"))

    def test_429_backlog_full(self):
        self.util.v = 0.9
        for _ in range(self.cfg["max_backlog"]):
            self.c("alice").submit("echo")
        with self.assertRaises(client.BackPressure) as bp:
            self.c("alice").submit("echo")
        self.assertEqual((bp.exception.status, bp.exception.code), (429, "backlog_full"))
        self.assertEqual(self.c("alice").status()["accepting"], "reject")

    def test_status_reports_accepting_levels(self):
        for v, want in ((0.1, "run"), (0.85, "backlog"), (0.96, "reject")):
            self.util.v = v
            self.assertEqual(self.c("reader").status()["accepting"], want)


class CapabilityTests(ApiBase):
    def test_schema(self):
        cap = self.c("alice").capabilities()
        for k in ("farmd_version", "api_version", "features", "os", "os_release", "arch", "node", "kinds", "limits",
                  "resources", "utilization", "thresholds", "backlog", "update"):
            self.assertIn(k, cap)
        self.assertEqual(cap["api_version"], 1)
        self.assertEqual(set(cap["resources"]), {"cpus", "mem_total", "disk_total", "disk_free"})
        self.assertEqual(set(cap["utilization"]), {"cpu", "mem", "disk", "max"})
        self.assertEqual(cap["thresholds"], {"run": 0.8, "reject": 0.95})
        self.assertIn("backlog", cap["features"])
        self.assertEqual(cap["update"]["enabled"], False)
        import platform
        self.assertEqual((cap["os"], cap["arch"]), (platform.system(), platform.machine()))
        self.assertEqual(sorted(k["name"] for k in cap["kinds"]), ["echo", "sh", "sleep"])
        self.assertNotIn("shell", [k["name"] for k in cap["kinds"]])
        json.dumps(cap)

    def test_no_secrets_or_paths_in_responses(self):
        blob = json.dumps(self.c("admin").capabilities()) + json.dumps(self.c("admin").status())
        self.assertNotIn(self.td, blob)
        for t in self.tok.values():
            self.assertNotIn(t, blob)


class ClientFlow(ApiBase):
    def test_submit_wait_logs_fetch_over_http(self):
        c = self.c("alice")
        t = c.submit("sh", ["echo hi; echo r > $FARMD_OUT/o.txt"], labels={"k": "v"}, inputs={"i": b"1"})
        d = c.wait(t["id"])
        self.assertEqual(d["state"], "succeeded")
        self.assertEqual(c.logs(t["id"])[0], b"hi\n")
        self.assertEqual(c.artifacts(t["id"]), [{"path": "o.txt", "size": 2}])
        self.assertEqual(c.fetch(t["id"], "o.txt"), b"r\n")
        self.assertEqual(c.list(state="succeeded")[0]["id"], t["id"])
        self.assertEqual(c.delete(t["id"]), {"deleted": t["id"]})

    def test_unix_socket(self):
        sock = os.path.join(self.td, "f.sock")
        self.stop()
        self.start(unix_socket=sock, listen=None)
        self.assertEqual(stat.S_IMODE(os.stat(sock).st_mode), 0o600)
        c = client.Client(unix_socket=sock, token=self.tok["alice"])
        self.assertEqual(c.status()["accepting"], "run")
        with self.assertRaises(client.FarmError):
            client.Client(unix_socket=sock, token="bad").status()


if __name__ == "__main__":
    unittest.main()
