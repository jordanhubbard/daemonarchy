#!/usr/bin/env python3
"""The 1.7 cut-over removal of 1.6-only trees (MONO-001; docs/roadmap/toplevel-audit.md).

    retire_cutover.py --check    list the retire paths and every tracked file outside the retire set that still names one
    retire_cutover.py --apply    git rm the retire paths (refuses while --check finds a blocking reference)

Run --check any time to see what the cut-over still needs; --apply belongs in the one change that goes to release/1.7.x.
A reference in docs/, verification/, the provenance records or CHANGELOG is history, not a blocker.  Standard library only.
"""
import argparse
import os
import re
import subprocess
import sys

HISTORY = ("docs/", "verification/", "build/fetch/provenance/", "CHANGELOG.md", "ROADMAP.md", "build/cutover/", "pkgs/INDEX")


def load(root):
    rows = []
    with open(os.path.join(root, "build/cutover/retire-at-cutover.tsv"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or not line.strip() or line.startswith("path\t"):
                continue
            p, action, why = line.rstrip("\n").split("\t")
            rows.append((p, action, why))
    return rows


def reviewed(root):
    """(file, path) pairs a person looked at and found to be the same word, not the same tree (build/cutover/reviewed.tsv)."""
    out = set()
    fn = os.path.join(root, "build/cutover/reviewed.tsv")
    if os.path.exists(fn):
        with open(fn, encoding="utf-8") as f:
            for line in f:
                if line.startswith("#") or not line.strip() or line.startswith("file\t"):
                    continue
                parts = line.rstrip("\n").split("\t")
                out.add((parts[0], parts[1]))
    return out


def git(root, *args):
    return subprocess.run(["git", "-C", root] + list(args), capture_output=True, text=True, check=True).stdout


def blockers(root, dirs, files, inside):
    """file -> retire paths it names, from one pass of git grep (not the retired files, not history).
    A tree is named as a path (dir/..., ./dir/... or the label //dir:...); a single file by its full path."""
    parts = []
    if dirs:
        parts.append("(%s)[/:]" % "|".join(re.escape(p) for p in sorted(dirs, key=len, reverse=True)))
    if files:
        parts.append("(%s)([^A-Za-z0-9_.+-]|$)" % "|".join(re.escape(p) for p in sorted(files, key=len, reverse=True)))
    # preceded by nothing path-like, or by a shell variable ($here/overlay/..., "${ROOT}"/keys/...)
    pat = r"(^|[^A-Za-z0-9_./+-]|\$\{?[A-Za-z_][A-Za-z0-9_]*\}?\"?/)(\./|//)?(%s)" % "|".join(parts)
    excl = [":!" + h for h in HISTORY] + [":!third_party"]
    r = subprocess.run(["git", "-C", root, "grep", "-I", "-o", "--null", "-E", "-e", pat, "--", "."] + excl, capture_output=True, text=True)
    out = {}
    for line in r.stdout.split("\n"):
        if "\0" not in line:
            continue
        f, rest = line.split("\0", 1)
        if f in inside:
            continue
        if f.startswith("pkgs/") and not f.endswith(("BUILD.bazel", ".bzl", "SOURCE.json")):
            continue    # imported third-party source: "keys/" or "native/" there is somebody else's directory
        for p in list(dirs) + list(files):
            if p in rest:
                out.setdefault(f, set()).add(p)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--check", action="store_true")
    g.add_argument("--apply", action="store_true")
    a = ap.parse_args(argv)
    rows = load(a.root)
    retire = [p for p, act, _ in rows if act == "retire"]
    hold = [p for p, act, _ in rows if act == "hold"]
    inside, missing = set(), []
    for p in retire:
        t = [x for x in git(a.root, "ls-files", "--", p).split("\n") if x]
        if not t:
            missing.append(p)
        inside.update(t)
    live = [p for p in retire if p not in missing]
    is_dir = {p: any(x != p for x in inside if x == p or x.startswith(p + "/")) for p in live}
    b = blockers(a.root, [p for p in live if is_dir[p]], [p for p in live if not is_dir[p]], inside) if live else {}
    print("retire: %d paths, %d tracked files; hold: %s" % (len(live), len(inside), ", ".join(hold) or "none"))
    if missing:
        print("not tracked (already gone or misspelt): %s" % ", ".join(missing))
    ok = reviewed(a.root)
    for f in list(b):
        b[f] = {p for p in b[f] if (f, p) not in ok and (f, "*") not in ok and not ((f, "tests/") in ok and p.startswith("tests/"))}
        if not b[f]:
            del b[f]
    for f in sorted(b):
        names = sorted(b[f])
        print("BLOCKER %s  names: %s" % (f, ", ".join(names[:4]) + (" ..." if len(names) > 4 else "")))
    print("%d blocking files" % len(b))
    if a.check:
        return 1 if b or missing else 0
    if b or missing:
        print("refusing to apply: fix the blockers first", file=sys.stderr)
        return 1
    subprocess.run(["git", "-C", a.root, "rm", "-q", "-r", "--"] + live, check=True)
    print("removed %d tracked files" % len(inside))
    return 0


if __name__ == "__main__":
    sys.exit(main())
