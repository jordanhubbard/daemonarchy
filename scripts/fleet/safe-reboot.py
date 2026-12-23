#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Reboot a coordinator host without killing the work it is driving.

The bare /sbin/reboot in cron killed a coding session and the agents it was running at 03:00 on 2026-12-23: three agents were each watching a
remote farmd job, and two of those jobs finished (and failed) with nobody left to read them. This guard replaces it.

    safe-reboot.py --check      print why the host is busy; exit 0 when free, 1 when busy. No side effects.
    safe-reboot.py --dry-run    run the whole decision, say what it would do, do not reboot
    safe-reboot.py              reboot when free; otherwise defer (exit 75) until MAX_DEFER_MINUTES, then reboot anyway

Busy means any of: an agent transcript under a user's ~/.claude/projects written in the last ACTIVE_MINUTES (a live session or subagent), or a
running or queued job on a worker of the fleet registry (or on the local farmd). Run it from cron every 15 minutes inside the maintenance window
(see etc/fleet-safe-reboot.cron). Before a reboot it drains the local farmd and writes STATE_DIR/last-reboot.json naming what was interrupted, so
the next session can resume it.

Configuration: /etc/fleet-safe-reboot.conf (KEY=value lines) or the environment; the file wins, as it did when it was sourced by a shell.
FARMD_PROBE_CMD (a shell command) prints one "NAME RUNNING QUEUED" line per farmd to inspect; the default reads the registry and the local socket.
Standard library only.
"""
import http.client
import json
import os
import shlex
import socket
import subprocess
import sys
import time
import urllib.request

DEFAULTS = {
    "USERS": "jkh",                  # whose agent sessions and fleet registry count
    "ACTIVE_MINUTES": "10",          # a transcript written this recently is a live agent
    "MAX_DEFER_MINUTES": "360",      # after this long of deferring, reboot anyway (patching must not wait for ever)
    "MIN_UPTIME_MINUTES": "120",     # a host that just rebooted is not rebooted again by the next cron run
    "DRAIN_GRACE": "120",            # seconds the local farmd gets to finish its running jobs after draining
    "STATE_DIR": "/var/lib/fleet-safe-reboot",
    "REBOOT_CMD": "/sbin/reboot",
    "LOCAL_SOCK": "/run/farmd/farmd.sock",
    "HOMES_ROOT": "/home",
    "FLEET_ENDPOINTS": "",
    "FARMD_PROBE_CMD": "",
}


def load_config(env=None):
    env = os.environ if env is None else env
    cfg = dict(DEFAULTS)
    for k in cfg:
        if env.get(k):
            cfg[k] = env[k]
    conf = env.get("SAFE_REBOOT_CONF", "/etc/fleet-safe-reboot.conf")
    try:
        with open(conf, encoding="utf-8") as f:
            for line in f:
                line = line.strip()
                if not line or line.startswith("#"):
                    continue
                if line.startswith("export "):
                    line = line[7:]
                k, sep, v = line.partition("=")
                if sep and k.strip() in cfg:
                    cfg[k.strip()] = shlex.split(v)[0] if v.strip() else ""
    except OSError:
        pass
    return cfg


class UnixConn(http.client.HTTPConnection):
    def __init__(self, path, timeout=4):
        super().__init__("localhost", timeout=timeout)
        self.path = path

    def connect(self):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.settimeout(self.timeout)
        self.sock.connect(self.path)


def unix_request(sock, method, path):
    try:
        c = UnixConn(sock)
        c.request(method, path)
        return c.getresponse().read().decode("utf-8", "replace")
    except Exception:
        return None


def tcp_get(url):
    try:
        with urllib.request.urlopen(url, timeout=4) as r:
            return r.read().decode("utf-8", "replace")
    except Exception:
        return None


def counts_of(body):
    try:
        ts = json.loads(body).get("tasks") or []
    except Exception:
        return None
    return sum(1 for t in ts if t.get("state") == "running"), sum(1 for t in ts if t.get("state") == "queued")


def log(msg):
    try:
        subprocess.run(["logger", "-t", "fleet-safe-reboot", msg], capture_output=True, timeout=5)
    except Exception:
        pass
    print("safe-reboot: " + msg, flush=True)


def active_transcripts(cfg, now):
    found = []
    for u in cfg["USERS"].split():
        proj = os.path.join(cfg["HOMES_ROOT"], u, ".claude", "projects")
        if not os.path.isdir(proj):
            continue
        cutoff = now - int(cfg["ACTIVE_MINUTES"]) * 60
        hit = None
        # followlinks: subagent transcripts are symlinks into the session that started them
        for root, _dirs, files in os.walk(proj, followlinks=True):
            for f in files:
                if f.endswith(".jsonl"):
                    try:
                        if os.stat(os.path.join(root, f)).st_mtime >= cutoff:
                            hit = os.path.join(root, f)
                            break
                    except OSError:
                        pass
            if hit:
                break
        if hit:
            found.append("agent transcript written in the last %s min (%s): %s" % (cfg["ACTIVE_MINUTES"], u, hit))
    return found


def fleet_endpoints(cfg):
    eps = set()
    try:   # the ssh -L forwards to a worker farmd (the supervised fleet tunnels)
        ps = subprocess.run(["ps", "-eo", "args"], capture_output=True, text=True, timeout=10).stdout
        import re
        for m in re.finditer(r" -L (\d+):127\.0\.0\.1:7391", ps):
            eps.add("http://127.0.0.1:" + m.group(1))
    except Exception:
        pass
    for u in cfg["USERS"].split():
        try:
            with open(os.path.join(cfg["HOMES_ROOT"], u, ".config", "farmd-fleet", "farm.json"), encoding="utf-8") as f:
                for w in json.load(f).get("workers", []):
                    if w.get("farmd"):
                        eps.add(w["farmd"])
        except Exception:
            pass
    eps.update(x for x in cfg["FLEET_ENDPOINTS"].split() if x)
    return sorted(eps)


def farmd_counts(cfg):
    """(name, running, queued) for every reachable farmd; an unreachable one is logged and not counted."""
    if cfg["FARMD_PROBE_CMD"]:
        out = subprocess.run(["sh", "-c", cfg["FARMD_PROBE_CMD"]], capture_output=True, text=True).stdout
        res = []
        for line in out.splitlines():
            p = line.split()
            if len(p) >= 3 and p[1].isdigit() and p[2].isdigit():
                res.append((p[0], int(p[1]), int(p[2])))
        return res
    res = []
    if os.path.exists(cfg["LOCAL_SOCK"]):
        c = counts_of(unix_request(cfg["LOCAL_SOCK"], "GET", "/v1/tasks?limit=400") or "")
        if c:
            res.append(("local", c[0], c[1]))
    for url in fleet_endpoints(cfg):
        c = counts_of(tcp_get(url + "/v1/tasks?limit=400") or "")
        if c:
            res.append((url, c[0], c[1]))
        else:
            log("farmd %s unreachable; its jobs are not counted" % url)
    return res


def busy_reasons(cfg, now):
    reasons = active_transcripts(cfg, now)
    for name, r, q in farmd_counts(cfg):
        if r > 0 or q > 0:
            reasons.append("farmd %s: %d running, %d queued" % (name, r, q))
    return reasons


def drain_local(cfg, now):
    sock = cfg["LOCAL_SOCK"]
    unix_request(sock, "POST", "/v1/drain")
    end = now + int(cfg["DRAIN_GRACE"])
    while time.time() < end:
        c = counts_of(unix_request(sock, "GET", "/v1/tasks?limit=400") or "")
        if c is None or c[0] == 0:
            break
        time.sleep(5)


def main(argv=None):
    args = list(sys.argv[1:] if argv is None else argv)
    mode = "run"
    if args == ["--check"]:
        mode = "check"
    elif args == ["--dry-run"]:
        mode = "dry"
    elif args:
        print("usage: safe-reboot.py [--check|--dry-run]", file=sys.stderr)
        return 2
    cfg = load_config()
    now = int(time.time())
    reasons = busy_reasons(cfg, now)
    if mode == "check":
        if reasons:
            print("busy")
            print("\n".join(reasons))
            return 1
        print("free")
        return 0

    # do not reboot a host that has only just booted
    try:
        with open("/proc/uptime") as f:
            up = int(float(f.read().split()[0]))
    except Exception:
        up = 999999
    if up < int(cfg["MIN_UPTIME_MINUTES"]) * 60:
        log("up only %d min; nothing to do" % (up // 60))
        return 0

    state = cfg["STATE_DIR"]
    try:
        os.makedirs(state, exist_ok=True)
    except OSError:
        pass
    first = os.path.join(state, "first-deferred")
    force = 0
    if reasons:
        if not os.path.exists(first):
            with open(first, "w") as f:
                f.write("%d\n" % now)
        with open(first) as f:
            waited = (now - int(f.read().strip() or now)) // 60
        if waited < int(cfg["MAX_DEFER_MINUTES"]):
            log("deferring reboot (busy for %d of %s min): %s" % (waited, cfg["MAX_DEFER_MINUTES"], ";".join(reasons)))
            return 75
        log("deferred %d min, rebooting anyway; interrupted: %s" % (waited, ";".join(reasons)))
        force = 1

    # drain the local farmd, give its jobs a chance to finish
    if os.path.exists(cfg["LOCAL_SOCK"]):
        if mode == "dry":
            print("would drain local farmd")
        else:
            drain_local(cfg, now)

    # leave a note for the next session: what was interrupted
    note = os.path.join(state, "last-reboot.json")
    body = json.dumps({"at": now, "forced": force, "reasons": "\n".join(reasons)}, separators=(",", ":"))
    if mode == "dry":
        print("would write %s: %s" % (note, body))
        print("would run: " + cfg["REBOOT_CMD"])
        return 0
    with open(note, "w") as f:
        f.write(body + "\n")
    try:
        os.remove(first)
    except OSError:
        pass
    log("rebooting now (forced=%d)" % force)
    argv = shlex.split(cfg["REBOOT_CMD"])
    os.execvp(argv[0], argv)


if __name__ == "__main__":
    sys.exit(main())
