#!/usr/bin/env python3
"""Static check that the package labels in pkgs/**/BUILD.bazel resolve (MONO-001): //pkgs/... and //third_party/... must name a
package that has a BUILD file, and a `:pkg` target (the converted-port target) must be defined in it. It is the cheap stand-in for
`bazel build --nobuild //pkgs/...`, which reports the same breakage after a long analysis, so CI can run this one first.

    check_labels.py [--tree .] [--fix]

--fix rewrites a label whose package moved (the one other directory with the same name) ; labels it cannot place are listed and exit status 1 is returned either way while any remain.
"""
import argparse
import os
import re
import sys

LABEL = re.compile(r'"//((?:pkgs|third_party)/[^":%]+)(?::([^"]+))?"')


def ignored(tree):
    """Directories .bazelignore keeps out of the build (their BUILD files are not loaded, so not checked and not a valid target)."""
    out = set()
    try:
        for line in open(os.path.join(tree, ".bazelignore"), encoding="utf-8"):
            line = line.strip()
            if line and not line.startswith("#"):
                out.add(line.rstrip("/"))
    except OSError:
        pass
    return out


def scan(tree):
    pk = {}
    ign = ignored(tree)
    for root, _dirs, files in os.walk(os.path.join(tree, "pkgs")):
        if "BUILD.bazel" in files and os.path.relpath(root, tree) not in ign:
            pk[os.path.relpath(root, tree)] = open(os.path.join(root, "BUILD.bazel"), encoding="utf-8", errors="replace").read()
    for root, _dirs, files in os.walk(os.path.join(tree, "third_party")):
        if "BUILD.bazel" in files and os.path.relpath(root, tree) not in ign:
            pk[os.path.relpath(root, tree)] = open(os.path.join(root, "BUILD.bazel"), encoding="utf-8", errors="replace").read()
    return pk


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tree", default=".")
    ap.add_argument("--fix", action="store_true")
    ap.add_argument("--closure", action="store_true", help="print the packages that depend, directly or not, on an unresolved label (for .bazelignore)")
    a = ap.parse_args()
    pk = scan(a.tree)
    byname = {}
    for p in pk:
        byname.setdefault(p.rsplit("/", 1)[-1], []).append(p)
    defines = lambda p, n: re.search(r'^\s+name = "%s"' % re.escape(n), pk[p], re.M) is not None
    unresolved = []
    for own, text in sorted(pk.items()):
        def sub(m):
            p, n = m.group(1), m.group(2)
            if p in pk:
                if n and n.startswith("files/") and not os.path.exists(os.path.join(a.tree, p, n)) and not defines(p, n):
                    unresolved.append((own, m.group(0)))
                    return m.group(0)
                if n == "pkg" and not defines(p, "pkg"):
                    # a converted port (port_build) needs PortInfo, which a native component does not provide: not rewritten
                    unresolved.append((own, m.group(0)))
                return m.group(0)
            cands = byname.get(p.rsplit("/", 1)[-1], [])
            if len(cands) == 1 and a.fix:
                q = cands[0]
                return '"//%s%s"' % (q, (":" + n) if n else "")
            unresolved.append((own, m.group(0)))
            return m.group(0)
        new = LABEL.sub(sub, text)
        if a.fix and new != text:
            open(os.path.join(a.tree, own, "BUILD.bazel"), "w", encoding="utf-8").write(new)
    # The legacy port machinery names tool packages in .bzl files (build/ports/toolchain.bzl: //pkgs/devel/gmake:pkg for every make-based port).
    # Converting such a package to a native one removes its :pkg target and breaks every wrapper that uses it, so check those references too.
    for root, _dirs, files in os.walk(os.path.join(a.tree, "build")):
        for fn in files:
            if not fn.endswith(".bzl"):
                continue
            path = os.path.join(root, fn)
            for m in LABEL.finditer(open(path, encoding="utf-8", errors="replace").read()):
                p, n = m.group(1), m.group(2)
                if p in pk and n == "pkg" and not defines(p, "pkg"):
                    unresolved.append((os.path.relpath(path, a.tree), m.group(0)))
    if a.fix:  # report what is left after the rewrite
        pk = scan(a.tree)
        unresolved = []
        for own, text in sorted(pk.items()):
            for m in LABEL.finditer(text):
                p, n = m.group(1), m.group(2)
                if p not in pk or (n == "pkg" and not defines(p, "pkg")) or (n and n.startswith("files/") and not os.path.exists(os.path.join(a.tree, p, n)) and not defines(p, n)):
                    unresolved.append((own, m.group(0)))
    if a.closure:
        broken = {o for o, _ in unresolved}
        while True:
            more = {o for o, t in pk.items() if o not in broken and any(m.group(1) in broken for m in LABEL.finditer(t))}
            if not more:
                break
            broken |= more
        print("\n".join(sorted(broken)))
        return 0
    for own, lab in unresolved:
        print("%s: unresolved %s" % (own, lab))
    print("%d unresolved label(s)" % len(unresolved))
    return 1 if unresolved else 0


if __name__ == "__main__":
    sys.exit(main())
