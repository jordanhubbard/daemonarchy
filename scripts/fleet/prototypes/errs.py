#!/usr/bin/env python3
# PROTOTYPE of the farmctl 1:n submit/collect feature (docs/roadmap/farm-submission-collection.md): cut a target list into small chunks,
# queue them across the workers of each ABI (a worker that refuses or is away is skipped), then collect and tally the results.  Not the product.
import os
import json, subprocess, re, sys
S = os.environ.get("FARM_SCRATCH", ".") + "/"   # chunk files live here
FC = os.environ.get("FARMCTL", "farmctl")
chunks = json.load(open(S + "chunks-%s.json" % sys.argv[1]))
seen = {}
for c in chunks:
    if not c["id"]: continue
    r = subprocess.run([FC, "--endpoint", c["endpoint"], "--json", "task", "get", c["id"]], capture_output=True, text=True)
    try:
        if json.loads(r.stdout)["state"] != "failed": continue
    except ValueError:
        continue
    t = subprocess.run([FC, "--endpoint", c["endpoint"], "task", "logs", c["id"]], capture_output=True, text=True).stdout.split("\n")
    for i, l in enumerate(t):
        m = re.search(r"Building upstream package (\S+) \((\w+)\) failed", l)
        if not m: continue
        blk = []
        for x in t[i + 1:i + 70]:
            if re.match(r"^(ERROR: /|INFO: |\[\d+ / \d+\]|Analyzing)", x):
                if blk: break
                continue
            if x.strip() and not x.startswith("Use --sandbox"): blk.append(x)
        errs = [x for x in blk if re.search(r"error|Error|No rule|cannot|not found|No such|undefined|Permission|fatal|requirements|unbound", x)]
        seen.setdefault((c["abi"], m.group(1)), (c["worker"], (errs or blk)[:2]))
for k, (w, v) in sorted(seen.items()):
    print(k[0][:5], k[1], w, "|", " / ".join(x[:140] for x in v))
