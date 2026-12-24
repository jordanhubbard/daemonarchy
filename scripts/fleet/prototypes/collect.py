#!/usr/bin/env python3
# PROTOTYPE of the farmctl 1:n submit/collect feature (docs/roadmap/farm-submission-collection.md): cut a target list into small chunks,
# queue them across the workers of each ABI (a worker that refuses or is away is skipped), then collect and tally the results.  Not the product.
import os
import json, subprocess, sys, re, collections
S = os.environ.get("FARM_SCRATCH", ".") + "/"   # chunk files live here
FC = os.environ.get("FARMCTL", "farmctl")
chunks = json.load(open(S + "chunks-%s.json" % sys.argv[1]))
states = collections.Counter(); fails = {}
for c in chunks:
    if not c["id"]:
        states["unsubmitted"] += 1; continue
    r = subprocess.run([FC, "--endpoint", c["endpoint"], "--json", "task", "get", c["id"]], capture_output=True, text=True)
    try:
        d = json.loads(r.stdout)
    except Exception:
        states["unreachable"] += 1; continue
    st = d["state"]; states[st] += 1
    c["state"] = st
    if st in ("failed",) and len(sys.argv) > 2:
        lg = subprocess.run([FC, "--endpoint", c["endpoint"], "task", "logs", c["id"]], capture_output=True, text=True).stdout
        for m in re.finditer(r"Building upstream package (\S+) \((\w+)\) failed", lg):
            fails.setdefault((c["abi"], m.group(1)), c["worker"])
        for m in re.finditer(r"ERROR: .*?(//\S+): (.*)", lg):
            fails.setdefault((c["abi"], m.group(1)), c["worker"] + ": " + m.group(2)[:100])
print(dict(states))
for k, v in sorted(fails.items()): print("FAIL", k, v)
