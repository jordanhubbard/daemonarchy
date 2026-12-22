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


def build(tmp, name, pkgs):
    """pkgs: [(store name, install-manifest lines, {rel: (mode, bytes)}, [(link rel, target)])]. Packs one signed set; returns (dist dir, digest)."""
    base = os.path.join(tmp, name)
    store = os.path.join(base, "src-store")
    os.makedirs(store)
    names = []
    for pname, manifest, files, links in pkgs:
        t.write_pkg(store, pname, manifest, files)
        for rel, target in links:
            os.symlink(target, os.path.join(store, pname, rel))
        names.append(pname)
    return t.pack_set(base, store, names)


tmp = tempfile.mkdtemp()
try:
    foo, etc, lib = t.h32("b") + "-foo-1", t.h32("c") + "-etc-1", t.h32("d") + "-libextra-1"
    app1, app2, bootp = t.h32("f") + "-app-1", t.h32("g") + "-app-2", t.h32("h") + "-bootpkg-1"
    foo_pkg = (foo, ["f 0555 4755 usr/bin/foo", "s usr/bin/foo-link foo", "h usr/bin/foo2 usr/bin/foo", "d 0700 var/foo"],
               {"usr/bin/foo": (0o555, b"#!/bin/sh\necho foo\n" * 4000)}, [])
    etc_pkg = (etc, ["f 0444 0600 etc/secret"], {"etc/secret": (0o444, blob("secret", 300000))}, [])
    lib_pkg = (lib, [], {"lib/libextra.so": (0o555, blob("lib", 700000)), "share/doc/README": (0o444, b"readme\n")},
               [("lib/libextra.so.1", "libextra.so")])
    sets = {
        "SET": [foo_pkg, etc_pkg, lib_pkg],                                    # the system
        "SET2": [(app1, ["f 0555 0555 usr/bin/app", "f 0444 0644 usr/share/app/data"],
                  {"usr/bin/app": (0o555, b"#!/bin/sh\necho app one\n"), "usr/share/app/data": (0o444, b"one\n")}, []), lib_pkg],
        "SET3": [(app2, ["f 0555 0555 usr/bin/app", "f 0444 0644 usr/share/app/data2"],
                  {"usr/bin/app": (0o555, b"#!/bin/sh\necho app two\n"), "usr/share/app/data2": (0o444, b"two\n")}, []), lib_pkg],
        "SET4": [(bootp, ["f 0555 0555 boot/kernel/extra.ko"], {"boot/kernel/extra.ko": (0o555, b"ko")}, [])],
        "SET5": [(t.h32("i") + "-clash-1", ["f 0555 0555 usr/bin/foo"], {"usr/bin/foo": (0o555, b"clash")}, [])],   # takes a file the system owns
    }
    dest = os.path.join(HERE, "dist")
    shutil.rmtree(dest, ignore_errors=True)
    for name, pkgs in sets.items():
        out, digest = build(tmp, name, pkgs)
        shutil.copytree(out, dest, dirs_exist_ok=True)
        with open(os.path.join(HERE, name), "w") as f:
            f.write(digest + "\n")
        print(name, digest)
    with open(os.path.join(HERE, "KEY"), "w") as f:
        f.write(t.keytext("rel-1") + "\n")
    with open(os.path.join(HERE, "BADKEY"), "w") as f:
        f.write(t.keytext("rel-1", b"\x02" * 32) + "\n")
finally:
    shutil.rmtree(tmp, ignore_errors=True)
