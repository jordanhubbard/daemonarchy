#!/usr/bin/env python3
"""go_modcache.py GO_SUM OUTDIR: fetch every module of a go.sum into a file:// GOPROXY layout, verifying each against go.sum's own h1: hashes.

OUTDIR/<escaped module>/@v/<version>.mod (always), .zip (when go.sum has a tree hash for the module) and .info.  A module whose downloaded
go.mod or zip does not match its go.sum h1 hash is a hard error, so the build needs no network and takes nothing unpinned (build/fetch/source_ref.bzl,
the go_modcache key of SOURCE.json).  Standard library only.
"""
import base64, concurrent.futures, hashlib, io, json, os, re, sys, urllib.request, zipfile

PROXY = "https://proxy.golang.org"


def escape(p):
    return re.sub(r"[A-Z]", lambda m: "!" + m.group(0).lower(), p)


def h1(lines):
    s = "".join("%s  %s\n" % (hashlib.sha256(d).hexdigest(), n) for n, d in sorted(lines))
    return "h1:" + base64.b64encode(hashlib.sha256(s.encode()).digest()).decode()


def get(url):
    for attempt in range(4):
        try:
            with urllib.request.urlopen(url, timeout=120) as r:
                return r.read()
        except Exception:
            if attempt == 3:
                raise


def fetch(mod, ver, want_mod, want_zip, out):
    d = os.path.join(out, escape(mod), "@v")
    os.makedirs(d, exist_ok=True)
    base = "%s/%s/@v/%s" % (PROXY, escape(mod), escape(ver))
    m = get(base + ".mod")
    if h1([("go.mod", m)]) != want_mod:
        raise SystemExit("go.mod hash mismatch for %s %s" % (mod, ver))
    open(os.path.join(d, ver + ".mod"), "wb").write(m)
    open(os.path.join(d, ver + ".info"), "w").write(json.dumps({"Version": ver, "Time": "2000-01-01T00:00:00Z"}))
    if want_zip:
        z = get(base + ".zip")
        zf = zipfile.ZipFile(io.BytesIO(z))
        if h1([(n, zf.read(n)) for n in zf.namelist() if not n.endswith("/")]) != want_zip:
            raise SystemExit("zip hash mismatch for %s %s" % (mod, ver))
        open(os.path.join(d, ver + ".zip"), "wb").write(z)


def main():
    gosum, out = sys.argv[1], sys.argv[2]
    mods = {}
    for line in open(gosum):
        f = line.split()
        if len(f) != 3:
            continue
        mod, ver, h = f
        if ver.endswith("/go.mod"):
            mods.setdefault((mod, ver[:-7]), {})["mod"] = h
        else:
            mods.setdefault((mod, ver), {})["zip"] = h
    with concurrent.futures.ThreadPoolExecutor(16) as ex:
        futs = [ex.submit(fetch, m, v, h.get("mod"), h.get("zip"), out) for (m, v), h in mods.items() if "mod" in h]
        # a module with only a tree hash and no go.mod line cannot be resolved offline; none is expected
        for (m, v), h in mods.items():
            if "mod" not in h:
                raise SystemExit("go.sum has no go.mod hash for %s %s" % (m, v))
        for f in futs:
            f.result()


main()
