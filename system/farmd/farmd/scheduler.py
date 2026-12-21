# SPDX-License-Identifier: BSD-2-Clause
"""Queue, admission and back-pressure. Pure logic: utilization and the clock are injected."""
import threading, time


class Rejection(Exception):
    def __init__(self, code, status, reason, retry_after, util, backlog):
        super().__init__(reason)
        self.code, self.status, self.reason, self.retry_after = code, status, reason, retry_after
        self.util, self.backlog = util, backlog

    def body(self, thresholds):
        return {"error": self.code, "state": "rejected", "message": self.reason, "reason": self.reason,
                "retry_after": self.retry_after, "utilization": self.util, "thresholds": thresholds,
                "backlog": self.backlog}


def _key(t):
    return (-t["priority"], t["seq"])


class Scheduler:
    def __init__(self, cfg, util_fn, clock=time.monotonic, totals_fn=None):
        self.cfg, self.util_fn, self.clock, self.totals_fn = cfg, util_fn, clock, totals_fn
        self.queue = []          # queued tasks, kept sorted by (-priority, seq)
        self.running = {}        # id -> task
        self.draining = False
        self._last_start = None
        self.lock = threading.RLock()

    def _backlog(self):
        return {"length": len(self.queue), "max": self.cfg["max_backlog"]}

    def accepting(self):
        """'run' | 'backlog' | 'reject' for a new submission right now (for status and pick-worker)."""
        with self.lock:
            u = self.util_fn()["max"]
            th = self.cfg["thresholds"]
            if self.draining or u >= th["reject"]:
                return "reject"
            if len(self.queue) >= self.cfg["max_backlog"] and not self._would_run(u):
                return "reject"
            if u < th["run"] and len(self.running) < self.cfg["max_running"] and not self.queue:
                return "run"
            return "backlog"

    def _would_run(self, u):
        """A new task would start at once (so it does not occupy the backlog)."""
        return not self.queue and u < self.cfg["thresholds"]["run"] and len(self.running) < self.cfg["max_running"]

    def admit(self, task):
        """Enqueue task (never starts it: the pump starts the head, so a new task cannot overtake the backlog)."""
        with self.lock:
            util = self.util_fn()
            th = self.cfg["thresholds"]
            ra = self.cfg["retry_after"]
            if self.draining:
                raise Rejection("draining", 503, "node is draining for an update", ra, util, self._backlog())
            if util["max"] >= th["reject"]:
                raise Rejection("overloaded", 503, "utilization >= reject threshold", ra, util, self._backlog())
            if len(self.queue) >= self.cfg["max_backlog"] and not self._would_run(util["max"]):
                raise Rejection("backlog_full", 429, "backlog is full", ra, util, self._backlog())
            self.queue.append(task)
            self.queue.sort(key=_key)

    def reprioritize(self):
        with self.lock:
            self.queue.sort(key=_key)

    def remove_queued(self, tid):
        with self.lock:
            for i, t in enumerate(self.queue):
                if t["id"] == tid:
                    return self.queue.pop(i)
        return None

    def _fits(self, t):
        if not self.totals_fn:
            return True
        tot = self.totals_fn()
        res = t.get("resources", {})
        used_mem = sum(r.get("resources", {}).get("mem_bytes", 0) for r in self.running.values())
        used_cpu = sum(r.get("resources", {}).get("cpus", 1) for r in self.running.values())
        return (used_mem + res.get("mem_bytes", 0) <= tot["mem_total"] or not tot["mem_total"]) and \
               (used_cpu + res.get("cpus", 1) <= max(tot["cpus"], self.cfg["max_running"]) or not self.running)

    def pump(self, start_fn):
        """Start queued tasks, head first, while utilization allows. Returns the started tasks."""
        started = []
        with self.lock:
            if self.draining:
                return started
            while self.queue:
                u = self.util_fn()["max"]
                if u >= self.cfg["thresholds"]["run"] or len(self.running) >= self.cfg["max_running"]:
                    break
                now = self.clock()
                if self._last_start is not None and now - self._last_start < self.cfg["start_settle"]:
                    break
                head = self.queue[0]
                if not self._fits(head):
                    break                      # strict: never skip the head
                self.queue.pop(0)
                self.running[head["id"]] = head
                self._last_start = now
                started.append(head)
                start_fn(head)
        return started

    def finished(self, tid):
        with self.lock:
            self.running.pop(tid, None)
