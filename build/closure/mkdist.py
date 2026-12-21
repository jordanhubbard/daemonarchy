#!/usr/bin/env python3
"""Make a distribution from a manifest (DIST-002): manifest -> resolved closure -> DIST-001 set.

    python3 mkdist.py resolve NAME --arch ARCH [--dir DIR]... [--component ID]...
        the resolved roots, components and build dependencies (no store needed)
    python3 mkdist.py closure NAME --arch ARCH --index FILE [--dir DIR]... [--component ID]... [--partial]
        the runtime closure: every package reachable from the roots, with its store path
    python3 mkdist.py set NAME --arch ARCH --index FILE --out DIR --abi ABI [--dir DIR]... [--component ID]... [--partial]
        pack the closure into a DIST-001 chunk store DIR and print the set digest. The manifest is stored in DIR as
        ``manifests/<digest>.json`` and its digest is recorded in the set manifest, so a verified set names the manifest
        it was made from. Nothing is signed here: builders make unsigned sets, signatures are added at the release step.
    python3 mkdist.py catalog --out FILE ENTRY...      (ENTRY is NAME:ARCH:SETDIGEST:MANIFESTDIGEST[:DIR]...)
        write the installer's choice list; see docs/roadmap/distribution-manifests.md

The package index (``daemonarchy-index/1``) maps each ref to the store path its build produced and to the refs it needs at
run time::

    {"format": "daemonarchy-index/1", "packages": {"bazel://pkgs/core/echo": {"store": "/path/h-echo-1.0", "requires": []}}}

``world:members`` expands, by the index, to the refs listed under ``"world": [...]`` in the index file.
A ref the index does not know is an error unless ``--partial``, which reports it and builds the rest: a partial set is
for developers and is marked ``"partial"`` in its name so no installer mistakes it for a release.
Standard library only (and build/dist/dist.py, which it loads from the repository).
"""
import argparse
import importlib.util
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import manifest as mf  # noqa: E402

INDEX_FORMAT = "daemonarchy-index/1"
CATALOG_FORMAT = "daemonarchy-profiles/1"      # the installer's existing catalog format (pkgs/sysutils/daemonarchy-install catalog.py)


def load_dist():
    path = os.environ.get("DAEMONARCHY_DIST_PY") or os.path.join(HERE, "..", "dist", "dist.py")
    spec = importlib.util.spec_from_file_location("dist", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def load_index(path):
    try:
        with open(path, "rb") as f:
            idx = json.loads(f.read().decode("utf-8"))
    except (OSError, ValueError) as error:
        raise mf.ManifestError("index %s: %s" % (path, error)) from error
    if not isinstance(idx, dict) or idx.get("format") != INDEX_FORMAT or not isinstance(idx.get("packages"), dict):
        raise mf.ManifestError("index %s: expected format %s with a packages object" % (path, INDEX_FORMAT))
    return idx


def closure(resolved, index, partial=False):
    """Packages reachable from the roots of ``resolved`` over the index's ``requires``, in a stable order.

    Returns ``(packages, missing)``: ``packages`` is a list of ``{"ref", "store", "requires", "root"}``; ``missing`` is
    the sorted refs that a root or a ``requires`` names and the index does not describe. With ``partial`` False any
    missing ref is an error."""
    pk = index["packages"]
    roots = []
    for r in resolved["roots"]:
        if r["ref"] == "world:members":
            roots.extend(x for x in index.get("world", []) if x not in roots)
        elif r["ref"] not in roots:
            roots.append(r["ref"])
    out, seen, missing, todo = [], set(), set(), list(roots)
    root_set = set(roots)
    while todo:
        ref = todo.pop(0)
        if ref in seen:
            continue
        seen.add(ref)
        entry = pk.get(ref)
        if entry is None:
            missing.add(ref)
            continue
        store = entry.get("store")
        if not isinstance(store, str) or not store:
            raise mf.ManifestError("index: %s has no store path" % ref)
        out.append({"ref": ref, "store": store, "requires": sorted(entry.get("requires", [])), "root": ref in root_set})
        todo.extend(sorted(entry.get("requires", [])))
    if missing and not partial:
        raise mf.ManifestError(["not in the index (not built, or not imported): " + ", ".join(sorted(missing))])
    return sorted(out, key=lambda e: e["ref"]), sorted(missing)


def make_set(finder, name, arch, index, out_dir, abi, components=None, partial=False, level=3, store_dir="/nix/store"):
    """Resolve, take the closure, pack it with dist.pack and store the manifest. Returns a result dict."""
    dist = load_dist()
    top = finder.get(name)
    res = mf.resolve(finder, name, arch, components, manifest=top)
    pkgs, missing = closure(res, index, partial)
    if not pkgs:
        raise mf.ManifestError("the closure of %s for %s is empty" % (name, arch))
    store = dist.ChunkStore(out_dir, dist.Zstd(level))
    paths = sorted({p["store"] for p in pkgs})
    for p in paths:
        if not os.path.isdir(p):
            raise mf.ManifestError("store path %s does not exist" % p)
    mdigest = store.put_manifest("manifests", top)
    set_digest = dist.pack(store, paths, name + ("-partial" if missing else ""), top["version"], store_dir, abi,
                           meta={"manifest": {"name": top["name"], "version": top["version"], "digest": mdigest}})
    return {"set": set_digest, "manifest": mdigest, "packages": len(pkgs), "paths": len(paths), "missing": missing,
            "arch": arch, "name": name, "version": top["version"]}


def catalog(entries, finder):
    """The installer's choice list built from ``NAME:ARCH:SETDIGEST:MANIFESTDIGEST`` entries and the manifests."""
    profiles = []
    for e in entries:
        parts = e.split(":")
        if len(parts) != 4:
            raise mf.ManifestError("catalog entry %r: expected NAME:ARCH:SETDIGEST:MANIFESTDIGEST" % e)
        name, arch, sdig, mdig = parts
        m = finder.get(name)
        if mf.digest(m) != mdig:
            raise mf.ManifestError("catalog entry %s: manifest digest %s is not the manifest found (%s)" % (name, mdig, mf.digest(m)))
        merged = mf.resolve(finder, name, arch, manifest=m)["installer"]
        profiles.append({"id": "%s-%s" % (name, arch), "title": m["title"], "description": m.get("description", ""),
                         "arch": arch, "set": sdig, "manifest": mdig, "default": bool(m.get("default", False)),
                         "min_disk_gib": merged.get("min_disk_gib", 16), "min_ram_mib": merged.get("min_ram_mib", 2048),
                         "desktop": bool(merged.get("desktop", False))})
    defaults = {}
    for p in profiles:
        if p["default"]:
            if p["arch"] in defaults:
                raise mf.ManifestError("two default manifests for %s: %s and %s" % (p["arch"], defaults[p["arch"]], p["id"]))
            defaults[p["arch"]] = p["id"]
    return {"format": CATALOG_FORMAT, "profiles": profiles}


def main(argv=None):
    ap = argparse.ArgumentParser(prog="mkdist.py", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="verb", required=True)

    def common(p, need_arch=True):
        p.add_argument("--dir", action="append", default=[], help="manifest directory (repeatable, first wins)")
        if need_arch:
            p.add_argument("--arch", required=True, choices=mf.ARCHES)
            p.add_argument("--component", action="append", default=None)

    p = sub.add_parser("resolve")
    p.add_argument("name")
    common(p)
    p = sub.add_parser("closure")
    p.add_argument("name")
    common(p)
    p.add_argument("--index", required=True)
    p.add_argument("--partial", action="store_true")
    p = sub.add_parser("set")
    p.add_argument("name")
    common(p)
    p.add_argument("--index", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--abi", required=True)
    p.add_argument("--partial", action="store_true")
    p.add_argument("--level", type=int, default=3)
    p = sub.add_parser("catalog")
    common(p, need_arch=False)
    p.add_argument("--out", required=True)
    p.add_argument("entries", nargs="+")
    args = ap.parse_args(argv)
    finder = mf.Finder(args.dir + [os.path.join(HERE, "..", "..", "profiles")])
    try:
        if args.verb == "resolve":
            print(json.dumps(mf.resolve(finder, args.name, args.arch, args.component), indent=2, sort_keys=True))
        elif args.verb == "closure":
            res = mf.resolve(finder, args.name, args.arch, args.component)
            pkgs, missing = closure(res, load_index(args.index), args.partial)
            print(json.dumps({"packages": pkgs, "missing": missing}, indent=2, sort_keys=True))
        elif args.verb == "set":
            res = make_set(finder, args.name, args.arch, load_index(args.index), args.out, args.abi, args.component,
                           args.partial, args.level)
            print(res["set"])
            print("manifest %(manifest)s packages %(packages)d paths %(paths)d missing %(missing)s" % res, file=sys.stderr)
        else:
            with open(args.out, "w") as f:
                json.dump(catalog(args.entries, finder), f, indent=2, sort_keys=True)
                f.write("\n")
    except (mf.ManifestError, getattr(load_dist(), "DistError", ValueError), OSError) as error:
        for x in getattr(error, "problems", [str(error)]):
            print("mkdist: %s" % x, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
