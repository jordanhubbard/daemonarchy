# SPDX-License-Identifier: BSD-2-Clause
"""The farm core: tasks, limits, process groups, GC. The HTTP layer (server.py) only translates."""
import base64, binascii, os, platform, re, resource, signal, stat, subprocess, threading, time

from . import API_VERSION, __version__, auth, log, resources, runner, store
from .scheduler import Rejection, Scheduler

FEATURES = ["tasks", "priority", "backlog", "cancel", "artifacts", "logs", "idempotency-key", "leases", "drain", "metrics",
            "openapi", "readiness", "update-verify", "update-push", "adopt-on-restart", "mtls"]


class ApiError(Exception):
    def __init__(self, status, code, message, **extra):
        super().__init__(message)
        self.status, self.code, self.message, self.extra = status, code, message, extra

    def body(self):
        d = {"error": self.code, "message": self.message}
        d.update(self.extra)
        return d


LIMIT_KEYS = ("wall_seconds", "cpu_seconds", "mem_bytes", "disk_bytes", "log_bytes")
HIDDEN = ("seq", "_pgid")


class Farm:
    def __init__(self, cfg, util_fn=None, clock=time.time):
        self.cfg, self.clock = cfg, clock
        self.store = store.Store(cfg["state_dir"])
        self.res = resources.Resources(self.store.root, cfg["disk_budget_bytes"], self.store.total_size, cfg["metrics"])
        self.util_fn = util_fn or self.res.utilization
        self.sched = Scheduler(cfg, self.util_fn, totals_fn=self.res.totals)
        self.tasks, self.rt, self.lock = {}, {}, threading.RLock()
        self._seq, self._halt, self._last_gc = 0, threading.Event(), 0.0
        self.counters = {"submitted": 0, "rejected": 0}
        self.updater = None
        self.runner = runner.make(cfg["runner"])
        self.started_at = clock()
        self.last_tick = clock()
        self._cleanups = {}
        log.configure(cfg["log_json"])
        if os.geteuid() == 0 and not (cfg["run_as"] or cfg["allow_root_tasks"]):
            self.root_blocked = True
        else:
            self.root_blocked = False
        self._recover()

    # ---- persistence ----
    def _recover(self):
        for t in self.store.load_all():
            self._seq = max(self._seq, t.get("seq", 0))
            if t["state"] == "running":
                self._reconcile(t)
            self.tasks[t["id"]] = t
            if t["state"] == "queued":
                self.sched.queue.append(t)
        self.sched.queue.sort(key=lambda t: (-t["priority"], t["seq"]))

    def _reconcile(self, t):
        """A task recorded as running: re-adopt it if the very same process is alive, else settle it from its exit file."""
        pid, started = t.get("pid"), t.get("proc_start")
        if pid and started and resources.proc_start(pid) == started:
            rt = {"proc": None, "pgid": pid, "reason": None, "final": None, "kill_at": None, "usage": {}, "adopted": True}
            self.rt[t["id"]] = rt
            self.sched.running[t["id"]] = t
            threading.Thread(target=self._wait, args=(t, rt), daemon=True, name="task-" + t["id"]).start()
            log.event("task.adopted", task=t["id"], pid=pid)
            return
        d = self.store.task_dir(t["id"])
        code = self._read_exit(d)
        t["finished"] = self.clock()
        if code is None:
            t.update(state="failed", error="lost: process gone and exit status unknown after restart")
        else:
            t.update(exit_code=code if code < 128 else None, state="succeeded" if code == 0 else "failed",
                     error=None if code == 0 else "exit status %d" % code)
        self.store.save(t)
        log.event("task.settled", task=t["id"], state=t["state"])

    @staticmethod
    def _read_exit(d):
        try:
            with open(os.path.join(d, "exit")) as f:
                return int(f.read().strip())
        except (OSError, ValueError):
            return None

    # ---- views ----
    def public(self, t):
        d = {k: v for k, v in t.items() if k not in HIDDEN and k != "proc_start"}
        base = self.cfg["artifact_base_url"]
        if base and t["state"] in store.TERMINAL:
            d["artifacts_url"] = base.rstrip("/") + "/" + t["id"]
        return d

    def _owned(self, client, tid):
        t = self.tasks.get(tid)
        if not t or not store.ID_RE.match(tid):
            raise ApiError(404, "not_found", "no such task")
        if t["client"] != client["name"] and "admin" not in client["scopes"]:
            raise ApiError(404, "not_found", "no such task")      # do not reveal other clients' ids
        return t

    # ---- capability ----
    def capabilities(self, client):
        kinds = []
        for name, k in sorted(self.cfg["kinds"].items()):
            if auth.kind_allowed(client, name):
                kinds.append({"name": name, "description": k.get("description", ""), "max_args": k.get("max_args", 64),
                              "arg_pattern": k.get("arg_pattern")})
        up = self.updater.state() if self.updater else {"enabled": False, "mode": "off"}
        return {"farmd_version": __version__, "api_version": API_VERSION, "api_versions": [API_VERSION], "features": FEATURES,
                "runner": self.runner.name, "auth": "open" if getattr(self, "auth_open", True) else "token",
                "os": platform.system(), "os_release": platform.release(), "arch": platform.machine(),
                "node": self.cfg["node"], "kinds": kinds, "limits": self.cfg["limits"],
                "default_limits": self.cfg["default_limits"],
                "resources": self.res.totals(), "utilization": self.util_fn(),
                "thresholds": self.cfg["thresholds"], "backlog": self.sched._backlog(), "update": up}

    def status(self):
        counts = {}
        for t in self.tasks.values():
            counts[t["state"]] = counts.get(t["state"], 0) + 1
        return {"accepting": self.sched.accepting(), "utilization": self.util_fn(), "thresholds": self.cfg["thresholds"],
                "backlog": self.sched._backlog(), "running": len(self.sched.running), "max_running": self.cfg["max_running"],
                "draining": self.sched.draining, "counts": counts, "counters": dict(self.counters)}

    # ---- CRUD ----
    def _limits(self, req):
        out = {}
        for k in LIMIT_KEYS:
            v = req.get(k, self.cfg["default_limits"][k])
            if not isinstance(v, int) or isinstance(v, bool) or v <= 0:
                raise ApiError(400, "bad_request", "resources.%s must be a positive integer" % k)
            if v > self.cfg["limits"][k]:
                raise ApiError(422, "exceeds_capacity", "resources.%s above this node's maximum" % k,
                               maximum=self.cfg["limits"][k])
            out[k] = v
        cpus = req.get("cpus", 1)
        if not isinstance(cpus, int) or isinstance(cpus, bool) or cpus < 1:
            raise ApiError(400, "bad_request", "resources.cpus must be a positive integer")
        tot = self.res.totals()
        if cpus > tot["cpus"] or (tot["mem_total"] and out["mem_bytes"] > tot["mem_total"]) or out["disk_bytes"] > tot["disk_total"]:
            raise ApiError(422, "exceeds_capacity", "resource hints exceed this node's totals", resources=tot)
        out["cpus"] = cpus
        return out

    def _check_args(self, kind, args):
        k = self.cfg["kinds"][kind]
        if not isinstance(args, list) or not all(isinstance(a, str) and "\x00" not in a and len(a) <= 4096 for a in args):
            raise ApiError(400, "bad_request", "args must be a list of strings")
        if len(args) > k.get("max_args", 64):
            raise ApiError(400, "bad_request", "too many args for kind %s" % kind)
        pat = k.get("arg_pattern")
        if pat and not all(re.fullmatch(pat, a) for a in args):
            raise ApiError(400, "bad_request", "an argument does not match this kind's pattern")

    def submit(self, client, body):
        if not isinstance(body, dict):
            raise ApiError(400, "bad_request", "body must be an object")
        if self.root_blocked:
            raise ApiError(503, "misconfigured", "running as root without run_as; tasks refused")
        kind = body.get("kind")
        if kind not in self.cfg["kinds"]:
            raise ApiError(422, "unknown_kind", "unsupported task kind")
        if not auth.kind_allowed(client, kind):
            raise ApiError(403, "forbidden", "this token may not run that kind")
        args = body.get("args", [])
        self._check_args(kind, args)
        prio = body.get("priority", 0)
        if not isinstance(prio, int) or isinstance(prio, bool) or not -100 <= prio <= 100:
            raise ApiError(400, "bad_request", "priority must be an integer from -100 to 100")
        labels = self._labels(body.get("labels", {}))
        rid = body.get("idempotency_key", body.get("request_id"))
        if rid is not None and (not isinstance(rid, str) or not re.fullmatch(r"[\w.-]{1,64}", rid)):
            raise ApiError(400, "bad_request", "bad request_id")
        inputs = self._inputs(body.get("inputs", {}))
        res = self._limits(body.get("resources", {}))
        lease = body.get("lease_seconds")
        if lease is not None and (not isinstance(lease, int) or isinstance(lease, bool) or not 1 <= lease <= self.cfg["lease_max_seconds"]):
            raise ApiError(400, "bad_request", "lease_seconds must be an integer from 1 to lease_max_seconds")
        with self.lock:
            if rid:
                for t in self.tasks.values():
                    if t["client"] == client["name"] and t.get("request_id") == rid:
                        d = self.public(t)
                        d["idempotent_replay"] = True
                        return d
            self._seq += 1
            tid = store.new_id()
            t = {"id": tid, "client": client["name"], "kind": kind, "args": args, "priority": prio, "labels": labels,
                 "resources": res, "state": "queued", "created": self.clock(), "started": None, "finished": None,
                 "exit_code": None, "signal": None, "error": None, "request_id": rid, "usage": {}, "seq": self._seq,
                 "lease_seconds": lease, "lease_expires": self.clock() + lease if lease else None}
            try:
                self.sched.admit(t)
            except Rejection as r:
                self.counters["rejected"] += 1
                log.event("task.rejected", client=client["name"], code=r.code, utilization=r.util["max"])
                raise ApiError(r.status, r.code, r.reason, **{k: v for k, v in r.body(self.cfg["thresholds"]).items()
                                                               if k not in ("error", "message")})
            try:
                d = self.store.create_dirs(tid)
                for name, data in inputs.items():
                    p = os.path.join(d, "in", name)
                    os.makedirs(os.path.dirname(p), exist_ok=True)
                    with open(p, "wb") as f:
                        f.write(data)
                self.store.save(t)
            except Exception:
                self.sched.remove_queued(tid)
                raise
            self.tasks[tid] = t
            self.counters["submitted"] += 1
            log.event("task.submitted", task=tid, client=client["name"], kind=kind, priority=prio)
        self.pump()
        return self.public(t)

    def _labels(self, labels):
        if not isinstance(labels, dict) or len(labels) > 32 or not all(
                isinstance(k, str) and isinstance(v, str) and 0 < len(k) <= 64 and len(v) <= 256 for k, v in labels.items()):
            raise ApiError(400, "bad_request", "labels must be an object of short strings")
        return labels

    def _inputs(self, inputs):
        if not isinstance(inputs, dict):
            raise ApiError(400, "bad_request", "inputs must be an object")
        out, total = {}, 0
        for name, b64 in inputs.items():
            if not store.safe_relpath(name) or not isinstance(b64, str):
                raise ApiError(400, "bad_request", "bad input name")
            try:
                data = base64.b64decode(b64, validate=True)
            except (binascii.Error, ValueError):
                raise ApiError(400, "bad_request", "input is not base64")
            total += len(data)
            if total > self.cfg["limits"]["max_inputs_bytes"]:
                raise ApiError(422, "exceeds_capacity", "inputs too large")
            out[name] = data
        return out

    def list(self, client, state=None, label=None, limit=200):
        with self.lock:
            ts = [t for t in self.tasks.values() if t["client"] == client["name"] or "admin" in client["scopes"]]
        if state:
            ts = [t for t in ts if t["state"] == state]
        if label:
            k, _, v = label.partition(":")
            ts = [t for t in ts if t["labels"].get(k) == v]
        ts.sort(key=lambda t: t["seq"])
        return [self.public(t) for t in ts[:limit]]

    def get(self, client, tid):
        t = self._owned(client, tid)
        rt = self.rt.get(tid)
        d = self.public(t)
        if rt and t["state"] == "running":
            d["usage"] = dict(rt.get("usage", {}))
        return d

    def update(self, client, tid, body):
        if not isinstance(body, dict) or not set(body) <= {"priority", "labels", "resources"}:
            raise ApiError(400, "bad_request", "only priority, labels and resources may be updated")
        with self.lock:
            t = self._owned(client, tid)
            if "resources" in body:
                if t["state"] != "queued":
                    raise ApiError(409, "conflict", "resources can only change while queued")
                merged = dict(t["resources"])
                merged.update(body["resources"] if isinstance(body["resources"], dict) else {})
                new_res = self._limits(merged)
            if "priority" in body:
                p = body["priority"]
                if not isinstance(p, int) or isinstance(p, bool) or not -100 <= p <= 100:
                    raise ApiError(400, "bad_request", "priority must be an integer from -100 to 100")
            if "labels" in body:
                labels = self._labels(body["labels"])
            if "resources" in body:
                t["resources"] = new_res
            if "priority" in body:
                t["priority"] = body["priority"]
                if t["state"] == "queued":
                    self.sched.reprioritize()
            if "labels" in body:
                t["labels"] = labels
            self.store.save(t)
        self.pump()
        return self.public(t)

    def heartbeat(self, client, tid):
        with self.lock:
            t = self._owned(client, tid)
            if t["state"] in store.TERMINAL:
                raise ApiError(409, "conflict", "task already %s" % t["state"])
            if not t.get("lease_seconds"):
                raise ApiError(409, "conflict", "task has no lease")
            t["lease_expires"] = self.clock() + t["lease_seconds"]
            self.store.save(t)
            return self.public(t)

    def _expire_leases(self):
        now = self.clock()
        for t in list(self.tasks.values()):
            if t["state"] in ("queued", "running") and t.get("lease_expires") and now > t["lease_expires"]:
                log.event("task.lease_expired", task=t["id"])
                with self.lock:
                    if t["state"] == "queued":
                        self.sched.remove_queued(t["id"])
                        t.update(state="cancelled", finished=now, error="lease expired")
                        self.store.save(t)
                    else:
                        self._stop(t["id"], "lease expired", "failed")

    def drain(self, on=True):
        self.sched.draining = on
        log.event("drain", on=on)
        return {"draining": on, "running": len(self.sched.running)}

    def ready(self):
        """Readiness: accepting new work is possible and the loop is alive. (Liveness is /v1/health.)"""
        stale = self.clock() - self.last_tick > max(10.0, 20 * self.cfg["tick"])
        writable = os.access(self.store.root, os.W_OK)
        ok = not self.sched.draining and not stale and writable
        return ok, {"ready": ok, "draining": self.sched.draining, "loop_alive": not stale, "state_dir_writable": writable}

    def metrics(self):
        u = self.util_fn()
        L = ["# HELP farmd_info Build information.", "# TYPE farmd_info gauge", 'farmd_info{version="%s",api="%d"} 1' % (__version__, API_VERSION),
             "# TYPE farmd_utilization gauge"]
        L += ['farmd_utilization{resource="%s"} %s' % (k, u[k]) for k in ("cpu", "mem", "disk", "max")]
        L += ["# TYPE farmd_tasks gauge"]
        counts = {s: 0 for s in ("queued", "running", "succeeded", "failed", "cancelled")}
        for t in list(self.tasks.values()):
            counts[t["state"]] = counts.get(t["state"], 0) + 1
        L += ['farmd_tasks{state="%s"} %d' % kv for kv in sorted(counts.items())]
        L += ["# TYPE farmd_backlog_length gauge", "farmd_backlog_length %d" % len(self.sched.queue),
              "# TYPE farmd_backlog_max gauge", "farmd_backlog_max %d" % self.cfg["max_backlog"],
              "# TYPE farmd_draining gauge", "farmd_draining %d" % int(self.sched.draining),
              "# TYPE farmd_submitted_total counter", "farmd_submitted_total %d" % self.counters["submitted"],
              "# TYPE farmd_rejected_total counter", "farmd_rejected_total %d" % self.counters["rejected"],
              "# TYPE farmd_uptime_seconds gauge", "farmd_uptime_seconds %d" % (self.clock() - self.started_at)]
        return "\n".join(L) + "\n"

    def cancel(self, client, tid):
        with self.lock:
            t = self._owned(client, tid)
            if t["state"] == "queued":
                self.sched.remove_queued(tid)
                t.update(state="cancelled", finished=self.clock(), error="cancelled while queued")
                self.store.save(t)
                return self.public(t)
            if t["state"] == "running":
                self._stop(tid, "cancel", "cancelled")
                return self.public(t)
        raise ApiError(409, "conflict", "task already %s" % t["state"])

    def delete(self, client, tid):
        with self.lock:
            t = self._owned(client, tid)
            if t["state"] not in store.TERMINAL:
                raise ApiError(409, "conflict", "task is %s; cancel it first" % t["state"])
            self.store.remove(tid)
            del self.tasks[tid]

    def logs(self, client, tid, offset=0, limit=1 << 20):
        self._owned(client, tid)
        p = os.path.join(self.store.task_dir(tid), "log")
        try:
            size = os.path.getsize(p)
            with open(p, "rb") as f:
                f.seek(max(0, offset))
                return f.read(max(0, min(limit, 4 << 20))), size
        except OSError:
            return b"", 0

    def artifacts(self, client, tid):
        self._owned(client, tid)
        base, out = os.path.join(self.store.task_dir(tid), "out"), []
        for dp, dns, fns in os.walk(base, followlinks=False):
            for fn in fns:
                p = os.path.join(dp, fn)
                st = os.lstat(p)
                if stat.S_ISREG(st.st_mode):
                    out.append({"path": os.path.relpath(p, base), "size": st.st_size})
        return sorted(out, key=lambda a: a["path"])

    def artifact_path(self, client, tid, rel):
        self._owned(client, tid)
        if not store.safe_relpath(rel):
            raise ApiError(400, "bad_request", "bad artifact path")
        base = os.path.join(self.store.task_dir(tid), "out")
        p = os.path.join(base, rel)
        try:
            st = os.lstat(p)
        except OSError:
            raise ApiError(404, "not_found", "no such artifact")
        if not stat.S_ISREG(st.st_mode) or os.path.realpath(p) != os.path.join(os.path.realpath(base), rel):
            raise ApiError(404, "not_found", "no such artifact")
        return p

    # ---- running ----
    def pump(self):
        self.sched.pump(self._start)

    def _argv(self, t):
        k = self.cfg["kinds"][t["kind"]]
        return list(k["argv"]) + list(t["args"])

    def _env(self, t, d):
        k = self.cfg["kinds"][t["kind"]]
        env = {"PATH": self.cfg["env_path"], "HOME": os.path.join(d, "work"), "TMPDIR": os.path.join(d, "tmp"),
               "LANG": "C", "FARMD_TASK_ID": t["id"], "FARMD_OUT": os.path.join(d, "out"),
               "FARMD_IN": os.path.join(d, "in")}
        env.update({str(a): str(b) for a, b in k.get("env", {}).items()})
        return env

    def _start(self, t):
        """Called under the scheduler lock for the task just taken off the queue."""
        d = self.store.task_dir(t["id"])
        lim = t["resources"]
        ra = self.cfg["run_as"]
        kw = {}
        if os.geteuid() == 0 and ra:
            import pwd
            pw = pwd.getpwnam(ra)
            kw = {"user": pw.pw_uid, "group": pw.pw_gid, "extra_groups": []}
            for dp, dns, fns in os.walk(d):
                for n in dns + fns:
                    try:
                        os.lchown(os.path.join(dp, n), pw.pw_uid, pw.pw_gid)
                    except OSError:
                        pass
            os.chown(d, pw.pw_uid, pw.pw_gid)

        def limits():
            resource.setrlimit(resource.RLIMIT_CPU, (lim["cpu_seconds"], lim["cpu_seconds"]))
            # one file may overshoot the quota by at most 1 MiB, so the monitor can see (and report) a breach
            fs = lim["disk_bytes"] + (1 << 20)
            resource.setrlimit(resource.RLIMIT_FSIZE, (fs, fs))
            resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
        t["state"], t["started"] = "running", self.clock()
        t.pop("pid", None)
        try:
            logf = open(os.path.join(d, "log"), "ab")
            inner = self.runner.wrap(self._argv(t), ra)
            argv = ["/bin/sh", "-c", '"$@"; rc=$?; echo $rc > "$FARMD_EXIT_FILE"; exit $rc', "farmd"] + inner
            env = self._env(t, d)
            env["FARMD_EXIT_FILE"] = os.path.join(d, "exit")
            proc = subprocess.Popen(argv, cwd=os.path.join(d, "work"), env=env, stdin=subprocess.DEVNULL,
                                    stdout=logf, stderr=subprocess.STDOUT, start_new_session=True, preexec_fn=limits,
                                    close_fds=True, **kw)
            logf.close()
        except OSError as e:
            t.update(state="failed", finished=self.clock(), error="could not start: %s" % e.strerror)
            self.store.save(t)
            self.sched.running.pop(t["id"], None)
            return
        t["_pgid"] = proc.pid
        t["pid"] = proc.pid
        t["proc_start"] = resources.proc_start(proc.pid)
        cleanup = self.runner.attach(t["id"], proc.pid, lim)
        if cleanup:
            self._cleanups[t["id"]] = cleanup
        log.event("task.started", task=t["id"], pid=proc.pid)
        rt = {"proc": proc, "pgid": proc.pid, "reason": None, "final": None, "kill_at": None, "usage": {}}
        self.rt[t["id"]] = rt
        self.store.save(t)
        threading.Thread(target=self._wait, args=(t, rt), daemon=True, name="task-" + t["id"]).start()

    def _stop(self, tid, reason, final):
        """Stop only the process group this farmd created for the task."""
        rt = self.rt.get(tid)
        if not rt or rt["reason"]:
            return
        rt["reason"], rt["final"] = reason, final
        rt["kill_at"] = time.monotonic() + self.cfg.get("kill_grace", 5.0)
        try:
            os.killpg(rt["pgid"], signal.SIGTERM)
        except OSError:
            pass

    def _wait(self, t, rt):
        try:
            self._wait_inner(t, rt)
        except Exception as e:              # a task must always reach a terminal state
            log.event("waiter.error", task=t["id"], error=repr(e))
            with self.lock:
                t.update(state="failed", error="internal error", finished=self.clock())
                self.rt.pop(t["id"], None)
                self.sched.finished(t["id"])
                try:
                    self.store.save(t)
                except OSError:
                    pass

    def _wait_inner(self, t, rt):
        pid, lim, d = rt["pgid"], t["resources"], self.store.task_dir(t["id"])
        t0 = time.monotonic() - (max(0.0, self.clock() - t["started"]) if rt.get("adopted") and t.get("started") else 0.0)
        last_check = 0.0
        status = ru = None
        while True:
            if rt.get("adopted"):          # not our child: poll for existence; the exit file gives the status
                try:
                    os.kill(pid, 0)
                    p = 0
                except ProcessLookupError:
                    p, status = pid, None
                except PermissionError:
                    p = 0
            else:
                try:
                    p, status, ru = os.wait4(pid, os.WNOHANG)
                except ChildProcessError:
                    p, status = pid, 0
            if p:
                break
            now = time.monotonic()
            if rt["kill_at"] and now >= rt["kill_at"]:
                try:
                    os.killpg(pid, signal.SIGKILL)
                except OSError:
                    pass
                rt["kill_at"] = now + 3600
            if not rt["reason"]:
                if now - t0 > lim["wall_seconds"]:
                    self._stop(t["id"], "wall time limit exceeded", "failed")
                elif now - last_check >= self.cfg.get("limit_check", 1.0):
                    last_check = now
                    rss = resources.group_rss([pid])[pid]
                    rt["usage"] = {"rss_bytes": rss, "wall_seconds": round(now - t0, 1)}
                    if rss > lim["mem_bytes"]:
                        self._stop(t["id"], "memory limit exceeded", "failed")
                    elif self._task_disk(d) > lim["disk_bytes"]:
                        self._stop(t["id"], "disk quota exceeded", "failed")
                    elif self._log_size(d) > lim["log_bytes"]:
                        self._stop(t["id"], "output limit exceeded", "failed")
            time.sleep(0.05)
        try:
            os.killpg(pid, signal.SIGKILL)       # stragglers of this task's group
        except OSError:
            pass
        if rt["proc"] is not None:
            rt["proc"].returncode = 0
        if status is None:                     # adopted: take the status the wrapper recorded
            code = self._read_exit(d)
            if code is None:
                code = -1000
        else:
            code = os.waitstatus_to_exitcode(status)
        cl = self._cleanups.pop(t["id"], None)
        if cl:
            cl()
        with self.lock:
            t["finished"] = self.clock()
            t["exit_code"] = code if code >= 0 else None
            t["signal"] = -code if code < 0 else None
            if ru:
                t["usage"] = {"cpu_user": round(ru.ru_utime, 3), "cpu_sys": round(ru.ru_stime, 3), "maxrss_kb": ru.ru_maxrss,
                              "wall_seconds": round(time.monotonic() - t0, 3), "disk_bytes": self._task_disk(d)}
            if rt["reason"]:
                t["state"] = rt["final"]
                t["error"] = rt["reason"] if rt["final"] == "failed" else "cancelled while running"
            elif code == -1000:
                t["state"] = "failed"
                t["error"] = "lost: exit status unknown"
                t["exit_code"] = t["signal"] = None
            elif code == 0:
                t["state"] = "succeeded"
            else:
                t["state"] = "failed"
                t["error"] = ("terminated by signal %d" % -code) if code < 0 else "exit status %d" % code
            t.pop("_pgid", None)
            self.store.save(t)
            log.event("task.finished", task=t["id"], state=t["state"], exit_code=t["exit_code"], error=t["error"])
            self.rt.pop(t["id"], None)
            self.sched.finished(t["id"])
        self.pump()
        if self.updater:
            self.updater.nudge()

    @staticmethod
    def _task_disk(d):
        """Bytes the task itself holds: its in, out, work and tmp directories (not farmd's record or the log)."""
        return sum(resources.tree_size(os.path.join(d, s)) for s in ("in", "out", "work", "tmp"))

    def _log_size(self, d):
        try:
            return os.path.getsize(os.path.join(d, "log"))
        except OSError:
            return 0

    # ---- service loop ----
    def tick(self):
        self.last_tick = self.clock()
        self.res.sample()
        self._expire_leases()
        self.pump()
        now = self.clock()
        if now - self._last_gc >= self.cfg["gc"]["interval"]:
            self._last_gc = now
            self.collect()

    def collect(self):
        g = self.cfg["gc"]
        with self.lock:
            gone = self.store.gc(self.tasks, g["max_age_seconds"], g["max_total_bytes"], self.clock())
            for tid in gone:
                self.tasks.pop(tid, None)
        return gone

    def run_loop(self):
        while not self._halt.wait(self.cfg["tick"]):
            try:
                self.tick()
                if self.updater:
                    self.updater.tick()
            except Exception as e:           # never let the loop die
                log.event("tick.error", error=str(e))

    def shutdown(self):
        self._halt.set()
        if self.cfg["shutdown_tasks"] == "keep":
            return                               # running tasks keep running and are re-adopted by the next farmd
        with self.lock:
            for tid in list(self.rt):
                self._stop(tid, "farmd stopping", "failed")
        deadline = time.monotonic() + self.cfg.get("kill_grace", 5.0) + 5
        while self.rt and time.monotonic() < deadline:
            time.sleep(0.05)
