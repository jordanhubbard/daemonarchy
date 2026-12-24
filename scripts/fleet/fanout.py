#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""1:n fan-out of a Bazel build over the farm: submit many small jobs, let each worker refuse by its own measurements, retry elsewhere, collect.

    fanout.py --config FARM.json --commit REF --targets FILE [--abis amd64,aarch64] [--chunk 4] [--retries 2] [--report FILE]

This is what `make buildworld` and the build of all ports map onto (docs/roadmap/farm-submission-collection.md).  The target list is cut into chunks;
each chunk is built once per ABI.  The driver
  - puts the tree of COMMIT on every reachable worker first (srcsync shards, peers, diffs), so no job can start on a worker that lacks it;
  - places a chunk on the worker that reports the most room, and only on one that is accepting: a worker that answers "reject" (its own CPU, memory,
    disk I/O or queue pressure) is simply not asked again until it says it has room;
  - treats a worker that stops answering as away: its running chunks are queued again for the others (a worker that comes back is used again);
  - retries a chunk that died of the infrastructure (a killed Bazel server, a missing tree) on another worker, up to --retries times, and reports a chunk
    that failed to build as failed (a real build error is not retried);
  - exits 0 only when every chunk built on every ABI.
Standard library only; farmctl and ssh come from the farm config (the same one farm.py reads).
"""
import argparse
import collections
import importlib.util
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
INFRA = re.compile(r"Server terminated abruptly|No such file or directory|Connection refused|Connection timed out|Disc quota|out of swap|unreachable|Broken pipe|Unknown host|Error accessing registry|Temporary failure in name resolution|Could not resolve host|still trying to connect to local Bazel server")


def load_farm():
    spec = importlib.util.spec_from_file_location("farm", HERE / "farm.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


class Cluster:
    """What the scheduler needs from a farm: ask a worker for room, submit, look at a task, read its log.  The real one runs farmctl; tests use a fake."""

    def __init__(self, cfg):
        self.fc = cfg.get("farmctl", "farmctl")
        self.last_error = ""

    def _run(self, w, *args):
        return subprocess.run([self.fc, "--endpoint", w["farmd"], "--json"] + list(args), capture_output=True, text=True)

    def room(self, w):
        """Free slots a worker would take now, or None when it does not answer; 0 when it says reject."""
        r = self._run(w, "status")
        try:
            d = json.loads(r.stdout)
        except ValueError:
            return None
        if d.get("accepting") == "reject":
            return 0
        return max(0, d["max_running"] - d["running"] - d["backlog"]["length"])

    def submit(self, w, key, wall, script):
        """The task id, "refused" when the worker applied back-pressure, or None when it is away."""
        r = subprocess.run([self.fc, "--endpoint", w["farmd"], "task", "submit", "--key", key, "--wall", str(wall), "--label", "fanout=1", "sh", script],
                           capture_output=True, text=True)
        if r.returncode in (3,):
            return "refused"
        if r.returncode == 1 and "bad_request" in r.stderr:   # the farmd said the request itself is wrong: no other worker will take it either
            self.last_error = r.stderr.strip()
            return "error"
        if r.returncode != 0:
            return None
        lines = r.stdout.strip().splitlines()
        return lines[-1].strip() if lines else None

    def state(self, w, tid):
        r = self._run(w, "task", "get", tid)
        try:
            d = json.loads(r.stdout)
            return d["state"], d.get("error") or ""
        except ValueError:
            return None, ""

    def has_tree(self, w, c12):
        """True when the worker has the tree of the commit (farm.py writes .synced last), False when it does not, None when it cannot be asked."""
        if not w.get("ssh"):
            return True   # no ssh path configured: nothing to check with
        try:
            r = subprocess.run(list(w["ssh"]) + ["test -f $HOME/bz/farm/%s/.synced" % c12], capture_output=True, timeout=45)
        except subprocess.TimeoutExpired:
            return None
        return True if r.returncode == 0 else (False if r.returncode == 1 else None)

    def log(self, w, tid):
        return subprocess.run([self.fc, "--endpoint", w["farmd"], "task", "logs", tid], capture_output=True, text=True).stdout


def slots(w, gib_per_server=6):
    """How many Bazel servers one worker may run at once: each is a JVM plus its compile actions, a few GiB, and the kernel kills the largest process when
    the host runs out of swap.  `fanout_slots` in the worker config overrides; without a known memory size the worker takes two."""
    if w.get("fanout_slots"):
        return int(w["fanout_slots"])
    if w.get("mem_gib"):
        return max(1, int(w["mem_gib"] / gib_per_server))
    return 2


def cut(targets, count, max_bytes=2800):
    """Chunks of at most `count` targets and, because farmd refuses an argument over about 4 KB and the build script carries the labels, at most `max_bytes` of labels."""
    out, cur, size = [], [], 0
    for t in targets:
        if cur and (len(cur) >= count or size + len(t) + 1 > max_bytes):
            out.append(cur); cur, size = [], 0
        cur.append(t); size += len(t) + 1
    if cur:
        out.append(cur)
    return out


def build_script(cfg, farm, w, c12, label, idx, abi, targets):
    prof = farm.profile()
    cache = w.get("cache_url", cfg.get("cache_url", ""))
    flags = ["--config=%s-%s" % (prof["bazel"]["config"], abi), "--keep_going", "--skip_incompatible_explicit_targets", "--curses=no", "--color=no", "--noshow_progress",
             "--jobs=%d" % max(1, farm.bazel_jobs(w, prof) // slots(w)), "--local_resources=memory=HOST_RAM*%.3f" % (0.7 / slots(w))]
    if cache:
        flags += ["--remote_cache=" + cache, "--remote_upload_local_results"]
    # The server is shut down when the chunk ends: each chunk has its own output root, and a Bazel server left idle keeps a JVM of a few GiB
    # resident for hours.  Dozens of finished chunks exhausted the swap of a 31 GiB worker and the kernel began killing the servers that were working.
    root = "$HOME/bz/farm-out/%s%d" % (label, idx)
    return ("cd $HOME/bz/farm/%s && export PATH=$HOME/bz/bin:$PATH && bazel --output_user_root=%s build %s %s; rc=$?; "
            "bazel --output_user_root=%s shutdown >/dev/null 2>&1; rm -rf %s/install %s/execroot 2>/dev/null; exit $rc"
            % (c12, root, " ".join(flags), " ".join(targets), root, root, root))


class Chunk:
    def __init__(self, idx, abi, targets):
        self.idx, self.abi, self.targets = idx, abi, targets
        self.attempt, self.worker, self.tid, self.state, self.note, self.failed = 0, None, None, "queued", "", []


def run(cfg, farm, commit, targets, abis, chunk, retries, label, cluster, poll=15, log=print, clock=time.time, sleep=time.sleep, deadline=None):
    c12 = commit[:12]
    by_abi = collections.defaultdict(list)
    excluded = {}
    for w in cfg["workers"]:
        have = cluster.has_tree(w, c12) if hasattr(cluster, "has_tree") else True
        if have:
            by_abi[w["abi"]].append(w)
        else:   # a worker without the tree would fail every chunk it was given ("no such directory"): it is not used, and the run says so
            excluded[w["name"]] = "no tree for %s" % c12 if have is False else "cannot be asked"
            log("%s is not used: %s" % (w["name"], excluded[w["name"]]))
    groups = cut(targets, chunk)
    chunks = [Chunk(i, abi, g) for abi in abis for i, g in enumerate(groups)]
    queue = collections.deque(chunks)
    running = []
    away = {}
    deadline = deadline or (clock() + 8 * 3600)
    while (queue or running) and clock() < deadline:
        # collect
        for c in list(running):
            w = c.worker
            st, err = cluster.state(w, c.tid)
            if st is None:
                away[w["name"]] = clock()
                log("%s not answering; chunk %d/%s goes back to the queue" % (w["name"], c.idx, c.abi))
                running.remove(c)
                c.state = "queued"
                queue.append(c)
                continue
            away.pop(w["name"], None)
            if st in ("queued", "running"):
                continue
            running.remove(c)
            text = cluster.log(w, c.tid) if st != "succeeded" else ""   # a log is megabytes through a tunnel: read it only to explain a failure
            failed = re.findall(r"Building upstream package (\S+) \(\w+\) failed", text)
            if st == "succeeded":   # the task is `exec bazel ...`: its exit status is Bazel's (a long log can be truncated, so it is not read for success)
                c.state = "built"
            elif re.search(r"cd: .*No such file or directory", text) and not failed:   # the tree vanished from that worker (a gc, a wipe): stop using it
                by_abi[c.abi] = [x for x in by_abi[c.abi] if x is not w]
                excluded[w["name"]] = "lost its tree during the run"
                log("%s lost its tree; not used again" % w["name"])
                c.state = "queued"
                queue.append(c)
            elif INFRA.search(text) and not failed and c.attempt <= retries:
                c.state = "queued"
                c.note = "infra: %s" % (INFRA.search(text).group(0))
                log("chunk %d/%s died of the infrastructure on %s (%s); retrying elsewhere" % (c.idx, c.abi, w["name"], c.note))
                queue.append(c)
            else:
                c.state, c.failed = "failed", failed or ["(see log)"]
                log("chunk %d/%s FAILED on %s: %s" % (c.idx, c.abi, w["name"], ", ".join(c.failed)[:120]))
        # place: the worker with the most room that is accepting; one that refuses is not asked again this round
        for c in list(queue):
            cands = []
            for w in by_abi.get(c.abi, []):
                r = cluster.room(w)
                if r is not None:
                    r = min(r, slots(w) - sum(1 for x in running if x.worker is w))   # this driver's own chunks on the worker: its memory is shared among them
                if r is None:
                    away[w["name"]] = clock()
                elif r > 0 and not (c.worker is w and c.attempt > 0 and len(by_abi[c.abi]) > 1):
                    cands.append((r, w))
            if not cands:
                continue
            cands.sort(key=lambda x: -x[0])
            w = cands[0][1]
            c.attempt += 1
            tid = cluster.submit(w, "%s-%s-%s-%d-a%d" % (label, c12, c.abi, c.idx, c.attempt), 28800, build_script(cfg, farm, w, c12, label, c.idx, c.abi, c.targets))
            if tid == "error":
                c.attempt -= 1
                c.state, c.failed = "failed", ["(farmd rejected the submission: %s)" % cluster.last_error[:80]]
                log("chunk %d/%s cannot be submitted: %s" % (c.idx, c.abi, cluster.last_error[:120]))
                queue.remove(c)
                continue
            if tid in (None, "refused"):
                c.attempt -= 1
                continue
            c.worker, c.tid, c.state = w, tid, "running"
            queue.remove(c)
            running.append(c)
        sleep(poll)
    run.excluded = excluded
    return chunks, away


def summarize(chunks, abis, targets):
    out = {}
    for abi in abis:
        cs = [c for c in chunks if c.abi == abi]
        out[abi] = {"chunks": len(cs), "built": sum(1 for c in cs if c.state == "built"), "failed": sorted({f for c in cs if c.state == "failed" for f in c.failed}),
                    "unfinished": sum(1 for c in cs if c.state in ("queued", "running")),
                    "targets_built": sum(len(c.targets) for c in cs if c.state == "built"), "targets": len(targets)}
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--config", required=True)
    ap.add_argument("--commit", required=True)
    ap.add_argument("--targets", required=True)
    ap.add_argument("--abis", default="amd64,aarch64")
    ap.add_argument("--chunk", type=int, default=100)
    ap.add_argument("--retries", type=int, default=2)
    ap.add_argument("--label", default="fo")
    ap.add_argument("--poll", type=int, default=15)
    ap.add_argument("--no-sync", action="store_true")
    ap.add_argument("--report")
    a = ap.parse_args(argv)
    farm = load_farm()
    cfg = farm.load_config(a.config)
    commit = farm.resolve_commit(a.commit)
    targets = [l.strip() for l in open(a.targets) if l.strip()]
    abis = a.abis.split(",")
    cluster = Cluster(cfg)
    if not a.no_sync:
        # only workers that answer: an absent worker does not hold the run up
        live = [w for w in cfg["workers"] if cluster.room(w) is not None]
        farm.prepare_shards(cfg, commit)
        res, err = farm.parallel(live, lambda w: farm.sync_one(cfg, w, commit))
        for n, e in err.items():
            print("%s: sync failed (%s); not used" % (n, str(e)[:100]), file=sys.stderr)
        cfg["workers"] = [w for w in live if w["name"] not in err]
    t0 = time.time()
    chunks, away = run(cfg, farm, commit, targets, abis, a.chunk, a.retries, a.label, cluster, poll=a.poll, log=lambda m: print(m, file=sys.stderr))
    summary = summarize(chunks, abis, targets)
    report = {"commit": commit, "seconds": int(time.time() - t0), "chunk": a.chunk, "summary": summary, "away": sorted(away),
              "excluded": getattr(run, "excluded", {}), "workers": [w["name"] for w in cfg["workers"]]}
    if a.report:
        Path(a.report).write_text(json.dumps(report, indent=1) + "\n")
    print(json.dumps(report, indent=1))
    ok = all(s["built"] == s["chunks"] and not s["unfinished"] for s in summary.values())
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
