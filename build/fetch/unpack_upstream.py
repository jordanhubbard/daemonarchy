#!/usr/bin/env python3
"""Unpack an upstream tarball in tree, pre-patched, with provenance (MONO-001 super-source, monorepo-supersource-architecture.md 1a).

    unpack_upstream.py --dest pkgs/devel/toml11 --url URL --sha256 HEX [--strip-prefix DIR] [--patch FILE ...] [--patch-strip N]
                       [--version V] [--license L] [--origin O] [--no-src-dir]

Fetches URL, verifies SHA-256, unpacks it into DEST/src (first path component stripped), applies the patches in order (copied to
DEST/patches), removes patch(1) backups, and writes DEST/SOURCE.json (kind tarball + patches + result_digest of DEST/src, build/fetch/
tree_digest.py) and the provenance file build/fetch/provenance/upstream/<dest with / as _>.json.  Standard library only.
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tree_digest import tree_digest  # noqa: E402


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dest", required=True)
    ap.add_argument("--url", required=True)
    ap.add_argument("--sha256", required=True)
    ap.add_argument("--strip-prefix", default=None)
    ap.add_argument("--patch", action="append", default=[])
    ap.add_argument("--patch-strip", type=int, default=0)
    ap.add_argument("--version", default="")
    ap.add_argument("--license", default="")
    ap.add_argument("--origin", default="")
    a = ap.parse_args()
    src = os.path.join(a.dest, "src")
    if os.path.exists(src):
        sys.exit("%s exists" % src)
    with tempfile.NamedTemporaryFile(delete=False) as t:
        with urllib.request.urlopen(a.url) as r:
            shutil.copyfileobj(r, t)
    got = hashlib.sha256(open(t.name, "rb").read()).hexdigest()
    if got != a.sha256:
        sys.exit("sha256 %s != %s" % (got, a.sha256))
    tmp = tempfile.mkdtemp()
    with tarfile.open(t.name) as tf:
        tf.extractall(tmp, filter="data")
    os.unlink(t.name)
    top = a.strip_prefix if a.strip_prefix is not None else (os.listdir(tmp)[0] if len(os.listdir(tmp)) == 1 else "")
    shutil.move(os.path.join(tmp, top) if top else tmp, src)
    pdir = os.path.join(a.dest, "patches")
    names = []
    for p in a.patch:
        os.makedirs(pdir, exist_ok=True)
        shutil.copy(p, pdir)
        names.append("patches/" + os.path.basename(p))
        subprocess.run(["patch", "-s", "-p%d" % a.patch_strip, "-i", os.path.abspath(os.path.join(pdir, os.path.basename(p)))], cwd=src, check=True)
    for dp, _, fs in os.walk(src):
        for f in fs:
            if f.endswith(".orig"):
                os.unlink(os.path.join(dp, f))
    meta = {"kind": "tarball", "url": a.url, "sha256": a.sha256, "strip_prefix": top, "version": a.version, "license": a.license,
            "origin": a.origin, "vendored": "src", "patch_strip": a.patch_strip, "patches": names, "result_digest": tree_digest(src)}
    with open(os.path.join(a.dest, "SOURCE.json"), "w") as f:
        json.dump(meta, f, indent=1)
        f.write("\n")
    prov = os.path.join(os.path.dirname(os.path.abspath(__file__)), "provenance", "upstream", a.dest.replace("/", "_") + ".json")
    os.makedirs(os.path.dirname(prov), exist_ok=True)
    with open(prov, "w") as f:
        json.dump({"package": "//" + a.dest, **{k: meta[k] for k in ("url", "version", "license", "origin")}, "tarball_sha256": a.sha256,
                   "imported_patches": names, "result_digest": meta["result_digest"]}, f, indent=1)
        f.write("\n")
    print(a.dest, meta["result_digest"])


if __name__ == "__main__":
    main()
