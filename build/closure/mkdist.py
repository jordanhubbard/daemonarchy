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
    python3 mkdist.py apps NAME... --arch ARCH --index FILE --out DIR --abi ABI --catalog FILE [--dir DIR]... [--partial]
        one set per optional entry (and per component nobody selects by default) of the named manifests, packed into the chunk
        store DIR, and the application catalog ``apps.json`` that lists them for dnix (pkgs/sysutils/daemonarchy-pkg/dnix/apps.h).
        An entry the index does not know yet is reported and left out. Unsigned: the release step signs the sets and the catalog.
    python3 mkdist.py restricted --index FILE
        the store directory names (one per line) of the packages whose LICENSE_PERMS forbid redistribution: a cache publisher or a medium
        builder must not copy these. ``--no-sell`` lists the packages that may be mirrored but not sold instead.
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
APPS_FORMAT = "daemonarchy-apps/1"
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


# LICENSE_PERMS words of the ports (build/nix/index.py uses the same two sets for its no_redistribute / no_sell lists).
NO_REDISTRIBUTE = frozenset(["no-pkg-mirror", "no-dist-mirror"])   # must not be put on release media or in a public cache
NO_SELL = frozenset(["no-pkg-sell", "no-dist-sell"])               # may be mirrored free, but not sold: marked in the release metadata


def perms_of(index, ref):
    """The LICENSE_PERMS words of ``ref``: its entry's ``license_perms``, plus the index's own ``no_redistribute`` / ``no_sell`` ref lists."""
    perms = set(index["packages"].get(ref, {}).get("license_perms", []))
    if ref in index.get("no_redistribute", []):
        perms.add("no-pkg-mirror")
    if ref in index.get("no_sell", []):
        perms.add("no-pkg-sell")
    return perms


def license_split(pkgs, index):
    """Split a closure by licence: returns ``(restricted, no_sell)``, two lists of ``{"ref", "name", "perms"}`` sorted by ref, where
    ``restricted`` may not be redistributed and ``no_sell`` may not be sold. ``name`` is the package's store directory name."""
    restricted, no_sell = [], []
    for p in pkgs:
        perms = perms_of(index, p["ref"])
        item = {"ref": p["ref"], "name": os.path.basename(p["store"].rstrip("/")), "perms": sorted(perms & (NO_REDISTRIBUTE | NO_SELL))}
        if perms & NO_REDISTRIBUTE:
            restricted.append(item)
        if perms & NO_SELL:
            no_sell.append(item)
    return restricted, no_sell


def license_meta(restricted, no_sell, include_restricted):
    """The ``license`` field of a set manifest (signed with it): what the set leaves out (``withheld``: the installer tells the user to fetch
    them from their own source), what is in it but not for sale (``no_sell``), and ``private`` when restricted packages were kept on request."""
    meta = {}
    if restricted and not include_restricted:
        meta["withheld"] = [{"ref": r["ref"], "name": r["name"]} for r in restricted]
    if restricted and include_restricted:
        meta["private"] = [r["ref"] for r in restricted]
    if no_sell:
        meta["no_sell"] = [r["ref"] for r in no_sell]
    return {"license": meta} if meta else {}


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


def make_set(finder, name, arch, index, out_dir, abi, components=None, partial=False, level=3, store_dir="/nix/store",
             include_restricted=False):
    """Resolve, take the closure, pack it with dist.pack and store the manifest. Returns a result dict.

    Packages whose LICENSE_PERMS forbid redistribution are left out (and named in the set's ``license.withheld``) unless
    ``include_restricted``: that is for a set kept on the builder's own storage, which is then named ``-private`` so that no one
    publishes it. Packages that may not be sold are packed and named in ``license.no_sell``."""
    dist = load_dist()
    top = finder.get(name)
    res = mf.resolve(finder, name, arch, components, manifest=top)
    pkgs, missing = closure(res, index, partial)
    if not pkgs:
        raise mf.ManifestError("the closure of %s for %s is empty" % (name, arch))
    store = dist.ChunkStore(out_dir, dist.Zstd(level))
    restricted, no_sell = license_split(pkgs, index)
    held = {r["ref"] for r in restricted} if not include_restricted else set()
    paths = sorted({p["store"] for p in pkgs if p["ref"] not in held})
    if not paths:
        raise mf.ManifestError("every package of %s for %s is restricted by its licence: nothing to pack" % (name, arch))
    for p in paths:
        if not os.path.isdir(p):
            raise mf.ManifestError("store path %s does not exist" % p)
    mdigest = store.put_manifest("manifests", top)
    meta = {"manifest": {"name": top["name"], "version": top["version"], "digest": mdigest}}
    meta.update(license_meta(restricted, no_sell, include_restricted))
    suffix = ("-partial" if missing else "") + ("-private" if restricted and include_restricted else "")
    set_digest = dist.pack(store, paths, name + suffix, top["version"], store_dir, abi, meta=meta)
    return {"set": set_digest, "manifest": mdigest, "packages": len(pkgs) - len(held), "paths": len(paths), "missing": missing,
            "arch": arch, "name": name, "version": top["version"], "withheld": sorted(held), "no_sell": [r["ref"] for r in no_sell]}


def _app_name(ref):
    """The name of an application: the last component of its ref (``port:lang/lua54`` -> ``lua54``)."""
    return ref.replace("port:", "").replace("bazel://", "").rstrip("/").split("/")[-1].split(":")[-1]


def _app_category(ref):
    parts = ref.replace("port:", "").replace("bazel://", "").split("/")
    return parts[0] if len(parts) > 1 else ""


def make_apps(finder, names, arch, index, out_dir, abi, partial=False, level=3, store_dir="/nix/store", include_restricted=False):
    """Pack every optional entry (and every component that is not selected by default) of the manifests ``names`` as a set of its own
    and return the application catalog (daemonarchy-apps/1, unsigned) with a list of the entries that could not be built.

    The set of an entry is the closure of its ref; packages shared with the system are shared chunks, and installing it later skips
    what is already there. Entries are named by their ref's last component; two entries of one name are an error."""
    dist = load_dist()
    store = dist.ChunkStore(out_dir, dist.Zstd(level))
    entries, skipped, seen, withheld_apps = [], [], {}, []

    def add(name, ref_roots, kind, version, comment, note, category, requires=()):
        if name in seen:
            raise mf.ManifestError("two optional entries are named %s: %s and %s" % (name, seen[name], ",".join(ref_roots)))
        seen[name] = ",".join(ref_roots)
        res = {"roots": [{"ref": r} for r in ref_roots]}
        pkgs, missing = closure(res, index, True)
        if missing:
            skipped.append({"name": name, "missing": missing})
            if not partial:
                return
        if not pkgs:
            return
        restricted, no_sell = license_split(pkgs, index)
        held = {r["ref"] for r in restricted} if not include_restricted else set()
        paths = sorted({p["store"] for p in pkgs if p["ref"] not in held})
        if not paths:   # nothing of it may be shipped: no set, but the catalog names it so that the user knows to fetch it themselves
            withheld_apps.append({"name": name, "packages": [r["name"] for r in restricted]})
            return
        for pth in paths:
            if not os.path.isdir(pth):
                raise mf.ManifestError("store path %s does not exist" % pth)
        meta = {"app": {"name": name, "kind": kind}}
        meta.update(license_meta(restricted, no_sell, include_restricted))
        digest = dist.pack(store, paths, name + ("-partial" if missing else "") + ("-private" if restricted and include_restricted else ""),
                           version, store_dir, abi, meta=meta)
        entry = {"name": name, "title": name, "comment": comment, "category": category, "kind": kind, "version": version,
                 "set": digest, "note": note, "requires": sorted(requires)}
        if no_sell:
            entry["no_sell"] = True
        if held:
            entry["withheld"] = [r["name"] for r in restricted]
        entries.append(entry)

    for n in names:
        top = finder.get(n)
        res = mf.resolve(finder, n, arch, manifest=top)
        for o in res["optional"]:
            add(_app_name(o["ref"]), [o["ref"]], "optional", top["version"], o["note"].split(";")[0][:120], o["note"], _app_category(o["ref"]))
        for c in res["components"]:
            if not c["selected"] and c["roots"] and c["when"] == "user":
                add(c["id"], c["roots"], "component", top["version"], c["title"], c["description"], "")
    cat = {"format": APPS_FORMAT, "arch": arch, "apps": sorted(entries, key=lambda e: e["name"])}
    if withheld_apps:
        cat["withheld"] = sorted(withheld_apps, key=lambda e: e["name"])
    return cat, skipped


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
    p.add_argument("--include-restricted", action="store_true",
                   help="keep packages whose LICENSE_PERMS forbid redistribution (a private set, named -private; never for release media or a public cache)")
    p = sub.add_parser("apps")
    p.add_argument("names", nargs="+")
    common(p)
    p.add_argument("--index", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--abi", required=True)
    p.add_argument("--catalog", required=True)
    p.add_argument("--partial", action="store_true")
    p.add_argument("--level", type=int, default=3)
    p.add_argument("--include-restricted", action="store_true", help="as for set")
    p = sub.add_parser("restricted")
    p.add_argument("--index", required=True)
    p.add_argument("--no-sell", action="store_true")
    p = sub.add_parser("catalog")
    common(p, need_arch=False)
    p.add_argument("--out", required=True)
    p.add_argument("entries", nargs="+")
    args = ap.parse_args(argv)
    finder = mf.Finder(getattr(args, "dir", []) + [os.path.join(HERE, "..", "..", "profiles")])
    try:
        if args.verb == "restricted":
            idx = load_index(args.index)
            want = NO_SELL if args.no_sell else NO_REDISTRIBUTE
            for ref in sorted(idx["packages"]):
                if perms_of(idx, ref) & want:
                    print(os.path.basename(idx["packages"][ref]["store"].rstrip("/")))
        elif args.verb == "resolve":
            print(json.dumps(mf.resolve(finder, args.name, args.arch, args.component), indent=2, sort_keys=True))
        elif args.verb == "closure":
            res = mf.resolve(finder, args.name, args.arch, args.component)
            pkgs, missing = closure(res, load_index(args.index), args.partial)
            print(json.dumps({"packages": pkgs, "missing": missing}, indent=2, sort_keys=True))
        elif args.verb == "set":
            res = make_set(finder, args.name, args.arch, load_index(args.index), args.out, args.abi, args.component,
                           args.partial, args.level, include_restricted=args.include_restricted)
            print(res["set"])
            print("manifest %(manifest)s packages %(packages)d paths %(paths)d missing %(missing)s" % res, file=sys.stderr)
            if res["withheld"]:
                print("mkdist: left out, not redistributable (the installer tells the user to fetch them): " + ", ".join(res["withheld"]), file=sys.stderr)
            if res["no_sell"]:
                print("mkdist: not for sale (marked in the set): " + ", ".join(res["no_sell"]), file=sys.stderr)
        elif args.verb == "apps":
            cat, skipped = make_apps(finder, args.names, args.arch, load_index(args.index), args.out, args.abi, args.partial, args.level,
                                     include_restricted=args.include_restricted)
            dist = load_dist()
            with open(args.catalog, "wb") as f:
                f.write(dist.canonical(cat))
            print("%d applications" % len(cat["apps"]), file=sys.stderr)
            for sk in skipped:
                print("mkdist: %s left out: not in the index: %s" % (sk["name"], ", ".join(sk["missing"])), file=sys.stderr)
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
