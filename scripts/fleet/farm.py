#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Build farm driver: static partitioning of the monorepo targets over workers sharing a Bazel cache.

This is not remote execution. Each worker builds and tests its own share with its own Bazel server, and uploads
unsigned results to the shared, unauthenticated, dev-only cache. Hosts, jump hosts, users and key paths come from an
untracked local config (see fleet/farm.example.json); nothing about them is stored in the repository.

  farm.py CONFIG sync    COMMIT              git archive of COMMIT to every worker
  farm.py CONFIG targets COMMIT              print the sorted target list per ABI
  farm.py CONFIG plan    COMMIT              print each worker's share
  farm.py CONFIG run     COMMIT [--mode fill|topup|proof] [--worker NAME] [--report FILE] [--farmd-only]
  farm.py CONFIG stop    COMMIT              bazel shutdown on every worker

fill:  all workers at once, each with its share, fresh output root, uploads results, ignores cached results.
topup: like fill but reads the cache too, so it builds and uploads only what is missing.
proof: one worker (--worker), the whole list for its ABI, fresh output root, no uploads; every action should be a hit.
"""
import argparse, json, os, re, shlex, subprocess, sys, threading, time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
PATH_TAIL = "/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"


def _load_srcsync():
    import importlib.util
    spec = importlib.util.spec_from_file_location("srcsync", Path(__file__).resolve().parent / "srcsync.py")
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


def load_config(path):
    cfg = json.loads(Path(path).read_text())
    seen = set()
    for w in cfg["workers"]:
        for key in ("name", "abi", "ssh"):
            if key not in w:
                raise SystemExit("worker lacks %r: %r" % (key, w))
        if w["abi"] not in ("amd64", "aarch64"):
            raise SystemExit("unknown abi %r" % w["abi"])
        if w["name"] in seen:
            raise SystemExit("duplicate worker %r" % w["name"])
        seen.add(w["name"])
    return cfg


def profile():
    return json.loads((ROOT / "fleet/config.json").read_text())


def rsh(worker, script, check=True, stdin=None, timeout=None):
    """Run a shell script on a worker over its ssh command; returns CompletedProcess."""
    cmd = list(worker["ssh"]) + ["sh -c " + shlex.quote(script)]
    r = subprocess.run(cmd, stdin=stdin, capture_output=True, text=True, timeout=timeout)
    if check and r.returncode != 0:
        raise RuntimeError("%s: exit %d: %s" % (worker["name"], r.returncode, r.stderr.strip()[-400:]))
    return r


def dirs(cfg, worker, commit):
    base = worker.get("workdir", cfg.get("workdir", "~/bz/farm"))
    out = worker.get("out_root", cfg.get("out_root", "~/bz/farm-out"))
    home = lambda p: "$HOME" + p[1:] if p.startswith("~") else p  # sh does not expand a tilde after "="
    return "%s/%s" % (home(base), commit[:12]), home(out)


def resolve_commit(ref):
    return subprocess.run(["git", "-C", str(ROOT), "rev-parse", ref + "^{commit}"],
                          capture_output=True, text=True, check=True).stdout.strip()


def local_commit(ref):
    r = subprocess.run(["git", "-C", str(ROOT), "rev-parse", "--verify", "-q", ref + "^{commit}"], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def changed_files(a, b):
    r = subprocess.run(["git", "-C", str(ROOT), "diff", "--name-only", "--no-renames", a, b], capture_output=True, text=True)
    return len(r.stdout.split("\n")) if r.returncode == 0 else 1 << 30


def pick_base(have, commit, limit=6):
    """The tree already on the worker that differs least from `commit` (by changed files): [(dir name, full commit)] -> full commit or "".
    Trees are named by the first 12 characters of their commit, newest first."""
    best, best_n = "", 1 << 30
    for name in have[:limit]:
        full = local_commit(name)
        if not full or full == commit:
            continue
        n = changed_files(full, commit)
        if n < best_n:
            best, best_n = full, n
    return best


def sync_shards(cfg, worker, commit, tree, base_dir):
    """Take the shards of the manifest the worker lacks (from its own cache, peers, then the object store) and assemble the tree there; the worker
    needs python3 and nothing else (srcsync.py is copied to it)."""
    ss = cfg["_srcsync"]
    code = (Path(__file__).resolve().parent / "srcsync.py").read_bytes()
    cmd = list(worker["ssh"]) + ["sh -c " + shlex.quote("mkdir -p $HOME/bz && cat > $HOME/bz/srcsync.py.new && mv $HOME/bz/srcsync.py.new $HOME/bz/srcsync.py")]
    r = subprocess.run(cmd, input=code, capture_output=True)
    if r.returncode != 0:
        raise RuntimeError("copying srcsync.py: " + r.stderr.decode(errors="replace")[-200:])
    peers = [u for u in cfg.get("srcsync_peers", []) if u != worker.get("peer_url")]
    manifest = ss.with_urls(cfg["_manifest"], cfg["_store"], peers, endpoint=worker.get("store_endpoint"))
    # make room first: a tree is several gigabytes and a worker's disk is finite (keep the two newest, one of which is the base)
    rsh(worker, "python3 $HOME/bz/srcsync.py gc --farm-dir %s --cache $HOME/bz/shards --keep 2" % base_dir, check=False)
    have = rsh(worker, "cd %s 2>/dev/null && for d in $(ls -1t); do [ -f $d/.shards.json ] && echo $d; done" % base_dir, check=False).stdout.split()
    base = pick_base(have, commit)
    # farmds that know which mesh members hold which shards: the worker's own (worker "mesh"), then any listed for the farm ("srcsync_mesh")
    mesh = [u for u in [worker.get("mesh")] + list(cfg.get("srcsync_mesh", [])) if u]
    script = "python3 $HOME/bz/srcsync.py fetch --dest %s --cache $HOME/bz/shards%s%s" % (
        tree, (" --base %s/%s" % (base_dir, base[:12])) if base else "", "".join(" --mesh " + shlex.quote(u) for u in mesh))
    cmd = list(worker["ssh"]) + ["sh -c " + shlex.quote(script)]
    r = subprocess.run(cmd, input=json.dumps(manifest).encode(), capture_output=True)
    if r.returncode != 0:
        raise RuntimeError(r.stderr.decode(errors="replace")[-300:])
    try:
        st = json.loads(r.stdout.decode().strip().splitlines()[-1])
    except (ValueError, IndexError):
        st = {}
    return "shards (%s)" % ", ".join("%s %s" % (k, v) for k, v in st.items())


def prepare_shards(cfg, commit):
    """Publish the commit as shards when an object store is configured (srcsync: keys in ~/.config/farmd/farm-src-*-key, or cfg["srcsync"]), so that
    workers take it from the store and from each other instead of from this host over ssh.  Without a store the sync falls back to diffs and archives."""
    conf = cfg.get("srcsync", {})
    if conf is False:
        return
    ss = _load_srcsync()
    ak = os.path.expanduser(conf.get("access_key_file", "~/.config/farmd/farm-src-access-key"))
    sk = os.path.expanduser(conf.get("secret_key_file", "~/.config/farmd/farm-src-secret-key"))
    if not (os.path.exists(ak) and os.path.exists(sk)):
        return
    try:
        store = ss.S3Store(conf.get("endpoint", "http://10.11.100.4:9100"), conf.get("bucket", "farm-src"), ak, sk)
        t0 = time.time()
        manifest = ss.publish(str(ROOT), commit, store)
        print("published %d shards of %s in %.0f s" % (len(manifest["shards"]), commit[:12], time.time() - t0), file=sys.stderr)
    except Exception as e:
        print("shard publish failed (%s); using diffs and archives" % str(e)[:200], file=sys.stderr)
        return
    cfg["_srcsync"], cfg["_store"], cfg["_manifest"] = ss, store, manifest
    cfg["srcsync_peers"] = list(conf.get("peers", [w["peer_url"] for w in cfg["workers"] if w.get("peer_url")]))
    cfg["srcsync_mesh"] = list(conf.get("mesh", []))


def sync_one(cfg, worker, commit):
    """Put the tree of `commit` on the worker.  The first time it is a full git archive over ssh; after that a copy of the closest tree the
    worker already has plus the diff between the two commits (a few files, not the whole multi-gigabyte tree).  Falls back to the full
    archive if the diff cannot be applied."""
    tree, _ = dirs(cfg, worker, commit)
    if rsh(worker, 'test -f %s/.synced' % tree, check=False).returncode == 0:
        return "present"
    base_dir = tree.rsplit("/", 1)[0]
    if cfg.get("_manifest"):
        try:
            return sync_shards(cfg, worker, commit, tree, base_dir)
        except Exception as e:   # the shard path is an accelerator, never a single point of failure
            print("%s: shard sync failed (%s); falling back" % (worker["name"], str(e)[-200:]), file=sys.stderr)
    listing = rsh(worker, 'cd %s 2>/dev/null && for d in $(ls -1t); do [ -f $d/.synced ] && echo $d; done' % base_dir, check=False).stdout.split()
    base = pick_base(listing, commit) if cfg.get("incremental_sync", True) else ""
    if base:
        diff = subprocess.run(["git", "-C", str(ROOT), "diff", "--binary", "--full-index", "--no-renames", base, commit], capture_output=True)
        t, bd = tree, "%s/%s" % (base_dir, base[:12])
        script = ("set -e; rm -rf %(t)s.partial; mkdir -p %(t)s.partial; cp -R %(b)s/. %(t)s.partial/; rm -f %(t)s.partial/.synced; "
                  "cd %(t)s.partial && git apply --whitespace=nowarn --binary - && cd .. && rm -rf %(t)s && mv %(t)s.partial %(t)s && touch %(t)s/.synced") % {"t": t, "b": bd}
        cmd = list(worker["ssh"]) + ["sh -c " + shlex.quote(script)]
        r = subprocess.run(cmd, input=diff.stdout, capture_output=True)
        if r.returncode == 0:
            return "incremental from %s (%d bytes of diff)" % (base[:12], len(diff.stdout))
        print("%s: incremental sync from %s failed (%s); sending the whole tree" % (worker["name"], base[:12], r.stderr.decode(errors="replace").strip()[-200:]), file=sys.stderr)
        rsh(worker, "rm -rf %s.partial" % tree, check=False)
    rsh(worker, "mkdir -p %s" % tree)
    arc = subprocess.Popen(["git", "-C", str(ROOT), "archive", commit], stdout=subprocess.PIPE)
    cmd = list(worker["ssh"]) + ["sh -c " + shlex.quote("tar -x -C %s && touch %s/.synced" % (tree, tree))]
    r = subprocess.run(cmd, stdin=arc.stdout, capture_output=True, text=True)
    arc.stdout.close()
    if arc.wait() != 0 or r.returncode != 0:
        raise RuntimeError("%s: sync failed: %s" % (worker["name"], r.stderr.strip()[-400:]))
    return "synced"


class WorkerLost(Exception):
    """A worker stopped answering for longer than the grace period while its share was running."""


def parallel(workers, fn):
    results, errors = {}, {}

    def go(w):
        try:
            results[w["name"]] = fn(w)
        except Exception as e:  # report every worker, not just the first failure
            errors[w["name"]] = str(e)
    threads = [threading.Thread(target=go, args=(w,)) for w in workers]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    return results, errors


def bazel_prefix(cfg, worker, commit, root):
    return "cd %s && " % dirs(cfg, worker, commit)[0] + "bazel --output_user_root=%s" % root


def query_targets(cfg, worker, commit):
    """Sorted target labels for this worker's ABI: //:world members plus tests, minus excluded tests."""
    prof = profile()
    excluded = set(prof["bazel"]["excluded_tests"])
    out = dirs(cfg, worker, commit)[1]
    root = "%s/query-%s" % (out, int(time.time()))
    q = "labels(members, //:world) + kind(test, //tests:all)"
    script = "%s query --config=%s --keep_going --output=label '%s' 2>/dev/null; bazel --output_user_root=%s shutdown >/dev/null 2>&1; true" % (
        bazel_prefix(cfg, worker, commit, root), prof["bazel"]["config"], q, root)
    r = rsh(worker, script)
    labels = sorted({l.strip() for l in r.stdout.splitlines() if l.startswith("//")} - excluded)
    if not labels:
        raise RuntimeError("%s: bazel query returned no targets: %s" % (worker["name"], r.stderr[-300:]))
    return labels


def target_cost(label, costs):
    """Relative cost of a target: the largest cost whose key is a substring of the label, else 1."""
    return max([c for k, c in costs.items() if k in label] or [1])


def partition(targets, workers, costs=None):
    """Deterministic weighted greedy: costliest first onto the worker with the least load per CPU.

    With no costs every target costs 1 and this is a weighted round robin. Same input, same shares."""
    costs = costs or {}
    ws = sorted(workers, key=lambda w: w["name"])
    weight = {w["name"]: max(1, int(w.get("cpus", 1))) for w in ws}
    load = {w["name"]: 0 for w in ws}
    shares = {w["name"]: [] for w in ws}
    for t in sorted(sorted(targets), key=lambda t: -target_cost(t, costs)):
        c = target_cost(t, costs)
        pick = min(ws, key=lambda w: ((load[w["name"]] + c) / weight[w["name"]], w["name"]))
        load[pick["name"]] += c
        shares[pick["name"]].append(t)
    return {k: sorted(v) for k, v in shares.items()}


def abi_targets(cfg, commit, by_abi_workers):
    return {abi: query_targets(cfg, ws[0], commit) for abi, ws in by_abi_workers.items()}


def group(workers):
    g = {}
    for w in workers:
        g.setdefault(w["abi"], []).append(w)
    return g


STAT = {
    "processes": re.compile(r"INFO: (\d+) processes?: ([^\n]*)"),
    "elapsed": re.compile(r"Elapsed time: ([\d.]+)s"),
    "executed": re.compile(r"Executed (\d+) out of (\d+) tests?: (\d+) tests? pass"),
}


def parse_log(text):
    """Pull action counts, cache hits and test results out of a Bazel log."""
    res = {"actions": 0, "remote_cache_hit": 0, "local_actions": 0}
    m = STAT["processes"].search(text)
    if m:
        res["actions"] = int(m.group(1))
        for count, kind in re.findall(r"(\d+) ([a-z][\w -]*?)(?:,|\.?$)", m.group(2)):
            if kind.strip() == "remote cache hit":
                res["remote_cache_hit"] = int(count)
            else:
                res["local_actions"] += int(count)
    m = STAT["elapsed"].search(text)
    res["bazel_elapsed_s"] = float(m.group(1)) if m else None
    m = STAT["executed"].search(text)
    if m:
        res["tests_executed"], res["tests_total"], res["tests_pass"] = (int(x) for x in m.groups())
    res["tests_cached_hits"] = len(re.findall(r"\(cached\)", text))
    res["failed"] = sorted(set(re.findall(r"^(//\S+)\s+.*FAILED", text, re.M)))
    res["hit_rate"] = round(res["remote_cache_hit"] / res["actions"], 4) if res["actions"] else None
    return res


def bazel_jobs(worker, prof):
    """Parallel Bazel actions for a worker: the CPU-based default, capped by memory.  A C++ compile or a test link takes a gigabyte or more, and the
    kernel kills the largest process (the Bazel server) when the host runs out of swap: msibsd (31 GiB) lost its server at 20 jobs, a 11 GiB VM at 6.
    `mem_gib` is the worker's RAM; `gib_per_job` (default 2) is what one action may need."""
    jobs = worker.get("jobs", prof["bazel"]["jobs"])
    if worker.get("mem_gib"):
        jobs = min(jobs, max(1, int(worker["mem_gib"] / worker.get("gib_per_job", 2))))
    return jobs


def run_script(cfg, worker, commit, run_id, targets, mode):
    prof = profile()
    tree, out = dirs(cfg, worker, commit)
    rundir = "%s/%s" % (out, run_id)
    cache = worker.get("cache_url", cfg["cache_url"])
    # --config=freebsd-<abi> names the worker's CPU in the execution platform, which keeps amd64 and aarch64 results apart in the shared
    # remote cache (build/platforms/BUILD.bazel); without it the two architectures share entries and a build links the other one's libraries.
    flags = ["--config=%s-%s" % (prof["bazel"]["config"], worker["abi"]), "--remote_cache=" + cache, "--remote_timeout=60s", "--keep_going", "--skip_incompatible_explicit_targets",
             "--jobs=%d" % bazel_jobs(worker, prof), "--local_resources=memory=HOST_RAM*.7", "--curses=no", "--color=no", "--noshow_progress",
             "--test_env=PATH=$HOME/bz/bin:" + PATH_TAIL, "--target_pattern_file=%s/targets.txt" % rundir]
    if mode == "fill":
        flags += ["--remote_upload_local_results", "--noremote_accept_cached"]
    elif mode == "topup":
        flags += ["--remote_upload_local_results", "--remote_accept_cached"]
    else:
        flags += ["--noremote_upload_local_results", "--remote_accept_cached"]
    flags += worker.get("bazel_flags", [])
    return rundir, """#!/bin/sh
cd %s || exit 97
start=$(date +%%s)
bazel --output_user_root=%s/root test %s >%s/bazel.log 2>&1
echo $? >%s/exit
echo $(( $(date +%%s) - start )) >%s/seconds
bazel --output_user_root=%s/root shutdown >/dev/null 2>&1
touch %s/done
""" % (tree, rundir, " ".join(flags), rundir, rundir, rundir, rundir, rundir)


def submit_farmd(cfg, worker, rundir, run_id):
    """Run run.sh through the worker's farmd (queued with back-pressure, cancellable) when the worker has a "farmd"
    endpoint (e.g. http://127.0.0.1:17391 through an ssh tunnel). Returns the farmd task id, or None to fall back to the ssh
    path: no endpoint, farmd unreachable (farmctl exit 4) or refusing work (exit 3). run.sh always ends by touching "done"
    unless it is killed, which the caller notices by asking farmd about the task."""
    endpoint = worker.get("farmd")
    if not endpoint:
        return None
    # No --wait: a blocking connection to farmd would drop when farmd restarts (an update, a rolling restart), and the driver would
    # read that as "farmd unavailable" while the task, re-adopted by the new farmd, goes on. The caller polls run.sh's "done" file, so
    # nothing here needs to outlive a restart. The key makes a repeated submit of the same run on the same worker the same task.
    # --wall asks for the longest run the node allows: a share is a whole build, and the default four hours killed a kernel and LLVM build.
    cmd = [cfg.get("farmctl", "farmctl"), "--endpoint", endpoint, "task", "submit", "--label", "farm.run=" + run_id,
           "--key", "farm-%s-%s" % (run_id, worker["name"]), "--wall", str(cfg.get("wall_seconds", 28800)),
           "sh", "cd %s && exec sh run.sh" % rundir]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode in (3, 4):
        print("%s: farmd unavailable (exit %d), using ssh" % (worker["name"], r.returncode), file=sys.stderr)
        return None
    ids = r.stdout.strip().splitlines()
    return ids[-1].strip() if ids else None


def farmd_task_state(cfg, worker, task_id):
    """(state, error) of a farmd task, or (None, "") when farmd cannot be asked right now."""
    r = subprocess.run([cfg.get("farmctl", "farmctl"), "--endpoint", worker["farmd"], "--json", "task", "get", task_id], capture_output=True, text=True)
    try:
        d = json.loads(r.stdout)
        return d.get("state"), d.get("error") or ""
    except ValueError:
        return None, ""


def run_one(cfg, worker, commit, run_id, targets, mode, poll):
    rundir, script = run_script(cfg, worker, commit, run_id, targets, mode)
    rsh(worker, "mkdir -p %s" % rundir)
    for name, body in (("targets.txt", "\n".join(targets) + "\n"), ("run.sh", script)):
        cmd = list(worker["ssh"]) + ["sh -c " + shlex.quote("cat > %s/%s" % (rundir, name))]
        subprocess.run(cmd, input=body, text=True, check=True, capture_output=True)
    task_id = submit_farmd(cfg, worker, rundir, run_id)
    if not task_id:
        if cfg.get("farmd_only"):
            raise RuntimeError("%s: farmd did not take the run and --farmd-only forbids the ssh path" % worker["name"])
        # shell expands $HOME inside run.sh's flags; nohup detaches the build from this ssh session
        rsh(worker, "cd %s && nohup sh run.sh >/dev/null 2>&1 </dev/null & echo started" % rundir)
    lost_after = cfg.get("lost_after", 300)
    down_since = None
    ended_without_done = 0
    killed = ""
    while True:
        try:
            rc = rsh(worker, "test -f %s/done" % rundir, check=False, timeout=90).returncode
        except subprocess.TimeoutExpired:
            rc = 255
        if rc == 0:
            break
        if rc == 255:  # ssh could not reach the worker (a worker that is up answers 0 or 1)
            down_since = down_since or time.time()
            if time.time() - down_since > lost_after:
                raise WorkerLost("lost: %s unreachable for %d s" % (worker["name"], lost_after))
        else:
            down_since = None
            if task_id:   # run.sh writes "done" last unless it is killed: farmd's wall limit, a cancel, an OOM
                st, err = farmd_task_state(cfg, worker, task_id)
                if st in ("failed", "cancelled", "succeeded"):
                    ended_without_done += 1
                    if ended_without_done >= 2:   # two polls, so a "done" written just now is not missed
                        killed = "farmd task %s %s without finishing run.sh: %s" % (task_id, st, err or "no reason given")
                        break
                else:
                    ended_without_done = 0
        time.sleep(poll)
    f = lambda n: rsh(worker, "cat %s/%s" % (rundir, n), check=False).stdout
    log = rsh(worker, "cat %s/bazel.log" % rundir, check=False, timeout=300).stdout
    res = parse_log(log)
    res.update(name=worker["name"], abi=worker["abi"], targets=len(targets), mode=mode,
               seconds=int(f("seconds").strip() or 0), exit_code=int(f("exit").strip() or -1),
               passed=int(f("exit").strip() or -1) == 0, log=rundir + "/bazel.log")
    if killed:
        res["killed"] = killed
        res["passed"] = False
    return res


class Failover:
    """Hands the share of a worker that was declared lost to a healthy worker of the same ABI the moment it is declared lost
    (not when the run ends). The share is a target list and the results go to the shared cache, so any worker of the ABI can
    build it; the heir runs it as a new farmd task under a distinct run id (so a distinct rundir and idempotency key).
    Heirs are chosen round robin among workers of the ABI that have not been lost."""

    def __init__(self, cfg, workers, commit, run_id, shares, mode, poll):
        self.cfg, self.workers, self.commit, self.run_id = cfg, workers, commit, run_id
        self.shares, self.mode, self.poll = shares, mode, poll
        self.lost, self.moved, self.turn = set(), {}, {}
        self.lock = threading.Lock()

    def heir(self, worker):
        with self.lock:
            self.lost.add(worker["name"])
            ok = sorted(w["name"] for w in self.workers if w["abi"] == worker["abi"] and w["name"] not in self.lost)
            if not ok:
                return None
            n = self.turn.get(worker["abi"], 0)
            self.turn[worker["abi"]] = n + 1
            name = ok[n % len(ok)]
            self.moved[worker["name"]] = name
            return next(w for w in self.workers if w["name"] == name)

    def run(self, worker):
        try:
            return run_one(self.cfg, worker, self.commit, self.run_id, self.shares[worker["name"]], self.mode, self.poll)
        except WorkerLost as e:
            heir = self.heir(worker)
            if heir is None:
                raise
            print("%s; its share goes to %s now" % (e, heir["name"]), file=sys.stderr)
            r = run_one(self.cfg, heir, self.commit, "%s-%s" % (self.run_id, worker["name"]), self.shares[worker["name"]], self.mode, self.poll)
            r["name"] = "%s (for %s)" % (heir["name"], worker["name"])
            return r


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("config")
    ap.add_argument("command", choices=["sync", "targets", "plan", "run", "stop"])
    ap.add_argument("commit")
    ap.add_argument("--mode", choices=["fill", "topup", "proof"], default="fill")
    ap.add_argument("--worker", action="append", help="restrict to these workers (required once for proof)")
    ap.add_argument("--report", help="write the JSON report here")
    ap.add_argument("--costs", help="JSON {label substring: relative cost}; default fleet/farm.costs.json")
    ap.add_argument("--poll", type=int, default=30)
    ap.add_argument("--farmd-only", action="store_true", help="never fall back to the ssh path: a worker whose farmd is unreachable or full fails the run")
    a = ap.parse_args(argv)
    cfg = load_config(a.config)
    if getattr(a, "farmd_only", False):
        cfg["farmd_only"] = True
    commit = resolve_commit(a.commit)
    workers = [w for w in cfg["workers"] if not a.worker or w["name"] in a.worker]
    if not workers:
        raise SystemExit("no matching workers")
    if a.command == "sync":
        prepare_shards(cfg, commit)
        res, err = parallel(workers, lambda w: sync_one(cfg, w, commit))
        print(json.dumps({"commit": commit, "results": res, "errors": err}, indent=1))
        return 1 if err else 0
    if a.command == "stop":
        def stop(w):
            return rsh(w, "for d in %s/*/root; do bazel --output_user_root=$d shutdown >/dev/null 2>&1; done; true" % dirs(cfg, w, commit)[1]).returncode
        res, err = parallel(workers, stop)
        print(json.dumps({"results": res, "errors": err}))
        return 1 if err else 0
    prepare_shards(cfg, commit)
    res, err = parallel(workers, lambda w: sync_one(cfg, w, commit))  # a no-op when the tree is already there
    if err:
        workers = [w for w in workers if w["name"] not in err]  # an unreachable worker sits this run out; the rest carry its share
        if not workers:
            raise SystemExit("sync failed everywhere: %s" % json.dumps(err))
        print("left out (sync failed): %s" % json.dumps(err), file=sys.stderr)
    by_abi = group(workers)
    lists = abi_targets(cfg, commit, by_abi)
    if a.command == "targets":
        print(json.dumps(lists, indent=1))
        return 0
    cpath = Path(a.costs) if a.costs else ROOT / "fleet/farm.costs.json"
    costs = json.loads(cpath.read_text()) if cpath.exists() else {}
    if a.mode == "proof" or (a.mode == "topup" and len(workers) == 1):
        if len(workers) != 1:
            raise SystemExit("proof mode needs exactly one --worker")
        shares = {workers[0]["name"]: lists[workers[0]["abi"]]}
    else:
        shares = {}
        for abi, ws in by_abi.items():
            shares.update(partition(lists[abi], ws, costs))
    if a.command == "plan":
        print(json.dumps({k: {"count": len(v), "first": v[:3]} for k, v in shares.items()}, indent=1))
        return 0
    run_id = time.strftime("%Y%m%d-%H%M%S")
    t0 = time.time()
    fo = Failover(cfg, workers, commit, run_id, shares, a.mode, a.poll)
    res, err = parallel(workers, fo.run)
    report = {"commit": commit, "mode": a.mode, "run_id": run_id, "wall_seconds": int(time.time() - t0),
              "workers": [res[k] for k in sorted(res)], "errors": err, "reassigned": fo.moved,
              "all_passed": not err and all(r["passed"] for r in res.values())}
    text = json.dumps(report, indent=1)
    if a.report:
        Path(a.report).write_text(text + "\n")
    print(text)
    return 0 if report["all_passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
