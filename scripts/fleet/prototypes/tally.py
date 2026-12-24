#!/usr/bin/env python3
# PROTOTYPE of the farmctl 1:n submit/collect feature (docs/roadmap/farm-submission-collection.md): cut a target list into small chunks,
# queue them across the workers of each ABI (a worker that refuses or is away is skipped), then collect and tally the results.  Not the product.
import os
import json, subprocess, re, sys, collections
S = os.environ.get("FARM_SCRATCH", ".") + "/"   # chunk files live here
FC = os.environ.get("FARMCTL", "farmctl")
tot = collections.defaultdict(lambda: [0, 0]); pending = 0
bad = collections.defaultdict(set)
seen_keys = {}
for name in sys.argv[1:]:
    for c in json.load(open(S + "chunks-%s.json" % name)):
        if not c["id"]:
            continue
        r = subprocess.run([FC, "--endpoint", c["endpoint"], "--json", "task", "get", c["id"]], capture_output=True, text=True)
        try:
            st = json.loads(r.stdout)["state"]
        except ValueError:
            continue
        if st in ("running", "queued"):
            pending += 1; continue
        lg = subprocess.run([FC, "--endpoint", c["endpoint"], "task", "logs", c["id"]], capture_output=True, text=True).stdout
        n = len(c["targets"])
        m = re.search(r"Build succeeded for only (\d+) of (\d+) top-level targets", lg)
        ok = int(m.group(1)) if m else (n if "Build completed successfully" in lg else 0)
        key = (c["abi"], tuple(c["targets"]))
        # a later (resubmitted) result for the same chunk wins
        seen_keys[key] = (ok, n, c["abi"])
        for mm in re.finditer(r"Building upstream package (\S+) \((\w+)\) failed", lg):
            bad[c["abi"]].add(mm.group(1))
for (abi, _), (ok, n, a) in seen_keys.items():
    tot[a][0] += ok; tot[a][1] += n
print("pending chunks:", pending)
for a, (ok, n) in tot.items(): print(a, "built", ok, "of", n)
for a, v in bad.items(): print(a, "failing packages:", sorted(v))
