#!/usr/bin/env python3
"""Regenerate testdata/inst: small signed DIST-001 sets for apply_test (variants: good, an unsigned set, an untrusted or unsigned path,
an unsigned development set, no kernel, an extra package, an extra package signed by an untrusted key). Test tooling only: it uses the Python
reference packer and the throwaway test key of tests/installer-apply.py (public by design; it signs nothing real).

    python3 -I pkgs/sysutils/daemonarchy-install/cc/testdata/gen_install_fixture.py        (from the repository root)
"""
import hashlib, importlib.util, json, os, shutil, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", "..", ".."))
spec = importlib.util.spec_from_file_location("apply_test", os.path.join(ROOT, "tests", "installer-apply.py"))
t = importlib.util.module_from_spec(spec)
sys.argv = [sys.argv[0]]
spec.loader.exec_module(t)
OUT = os.path.join(HERE, "inst")


def blob(tag, n):
    out, i = b"", 0
    while len(out) < n:
        out += hashlib.sha256(("%s%d" % (tag, i)).encode()).digest()
        i += 1
    return out[:n]


def mf(name="desktop", **kw):
    d = {"format": "daemonarchy-manifest/1", "name": name, "version": "1.7.0", "title": name.title(), "description": "The %s system." % name,
         "arches": ["amd64", "aarch64"], "installer": {"min_disk_gib": 16, "min_ram_mib": 2048}, "roots": [{"ref": "world:members"}]}
    d.update(kw)
    return d


def digest_of(data):
    body = {k: v for k, v in data.items() if k != "signatures"}
    return hashlib.sha256(json.dumps(body, sort_keys=True, separators=(",", ":"), ensure_ascii=False).encode()).hexdigest()


def signed(data, seed=t.SEED, key="rel-1"):
    d = dict(data)
    d["signatures"] = [t.sigtext(key, seed, ("daemonarchy-dist-manifest/1 %s" % digest_of(d)).encode())]
    return d


def build(tmp, name, with_kernel=True, extra=None, **kw):
    base = os.path.join(tmp, name)
    store = os.path.join(base, "src-store")
    os.makedirs(store)
    kb, fb, cb = t.h32("a") + "-kernel-1", t.h32("b") + "-foo-1", t.h32("c") + "-etc-1"
    paths = []
    if extra is None:
        t.write_pkg(store, fb, ["f 0555 4755 usr/bin/foo", "s usr/bin/foo-link foo", "h usr/bin/foo2 usr/bin/foo"],
                    {"usr/bin/foo": (0o555, b"#!/bin/sh\necho foo\n" * 200)})
        t.write_pkg(store, cb, ["f 0444 0600 etc/secret"], {"etc/secret": (0o444, blob("secret", 30000))})
        paths = [fb, cb]
        if with_kernel:
            t.write_pkg(store, kb, ["f 0555 0555 boot/kernel/kernel", "f 0444 0444 boot/kernel/zfs.ko", "f 0444 0444 boot/kernel/opensolaris.ko"],
                        {"boot/kernel/kernel": (0o555, blob("kernel", 50000)), "boot/kernel/zfs.ko": (0o444, blob("zfs", 7000)),
                         "boot/kernel/opensolaris.ko": (0o444, blob("sol", 4000))})
            paths.append(kb)
    else:
        eb = t.h32("d") + "-extra-1" if extra == "extra" else t.h32("f") + "-evil-1"
        t.write_pkg(store, eb, ["f 0555 0555 usr/bin/" + extra], {"usr/bin/" + extra: (0o555, b"#!/bin/sh\necho %s\n" % extra.encode())})
        paths = [eb]
    out, digest = t.pack_set(base, store, paths, **kw)
    sm = json.load(open(os.path.join(out, "sets", digest + ".json")))
    nar = sum(json.load(open(os.path.join(out, "paths", d + ".json")))["narSize"] for d in sm["paths"])
    d = os.path.join(OUT, name)
    shutil.copytree(out, os.path.join(d, "dist"))
    open(os.path.join(d, "DIGEST"), "w").write(digest)
    json.dump({"digest": digest, "name": "base", "version": "1.7.0", "paths": len(sm["paths"]), "nar_bytes": nar, "arch": "amd64", "abi": t.ABI,
               "signature": "unsigned-dev" if kw.get("sign_set") is False and kw.get("sign_paths") is False else "verified"}, open(os.path.join(d, "info.json"), "w"), sort_keys=True)


shutil.rmtree(OUT, ignore_errors=True)
os.makedirs(OUT)
tmp = tempfile.mkdtemp()
try:
    build(tmp, "good")
    build(tmp, "unsigned-set", sign_set=False)
    build(tmp, "untrusted-paths", signer="rel-2")
    build(tmp, "unsigned-paths", sign_paths=False)
    build(tmp, "dev", sign_set=False, sign_paths=False)
    build(tmp, "nokernel", with_kernel=False)
    build(tmp, "extra", extra="extra")
    build(tmp, "evil", extra="evil", signer="other-1")
    m = mf()
    md = digest_of(m)
    bind = {"manifest": {"name": "desktop", "version": "1.7.0", "digest": md}}
    build(tmp, "man-bound", meta=bind)
    build(tmp, "man-other", meta={"manifest": {"name": "desktop", "version": "1.7.0", "digest": "ee" * 32}})
    build(tmp, "man-dev", sign_set=False, sign_paths=False, meta=bind)
    mdir = os.path.join(OUT, "man")
    os.makedirs(mdir)
    other = bytes([9]) * 32
    tampered = signed(m)
    tampered["title"] = "changed"
    docs = {"desktop.json": m, "desktop.signed.json": signed(m), "desktop.otherkey.json": signed(m, other, "other"), "desktop.badsig.json": signed(m, other, "rel-1"),
            "desktop.tampered.json": tampered, "evil.json": mf("desktop", title="Evil")}
    for fn, doc in docs.items():
        open(os.path.join(mdir, fn), "w").write(json.dumps(doc))
    open(os.path.join(mdir, "DIGEST"), "w").write(md)
    open(os.path.join(mdir, "EVIL_DIGEST"), "w").write(digest_of(docs["evil.json"]))
    open(os.path.join(OUT, "KEY"), "w").write(t.keytext("rel-1") + "\n")
finally:
    for r, ds, fs in os.walk(tmp):
        for n in ds:
            os.chmod(os.path.join(r, n), 0o755)
    shutil.rmtree(tmp, ignore_errors=True)
