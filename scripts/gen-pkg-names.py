#!/usr/bin/env python3
"""Write the name map of the 1.7 `pkg` shim from the packages themselves.

    gen-pkg-names.py --src DIR --ports DIR > pkg-names.tsv

DIR for --src is a checkout of daemonarchy-src (the `dir = "bin/ls"` entries of nix/comp_*.bzl, one Nix
package each, attribute and name as nix/components.bzl derives them). DIR for --ports is a checkout of
daemonarchy-ports (the origins of bazel/ports.list; portname and PORTVERSION from the origin's BUILD.bazel).
Each row is name, Nix attribute, package name, version, separated by tabs, and `pkg` resolves a name to the
row's attribute. A package is reachable by its full name (bin-ls, devel/libffi, bin/ls) and by its short name
(ls, libffi) when no other package claims it; a port wins a short name over a src component.
"""
import argparse
import glob
import os
import re
import sys


def components(src):
    for f in sorted(glob.glob(os.path.join(src, "nix", "comp_*.bzl"))):
        for d in re.findall(r'^\s*"dir":\s*"([^"]+)"', open(f, encoding="utf-8").read(), re.M):
            yield d


def ports(root):
    for line in open(os.path.join(root, "bazel", "ports.list"), encoding="utf-8"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        origin = line.split()[0]
        name, version = origin.rsplit("/", 1)[1], ""
        try:
            text = open(os.path.join(root, origin, "BUILD.bazel"), encoding="utf-8").read()
            name = (re.search(r'portname\s*=\s*"([^"]+)"', text) or [None, name])[1]
            version = (re.search(r'"PORTVERSION":\s*"([^"]+)"', text) or [None, ""])[1]
        except OSError:
            pass
        yield origin, name, version


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--src")
    ap.add_argument("--ports")
    a = ap.parse_args()
    rows, taken = [], set()

    def add(name, attr, pname, version):
        if name not in taken:
            taken.add(name)
            rows.append((name, attr, pname, version))

    pk = list(ports(a.ports)) if a.ports else []
    cs = list(components(a.src)) if a.src else []
    for origin, name, version in pk:
        add(origin, origin.replace("/", "_"), name, version)
    for d in cs:
        add(d.replace("/", "-"), d.replace("/", "_"), d.replace("/", "-"), "0")
        add(d, d.replace("/", "_"), d.replace("/", "-"), "0")
    for origin, name, version in pk:
        add(name, origin.replace("/", "_"), name, version)
    for d in cs:
        add(d.rsplit("/", 1)[1], d.replace("/", "_"), d.replace("/", "-"), "0")
    for r in sorted(rows):
        print("\t".join(r))


if __name__ == "__main__":
    sys.exit(main())
