#!/usr/bin/env python3
"""Regenerate testdata/dist (a small signed DIST-001 set) for the dnix tests. Builder/test tooling only: it uses the Python
reference packer and the throwaway test key of tests/installer-apply.py (public by design; it signs nothing real).

    python3 gen_fixture.py        (from the repository root)
"""
import hashlib
import importlib.util
import os
import shutil
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", "..", ".."))
spec = importlib.util.spec_from_file_location("apply_test", os.path.join(ROOT, "tests", "installer-apply.py"))
t = importlib.util.module_from_spec(spec)
sys.argv = [sys.argv[0]]
spec.loader.exec_module(t)


def blob(tag, n):
    out, i = b"", 0
    while len(out) < n:
        out += hashlib.sha256(("%s%d" % (tag, i)).encode()).digest()
        i += 1
    return out[:n]


tmp = tempfile.mkdtemp()
try:
    store = os.path.join(tmp, "store")
    os.makedirs(store)
    foo, etc, lib = t.h32("b") + "-foo-1", t.h32("c") + "-etc-1", t.h32("d") + "-libextra-1"
    t.write_pkg(store, foo, ["f 0555 4755 usr/bin/foo", "s usr/bin/foo-link foo", "h usr/bin/foo2 usr/bin/foo", "d 0700 var/foo"],
                {"usr/bin/foo": (0o555, b"#!/bin/sh\necho foo\n" * 4000)})
    t.write_pkg(store, etc, ["f 0444 0600 etc/secret"], {"etc/secret": (0o444, blob("secret", 300000))})
    t.write_pkg(store, lib, [], {"lib/libextra.so": (0o555, blob("lib", 700000)), "share/doc/README": (0o444, b"readme\n")})
    os.symlink("libextra.so", os.path.join(store, lib, "lib", "libextra.so.1"))
    out, digest = t.pack_set(tmp, store, [foo, etc, lib])
    dest = os.path.join(HERE, "dist")
    shutil.rmtree(dest, ignore_errors=True)
    shutil.copytree(out, dest)
    with open(os.path.join(HERE, "SET"), "w") as f:
        f.write(digest + "\n")
    with open(os.path.join(HERE, "KEY"), "w") as f:
        f.write(t.keytext("rel-1") + "\n")
    with open(os.path.join(HERE, "BADKEY"), "w") as f:
        f.write(t.keytext("rel-1", b"\x02" * 32) + "\n")
finally:
    shutil.rmtree(tmp, ignore_errors=True)
print("set", digest)
