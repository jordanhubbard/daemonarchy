#!/usr/bin/env python3
"""Every package that owns members of build/world_members.bzl must have a Nix component in build/nix/world/comp_*.bzl.

Prints the member packages without one and the counts; exit status 1 if any is missing. The `dir` of a component is the
identity it had in daemonarchy-src (pname bin-cat) and does not move with the layout, so a member package is looked up
under the directory it was imported from (build/fetch/provenance) and, when it has none, under its own path.
A component is added by writing an entry in the comp_*.bzl list of its area (nix/gen-components.py of daemonarchy-src drafted them).

usage: check_nix.py [ROOT]
"""
import glob
import os
import re
import sys


def taxonomy(root):
    """pre-rename component path -> its pkgs/<category>/<name> path (build/fetch/taxonomy-map.tsv), longest prefix first."""
    mp = {}
    path = os.path.join(root, "build/fetch/taxonomy-map.tsv")
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            next(f, None)
            for line in f:
                c = line.rstrip("\n").split("\t")
                if len(c) > 1 and c[1]:
                    mp[c[0]] = c[1]
    return mp


def renamed(pkg, mp):
    parts = pkg.split("/")
    for n in (3, 2, 1):
        if "/".join(parts[:n]) in mp:
            return "/".join([mp["/".join(parts[:n])]] + parts[n:])
    return pkg


def source_dirs(root):
    """current package dir -> the directory it came from, from the provenance of every import (which records the
    path before the taxonomy rename, so it is translated through the rename map)."""
    mp = taxonomy(root)
    out = {}
    for tsv in glob.glob(os.path.join(root, "build/fetch/provenance/*/*.tsv")):
        with open(tsv, encoding="utf-8") as f:
            for line in f:
                if line.startswith("#"):
                    continue
                cols = line.rstrip("\n").split("\t")
                if len(cols) >= 2 and os.path.basename(cols[0]) in ("BUILD.bazel", "BUILD"):
                    out[renamed(os.path.dirname(cols[0]), mp)] = os.path.dirname(cols[1])
    return out


def main(argv):
    root = argv[1] if len(argv) > 1 else "."
    with open(os.path.join(root, "build/world_members.bzl"), encoding="utf-8") as f:
        members = sorted(set(re.findall(r'^\s*"//([^:"]*):', f.read(), re.M)))
    comps = set()
    for p in glob.glob(os.path.join(root, "build/nix/world/comp_*.bzl")):
        with open(p, encoding="utf-8") as f:
            comps |= set(re.findall(r'^\s*"dir": "([^"]*)"', f.read(), re.M))
    src = source_dirs(root)
    def covered(m):
        # a component of the package, or of one of its targets (data packages: <package>/<target>)
        return src.get(m, m) in comps or m in comps or any(c.startswith(m + "/") for c in comps)

    missing = [m for m in members if not covered(m)]
    print("member directories: %d  with a Nix component: %d  components in all: %d" % (len(members), len(members) - len(missing), len(comps)))
    for m in missing:
        print(m)
    return 1 if missing else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
