#!/usr/bin/env python3
# PROTOTYPE of the farmctl 1:n submit/collect feature (docs/roadmap/farm-submission-collection.md): cut a target list into small chunks,
# queue them across the workers of each ABI (a worker that refuses or is away is skipped), then collect and tally the results.  Not the product.
import os
"""Cut a target list into small chunks and queue them across every worker of each ABI (farmd queues what does not fit)."""
import json, subprocess, sys
S = os.environ.get("FARM_SCRATCH", ".") + "/"   # chunk files live here
FC = os.environ.get("FARMCTL", "farmctl")
targets = [l.strip() for l in open(sys.argv[1]) if l.strip()]
c12 = sys.argv[2]; label = sys.argv[3]; chunk = int(sys.argv[4]) if len(sys.argv) > 4 else 8
allowed = set(sys.argv[5].split(",")) if len(sys.argv) > 5 else None
cfg = json.load(open(os.environ.get("FARM_TUNNELS", "farm-tunnels.json")))
by_abi = {}
for w in cfg["workers"]:
    if allowed and w["name"] not in allowed:
        continue
    st = subprocess.run([FC, "--endpoint", w["farmd"], "status"], capture_output=True, text=True)
    if st.returncode != 0:
        print("skipping", w["name"], "(unreachable)"); continue
    by_abi.setdefault(w["abi"], []).append(w)
chunks = [targets[i:i + chunk] for i in range(0, len(targets), chunk)]
out = []
for abi, ws in by_abi.items():
    for i, ch in enumerate(chunks):
        w = ws[i % len(ws)]
        key = "%s-%s-%s-%d" % (label, c12, abi, i)
        root = "$HOME/bz/farm-out/%s%d" % (label, i)
        cmd = [FC, "--endpoint", w["farmd"], "task", "submit", "--label", "nix=" + label, "--key", key, "--wall", "28800", "sh",
               "cd $HOME/bz/farm/%s && export PATH=$HOME/bz/bin:$PATH && exec bazel --output_user_root=%s build --config=freebsd-%s --keep_going "
               "--remote_cache=%s --remote_upload_local_results %s" % (c12, root, abi, w.get("cache_url", cfg.get("cache_url", "http://10.11.100.4:9200")), " ".join(ch))]
        r = subprocess.run(cmd, capture_output=True, text=True)
        tid = r.stdout.strip().splitlines()[-1] if r.stdout.strip() else ""
        out.append({"abi": abi, "worker": w["name"], "endpoint": w["farmd"], "id": tid, "targets": ch, "err": r.stderr.strip()[:120]})
        print(abi, w["name"], tid or r.stderr.strip()[:100])
json.dump(out, open(S + "chunks-%s.json" % label, "w"), indent=1)
