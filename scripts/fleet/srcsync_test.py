#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""srcsync cuts a commit into content-addressed shards, uploads only what the store lacks, and a worker assembles the identical tree."""
import importlib.util
import os
import subprocess
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("srcsync", os.path.join(HERE, "srcsync.py"))
ss = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ss)


def git(repo, *a):
    return subprocess.run(["git", "-C", repo] + list(a), capture_output=True, text=True, check=True).stdout.strip()


def write(repo, path, text):
    p = os.path.join(repo, path)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "w").write(text)


def files_of(root, skip=(".synced", ".shards.json")):
    out = {}
    for dp, _, fs in os.walk(root):
        for f in fs:
            if f in skip or f.startswith(".loose-"):
                continue
            full = os.path.join(dp, f)
            out[os.path.relpath(full, root)] = open(full, "rb").read()
    return out


class Tests(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self.repo = os.path.join(self.d, "repo")
        os.makedirs(self.repo)
        git(self.repo, "init", "-q")
        git(self.repo, "config", "user.email", "t@example.com")
        git(self.repo, "config", "user.name", "t")
        write(self.repo, "README", "root\n")
        write(self.repo, "pkgs/INDEX", "loose in pkgs\n")
        write(self.repo, "pkgs/audio/INDEX", "loose in a category\n")
        write(self.repo, "pkgs/audio/lame/BUILD.bazel", "lame\n")
        write(self.repo, "pkgs/audio/lame/src/lame.c", "int main(){}\n")
        write(self.repo, "pkgs/devel/gmake/BUILD.bazel", "gmake\n")
        write(self.repo, "system/farmd/farmd.cpp", "farmd\n")
        write(self.repo, "tools/x.sh", "#!/bin/sh\n")
        os.chmod(os.path.join(self.repo, "tools/x.sh"), 0o755)
        git(self.repo, "add", "-A")
        git(self.repo, "commit", "-q", "-m", "one")
        self.c1 = git(self.repo, "rev-parse", "HEAD")
        self.store = ss.DirStore(os.path.join(self.d, "store"))
        self.cache = os.path.join(self.d, "pubcache")

    def worker(self, name):
        return os.path.join(self.d, name, "shards"), os.path.join(self.d, name, "tree")

    def expected(self, commit, name):
        want = os.path.join(self.d, name)
        os.makedirs(want)
        subprocess.run("git -C %s archive %s | tar -x -C %s" % (self.repo, commit, want), shell=True, check=True)
        return files_of(want)

    def test_shards_follow_the_layout(self):
        s = ss.shard_of
        self.assertEqual(s("pkgs/audio/lame/src/lame.c"), "pkgs/audio/lame")
        self.assertEqual(s("pkgs/audio/INDEX"), "pkgs/.")
        self.assertEqual(s("pkgs/INDEX"), "pkgs/.")
        self.assertEqual(s("system/farmd/farmd.cpp"), "system")
        self.assertEqual(s("README"), ".")

    def test_a_worker_gets_the_identical_tree_and_modes(self):
        m = ss.publish(self.repo, self.c1, self.store, self.cache)
        cache, dest = self.worker("w1")
        ss.fetch(ss.with_urls(m, self.store), dest, cache)
        self.assertEqual(files_of(dest), self.expected(self.c1, "want"))
        self.assertTrue(os.access(os.path.join(dest, "tools/x.sh"), os.X_OK))
        self.assertTrue(os.path.exists(os.path.join(dest, ".synced")))

    def test_a_new_commit_uploads_and_moves_only_what_changed(self):
        m1 = ss.publish(self.repo, self.c1, self.store, self.cache)
        cache, dest1 = self.worker("w1")
        ss.fetch(ss.with_urls(m1, self.store), dest1, cache)
        write(self.repo, "pkgs/audio/lame/src/lame.c", "int main(){return 1;}\n")   # one package
        write(self.repo, "README", "root changed\n")                                 # the loose shard
        git(self.repo, "add", "-A"); git(self.repo, "commit", "-q", "-m", "two")
        c2 = git(self.repo, "rev-parse", "HEAD")
        before = set(os.listdir(os.path.join(self.store.path, "shards")))
        m2 = ss.publish(self.repo, c2, self.store, self.cache)
        new = set(os.listdir(os.path.join(self.store.path, "shards"))) - before
        self.assertEqual(len(new), 2)   # the lame shard and the root files shard: everything else is the same bytes
        by1 = {e["path"]: e["sha256"] for e in m1["shards"]}
        by2 = {e["path"]: e["sha256"] for e in m2["shards"]}
        self.assertEqual(sorted(p for p in by2 if by2[p] != by1.get(p)), [".", "pkgs/audio/lame"])
        dest2 = dest1 + "2"
        st = ss.fetch(ss.with_urls(m2, self.store), dest2, cache, base=dest1)
        self.assertEqual(st["fetched"], 2)
        self.assertEqual(st["reused"], len(m2["shards"]) - 2)
        self.assertEqual(files_of(dest2), self.expected(c2, "want2"))
        self.assertEqual(open(os.path.join(dest1, "README")).read(), "root\n")   # the base tree is untouched

    def test_a_deleted_file_and_a_deleted_package_disappear(self):
        m1 = ss.publish(self.repo, self.c1, self.store, self.cache)
        cache, dest1 = self.worker("w1")
        ss.fetch(ss.with_urls(m1, self.store), dest1, cache)
        git(self.repo, "rm", "-q", "-r", "pkgs/devel/gmake", "pkgs/audio/INDEX"); git(self.repo, "commit", "-q", "-m", "rm")
        c2 = git(self.repo, "rev-parse", "HEAD")
        m2 = ss.publish(self.repo, c2, self.store, self.cache)
        dest2 = dest1 + "2"
        ss.fetch(ss.with_urls(m2, self.store), dest2, cache, base=dest1)
        self.assertEqual(files_of(dest2), self.expected(c2, "want3"))

    def test_a_wrong_shard_is_refused_and_a_dead_peer_is_skipped(self):
        m = ss.publish(self.repo, self.c1, self.store, self.cache)
        cache, dest = self.worker("w2")
        mm = dict(m)
        mm["shards"] = [dict(x, urls=["http://127.0.0.1:1/" + x["sha256"], self.store.url("shards/" + x["sha256"])]) for x in m["shards"]]
        ss.fetch(mm, dest, cache)   # the dead peer costs a failed attempt, the store answers
        self.assertTrue(os.path.exists(os.path.join(dest, ".synced")))
        e = m["shards"][0]
        open(os.path.join(self.store.path, "shards", e["sha256"]), "wb").write(b"not the shard")
        cache2, dest2 = self.worker("w3")
        with self.assertRaises(RuntimeError):
            ss.fetch(ss.with_urls(m, self.store), dest2, cache2)

    def test_shards_come_from_the_mesh_members_that_announce_them(self):
        import http.server, json, threading
        m = ss.publish(self.repo, self.c1, self.store, self.cache)
        holder_cache, holder_dest = self.worker("holder")
        ss.fetch(ss.with_urls(m, self.store), holder_dest, holder_cache)   # this worker now holds every shard

        class H(http.server.BaseHTTPRequestHandler):   # what farmd does: /v1/mesh/src and /v1/src/<sha256>
            def log_message(self, *a):
                pass

            def do_POST(self):
                want = json.loads(self.rfile.read(int(self.headers["Content-Length"])))["sha"]
                body = json.dumps({"holders": {x: ["http://127.0.0.1:%d" % self.server.server_port] for x in want}}).encode()
                self.send_response(200); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)

            def do_GET(self):
                f = os.path.join(holder_cache, self.path.rsplit("/", 1)[1])
                body = open(f, "rb").read() if os.path.exists(f) else None
                self.send_response(200 if body is not None else 404); self.send_header("Content-Length", str(len(body or b""))); self.end_headers(); self.wfile.write(body or b"")

        srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        try:
            for e in os.listdir(os.path.join(self.store.path, "shards")):   # the store has nothing left: only the mesh can answer
                os.unlink(os.path.join(self.store.path, "shards", e))
            cache, dest = self.worker("joiner")
            st = ss.fetch(ss.with_urls(m, self.store), dest, cache, mesh=["http://127.0.0.1:1", "http://127.0.0.1:%d" % srv.server_port])
            self.assertEqual(st["mesh"], len(m["shards"]))
            self.assertEqual(st["peer"], len(m["shards"]))
            self.assertEqual(st["store"], 0)
            self.assertTrue(os.path.exists(os.path.join(dest, ".synced")))
        finally:
            srv.shutdown()

    def test_gc_keeps_a_tree_a_running_task_builds_in(self):
        import http.server, json, threading
        farm = os.path.join(self.d, "busy", "farm")
        for i, name in enumerate(("old_busy", "old_idle", "new1", "new2")):
            os.makedirs(os.path.join(farm, name))
            marker = os.path.join(farm, name, ".synced")
            open(marker, "w").close()
            os.utime(marker, (1000 + i, 1000 + i))

        class H(http.server.BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_GET(self):
                body = json.dumps({"tasks": [{"args": [farm + "/old_busy", "--output_user_root=/x", "build"]}] if "running" in self.path else []}).encode()
                self.send_response(200); self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)

        srv = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        try:
            self.assertEqual(ss.busy_trees(farm, "http://127.0.0.1:%d" % srv.server_port), {"old_busy"})
            ss.busy_trees.__defaults__ = ("http://127.0.0.1:%d" % srv.server_port,)
            ss.gc(farm, os.path.join(self.d, "busy", "shards"), keep=2)
        finally:
            ss.busy_trees.__defaults__ = ("http://127.0.0.1:7391",)
            srv.shutdown()
        self.assertEqual(sorted(os.listdir(farm)), ["new1", "new2", "old_busy"])

    def test_gc_keeps_the_newest_trees_and_the_shards_they_use(self):
        m = ss.publish(self.repo, self.c1, self.store, self.cache)
        cache, _ = self.worker("g")
        farm = os.path.join(self.d, "g", "farm")
        os.makedirs(farm)
        trees = []
        for i in range(4):
            dest = os.path.join(farm, "t%d" % i)
            ss.fetch(ss.with_urls(m, self.store), dest, cache)
            os.utime(os.path.join(dest, ".shards.json"), (1000 + i, 1000 + i))
            trees.append(dest)
        stray = os.path.join(cache, "0" * 64)
        open(stray, "w").write("unused")
        os.utime(stray, (1, 1))   # old and referenced by nothing
        ss.gc(farm, cache, keep=2)
        self.assertEqual(sorted(os.listdir(farm)), ["t2", "t3"])
        self.assertFalse(os.path.exists(stray))
        self.assertTrue(all(os.path.exists(os.path.join(cache, e["sha256"])) for e in m["shards"]))

    def test_the_presigned_url_carries_no_secret(self):
        k = tempfile.mkdtemp()
        open(os.path.join(k, "a"), "w").write("AKIDEXAMPLE")
        open(os.path.join(k, "s"), "w").write("SECRETSECRETSECRET")
        u = ss.S3Store("http://127.0.0.1:9", "b", os.path.join(k, "a"), os.path.join(k, "s")).url("shards/abc", 60)
        self.assertIn("X-Amz-Signature=", u)
        self.assertNotIn("SECRETSECRETSECRET", u)
        self.assertIn("X-Amz-Expires=60", u)


if __name__ == "__main__":
    unittest.main()
