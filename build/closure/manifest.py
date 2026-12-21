#!/usr/bin/env python3
"""Distribution manifests (DIST-002): the single source for what a Daemonarchy distribution contains.

A manifest is a JSON file ``<name>.manifest.json`` (format ``daemonarchy-manifest/1``). A release engineer defines a
distribution by writing one; ``mkdist.py`` turns it into a DIST-001 set and the installer consumes the result. The
spec, the identity and signature rules and the installer contract are in docs/roadmap/distribution-manifests.md.

This module is standard library only. It validates a manifest (every problem is reported, not just the first),
computes its digest, finds the manifests it includes, and resolves the composition::

    python3 manifest.py validate FILE...                 exit 0 if every file is valid
    python3 manifest.py digest FILE                      the SHA-256 identity of a manifest
    python3 manifest.py resolve NAME --arch ARCH [--dir DIR]... [--component ID]...   the resolved composition as JSON

A reference (``ref``) names one thing to install and has a scheme: ``bazel:<label>`` for a package of this
repository, ``port:<origin>`` for a port origin (category/name), ``world:members`` for every member of //:world
for the architecture. Nothing else is accepted; the closure tool decides what a ref depends on and never guesses.
"""
import argparse
import hashlib
import json
import os
import re
import sys

FORMAT = "daemonarchy-manifest/1"
RESOLVED_FORMAT = "daemonarchy-resolved/1"
ARCHES = ("amd64", "aarch64")
NAME = re.compile(r"^[a-z0-9][a-z0-9._-]*$")
VERSION = re.compile(r"^[0-9]+(\.[0-9]+)*([-+._a-z0-9]*)$")
COMPONENT_ID = NAME
REF = re.compile(r"^(?:bazel:(?://[A-Za-z0-9_./+-]*(?::[A-Za-z0-9_./+=,@-]+)?)|port:[A-Za-z0-9_+.-]+/[A-Za-z0-9_+.@-]+|world:members)$")
SIGNATURE = re.compile(r"^[A-Za-z0-9._-]+:[A-Za-z0-9+/=]+$")
WHEN = re.compile(r"^(?:user|always|hardware:[a-z0-9][a-z0-9._-]*)$")
TOP_KEYS = {"format", "name", "version", "title", "description", "default", "arches", "includes", "installer",
            "roots", "optional", "components", "exclude", "build_dependencies", "signatures"}
ROOT_KEYS = {"ref", "arch", "note", "default"}
COMPONENT_KEYS = {"id", "title", "description", "default", "when", "arch", "roots", "size_mib"}
INSTALLER_KEYS = {"min_disk_gib", "min_ram_mib", "size_mib", "desktop"}
SUFFIX = ".manifest.json"


class ManifestError(ValueError):
    """A manifest is malformed, or cannot be resolved. ``problems`` lists every defect found."""

    def __init__(self, problems):
        self.problems = [problems] if isinstance(problems, str) else list(problems)
        super().__init__("; ".join(self.problems))


def canonical(obj):
    """Canonical JSON, byte for byte what build/dist/dist.py uses: sorted keys, no spaces, UTF-8, no floats."""
    return json.dumps(obj, sort_keys=True, separators=(",", ":"), ensure_ascii=False, allow_nan=False).encode()


def digest(manifest):
    """The identity of a manifest: SHA-256 of its canonical body without ``signatures``, so signing it later does
    not change who it is (the same rule as every DIST-001 object)."""
    return hashlib.sha256(canonical({k: v for k, v in manifest.items() if k != "signatures"})).hexdigest()


def _is_int(v):
    return isinstance(v, int) and not isinstance(v, bool)


def _roots(items, where, problems, want_default=None):
    seen = set()
    if not isinstance(items, list):
        problems.append("%s: must be a list" % where)
        return
    for i, r in enumerate(items):
        w = "%s[%d]" % (where, i)
        if not isinstance(r, dict):
            problems.append("%s: must be an object" % w)
            continue
        for k in sorted(set(r) - ROOT_KEYS):
            problems.append("%s: unknown key %r" % (w, k))
        ref = r.get("ref")
        if not isinstance(ref, str) or REF.match(ref) is None:
            problems.append("%s: bad ref %r (expected bazel:LABEL, port:CATEGORY/NAME or world:members)" % (w, ref))
        else:
            arch = r.get("arch")
            key = (ref, tuple(arch) if isinstance(arch, list) else ARCHES)
            if key in seen:
                problems.append("%s: duplicate ref %s" % (w, ref))
            seen.add(key)
        _arch(r.get("arch"), w, problems)
        if "note" in r and not isinstance(r["note"], str):
            problems.append("%s: note must be a string" % w)
        if "default" in r:
            if not isinstance(r["default"], bool):
                problems.append("%s: default must be true or false" % w)
            elif want_default is not None and r["default"] != want_default:
                problems.append("%s: default is %s, but %s holds %s entries" % (
                    w, str(r["default"]).lower(), where, "default" if want_default else "optional"))


def _arch(v, where, problems):
    if v is None:
        return
    if not (isinstance(v, list) and v and all(a in ARCHES for a in v) and len(set(v)) == len(v)):
        problems.append("%s: arch must be a non-empty list of %s" % (where, ", ".join(ARCHES)))


def problems_of(m):
    """Every defect of manifest ``m`` as a list of strings; empty if it is valid."""
    p = []
    if not isinstance(m, dict):
        return ["manifest must be a JSON object"]
    if m.get("format") != FORMAT:
        p.append("format must be %r" % FORMAT)
    for k in sorted(set(m) - TOP_KEYS):
        p.append("unknown key %r" % k)
    if not isinstance(m.get("name"), str) or NAME.match(m["name"]) is None:
        p.append("name must match %s" % NAME.pattern)
    if not isinstance(m.get("version"), str) or VERSION.match(m["version"]) is None:
        p.append("version must match %s" % VERSION.pattern)
    for k in ("title", "description"):
        if k in m and not isinstance(m[k], str):
            p.append("%s must be a string" % k)
    if not m.get("title"):
        p.append("title is required (the installer prompts with it)")
    if "default" in m and not isinstance(m["default"], bool):
        p.append("default must be true or false")
    arches = m.get("arches")
    if not (isinstance(arches, list) and arches and all(a in ARCHES for a in arches) and len(set(arches)) == len(arches)):
        p.append("arches must be a non-empty list of %s" % ", ".join(ARCHES))
    inc = m.get("includes", [])
    if not (isinstance(inc, list) and all(isinstance(i, str) and NAME.match(i) for i in inc) and len(set(inc)) == len(inc)):
        p.append("includes must be a list of distinct manifest names")
    elif m.get("name") in inc:
        p.append("a manifest cannot include itself")
    ins = m.get("installer", {})
    if not isinstance(ins, dict):
        p.append("installer must be an object")
    else:
        for k in sorted(set(ins) - INSTALLER_KEYS):
            p.append("installer: unknown key %r" % k)
        for k in ("min_disk_gib", "min_ram_mib", "size_mib"):
            if k in ins and not (_is_int(ins[k]) and ins[k] > 0):
                p.append("installer.%s must be a positive integer" % k)
        if "desktop" in ins and not isinstance(ins["desktop"], bool):
            p.append("installer.desktop must be true or false")
    _roots(m.get("roots", []), "roots", p, want_default=True)
    _roots(m.get("optional", []), "optional", p, want_default=False)
    both = {r.get("ref") for r in m.get("roots", []) if isinstance(r, dict)} & {r.get("ref") for r in m.get("optional", []) if isinstance(r, dict)}
    for ref in sorted(x for x in both if x):
        p.append("%s is both a default root and optional" % ref)
    _roots(m.get("build_dependencies", []), "build_dependencies", p)
    ex = m.get("exclude", [])
    if not (isinstance(ex, list) and all(isinstance(e, str) and REF.match(e) for e in ex)):
        p.append("exclude must be a list of refs")
    comps = m.get("components", [])
    if not isinstance(comps, list):
        p.append("components must be a list")
    else:
        ids = set()
        for i, c in enumerate(comps):
            w = "components[%d]" % i
            if not isinstance(c, dict):
                p.append("%s: must be an object" % w)
                continue
            for k in sorted(set(c) - COMPONENT_KEYS):
                p.append("%s: unknown key %r" % (w, k))
            cid = c.get("id")
            if not isinstance(cid, str) or COMPONENT_ID.match(cid) is None:
                p.append("%s: bad id %r" % (w, cid))
            elif cid in ids:
                p.append("%s: duplicate component id %s" % (w, cid))
            else:
                ids.add(cid)
            if not c.get("title") or not isinstance(c.get("title"), str):
                p.append("%s: title is required" % w)
            if "description" in c and not isinstance(c["description"], str):
                p.append("%s: description must be a string" % w)
            if "default" in c and not isinstance(c["default"], bool):
                p.append("%s: default must be true or false" % w)
            if "when" in c and (not isinstance(c["when"], str) or WHEN.match(c["when"]) is None):
                p.append("%s: when must be user, always or hardware:ID" % w)
            if "size_mib" in c and not (_is_int(c["size_mib"]) and c["size_mib"] > 0):
                p.append("%s: size_mib must be a positive integer" % w)
            _arch(c.get("arch"), w, p)
            _roots(c.get("roots", []), w + ".roots", p)
    sigs = m.get("signatures", [])
    if not (isinstance(sigs, list) and all(isinstance(s, str) and SIGNATURE.match(s) for s in sigs)):
        p.append("signatures must be a list of 'keyname:base64' strings")
    try:
        canonical(m)
    except (TypeError, ValueError) as error:
        p.append("not canonical JSON (floats and non-JSON values are refused): %s" % error)
    return p


def validate(m, where=""):
    problems = problems_of(m)
    if problems:
        raise ManifestError([("%s: %s" % (where, x)) if where else x for x in problems])
    return m


def load(path):
    """Read and validate one manifest file."""
    try:
        with open(path, "rb") as f:
            data = json.loads(f.read().decode("utf-8"))
    except (OSError, ValueError) as error:
        raise ManifestError("%s: cannot read: %s" % (path, error)) from error
    return validate(data, os.fspath(path))


class Finder:
    """Finds manifests by name in an ordered list of directories (``NAME.manifest.json``). The first hit wins, so a
    release engineer's own directory can shadow the shipped ``profiles/``."""

    def __init__(self, dirs):
        self.dirs = [os.fspath(d) for d in dirs]

    def path(self, name):
        for d in self.dirs:
            p = os.path.join(d, name + SUFFIX)
            if os.path.isfile(p):
                return p
        raise ManifestError("manifest %r not found in: %s" % (name, ", ".join(self.dirs) or "(no directories)"))

    def get(self, name):
        return load(self.path(name))

    def all(self):
        """Every manifest visible, shadowed ones omitted: ``{name: path}``."""
        out = {}
        for d in self.dirs:
            try:
                names = sorted(os.listdir(d))
            except OSError:
                continue
            for n in names:
                if n.endswith(SUFFIX) and n[:-len(SUFFIX)] not in out:
                    out[n[:-len(SUFFIX)]] = os.path.join(d, n)
        return out


def _wants(entry_arch, arch):
    return entry_arch is None or arch in entry_arch


def resolve(finder, name, arch, components=None, manifest=None):
    """Resolve manifest ``name`` (or the given ``manifest`` dict) for ``arch``.

    Includes are followed depth first, in order, each manifest once; a cycle is an error. Roots are the union over the
    included manifests and then the manifest itself, in that order, each ref once, filtered by arch; ``exclude`` in a
    manifest removes refs contributed by manifests it includes (and by itself). Components are chosen by ``components``
    (a list of ids; ``None`` means every component whose ``default`` is true); a requested id that no manifest in the
    composition defines is an error. ``build_dependencies`` are collected separately and are NOT part of the runtime
    roots. The result is plain JSON-able data."""
    if arch not in ARCHES:
        raise ManifestError("arch must be one of %s" % ", ".join(ARCHES))
    order, seen = [], {}

    def visit(m, stack):
        n = m["name"]
        if n in stack:
            raise ManifestError("include cycle: %s" % " -> ".join(stack + [n]))
        if n in seen:
            return
        if arch not in m["arches"]:
            raise ManifestError("manifest %s does not support %s (arches: %s)" % (n, arch, ", ".join(m["arches"])))
        for i in m.get("includes", []):
            visit(finder.get(i), stack + [n])
        seen[n] = m
        order.append(m)

    top = manifest if manifest is not None else finder.get(name)
    validate(top, top.get("name", "manifest") if isinstance(top, dict) else "manifest")
    visit(top, [])
    roots, origin, build, comp_defs, optional = [], {}, [], {}, []
    for m in order:
        for r in m.get("optional", []):
            if _wants(r.get("arch"), arch) and r["ref"] not in [o["ref"] for o in optional]:
                optional.append({"ref": r["ref"], "from": m["name"], "note": r.get("note", "")})
        for r in m.get("roots", []):
            if _wants(r.get("arch"), arch) and r["ref"] not in origin:
                origin[r["ref"]] = m["name"]
                roots.append(r["ref"])
        for r in m.get("build_dependencies", []):
            if _wants(r.get("arch"), arch) and r["ref"] not in [b["ref"] for b in build]:
                build.append({"ref": r["ref"], "from": m["name"]})
        for c in m.get("components", []):
            if c["id"] in comp_defs:
                raise ManifestError("component %s is defined by both %s and %s" % (c["id"], comp_defs[c["id"]][0], m["name"]))
            comp_defs[c["id"]] = (m["name"], c)
        removed = set(m.get("exclude", []))
        roots = [x for x in roots if x not in removed]
    if components is None:
        chosen = [cid for cid, (_, c) in comp_defs.items() if c.get("default", False)]
    else:
        unknown = sorted(set(components) - set(comp_defs))
        if unknown:
            raise ManifestError("no component %s in %s" % (", ".join(unknown), "+".join(m["name"] for m in order)))
        chosen = list(components)
    comp_out = []
    for cid, (owner, c) in comp_defs.items():
        sel = cid in chosen and _wants(c.get("arch"), arch)
        comp_out.append({"id": cid, "from": owner, "title": c["title"], "description": c.get("description", ""),
                         "when": c.get("when", "user"), "default": bool(c.get("default", False)), "selected": sel,
                         "roots": [r["ref"] for r in c.get("roots", []) if _wants(r.get("arch"), arch)]})
        if sel:
            for r in c.get("roots", []):
                if _wants(r.get("arch"), arch) and r["ref"] not in origin:
                    origin[r["ref"]] = "%s:%s" % (owner, cid)
                    roots.append(r["ref"])
    final_exclude = set(top.get("exclude", []))
    roots = [x for x in roots if x not in final_exclude]
    in_roots = set(roots)
    optional = [o for o in optional if o["ref"] not in in_roots]  # an including manifest may promote an optional to default
    return {"format": RESOLVED_FORMAT, "name": top["name"], "version": top["version"], "arch": arch, "optional": optional,
            "manifest": digest(top),
            "includes": [{"name": m["name"], "version": m["version"], "digest": digest(m)} for m in order[:-1]],
            "roots": [{"ref": r, "from": origin[r]} for r in roots], "components": comp_out,
            "build_dependencies": build, "installer": merged_installer(order)}


def merged_installer(order):
    """The installer hints of a composition: the largest minimum of any manifest, ``desktop`` if any asks for it."""
    out = {}
    for m in order:
        for k, v in m.get("installer", {}).items():
            out[k] = (out.get(k, False) or v) if k == "desktop" else max(out.get(k, 0), v)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(prog="manifest.py", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="verb", required=True)
    p = sub.add_parser("validate")
    p.add_argument("files", nargs="+")
    p = sub.add_parser("digest")
    p.add_argument("file")
    p = sub.add_parser("resolve")
    p.add_argument("name")
    p.add_argument("--arch", required=True, choices=ARCHES)
    p.add_argument("--dir", action="append", default=[], help="manifest directory (repeatable, first wins)")
    p.add_argument("--component", action="append", default=None, help="component id to include (repeatable)")
    args = ap.parse_args(argv)
    try:
        if args.verb == "validate":
            bad = 0
            for f in args.files:
                try:
                    load(f)
                    print("ok   " + f)
                except ManifestError as error:
                    bad += 1
                    for x in error.problems:
                        print("FAIL " + x, file=sys.stderr)
            return 1 if bad else 0
        if args.verb == "digest":
            print(digest(load(args.file)))
            return 0
        here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "profiles")
        res = resolve(Finder(args.dir + [here]), args.name, args.arch, args.component)
        print(json.dumps(res, indent=2, sort_keys=True))
        return 0
    except ManifestError as error:
        for x in error.problems:
            print("manifest: " + x, file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
