# SPDX-License-Identifier: BSD-2-Clause
"""Two real farmd processes on loopback: back-pressure on the first makes the client fail over to the second."""
import json, os, shutil, signal, subprocess, sys, tempfile, time, unittest
import testutil
from testutil import free_port, wait_for
from farmd import client

MAIN = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "farmd", "__main__.py")
KINDS = testutil.KINDS


class TwoWorkers(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.td, True)
        self.procs, self.workers = [], []
        self.tokfile = os.path.join(self.td, "tokens.json")
        self.token = subprocess.run([sys.executable, "-I", MAIN, "token", "create", "agent", "--tokens-file", self.tokfile],
                                    capture_output=True, text=True, check=True).stdout.strip()
        self.tokpath = os.path.join(self.td, "agent.token")
        fd = os.open(self.tokpath, os.O_WRONLY | os.O_CREAT, 0o600)
        os.write(fd, self.token.encode()); os.close(fd)

    def spawn(self, name, **over):
        port = free_port()
        cfg = {"node": name, "listen": "127.0.0.1:%d" % port, "state_dir": os.path.join(self.td, name),
               "tokens_file": self.tokfile, "kinds": KINDS, "start_settle": 0, "tick": 0.1, "kill_grace": 0.5, "shutdown_tasks": "stop"}
        cfg.update(over)
        path = os.path.join(self.td, name + ".json")
        json.dump(cfg, open(path, "w"))
        log = open(os.path.join(self.td, name + ".log"), "w")
        p = subprocess.Popen([sys.executable, "-I", MAIN, "serve", "--config", path], stdout=log, stderr=subprocess.STDOUT)
        self.procs.append(p)
        self.addCleanup(self.reap, p)
        c = client.Client("http://127.0.0.1:%d" % port, token_file=self.tokpath, name=name, timeout=5)
        wait_for(lambda: self.alive(c, p), 20)
        self.workers.append({"name": name, "url": "http://127.0.0.1:%d" % port, "token_file": self.tokpath})
        return c

    def alive(self, c, p):
        self.assertIsNone(p.poll(), "farmd exited: " + open(p.args[-1].replace(".json", ".log")).read()[-600:])
        try:
            return c.health()["status"] == "ok"
        except OSError:
            return False

    def reap(self, p):
        if p.poll() is None:
            p.send_signal(signal.SIGTERM)
            try:
                p.wait(15)
            except subprocess.TimeoutExpired:
                p.kill(); p.wait()

    def workers_file(self):
        path = os.path.join(self.td, "workers.json")
        json.dump({"workers": self.workers}, open(path, "w"))
        return path

    def test_overloaded_worker_503_fails_over(self):
        # thresholds so low that any real utilization is at or above "reject": deterministic 503 on worker a
        a = self.spawn("a", thresholds={"run": 0.0001, "reject": 0.0001})
        b = self.spawn("b", thresholds={"run": 1.0, "reject": 1.0}, metrics=["disk"])
        with self.assertRaises(client.BackPressure) as bp:
            a.submit("echo", ["x"])
        self.assertEqual((bp.exception.status, bp.exception.code), (503, "overloaded"))
        self.assertGreaterEqual(bp.exception.retry_after, 1)
        self.assertGreater(bp.exception.utilization["max"], 0)
        picked = client.pick_worker(client.load_workers(self.workers_file()))
        self.assertEqual(picked[0].name, "b")
        w, t = client.submit_any(client.load_workers(self.workers_file()), "sh", args=["echo from-b"])
        self.assertEqual(w.name, "b")
        self.assertEqual(b.wait(t["id"], timeout=60)["state"], "succeeded")
        self.assertEqual(b.logs(t["id"])[0], b"from-b\n")
        self.assertEqual(a.status()["counters"]["rejected"], 2)             # the direct submit and the first try of submit_any

    def test_full_backlog_429_fails_over_and_cli(self):
        calm = {"run": 1.0, "reject": 1.0}                # only the bounded backlog may refuse here; a busy host's CPU must not (metrics=disk)
        a = self.spawn("a", max_running=1, max_backlog=1, thresholds=calm, metrics=["disk"])
        b = self.spawn("b", thresholds=calm, metrics=["disk"])
        busy = a.submit("sleep", ["30"])
        wait_for(lambda: a.get(busy["id"])["state"] == "running")
        waiting = a.submit("echo", ["queued"])                     # fills the backlog
        self.assertEqual(a.get(waiting["id"])["state"], "queued")
        self.assertEqual(a.status()["accepting"], "reject")
        with self.assertRaises(client.BackPressure) as bp:
            a.submit("echo", ["x"])
        self.assertEqual((bp.exception.status, bp.exception.code), (429, "backlog_full"))
        wf = self.workers_file()
        out = subprocess.run([sys.executable, "-I", os.path.join(os.path.dirname(MAIN), "client.py"), "--workers", wf,
                              "pick-worker"], capture_output=True, text=True, env={"PYTHONPATH": os.path.dirname(os.path.dirname(MAIN))})
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)["worker"], "b")
        # the CLI can also submit with failover; a is tried first and refuses
        out = subprocess.run([sys.executable, "-m", "farmd.client", "--workers", wf, "submit", "--any", "echo", "hi"],
                             capture_output=True, text=True, cwd=os.path.dirname(os.path.dirname(MAIN)),
                             env={"PATH": os.environ["PATH"]})
        self.assertEqual(out.returncode, 0, out.stderr)
        self.assertEqual(json.loads(out.stdout)["worker"], "b")
        # explicit cancel of the queued task frees backlog on a; the running one is cancelled by its group
        self.assertEqual(a.cancel(waiting["id"])["state"], "cancelled")
        self.assertEqual(a.status()["backlog"]["length"], 0)
        a.cancel(busy["id"])
        self.assertEqual(a.wait(busy["id"], timeout=60)["state"], "cancelled")

    def test_all_workers_refusing_reports_back_pressure(self):
        self.spawn("a", thresholds={"run": 0.0001, "reject": 0.0001})
        self.spawn("b", thresholds={"run": 0.0001, "reject": 0.0001})
        self.assertIsNone(client.pick_worker(client.load_workers(self.workers_file())))
        with self.assertRaises(client.BackPressure):
            client.submit_any(client.load_workers(self.workers_file()), "echo")

    def test_unreachable_worker_is_skipped(self):
        self.spawn("b", thresholds={"run": 1.0, "reject": 1.0}, metrics=["disk"])
        ws = client.load_workers(self.workers_file())
        dead = client.Client("http://127.0.0.1:%d" % free_port(), token=self.token, name="dead", timeout=1)
        w, t = client.submit_any([dead] + ws, "echo", args=["ok"])
        self.assertEqual(w.name, "b")

    def test_sigterm_stops_running_tasks_and_restart_recovers_queue(self):
        a = self.spawn("a", max_running=1, max_backlog=5, thresholds={"run": 1.0, "reject": 1.0}, metrics=["disk"])
        run = a.submit("sleep", ["30"]); q = a.submit("echo", ["later"])
        wait_for(lambda: a.get(run["id"])["state"] == "running")
        p = self.procs[-1]
        p.send_signal(signal.SIGTERM); p.wait(20)
        st = json.load(open(os.path.join(self.td, "a", "tasks", run["id"], "task.json")))
        self.assertEqual((st["state"], st["error"]), ("failed", "farmd stopping"))
        cfg = os.path.join(self.td, "a.json")
        port = json.load(open(cfg))["listen"].split(":")[1]
        p2 = subprocess.Popen([sys.executable, "-I", MAIN, "serve", "--config", cfg], stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
        self.procs.append(p2); self.addCleanup(self.reap, p2)
        a2 = client.Client("http://127.0.0.1:%s" % port, token_file=self.tokpath, timeout=5)
        wait_for(lambda: self.alive(a2, p2), 20)
        self.assertEqual(a2.wait(q["id"], timeout=60)["state"], "succeeded")      # the backlog survived the restart


if __name__ == "__main__":
    unittest.main()
