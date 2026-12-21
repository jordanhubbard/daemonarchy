# SPDX-License-Identifier: BSD-2-Clause
import unittest
import testutil  # noqa: F401
from farmd.scheduler import Scheduler, Rejection

CFG = {"thresholds": {"run": 0.8, "reject": 0.95}, "max_backlog": 3, "max_running": 2, "retry_after": 7, "start_settle": 0}


class Clock:
    t = 0.0
    def __call__(self):
        return self.t


def task(i, prio=0):
    return {"id": "t%d" % i, "seq": i, "priority": prio, "resources": {}}


class SchedulerTests(unittest.TestCase):
    def setUp(self):
        self.u = testutil.Util(0.0)
        self.clock = Clock()
        self.s = Scheduler(dict(CFG), self.u, clock=self.clock)
        self.started = []

    def pump(self):
        return self.s.pump(lambda t: self.started.append(t["id"]))

    def test_idle_node_runs_head_immediately(self):
        self.s.admit(task(1)); self.pump()
        self.assertEqual(self.started, ["t1"])

    def test_backlog_first_fifo_when_load_drains(self):
        self.u.v = 0.9                      # between run and reject: accept into backlog, start nothing
        for i in (1, 2, 3):
            self.s.admit(task(i))
        self.pump(); self.assertEqual(self.started, [])
        self.u.v = 0.1                      # drains: backlog first, in FIFO order, not the new one
        self.pump()
        self.assertEqual(self.started, ["t1", "t2"])      # max_running 2
        self.s.admit(task(4))               # a new submission cannot overtake the backlog
        self.pump()
        self.assertEqual(self.started, ["t1", "t2"])
        self.s.finished("t1"); self.pump()
        self.assertEqual(self.started, ["t1", "t2", "t3"])
        self.s.finished("t2"); self.pump()
        self.assertEqual(self.started, ["t1", "t2", "t3", "t4"])

    def test_priority_then_fifo(self):
        self.u.v = 0.9; self.s.cfg['max_backlog'] = 10
        self.s.admit(task(1, 0)); self.s.admit(task(2, 5)); self.s.admit(task(3, 5)); self.s.admit(task(4, -1))
        self.assertEqual([t["id"] for t in self.s.queue], ["t2", "t3", "t1", "t4"])
        self.u.v = 0.0
        self.s.cfg["max_running"] = 10; self.pump()
        self.assertEqual(self.started, ["t2", "t3", "t1", "t4"])

    def test_reprioritize(self):
        self.u.v = 0.9
        a, b = task(1), task(2)
        self.s.admit(a); self.s.admit(b)
        b["priority"] = 9; self.s.reprioritize()
        self.assertEqual(self.s.queue[0]["id"], "t2")

    def test_cancel_queued(self):
        self.u.v = 0.9
        self.s.admit(task(1)); self.s.admit(task(2))
        self.assertEqual(self.s.remove_queued("t1")["id"], "t1")
        self.assertIsNone(self.s.remove_queued("t1"))
        self.u.v = 0; self.pump()
        self.assertEqual(self.started, ["t2"])

    def test_reject_at_threshold_is_explicit(self):
        self.u.v = 0.95
        with self.assertRaises(Rejection) as c:
            self.s.admit(task(1))
        e = c.exception
        self.assertEqual((e.status, e.code, e.retry_after), (503, "overloaded", 7))
        body = e.body(CFG["thresholds"])
        self.assertEqual(body["state"], "rejected")
        self.assertEqual(body["utilization"]["max"], 0.95)
        self.assertEqual(self.s.accepting(), "reject")

    def test_backlog_band_and_bound(self):
        self.u.v = 0.8                      # at the run threshold: backlog, not run
        self.assertEqual(self.s.accepting(), "backlog")
        for i in (1, 2, 3):
            self.s.admit(task(i))
        with self.assertRaises(Rejection) as c:
            self.s.admit(task(4))
        self.assertEqual((c.exception.status, c.exception.code), (429, "backlog_full"))
        self.assertEqual(c.exception.backlog, {"length": 3, "max": 3})
        self.assertEqual(self.s.accepting(), "reject")

    def test_accepting_levels(self):
        self.assertEqual(self.s.accepting(), "run")
        self.u.v = 0.5; self.assertEqual(self.s.accepting(), "run")
        self.u.v = 0.85; self.assertEqual(self.s.accepting(), "backlog")
        self.u.v = 0.99; self.assertEqual(self.s.accepting(), "reject")

    def test_max_running_makes_new_work_wait_not_reject(self):
        for i in (1, 2, 3):
            self.s.admit(task(i)); self.pump()
        self.assertEqual(self.started, ["t1", "t2"])
        self.assertEqual(len(self.s.queue), 1)

    def test_zero_backlog_still_runs_when_idle(self):
        self.s.cfg["max_backlog"] = 0
        self.s.admit(task(1)); self.pump()
        self.s.admit(task(2)); self.pump()
        with self.assertRaises(Rejection):
            self.s.admit(task(3))           # both slots busy, no backlog allowed

    def test_start_settle_spaces_starts(self):
        self.s.cfg["start_settle"] = 2.0
        self.s.admit(task(1)); self.s.admit(task(2))
        self.pump(); self.assertEqual(self.started, ["t1"])
        self.clock.t = 2.5; self.pump(); self.assertEqual(self.started, ["t1", "t2"])

    def test_draining_rejects_and_holds_backlog(self):
        self.u.v = 0.9
        self.s.admit(task(1))
        self.s.draining = True; self.u.v = 0
        self.pump(); self.assertEqual(self.started, [])
        with self.assertRaises(Rejection) as c:
            self.s.admit(task(2))
        self.assertEqual(c.exception.code, "draining")
        self.s.draining = False; self.pump()
        self.assertEqual(self.started, ["t1"])

    def test_strict_head_of_line_no_skipping(self):
        s = Scheduler(dict(CFG), self.u, clock=self.clock, totals_fn=lambda: {"mem_total": 100, "cpus": 8})
        big, small = task(1), task(2)
        big["resources"] = {"mem_bytes": 90}; small["resources"] = {"mem_bytes": 5}
        run = task(0); run["resources"] = {"mem_bytes": 50}
        s.running["t0"] = run
        s.admit(big); s.admit(small)
        got = []
        s.pump(lambda t: got.append(t["id"]))
        self.assertEqual(got, [])          # head does not fit; the small task must not jump it
        s.finished("t0"); s.pump(lambda t: got.append(t["id"]))
        self.assertEqual(got, ["t1", "t2"])


if __name__ == "__main__":
    unittest.main()
