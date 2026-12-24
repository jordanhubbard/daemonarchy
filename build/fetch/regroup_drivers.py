#!/usr/bin/env python3
"""Regroup pkgs/drivers/<module> by device class (MONO-001; docs/roadmap/monorepo-taxonomy.md, "Drivers by device class").

    regroup_drivers.py --moves OUT      write the move map for rename_taxonomy.py --map OUT (current = today's path, new = the class path)
    regroup_drivers.py --record         after the rename, make taxonomy-map.tsv say where each module now lives

The classification is build/fetch/driver-classes.tsv.  Hardware goes to pkgs/drivers-<class>/<name> (a hyphenated category, as the ports
tree does with x11-fonts and net-mgmt, so every component stays pkgs/<category>/<name>); a module with no hardware goes to the existing
category of what it provides.  Standard library only.
"""
import argparse
import csv
import os
import sys

COLS = ["current", "new", "category", "kind", "origin", "rationale"]


def classes(root):
    out = []
    with open(os.path.join(root, "build/fetch/driver-classes.tsv"), encoding="utf-8") as f:
        for line in f:
            if line.startswith("#") or not line.strip() or line.startswith("name\t"):
                continue
            n, new, cat, why = line.rstrip("\n").split("\t")
            out.append((n, new, cat, why))
    return out


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--moves")
    g.add_argument("--record", action="store_true")
    a = ap.parse_args(argv)
    cl = classes(a.root)
    if a.moves:
        seen = set()
        with open(a.moves, "w", encoding="utf-8", newline="") as f:
            w = csv.writer(f, delimiter="\t", lineterminator="\n")
            w.writerow(COLS)
            for n, new, cat, why in cl:
                dst = "pkgs/%s/%s" % (cat, new)
                if dst in seen:
                    sys.exit("duplicate destination " + dst)
                seen.add(dst)
                if os.path.exists(os.path.join(a.root, dst)):
                    sys.exit("destination exists: " + dst)
                w.writerow(["pkgs/drivers/" + n, dst, cat, "base", "", why])
        print("%d moves" % len(cl))
        return 0
    path = os.path.join(a.root, "build/fetch/taxonomy-map.tsv")
    with open(path, encoding="utf-8") as f:
        rows = list(csv.DictReader(f, delimiter="\t"))
    by = {"pkgs/drivers/" + n: (n, new, cat, why) for n, new, cat, why in cl}
    n = 0
    have = {r["new"] for r in rows}
    for name, new, cat, why in cl:          # modules imported outside the map get their row now: pkgs/drivers/NAME -> the class path
        if "pkgs/drivers/" + name not in have and not any(r["new"] == "pkgs/%s/%s" % (cat, new) for r in rows):
            rows.append({"current": "pkgs/drivers/" + name, "new": "pkgs/%s/%s" % (cat, new), "category": cat, "kind": "base", "origin": "",
                         "rationale": "%s (regrouped from pkgs/drivers/%s, 2026-12-23)" % (why, name)})
            n += 1
    for r in rows:
        if r["new"] in by:
            name, new, cat, why = by[r["new"]]
            r["new"], r["category"] = "pkgs/%s/%s" % (cat, new), cat
            r["rationale"] = "%s (regrouped from pkgs/drivers/%s, 2026-12-23)" % (why, name)
            n += 1
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(COLS)
        for r in rows:
            w.writerow([r[c] for c in COLS])
    print("%d rows recorded" % n)
    return 0


if __name__ == "__main__":
    sys.exit(main())
