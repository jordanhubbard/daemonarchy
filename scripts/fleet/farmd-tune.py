#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Change keys of a worker's farmd config in place and restart it, keeping everything else (mesh, checkpoint sink, limits).

    farmd-tune.py [--max-running N | --per-cpu K] [--metrics cpu,mem,disk,io] [--start-settle S] [--backlog-ratio R] [--mesh-src-dir DIR] NODE -- SSH-COMMAND...

--per-cpu K sets max_running to K times the CPUs the worker has, which is the over-commit: more tasks than CPUs may be admitted, and the
metrics (the node's own CPU, memory, disk and disk I/O pressure) decide when starting stops.  A running task survives the restart
(shutdown_tasks=keep re-adopts it).  The restart is the one farmd-deploy.py uses (rc.d service when installed, else daemon(8)).
"""
import argparse
import importlib.util
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import fleetlib  # noqa: E402

spec = importlib.util.spec_from_file_location("farmd_deploy", os.path.join(HERE, "farmd-deploy.py"))
deploy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(deploy)

EDIT = r'''
import json, os
p = os.path.expanduser("~/farmd/etc/farmd.json")
d = json.load(open(p))
patch = json.loads(%(patch)r)
for k, v in patch.items():
    t = d
    *path, leaf = k.split(".")        # "mesh.src_dir" sets d["mesh"]["src_dir"]
    for part in path:
        t = t.setdefault(part, {})
    t[leaf] = v
tmp = p + ".new"
json.dump(d, open(tmp, "w"), indent=2)
os.rename(tmp, p)
print(patch)
'''


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--max-running", type=int)
    ap.add_argument("--per-cpu", type=float)
    ap.add_argument("--metrics")
    ap.add_argument("--start-settle", type=float)
    ap.add_argument("--backlog-ratio", type=float)
    ap.add_argument("--mesh-src-dir", help="the worker's source shard cache; the mesh announces its shards and serves them (mesh.src_dir)")
    ap.add_argument("--no-restart", action="store_true")
    ap.add_argument("node")
    ap.add_argument("ssh", nargs=argparse.REMAINDER)
    a = ap.parse_args(argv)
    prefix = fleetlib.after_dashdash(a.ssh)
    patch = {}
    if a.per_cpu:
        r = fleetlib.ssh(prefix, "getconf NPROCESSORS_ONLN 2>/dev/null || sysctl -n hw.ncpu")
        patch["max_running"] = max(1, int(float(fleetlib.out(r).strip().split()[-1]) * a.per_cpu))
    if a.max_running:
        patch["max_running"] = a.max_running
    if a.metrics:
        patch["metrics"] = a.metrics.split(",")
    if a.start_settle is not None:
        patch["start_settle"] = a.start_settle
    if a.backlog_ratio is not None:
        patch["backlog_ratio"] = a.backlog_ratio
    if a.mesh_src_dir:
        patch["mesh.src_dir"] = a.mesh_src_dir
    if not patch:
        sys.exit("nothing to change")
    r = fleetlib.ssh(prefix, "python3 -c %s" % __import__("shlex").quote(EDIT % {"patch": json.dumps(patch)}))
    fleetlib.must(r, "editing the config")
    sys.stdout.write(a.node + ": " + fleetlib.out(r))
    if a.no_restart:
        return 0
    if fleetlib.ssh(prefix, deploy.RC_ACTIVE).returncode == 0:
        r = fleetlib.ssh(prefix, deploy.RC_RESTART)
    else:
        r = fleetlib.ssh(prefix, deploy.STOP_OLD + deploy.DAEMON_START)
    sys.stdout.write(fleetlib.out(r))
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
