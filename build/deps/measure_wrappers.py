#!/usr/bin/env python3
"""Measure the language-ecosystem wrapper ports (design: docs/roadmap/language-ecosystem-lockfiles.md).

Read-only. Three measurements, all from a monorepo checkout (--tree):
  index     wrapper origins by ecosystem in build/ports/ports_index.json
  imported  imported pkgs/<domain>/<name> port() packages by build type, and which carry patch files, sorted into
            bound relaxations, other build-metadata patches, test-only patches and source patches (with an
            OS-marker flag). The classification is a heuristic on the patch text, listed so it can be checked.
  closure   with --ports-tree: the language wrappers that the base and desktop manifest roots name, directly and
            through the *_DEPENDS lines of their Makefiles (text scan; Makefile variables are not expanded, so the
            result is neither a lower nor an upper bound: it counts dependencies that options and OS tests add, and
            misses dependencies named through variables. A second pass counts only unconditional lines.)
Stdlib only. No network, no writes.
"""
import argparse
import glob
import json
import os
import re
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "closure"))
import manifest as mf  # noqa: E402

PREFIXES = (("py-", "python"), ("p5-", "perl"), ("rubygem-", "ruby"))
SYSTEM_ECO = {"python_pep517": "python", "python_distutils": "python", "perl_mm": "perl", "perl_build": "perl",
              "gem": "ruby", "go": "go", "cargo": "rust"}
METADATA = re.compile(r"(^|/)(pyproject\.toml|setup\.py|setup\.cfg|setupbase\.py|setup3lib\.py|SetupConfig\.py|Build\.PL|Makefile\.PL|MANIFEST|PKG-INFO|requirements\.txt|Gemfile|Cargo\.toml|[^/]*\.gemspec)$")
# Changed lines that only adjust packaging metadata: build-system requires and backend, license field spelling,
# dependency bounds. Such a patch exists because the ports' older setuptools or Python cannot read the upstream
# metadata; a lockfile that pins its own build toolchain does not need it.
COMPAT = re.compile(r"""^\s*("?(setuptools|wheel|flit|hatch|poetry|pdm|maturin|scikit|cython|versioneer|uv_build|swig|coherent)[^"]*"?,?\s*|requires\s*=.*|build-backend\s*=.*|license(-files)?\s*=.*|\[build-system\]|\[project\]|dynamic\s*=.*|\]|)$""", re.I)
TESTPATH = re.compile(r"(^|[/_.-])(tests?|t)([/_.-]|$)|^t__|test_", re.I)
OSMARK = re.compile(r"freebsd|cuaU|ttyU|LOCALBASE|sysctl|kqueue|libressl|getifaddrs|USE_BSD|/dev/|[^a-z]tls|ssl_|SSLeay|pcap", re.I)


def eco_of_origin(origin, ent=None):
    name = origin.rsplit("/", 1)[-1]
    for pre, eco in PREFIXES:
        if name.startswith(pre):
            return eco
    if ent:
        urls = " ".join(u for d in ent.get("dists", []) for u in d.get("urls", []))
        if "golock" in ent or "proxy.golang.org" in urls:
            return "go"
        if "crates.io" in urls or "static.crates.io" in urls:
            return "rust"
    return None


def measure_index(tree):
    with open(os.path.join(tree, "build/ports/ports_index.json"), encoding="utf-8") as f:
        idx = json.load(f)
    c = {}
    for origin, ent in idx.items():
        eco = eco_of_origin(origin, ent) or "native/other"
        c[eco] = c.get(eco, 0) + 1
    return {"total": len(idx), "by_ecosystem": c, "wrappers": sum(v for k, v in c.items() if k != "native/other")}


def patch_targets(text):
    out = []
    for line in text.splitlines():
        if line.startswith("+++ "):
            p = line[4:].split("\t")[0].strip()
            out.append(re.sub(r"^[ab]/", "", p))
    return out


def changed_lines(text):
    return [l[1:] for l in text.splitlines() if l[:1] in "+-" and not l.startswith(("+++", "---"))]


def classify_patch_dir(files_dir):
    """Class of a wrapper's patch set: the strongest class among its patches."""
    order = ["build-compat", "metadata-other", "tests-only", "source"]
    worst, os_marked, names = 0, False, []
    for fn in sorted(os.listdir(files_dir)):
        if not fn.startswith("patch-"):
            continue
        with open(os.path.join(files_dir, fn), encoding="utf-8", errors="replace") as f:
            text = f.read()
        names.append(fn)
        targets = patch_targets(text) or [fn[len("patch-"):]]
        body = changed_lines(text)
        if all(METADATA.search(t) for t in targets):
            cls = "build-compat" if all(COMPAT.match(l) for l in body) else "metadata-other"
        elif all(TESTPATH.search(t) for t in targets):
            cls = "tests-only"
        else:
            cls = "source"
        if OSMARK.search("\n".join(body)) and cls != "build-compat":
            os_marked = True
        worst = max(worst, order.index(cls))
    return (order[worst] if names else None), os_marked, names


def measure_imported(tree):
    by_system, by_eco = {}, {}
    wrappers, patched = 0, []
    for b in sorted(glob.glob(os.path.join(tree, "pkgs", "*", "*", "BUILD.bazel"))):
        with open(b, encoding="utf-8", errors="replace") as f:
            t = f.read()
        if "port(" not in t:
            continue
        m = re.search(r'\bsystem\s*=\s*"(\w+)"', t)
        system = m.group(1) if m else "none"
        by_system[system] = by_system.get(system, 0) + 1
        eco = SYSTEM_ECO.get(system)
        d = os.path.dirname(b)
        if not eco:
            continue
        wrappers += 1
        by_eco[eco] = by_eco.get(eco, 0) + 1
        fd = os.path.join(d, "files")
        if os.path.isdir(fd):
            cls, osm, names = classify_patch_dir(fd)
            if cls:
                patched.append({"pkg": os.path.relpath(d, tree), "system": system, "class": cls, "os_marker": osm, "patches": names})
    classes = {}
    for p in patched:
        k = p["class"] + ("+os-marker" if p["os_marker"] else "")
        classes[k] = classes.get(k, 0) + 1
    return {"port_packages": sum(by_system.values()), "by_system": by_system, "wrapper_packages": wrappers,
            "wrappers_by_ecosystem": by_eco, "wrappers_with_patches": len(patched), "patch_classes": classes,
            "patched": patched}


# The variable name decides: BUILD/TEST/FETCH/EXTRACT/PATCH_DEPENDS are build time, the rest run time. A prefixed name
# (DOCS_BUILD_DEPENDS, X11_RUN_DEPENDS) is an option's dependency and only counts in the any-line pass.
DEP_LINE = re.compile(r"^(?P<var>(?:[A-Z0-9_]+_)?(?:RUN|BUILD|LIB|TEST|FETCH|EXTRACT|PATCH)_DEPENDS)[?+]?=\s*(?P<val>.*)$")
PLAIN = ("RUN_DEPENDS", "BUILD_DEPENDS", "LIB_DEPENDS", "TEST_DEPENDS", "FETCH_DEPENDS", "EXTRACT_DEPENDS", "PATCH_DEPENDS")
ORIGIN = re.compile(r":(?:\$\{PORTSDIR\}/)?([a-z0-9][a-z0-9-]*/[A-Za-z0-9][A-Za-z0-9._+-]*)(?:@[^\s\\]*)?")


def makefile_deps(path, unconditional=False, with_test=True):
    """({runtime origins}, {build origins}) named in *_DEPENDS lines of a Makefile; variables are not expanded.
    With ``with_test`` False, TEST_DEPENDS lines are ignored. With ``unconditional`` only the plain variables outside .if/.for blocks count (options and OS tests add the rest)."""
    run, build = set(), set()
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            lines = f.read().split("\n")
    except OSError:
        return None
    i, depth = 0, 0
    while i < len(lines):
        ln = lines[i]
        if re.match(r"^\.\s*(if|for|ifdef|ifndef|ifmake)\b", ln):
            depth += 1
        elif re.match(r"^\.\s*(endif|endfor)\b", ln):
            depth = max(0, depth - 1)
        m = DEP_LINE.match(ln)
        if not m or (unconditional and (depth or m.group("var") not in PLAIN)) or (not with_test and m.group("var").endswith("TEST_DEPENDS")):
            i += 1
            continue
        val = m.group("val")
        while val.rstrip().endswith("\\") and i + 1 < len(lines):
            i += 1
            val = val.rstrip()[:-1] + " " + lines[i]
        i += 1
        target = build if m.group("var").endswith(("BUILD_DEPENDS", "TEST_DEPENDS", "FETCH_DEPENDS", "EXTRACT_DEPENDS", "PATCH_DEPENDS")) else run
        for o in ORIGIN.findall(val):
            target.add(o)
    return run, build


def measure_closure(tree, ports_tree, manifest_dir, unconditional=False):
    finder = mf.Finder([manifest_dir])
    res = {}
    for name in ("base", "desktop"):
        roots = {}
        for arch in ("amd64", "aarch64"):
            for r in mf.resolve(finder, name, arch)["roots"]:
                if r["ref"].startswith("port:") and (name == "desktop" or r["from"] == "base"):
                    roots[r["ref"][5:]] = True
        seen_run, seen_build, direct, unseen = {}, {}, {}, set()
        todo = [(o, "run") for o in roots]
        for o in roots:
            direct[o] = True
        while todo:
            o, kind = todo.pop()
            seen = seen_run if kind == "run" else seen_build
            if o in seen:
                continue
            seen[o] = True
            deps = makefile_deps(os.path.join(ports_tree, o, "Makefile"), unconditional)
            if deps is None:
                unseen.add(o)
                continue
            for d in deps[0]:
                todo.append((d, kind))
            if kind == "run":  # build dependencies of runtime packages are listed apart
                for d in deps[1]:
                    todo.append((d, "build"))
        def wrap(s):
            c = {}
            names = {}
            for o in s:
                e = eco_of_origin(o)
                if e:
                    c[e] = c.get(e, 0) + 1
                    names.setdefault(e, []).append(o)
            return c, {k: sorted(v) for k, v in names.items()}
        rc, rn = wrap(seen_run)
        bc, bn = wrap({o for o in seen_build if o not in seen_run})
        res[name] = {"roots": sorted(roots), "runtime_closure_size": len(seen_run),
                     "runtime_wrappers": rc, "runtime_wrapper_origins": rn,
                     "build_only_closure_size": len([o for o in seen_build if o not in seen_run]),
                     "build_only_wrappers": bc, "build_only_wrapper_origins": bn, "unread": sorted(unseen)}
    return res


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--tree", required=True)
    ap.add_argument("--ports-tree")
    ap.add_argument("--manifests")
    ap.add_argument("--format", choices=("text", "json"), default="text")
    a = ap.parse_args(argv)
    out = {"index": measure_index(a.tree), "imported": measure_imported(a.tree)}
    if a.ports_tree:
        md = a.manifests or os.path.join(a.tree, "profiles")
        out["closure"] = measure_closure(a.tree, a.ports_tree, md)
        out["closure_unconditional"] = measure_closure(a.tree, a.ports_tree, md, True)
    if a.format == "json":
        json.dump(out, sys.stdout, indent=1, sort_keys=True)
        print()
        return 0
    i, m = out["index"], out["imported"]
    print("INDEX: %d origins; wrappers %d; by ecosystem %s" % (i["total"], i["wrappers"], json.dumps(i["by_ecosystem"], sort_keys=True)))
    print("IMPORTED: %d port packages; by system %s" % (m["port_packages"], json.dumps(m["by_system"], sort_keys=True)))
    print("  language wrappers %d %s; with patch files %d; classes %s" % (
        m["wrapper_packages"], json.dumps(m["wrappers_by_ecosystem"], sort_keys=True), m["wrappers_with_patches"], json.dumps(m["patch_classes"], sort_keys=True)))
    for p in m["patched"]:
        if p["class"] in ("source", "metadata-other", "tests-only") and p["os_marker"]:
            print("  candidate OS patch: %-40s %-8s %s" % (p["pkg"], p["class"], ",".join(p["patches"])))
    for key in ("closure_unconditional", "closure"):
        label = "UNCONDITIONAL" if key.endswith("unconditional") else "ANY-LINE"
        for name, c in out.get(key, {}).items():
            print("CLOSURE/%s %s: %d port roots; runtime closure %d origins; wrappers %s; build-only closure %d, wrappers %s; unread %d" % (
                label, name, len(c["roots"]), c["runtime_closure_size"], json.dumps(c["runtime_wrappers"], sort_keys=True),
                c["build_only_closure_size"], json.dumps(c["build_only_wrappers"], sort_keys=True), len(c["unread"])))
            for e, names in sorted(c["runtime_wrapper_origins"].items()):
                print("  runtime %s: %s" % (e, " ".join(names)))
            for e, names in sorted(c["build_only_wrapper_origins"].items()):
                print("  build-only %s: %s" % (e, " ".join(names)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
