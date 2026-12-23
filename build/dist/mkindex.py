#!/usr/bin/env python3
"""Turn staged Nix components into store directories and a package index (daemonarchy-index/1), the input of build/closure/mkdist.py.

    python3 mkindex.py --list FILE --store DIR --index FILE [--world REF]...

FILE has one tab-separated row per package: ``ref, pname, version, tree, install.list, needs.txt, provides.txt`` and, optionally,
``license_perms`` (the port's LICENSE_PERMS words, comma separated; they go into the index and decide what a set may carry). ``tree`` is the
component's ``files`` directory (store modes already applied by nix_install), ``install.list`` its rows (``f store real dest``,
``h dest target``, ``s dest target``) which become ``nix-support/install-manifest``. The store directory is named
``<32 nix32 chars>-<pname>-<version>`` with the hash taken from the content, as installer-e2e's mkset does. ``requires`` of a package are the
refs of the packages that provide the shared objects it needs (an unprovided soname, such as libc.so.7 from the base system, is not an edge).
Every ref is in the index's ``world`` list unless ``--world`` names the ones that are. Standard library only; no keys.
"""
import argparse
import hashlib
import importlib.util
import json
import os
import shutil
import stat
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
INDEX_FORMAT = "daemonarchy-index/1"


def load_dist():
    spec = importlib.util.spec_from_file_location("dist", os.environ.get("DAEMONARCHY_DIST_PY") or os.path.join(HERE, "dist.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def lines(path):
    with open(path, encoding="utf-8") as f:
        return [l.rstrip("\n") for l in f if l.strip()]


def row_dest(line):
    """The destination path an install.list row names (f: ``f store real dest``; h and s: ``h dest target``), or None."""
    t = line.split()
    if len(t) == 4 and t[0] == "f":
        return t[3]
    if len(t) >= 3 and t[0] in ("h", "s"):
        return t[1]
    return None


def dedupe(rows, allow_conflicts=False):
    """Packages of a world may install the same path (a component moved from the old taxonomy to pkgs/ and left behind, a man page both
    components list). One owner may keep it when every owner installs the same bytes and mode (or the same link): the others stop
    installing it. Returns ``({ref: set of dests it skips}, [conflicts])``; a conflict is a path with different content, which no set can carry."""
    owners = {}
    for ref, pname, version, tree, manifest, needs, provides, *_ in sorted(rows):
        with open(manifest, encoding="utf-8") as f:
            for line in f:
                d = row_dest(line)
                if d is None:
                    continue
                t = line.split()
                if t[0] == "f":
                    with open(os.path.join(tree, d), "rb") as g:
                        sig = ("f", hashlib.sha256(g.read()).hexdigest(), t[1], t[2])
                else:
                    sig = (t[0], t[2])
                owners.setdefault(d, []).append((ref, sig))
    skip, conflicts = {}, []
    for d, o in owners.items():
        if len(o) < 2:
            continue
        if any(sig != o[0][1] for _r, sig in o):
            conflicts.append("%s: %s" % (d, ", ".join(r for r, _s in o)))
            if not allow_conflicts:
                continue
        for r, _s in o[1:]:
            skip.setdefault(r, set()).add(d)
    return skip, sorted(conflicts)


def copy_tree(src, dst, links=frozenset(), skip=frozenset()):
    """Copy ``src`` to ``dst`` keeping modes; the content hash is returned. Bazel shows a directory artifact to an action as
    symbolic links to its files, so a link is a link of the package only when ``links`` (the ``s`` rows of install.list) names it;
    any other link is followed and its file copied."""
    h = hashlib.sha256()
    for root, dirs, files in os.walk(src, followlinks=False):
        dirs.sort()
        rel = os.path.relpath(root, src)
        os.makedirs(os.path.join(dst, rel), exist_ok=True)
        for name in sorted(files):
            s, d = os.path.join(root, name), os.path.join(dst, rel, name)
            r = os.path.normpath(os.path.join(rel, name))
            if r in skip:
                continue
            if os.path.islink(s) and r in links:
                os.symlink(os.readlink(s), d)
                h.update(b"l" + r.encode() + b"\0" + os.readlink(s).encode() + b"\0")
                continue
            shutil.copyfile(s, d)
            mode = stat.S_IMODE(os.stat(s).st_mode)
            os.chmod(d, mode)
            with open(s, "rb") as f:
                h.update(b"f" + r.encode() + b"\0%o\0" % mode + hashlib.sha256(f.read()).digest())
    return h


def build(rows, store, world=None, allow_conflicts=False):
    """Make the store directories; return the index dict."""
    dist = load_dist()
    os.makedirs(store, exist_ok=True)
    provided, pkgs = {}, {}
    skips, conflicts = dedupe(rows, allow_conflicts)
    if conflicts and allow_conflicts:
        print("mkindex: %d paths are installed by several packages with different content; the first keeps each:\n  %s" % (len(conflicts), "\n  ".join(conflicts)), file=sys.stderr)
    elif conflicts:
        raise SystemExit("mkindex: %d paths are installed by more than one package with different content:\n  %s" % (len(conflicts), "\n  ".join(conflicts[:40])))
    for ref, pname, version, tree, manifest, needs, provides, *_ in rows:
        for so in lines(provides):
            if so in provided and provided[so] != ref:
                raise SystemExit("mkindex: %s is provided by both %s and %s" % (so, provided[so], ref))
            provided[so] = ref
    for ref, pname, version, tree, manifest, needs, provides, *perms in rows:
        if ref in pkgs:
            raise SystemExit("mkindex: %s is listed twice" % ref)
        tmp = os.path.join(store, ".mkindex-%d-%s" % (os.getpid(), pname))
        with open(manifest, "rb") as f:
            text = f.read()
        mine = skips.get(ref, set())
        if mine:   # another package installs these paths (the same bytes): this one leaves them out
            text = "".join(l + "\n" for l in text.decode().splitlines() if row_dest(l) not in mine).encode()
        links = {l.split()[1] for l in text.decode().splitlines() if l.startswith("s ")}
        if mine and not any(row_dest(l) for l in text.decode().splitlines()):   # everything it installs is installed by another package: no package
            continue
        h = copy_tree(tree, tmp, links, mine)
        os.makedirs(os.path.join(tmp, "nix-support"), exist_ok=True)
        with open(os.path.join(tmp, "nix-support", "install-manifest"), "wb") as f:
            f.write(text)
        h.update(text)
        final = os.path.join(store, "%s-%s-%s" % (dist.nix32(h.digest()[:20]), pname, version))
        os.rename(tmp, final)
        req = sorted({provided[s] for s in lines(needs) if s in provided and provided[s] != ref})
        pkgs[ref] = {"store": os.path.abspath(final), "requires": req}
        words = sorted({w for w in (perms[0].split(",") if perms else []) if w})
        if words:
            pkgs[ref]["license_perms"] = words
    for entry in pkgs.values():   # an edge to a package that had nothing left of its own is not an edge
        entry["requires"] = [r for r in entry["requires"] if r in pkgs]
    out_conflicts = {c.split(": ")[0]: c.split(": ", 1)[1].split(", ") for c in conflicts}
    return {"format": INDEX_FORMAT, **({"conflicts": out_conflicts} if out_conflicts else {}), "world": sorted(w for w in (world if world is not None else pkgs) if w in pkgs), "packages": pkgs}


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--list", required=True)
    ap.add_argument("--store", required=True)
    ap.add_argument("--index", required=True)
    ap.add_argument("--world", action="append", default=None)
    ap.add_argument("--allow-conflicts", action="store_true", help="a path with different content in several packages goes to the first and is listed, not refused")
    a = ap.parse_args(argv)
    rows = [tuple(l.split("\t")) for l in lines(a.list)]
    for r in rows:
        if len(r) not in (7, 8):
            raise SystemExit("mkindex: %s: expected 7 or 8 tab-separated fields: %r" % (a.list, r))
    idx = build(rows, a.store, a.world, a.allow_conflicts)
    with open(a.index, "w", encoding="utf-8") as f:
        json.dump(idx, f, indent=1, sort_keys=True)
        f.write("\n")
    print("mkindex: %d packages" % len(rows), file=sys.stderr)


if __name__ == "__main__":
    main()
