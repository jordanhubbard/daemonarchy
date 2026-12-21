#!/usr/bin/env python3
"""Generate build/fetch/taxonomy-map.tsv: every monorepo component -> pkgs/<category>/<name> (MONO-001, docs/roadmap/monorepo-taxonomy.md).

    gentaxonomy.py [--root .] [--out build/fetch/taxonomy-map.tsv] [--check] [--list-unresolved]

Inputs (all in the repository):
  build/ports/ports_index.json, docs/roadmap/monorepo-supersource-manifest.tsv  port origins and their disposition
  build/fetch/freebsd-path-map.json                                              src origin of a current path (rationale column)
  build/fetch/taxonomy-base.tsv                                                  hand-written category assignments for base components
  the current tree (pkgs/<domain>/<name>, kernel/, drivers/, system/, apps/, third_party/)
Resolution order for a component: fixed roots, explicit base override, glob override, port origin category, domain default.
Pure function of its inputs, standard library only; the output is sorted so diffs are reviewable.
"""
import argparse
import csv
import fnmatch
import json
import os
import sys

COLS = ["current", "new", "category", "kind", "origin", "rationale"]
# Fixed assignments for the non-pkgs roots whose identity is not a ports origin.
# Categories the base adds to the FreeBSD ports set (justified in docs/roadmap/monorepo-taxonomy.md); every other category must be a ports category.
NEW_CATEGORIES = {"kernel", "drivers", "boot", "libc", "toolchain", "core"}
# The FreeBSD ports categories (ports-mgmt is dropped in 1.7: no pkg(8)); the real categories are the base set of the taxonomy.
PORTS_CATEGORIES = set("""accessibility arabic archivers astro audio benchmarks biology cad chinese comms converters databases deskutils devel
dns docs editors emulators filesystems finance french ftp games german graphics hebrew hungarian irc japanese java korean lang mail math
misc multimedia net net-im net-mgmt net-p2p news polish portuguese print russian science security shells sysutils textproc ukrainian
vietnamese www x11 x11-clocks x11-drivers x11-fm x11-fonts x11-servers x11-themes x11-toolkits x11-wm""".split())
PRUNED_PREFIXES = ("py-", "p5-", "rubygem-")


def load_overrides(path):
    """taxonomy-base.tsv lines: scope<TAB>category<TAB>names<TAB>rationale; scope is a pkgs domain, a root (kernel, drivers, system, apps,
    third_party), or '*'. names is space separated exact names or globs; 'default' as the only name sets the scope default; '->new' after a
    name (name->newname) renames."""
    exact, globs, defaults = {}, [], {}
    with open(path, encoding="utf-8") as f:
        for n, line in enumerate(f, 1):
            line = line.rstrip("\n")
            if not line.strip() or line.lstrip().startswith("#"):
                continue
            parts = line.split("\t")
            if len(parts) != 4:
                sys.exit("%s:%d: want 4 tab separated fields" % (path, n))
            scope, cat, names, why = parts
            for nm in names.split():
                if nm == "default":
                    defaults[scope] = (cat, why)
                    continue
                newname = None
                if "->" in nm:
                    nm, newname = nm.split("->", 1)
                if any(c in nm for c in "*?["):
                    globs.append((scope, nm, cat, why, newname))
                else:
                    if (scope, nm) in exact:
                        sys.exit("%s:%d: duplicate override %s %s" % (path, n, scope, nm))
                    exact[(scope, nm)] = (cat, why, newname)
    return exact, globs, defaults


def current_components(root):
    """(domain, name, current path) for every component directory in the tree."""
    out = []
    for dom in sorted(os.listdir(os.path.join(root, "pkgs"))):
        p = os.path.join(root, "pkgs", dom)
        if os.path.isdir(p):
            for n in sorted(os.listdir(p)):
                if os.path.isdir(os.path.join(p, n)):
                    out.append((dom, n, "pkgs/%s/%s" % (dom, n)))
    for top in ("kernel", "system", "apps", "third_party"):
        p = os.path.join(root, top)
        if os.path.isdir(p):
            for n in sorted(os.listdir(p)):
                if os.path.isdir(os.path.join(p, n)):
                    out.append((top, n, "%s/%s" % (top, n)))
    p = os.path.join(root, "drivers")
    if os.path.isdir(p):
        for g in sorted(os.listdir(p)):
            gp = os.path.join(p, g)
            if os.path.isdir(gp):
                for n in sorted(os.listdir(gp)):
                    if os.path.isdir(os.path.join(gp, n)):
                        out.append(("drivers", n, "drivers/%s/%s" % (g, n)))
    return out


def src_origins(pathmap):
    """to_prefix -> from_prefix for daemonarchy-src rules, to show the historical location in the rationale column."""
    out = {}
    for r in pathmap.get("prefix_rules", []):
        if r.get("from_repo") == "daemonarchy-src":
            out[r["to_prefix"].rstrip("/")] = r["from_prefix"].rstrip("/")
    return out


def build(root):
    exact, globs, defaults = load_overrides(os.path.join(root, "build/fetch/taxonomy-base.tsv"))
    manifest = {}
    with open(os.path.join(root, "docs/roadmap/monorepo-supersource-manifest.tsv"), encoding="utf-8") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            manifest[r["monorepo_pkg"]] = r
    with open(os.path.join(root, "build/fetch/freebsd-path-map.json"), encoding="utf-8") as f:
        srcfrom = src_origins(json.load(f))
    rows, unresolved = [], []
    cur = current_components(root)
    curset = {c for _, _, c in cur}

    def find_override(scope, name):
        if (scope, name) in exact:
            return exact[(scope, name)]
        if ("*", name) in exact:
            return exact[("*", name)]
        for s, g, cat, why, nn in globs:
            if s in (scope, "*") and fnmatch.fnmatchcase(name, g):
                return cat, why, nn
        return None

    for dom, name, path in cur:
        m = manifest.get(path)
        ov = find_override(dom, name)
        origin = m["origin"] if m else ""
        hist = srcfrom.get(path, "")
        if m and m["disposition"] == "prune_to_lockfile" and not ov:
            rows.append((path, "", "", "pruned", origin, "wrapper port pruned to a lockfile (monorepo-supersource-architecture.md)"))
            continue
        if ov:
            cat, why, nn = ov
            kind = "base" if not m else "port"
            rows.append((path, "pkgs/%s/%s" % (cat, nn or name), cat, kind, origin or ("src:" + hist if hist else ""), why))
        elif m:
            cat = origin.split("/")[0]
            rows.append((path, "pkgs/%s/%s" % (cat, name), cat, "port", origin, ""))
        elif name.startswith(PRUNED_PREFIXES):
            rows.append((path, "", "", "pruned", "", "language-module wrapper"))
        elif dom in defaults:
            cat, why = defaults[dom]
            rows.append((path, "pkgs/%s/%s" % (cat, name), cat, "base", "src:" + hist if hist else "", "DEFAULT " + why))
        else:
            unresolved.append(path)
    # ports not yet imported land directly in their ports category
    for path, m in sorted(manifest.items()):
        if path in curset or m["disposition"] == "prune_to_lockfile":
            continue
        cat, _, port = m["origin"].partition("/")
        rows.append((path, "pkgs/%s/%s" % (cat, os.path.basename(path)), cat, "port-pending", m["origin"], "not yet imported; lands in its ports category"))
    # domain-level files that other packages load
    for path, new, cat, why in FILES:
        if os.path.exists(os.path.join(root, path)):
            rows.append((path, new, cat, "file", "", why))
    # collisions: the base component keeps the name (source wins over ports); a port gets -<category>
    taken = {}
    order = {"base": 0, "file": 0, "port": 1, "port-pending": 2, "pruned": 3}
    final = []
    for r in sorted(rows, key=lambda r: (order[r[3]], r[0].startswith("third_party/"), r[0])):
        if r[1] and r[3] != "file":
            new = r[1]
            if new in taken:
                # the loser of a name collision is qualified; a duplicate component (same name in two old places) is a dedupe candidate
                if r[3] in ("port", "port-pending"):
                    new = "%s-%s" % (new, r[2])
                else:
                    first = r[0].split("/")
                    new = "%s-%s" % (new, "src" if first[0] == "third_party" else first[1] if first[0] == "pkgs" else first[0])
                if new in taken:
                    sys.exit("unresolvable collision %s %s" % (r[0], new))
                r = r[:1] + (new,) + r[2:5] + (("DUPLICATE of " + taken[r[1]] + " (dedupe candidate); " + r[5]).strip("; "),)
            taken[r[1]] = r[0]
        final.append(r)
    ports_cats = PORTS_CATEGORIES | {m["origin"].split("/")[0] for m in manifest.values()}
    for r in final:
        if r[3] != "pruned" and r[2] not in ports_cats | NEW_CATEGORIES:
            sys.exit("%s: category %r is neither a ports category nor in NEW_CATEGORIES" % (r[0], r[2]))
    return sorted(final), unresolved


# (current file, new file, category, rationale): domain level starlark and BUILD files other packages load.
FILES = [
    ("pkgs/storage/BUILD.bazel", "pkgs/filesystems/BUILD.bazel", "filesystems", "package for the filesystems category"),
    ("pkgs/storage/zfs.bzl", "pkgs/filesystems/zfs.bzl", "filesystems", "OpenZFS build macros move with the zfs components"),
]


def write(rows, out):
    with open(out, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(COLS)
        w.writerows(rows)


def applied(root, mapfile):
    """True when the tree already has the renamed layout (rename_taxonomy.py --apply ran): every component the committed map
    places exists at its new path and no old path that is not somebody's new path remains.  The map is then the record of the
    rename and cannot be regenerated: its scopes are the old domains."""
    with open(mapfile, encoding="utf-8") as f:
        rows = [r for r in csv.DictReader(f, delimiter="\t") if r["kind"] in ("base", "port")]
    news = {r["new"] for r in rows}
    return bool(rows) and all(os.path.isdir(os.path.join(root, n)) for n in news) and not any(
        r["current"] not in news and os.path.exists(os.path.join(root, r["current"])) for r in rows)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    ap.add_argument("--out", default=None)
    ap.add_argument("--check", action="store_true", help="fail if the committed map differs from the regenerated one")
    ap.add_argument("--list-unresolved", action="store_true")
    a = ap.parse_args(argv)
    out = a.out or os.path.join(a.root, "build/fetch/taxonomy-map.tsv")
    if os.path.exists(out) and applied(a.root, out):
        if a.check:
            print("tree already renamed: taxonomy-map.tsv is the record of the rename (old path -> new path), not regenerated", file=sys.stderr)
            return 0
        print("tree already renamed: refusing to regenerate the record of the rename", file=sys.stderr)
        return 1
    rows, unresolved = build(a.root)
    if unresolved:
        print("unresolved (%d):" % len(unresolved), file=sys.stderr)
        print(" ".join(sorted(unresolved)) if a.list_unresolved else "\n".join(sorted(unresolved)[:20]), file=sys.stderr)
        return 1
    if a.check:
        tmp = out + ".new"
        write(rows, tmp)
        same = open(tmp, "rb").read() == open(out, "rb").read()
        os.remove(tmp)
        if not same:
            print("taxonomy-map.tsv is stale: rerun gentaxonomy.py", file=sys.stderr)
            return 1
        return 0
    write(rows, out)
    cats = {}
    for r in rows:
        if r[3] != "pruned":
            cats[r[2]] = cats.get(r[2], 0) + 1
    print("%d rows, %d categories, %d pruned" % (len(rows), len(cats), sum(1 for r in rows if r[3] == "pruned")))
    return 0


if __name__ == "__main__":
    sys.exit(main())
