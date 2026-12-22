#!/usr/bin/env python3
"""Write build/nix/world/comp_generated.bzl: a Nix component for every package that owns members of build/world_members.bzl
and has none in the hand-kept comp_*.bzl lists (MONO-001: every converted component gets a Nix package).

The install layout comes from the rule kind of the member, found with `bazel query --output=label_kind`, so a new Bazel
component needs no hand-written entry: a kernel module goes to boot/modules, a kernel to boot/kernel, a program to usr/bin,
a shared object to usr/lib. Packages that need man pages, links or renames keep a hand entry in the comp_*.bzl list of their
area, which takes precedence (this script skips them). The `dir` of an entry is the package path (package path/target for a data_install target, whose tree is installed whole).

usage: gen_nix_components.py [--check] [--bazel 'bazel ...'] [--query-arg ARG ...]
  --check   write nothing; exit 1 when comp_generated.bzl differs from what would be written.
Language: a thin Python script like gen_world_members.py (build-time tooling); a Lua or C++ rewrite is pending the operator's scope answer.
"""
import argparse
import glob
import os
import re
import shlex
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "build/nix/world/comp_generated.bzl")
HEADER = '''"""Install layouts derived from the rule kind of the members of a package by build/nix/gen_nix_components.py; do not edit.
A package with a hand-kept entry in another comp_*.bzl is not repeated here."""

COMPONENTS = [
'''
DEST = {  # data_install is handled in render()
    "kmod_rule": "boot/modules:555", "kernel_build": "boot/kernel:555", "kernel_link": "boot/kernel:555", "cc_binary": "usr/bin:555"}


def members():
    with open(os.path.join(ROOT, "build/world_members.bzl"), encoding="utf-8") as f:
        return sorted(set(re.findall(r'^\s*"(//[^"]+)"', f.read(), re.M)))


def hand_dirs():
    """Package paths that have a hand-kept component, as `dir` strings (legacy source dirs are translated through check_nix)."""
    sys.path.insert(0, os.path.join(ROOT, "build/nix"))
    import check_nix
    mp = check_nix.taxonomy(ROOT)
    src = check_nix.source_dirs(ROOT)
    have = set()
    for p in glob.glob(os.path.join(ROOT, "build/nix/world/comp_*.bzl")):
        if p == OUT:
            continue
        with open(p, encoding="utf-8") as f:
            have |= set(re.findall(r'^\s*"dir": "([^"]*)"', f.read(), re.M))
    return {pkg for pkg, old in src.items() if old in have or pkg in have} | {d for d in have if "/" in d}


def kinds(bazel, extra, labels):
    out = {}
    for i in range(0, len(labels), 400):
        cmd = bazel + ["query", "--keep_going", "--noshow_progress", "--output=label_kind"] + extra + ["set(%s)" % " ".join('"%s"' % l for l in labels[i:i + 400])]
        p = subprocess.run(cmd, cwd=ROOT, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        if p.returncode not in (0, 3):
            sys.stderr.write(p.stderr)
            raise SystemExit("bazel query failed (%d)" % p.returncode)
        for line in p.stdout.splitlines():
            m = re.match(r"(\S+) rule (//\S+)$", line)
            if m:
                out[m.group(2)] = m.group(1)
    return out


def dest(label, kind):
    d = DEST.get(kind)
    if d is None:
        return None
    if kind == "cc_binary" and ".so" in label.split(":")[1]:
        return "usr/lib:444"
    return d


def render(labels, kind_of, have):
    by_pkg = {}
    out, skipped = [], []
    for l in labels:
        if kind_of.get(l) == "data_install":
            # a data package (share/, etc/): the DESTDIR tree its rule lays out, one component per target
            pkg, name = l[2:].split(":")
            out.append('    {\n        "dir": "%s/%s",\n        "tests_tree": "%s",\n        "tests_dir": ".",\n    },\n' % (pkg, name, l))
        elif kind_of.get(l) in ("kernel_build", "kernel_link"):
            # kernel_link's output is a directory (kernel, kernel.debug, kernel.full): stage it as a tree into boot/kernel
            pkg, name = l[2:].split(":")
            out.append('    {\n        "dir": "%s/%s",\n        "tests_tree": "%s",\n        "tests_dir": "boot/kernel",\n    },\n' % (pkg, name, l))
        else:
            by_pkg.setdefault(l[2:].split(":")[0], []).append(l)
    for pkg in sorted(by_pkg):
        if pkg in have:
            continue
        files = {}
        for l in sorted(by_pkg[pkg]):
            d = dest(l, kind_of.get(l, ""))
            if d is None:
                skipped.append(l)
            else:
                files[l] = d
        if files:
            body = "".join('            "%s": "%s",\n' % (k, v) for k, v in sorted(files.items()))
            out.append('    {\n        "dir": "%s",\n        "files": {\n%s        },\n    },\n' % (pkg, body))
    return HEADER + "".join(out) + "]\n", skipped


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--bazel", default=os.environ.get("BAZEL", "bazel"))
    ap.add_argument("--query-arg", action="append", default=[])
    a = ap.parse_args(argv)
    labels = members()
    text, skipped = render(labels, kinds(shlex.split(a.bazel), a.query_arg, labels), hand_dirs())
    for l in skipped:
        print("no layout for the kind of %s: add a hand entry" % l, file=sys.stderr)
    if a.check:
        have = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if have != text:
            print("comp_generated.bzl is out of date: run build/nix/gen_nix_components.py")
            return 1
        return 0
    with open(OUT, "w", encoding="utf-8") as f:
        f.write(text)
    print("comp_generated.bzl: %d components" % text.count('"dir"'))
    return 0


if __name__ == "__main__":
    sys.exit(main())
