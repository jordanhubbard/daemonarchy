# SPDX-License-Identifier: BSD-2-Clause
import base64, os, shutil, tempfile, time, unittest
import testutil
from testutil import CLIENT, make_cfg, wait_for
from farmd import service, store


class FarmTests(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.td, True)
        self.util = testutil.Util(0.0)
        self.mk()

    def mk(self, **over):
        over.setdefault("state_dir", os.path.join(self.td, "state"))
        self.farm = service.Farm(make_cfg(over.pop("state_dir"), **over), util_fn=self.util)
        self.addCleanup(self.farm.shutdown)
        return self.farm

    def done(self, tid):
        return wait_for(lambda: self.farm.tasks[tid]["state"] in store.TERMINAL and self.farm.tasks[tid])

    def test_run_logs_artifacts_and_usage(self):
        t = self.farm.submit(CLIENT, {"kind": "sh", "args": ["echo hello; echo data > $FARMD_OUT/r.txt; cat $FARMD_IN/a.txt"],
                                      "inputs": {"a.txt": base64.b64encode(b"input\n").decode()}})
        d = self.done(t["id"])
        self.assertEqual(d["state"], "succeeded")
        log, size = self.farm.logs(CLIENT, t["id"])
        self.assertEqual(log, b"hello\ninput\n")
        self.assertEqual(self.farm.artifacts(CLIENT, t["id"]), [{"path": "r.txt", "size": 5}])
        self.assertEqual(open(self.farm.artifact_path(CLIENT, t["id"], "r.txt")).read(), "data\n")
        self.assertIn("cpu_user", d["usage"])

    def test_many_concurrent_tasks_all_reach_a_terminal_state(self):
        f = self.mk(state_dir=os.path.join(self.td, "many"), max_running=8, max_backlog=100)
        ids = [f.submit(CLIENT, {"kind": "echo", "args": [str(i)]})["id"] for i in range(60)]
        for i in range(60):                          # concurrent record writes from request, scheduler and waiter threads
            f.update(CLIENT, ids[i], {"labels": {"n": str(i)}}) if f.tasks[ids[i]]["state"] == "queued" else None
        wait_for(lambda: all(f.tasks[i]["state"] in store.TERMINAL for i in ids), 60)
        self.assertEqual({f.tasks[i]["state"] for i in ids}, {"succeeded"})
        self.assertEqual(len(f.store.load_all()), 60)

    def test_failure_exit_code(self):
        t = self.farm.submit(CLIENT, {"kind": "sh", "args": ["exit 3"]})
        d = self.done(t["id"])
        self.assertEqual((d["state"], d["exit_code"]), ("failed", 3))

    def test_environment_is_scrubbed(self):
        os.environ["FARMD_SECRET_TEST"] = "leak"
        t = self.farm.submit(CLIENT, {"kind": "sh", "args": ["env"]})
        self.done(t["id"])
        log = self.farm.logs(CLIENT, t["id"])[0].decode()
        self.assertNotIn("leak", log); self.assertNotIn("SECRET", log)
        self.assertIn("FARMD_TASK_ID=" + t["id"], log)
        keys = {l.split("=", 1)[0] for l in log.splitlines() if "=" in l}
        self.assertEqual(keys, {"HOME", "TMPDIR", "LANG", "PATH", "PWD", "FARMD_EXIT_FILE", "FARMD_TASK_ID", "FARMD_OUT", "FARMD_IN"})
        self.assertIn("HOME=" + os.path.join(self.farm.store.task_dir(t["id"]), "work"), log)

    def test_unknown_kind_and_shell_off_by_default(self):
        for kind in ("shell", "nope"):
            with self.assertRaises(service.ApiError) as c:
                self.farm.submit(CLIENT, {"kind": kind, "args": ["id"]})
            self.assertEqual(c.exception.status, 422)

    def test_arg_pattern_enforced(self):
        with self.assertRaises(service.ApiError) as c:
            self.farm.submit(CLIENT, {"kind": "sleep", "args": ["1; rm -rf /"]})
        self.assertEqual(c.exception.status, 400)

    def test_shell_kind_when_operator_enables(self):
        f = self.mk(state_dir=os.path.join(self.td, "s2"), allow_shell=True)
        self.assertNotIn("shell", testutil.KINDS)
        self.assertIn("shell", [k["name"] for k in f.capabilities(CLIENT)["kinds"]])

    def test_cancel_running_kills_only_its_process_group(self):
        bystander = __import__("subprocess").Popen(["/bin/sleep", "30"])          # not ours to kill
        self.addCleanup(bystander.kill)
        t = self.farm.submit(CLIENT, {"kind": "sh", "args": ["sleep 30 & sleep 30; wait"]})
        wait_for(lambda: self.farm.tasks[t["id"]]["state"] == "running")
        pgid = self.farm.tasks[t["id"]]["_pgid"]
        time.sleep(0.3)
        self.farm.cancel(CLIENT, t["id"])
        d = self.done(t["id"])
        self.assertEqual(d["state"], "cancelled")
        self.assertIsNone(bystander.poll())
        with self.assertRaises(ProcessLookupError):
            os.killpg(pgid, 0)                       # whole group, children included, is gone

    def test_cancel_queued(self):
        self.util.v = 0.9
        t = self.farm.submit(CLIENT, {"kind": "echo", "args": ["x"]})
        self.assertEqual(self.farm.tasks[t["id"]]["state"], "queued")
        self.assertEqual(self.farm.cancel(CLIENT, t["id"])["state"], "cancelled")
        self.util.v = 0; self.farm.pump()
        self.assertEqual(self.farm.tasks[t["id"]]["state"], "cancelled")
        with self.assertRaises(service.ApiError) as c:
            self.farm.cancel(CLIENT, t["id"])
        self.assertEqual(c.exception.status, 409)

    def test_wall_limit_and_output_limit_and_disk_quota(self):
        t = self.farm.submit(CLIENT, {"kind": "sleep", "args": ["30"], "resources": {"wall_seconds": 1}})
        self.assertEqual(self.done(t["id"])["error"], "wall time limit exceeded")
        t = self.farm.submit(CLIENT, {"kind": "sh", "args": ["yes"], "resources": {"log_bytes": 5000}})
        self.assertEqual(self.done(t["id"])["error"], "output limit exceeded")
        t = self.farm.submit(CLIENT, {"kind": "sh", "args": ["head -c 3000000 /dev/zero > $FARMD_OUT/big; sleep 30"],
                                      "resources": {"disk_bytes": 1000000}})
        self.assertEqual(self.done(t["id"])["error"], "disk quota exceeded")

    def test_limits_cannot_exceed_node_maximum(self):
        with self.assertRaises(service.ApiError) as c:
            self.farm.submit(CLIENT, {"kind": "echo", "resources": {"wall_seconds": 10 ** 9}})
        self.assertEqual((c.exception.status, c.exception.code), (422, "exceeds_capacity"))
        with self.assertRaises(service.ApiError) as c:
            self.farm.submit(CLIENT, {"kind": "echo", "resources": {"cpus": 10 ** 6}})
        self.assertEqual(c.exception.status, 422)

    def test_crud_update_priority_labels_resources(self):
        self.util.v = 0.9
        a = self.farm.submit(CLIENT, {"kind": "echo", "args": ["a"], "labels": {"x": "1"}})
        b = self.farm.submit(CLIENT, {"kind": "echo", "args": ["b"]})
        self.farm.update(CLIENT, b["id"], {"priority": 5, "labels": {"y": "2"}, "resources": {"cpus": 2}})
        got = self.farm.get(CLIENT, b["id"])
        self.assertEqual((got["priority"], got["labels"], got["resources"]["cpus"]), (5, {"y": "2"}, 2))
        self.assertEqual([t["id"] for t in self.farm.sched.queue], [b["id"], a["id"]])
        self.assertEqual([t["id"] for t in self.farm.list(CLIENT, label="x:1")], [a["id"]])
        with self.assertRaises(service.ApiError):
            self.farm.update(CLIENT, b["id"], {"kind": "sleep"})
        self.util.v = 0
        self.farm.pump(); self.done(a["id"]); self.done(b["id"])
        with self.assertRaises(service.ApiError) as c:
            self.farm.update(CLIENT, b["id"], {"resources": {"cpus": 1}})
        self.assertEqual(c.exception.status, 409)
        self.farm.delete(CLIENT, b["id"])
        self.assertFalse(os.path.exists(self.farm.store.task_dir(b["id"])))
        with self.assertRaises(service.ApiError) as c:
            self.farm.get(CLIENT, b["id"])
        self.assertEqual(c.exception.status, 404)

    def test_delete_active_refused(self):
        self.util.v = 0.9
        t = self.farm.submit(CLIENT, {"kind": "echo"})
        with self.assertRaises(service.ApiError) as c:
            self.farm.delete(CLIENT, t["id"])
        self.assertEqual(c.exception.status, 409)

    def test_request_id_is_idempotent(self):
        a = self.farm.submit(CLIENT, {"kind": "echo", "request_id": "r1"})
        b = self.farm.submit(CLIENT, {"kind": "echo", "request_id": "r1"})
        self.assertEqual(a["id"], b["id"])

    def test_clients_are_isolated(self):
        bob = {"name": "bob", "scopes": ["submit"], "kinds": ["*"]}
        t = self.farm.submit(CLIENT, {"kind": "echo"})
        with self.assertRaises(service.ApiError) as c:
            self.farm.get(bob, t["id"])
        self.assertEqual(c.exception.status, 404)
        self.assertEqual(self.farm.list(bob), [])

    def test_rejection_is_explicit_and_counted(self):
        self.util.v = 0.97
        with self.assertRaises(service.ApiError) as c:
            self.farm.submit(CLIENT, {"kind": "echo"})
        e = c.exception
        self.assertEqual((e.status, e.code), (503, "overloaded"))
        self.assertEqual(e.extra["retry_after"], 30)
        self.assertEqual(e.extra["utilization"]["max"], 0.97)
        self.assertEqual(e.extra["state"], "rejected")
        self.assertEqual(self.farm.counters["rejected"], 1)
        self.assertEqual(self.farm.tasks, {})          # nothing was stored

    def test_restart_keeps_queue_order_and_reconciles_dead_running_task(self):
        self.util.v = 0.9
        a = self.farm.submit(CLIENT, {"kind": "echo", "args": ["a"]})
        b = self.farm.submit(CLIENT, {"kind": "echo", "args": ["b"], "priority": 3})
        self.util.v = 0
        self.farm.shutdown()
        ghost = dict(self.farm.tasks[a["id"]], id="1000000000-00000001", state="running", pid=999999, proc_start="never", seq=99)
        self.farm.store.create_dirs(ghost["id"]); self.farm.store.save(ghost)
        f2 = self.mk()
        self.assertEqual([t["id"] for t in f2.sched.queue], [b["id"], a["id"]])
        g = f2.tasks[ghost["id"]]
        self.assertEqual((g["state"], g["error"][:5]), ("failed", "lost:"))      # gone, no exit file
        ghost2 = dict(ghost, id="1000000000-00000002")
        f2.store.create_dirs(ghost2["id"]); open(os.path.join(f2.store.task_dir(ghost2["id"]), "exit"), "w").write("0\n")
        f2.store.save(ghost2)
        f3 = self.mk()
        self.assertEqual(f3.tasks[ghost2["id"]]["state"], "succeeded")           # finished while farmd was down

    def test_running_task_is_readopted_after_restart_and_can_be_cancelled(self):
        f = self.mk(shutdown_tasks="keep")
        t = f.submit(CLIENT, {"kind": "sleep", "args": ["30"]})
        wait_for(lambda: f.tasks[t["id"]]["state"] == "running" and f.tasks[t["id"]].get("proc_start"))
        pid = f.tasks[t["id"]]["pid"]
        f.shutdown()                                    # keep: nothing is stopped
        os.killpg(pid, 0)
        f2 = self.mk(shutdown_tasks="stop")
        self.assertEqual(f2.tasks[t["id"]]["state"], "running")
        self.assertIn(t["id"], f2.sched.running)
        f2.cancel(CLIENT, t["id"])
        self.assertEqual(wait_for(lambda: f2.tasks[t["id"]]["state"] == "cancelled" and 1), 1)
        with self.assertRaises(ProcessLookupError):
            os.killpg(pid, 0)

    def test_readopted_task_that_exits_gets_its_recorded_status(self):
        f = self.mk(shutdown_tasks="keep")
        t = f.submit(CLIENT, {"kind": "sh", "args": ["sleep 1; exit 4"]})
        wait_for(lambda: f.tasks[t["id"]]["state"] == "running" and f.tasks[t["id"]].get("proc_start"))
        f.shutdown()
        f2 = self.mk()
        d = wait_for(lambda: f2.tasks[t["id"]]["state"] in store.TERMINAL and f2.tasks[t["id"]])
        self.assertEqual((d["state"], d["error"]), ("failed", "exit status 4"))

    def test_lease_expiry_cancels_and_heartbeat_renews(self):
        self.util.v = 0.9
        t = self.farm.submit(CLIENT, {"kind": "echo", "lease_seconds": 100})
        self.farm.clock = lambda: time.time() + 50
        self.assertGreater(self.farm.heartbeat(CLIENT, t["id"])["lease_expires"], time.time() + 140)
        self.farm.clock = lambda: time.time() + 300
        self.farm._expire_leases()
        d = self.farm.tasks[t["id"]]
        self.assertEqual((d["state"], d["error"]), ("cancelled", "lease expired"))
        with self.assertRaises(service.ApiError):
            self.farm.heartbeat(CLIENT, t["id"])
        nolease = self.farm.submit(CLIENT, {"kind": "echo"})
        with self.assertRaises(service.ApiError):
            self.farm.heartbeat(CLIENT, nolease["id"])

    def test_idempotency_key_and_replay_flag(self):
        a = self.farm.submit(CLIENT, {"kind": "echo", "idempotency_key": "k-1"})
        b = self.farm.submit(CLIENT, {"kind": "echo", "idempotency_key": "k-1"})
        self.assertEqual(a["id"], b["id"])
        self.assertTrue(b["idempotent_replay"])
        self.assertNotIn("idempotent_replay", a)

    def test_drain_and_readiness(self):
        ok, body = self.farm.ready()
        self.assertTrue(ok)
        self.farm.drain(True)
        ok, body = self.farm.ready()
        self.assertEqual((ok, body["draining"]), (False, True))
        with self.assertRaises(service.ApiError) as c:
            self.farm.submit(CLIENT, {"kind": "echo"})
        self.assertEqual((c.exception.status, c.exception.code), (503, "draining"))
        self.farm.drain(False)
        self.assertTrue(self.farm.ready()[0])

    def test_metrics_text(self):
        self.farm.submit(CLIENT, {"kind": "echo"})
        m = self.farm.metrics()
        for needle in ('farmd_utilization{resource="cpu"}', 'farmd_tasks{state="queued"}', "farmd_backlog_max 64",
                       "farmd_submitted_total 1", "farmd_rejected_total 0", "farmd_info{version="):
            self.assertIn(needle, m)

    def test_artifacts_url_when_shared_store_configured(self):
        f = self.mk(artifact_base_url="https://store.example/results/")
        t = f.submit(CLIENT, {"kind": "echo"})
        d = wait_for(lambda: f.tasks[t["id"]]["state"] in store.TERMINAL and f.tasks[t["id"]])
        self.assertEqual(f.get(CLIENT, t["id"])["artifacts_url"], "https://store.example/results/" + t["id"])

    def test_runners(self):
        from farmd import runner
        self.assertEqual(runner.make({"type": "process"}).wrap(["/bin/x"]), ["/bin/x"])
        j = runner.make({"type": "jail", "jail": "build1"})
        self.assertEqual(j.wrap(["/bin/x", "1"], "farmd-task"), ["/usr/sbin/jexec", "-U", "farmd-task", "build1", "/bin/x", "1"])
        root = os.path.join(self.td, "cg"); os.makedirs(root)
        c = runner.make({"type": "cgroup", "cgroup_root": root})
        undo = c.attach("1000000000-0000000a", 4242, {"mem_bytes": 1 << 30, "cpus": 2})
        d = os.path.join(root, "farmd-1000000000-0000000a")
        self.assertEqual(open(os.path.join(d, "memory.max")).read(), str(1 << 30))
        self.assertEqual(open(os.path.join(d, "cpu.max")).read(), "200000 100000")
        self.assertEqual(open(os.path.join(d, "cgroup.procs")).read(), "4242")
        for n in os.listdir(d):
            os.unlink(os.path.join(d, n))
        undo(); self.assertFalse(os.path.exists(d))

    def test_config_file_and_env(self):
        from farmd import config
        cfg = config.load({"listen": "127.0.0.1:1"}, env={"FARMD_LISTEN": "0.0.0.0:9", "FARMD_MAX_BACKLOG": "5",
                                                          "FARMD_THRESHOLDS": '{"run": 0.5, "reject": 0.9}', "OTHER": "x"})
        self.assertEqual((cfg["listen"], cfg["max_backlog"], cfg["thresholds"]["run"]), ("0.0.0.0:9", 5, 0.5))
        self.assertTrue(cfg["state_dir"])
        self.assertFalse(cfg["require_tls"]); self.assertFalse(cfg["enforce_auth"]); self.assertIsNone(cfg["tokens_file"])


class ResourceTests(unittest.TestCase):
    def test_sample_ranges_and_metrics_selection(self):
        from farmd import resources
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, True)
        r = resources.Resources(td)
        u = r.sample()
        self.assertEqual(set(u), {"cpu", "mem", "disk", "max"})
        self.assertTrue(all(0.0 <= v <= 1.0 for v in u.values()))
        self.assertEqual(u["max"], max(u["cpu"], u["mem"], u["disk"]))
        d = resources.Resources(td, metrics=["disk"]).sample()
        self.assertEqual(d["max"], d["disk"])
        tot = r.totals()
        self.assertGreaterEqual(tot["cpus"], 1)
        self.assertGreater(tot["mem_total"], 0)
        self.assertGreater(tot["disk_total"], tot["disk_free"] - 1)

    def test_group_rss_sees_own_group(self):
        from farmd import resources
        p = __import__("subprocess").Popen(["/bin/sleep", "5"], start_new_session=True)
        self.addCleanup(p.kill)
        wait_for(lambda: resources.group_rss([p.pid])[p.pid] > 0)      # the child may not have called setsid yet

    def test_tree_size_does_not_follow_symlinks(self):
        from farmd import resources
        td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, td, True)
        big = os.path.join(td, "big"); os.makedirs(big); open(os.path.join(big, "f"), "wb").write(b"x" * 5000)
        d = os.path.join(td, "d"); os.makedirs(d); os.symlink(big, os.path.join(d, "l"))
        self.assertLess(resources.tree_size(d), 5000)


class GcTests(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.td, True)
        self.st = store.Store(os.path.join(self.td, "state"))

    def mkdone(self, i, finished, size=0, state="succeeded"):
        t = {"id": "%010d-%08x" % (1000000000 + i, i), "state": state, "finished": finished, "client": "a"}
        self.st.create_dirs(t["id"])
        self.st.save(t)
        with open(os.path.join(self.st.task_dir(t["id"]), "out", "f"), "wb") as f:
            f.write(b"x" * size)
        return t

    def test_gc_by_age_keeps_active_and_recent(self):
        now = 1_000_000
        old, new = self.mkdone(1, now - 5000), self.mkdone(2, now - 10)
        run = self.mkdone(3, None, state="running")
        run["finished"] = now - 99999                      # even with a stale stamp, active tasks are never collected
        tasks = {t["id"]: t for t in (old, new, run)}
        gone = self.st.gc(tasks, 1000, 10 ** 12, now)
        self.assertEqual(gone, [old["id"]])
        self.assertTrue(os.path.isdir(self.st.task_dir(new["id"])))
        self.assertTrue(os.path.isdir(self.st.task_dir(run["id"])))

    def test_gc_by_total_size_oldest_first(self):
        now = 1_000_000
        ts = [self.mkdone(i, now - 100 + i, size=1000) for i in range(1, 5)]
        gone = self.st.gc({t["id"]: t for t in ts}, 10 ** 9, 2500, now)
        self.assertEqual(gone, [ts[0]["id"], ts[1]["id"]])

    def test_gc_never_deletes_what_it_did_not_create(self):
        now = 1_000_000
        foreign = os.path.join(self.st.tasks_dir, "1000000009-0000000a")      # id-shaped but no task.json
        os.makedirs(foreign); open(os.path.join(foreign, "precious"), "w").write("keep")
        outside = os.path.join(self.td, "outside"); os.makedirs(outside)
        open(os.path.join(outside, "precious"), "w").write("keep")
        t = self.mkdone(7, now - 99999)
        link = os.path.join(self.st.task_dir(t["id"]), "out", "link")
        os.symlink(outside, link)                                             # a task tries to aim GC at outside
        other = {"id": "1000000009-0000000a", "state": "succeeded", "finished": 1, "client": "a"}
        gone = self.st.gc({t["id"]: t, other["id"]: other}, 10, 0, now)
        self.assertEqual(gone, [t["id"]])
        self.assertTrue(os.path.exists(os.path.join(foreign, "precious")))
        self.assertTrue(os.path.exists(os.path.join(outside, "precious")))
        # a symlinked task directory is not removed or followed
        tgt = os.path.join(self.td, "tgt"); os.makedirs(tgt); open(os.path.join(tgt, "p"), "w").write("k")
        sid = "1000000010-0000000b"
        os.symlink(tgt, os.path.join(self.st.tasks_dir, sid))
        self.assertFalse(self.st.remove(sid))
        self.assertTrue(os.path.exists(os.path.join(tgt, "p")))

    def test_traversal_ids_and_paths_rejected(self):
        with self.assertRaises(ValueError):
            self.st.task_dir("../etc")
        for p in ("../x", "/etc/passwd", "a//b", ".", "a/../b", "a\x00b", ""):
            self.assertFalse(store.safe_relpath(p), p)
        self.assertTrue(store.safe_relpath("dir/file-1.txt"))


if __name__ == "__main__":
    unittest.main()
