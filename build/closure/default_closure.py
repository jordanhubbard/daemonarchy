#!/usr/bin/env python3
"""Default-enabled closure of the base and desktop manifests, one row per component (DIST-002 / MONO-001).

Default-enabled means what the manifests' own ``roots`` name for an architecture, plus the ``//:world`` members. Parts
a user adds later (``components`` the installer offers, anything installed through the app workflow) are listed apart.
Operator decisions of 2026-12-21: no MTA and no share/mk in the default set; both are marked optional here.

Read-only and static: no make. Inputs: a monorepo checkout (--tree), optionally a ports tree (--ports-tree, for
dependencies read from Makefile *_DEPENDS lines) and open pull requests (--pr NUMBER=FILELIST [--pending NUMBER=DIR]
with the provenance TSVs of that PR). What it cannot see is printed with the result. Stdlib only.
"""
import argparse
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "deps"))
import closure as cl  # noqa: E402
import manifest as mf  # noqa: E402
import measure_wrappers as mw  # noqa: E402

ARCHES = ("amd64", "aarch64")
WRAPPER_PREFIXES = ("py-", "p5-", "rubygem-")

# Operator decision 2026-12-21: not part of the default set. Old-layout package directories of //:world members.
OPTIONAL_MTA = ("usr.sbin/sendmail", "usr.sbin/mailwrapper", "usr.sbin/makemap", "usr.sbin/editmap", "usr.sbin/praliases",
                "usr.sbin/mailstats", "lib/libmilter", "libexec/mail.local", "libexec/smrsh", "libexec/dma",
                "usr.bin/vacation", "bin/rmail")
OPTIONAL_REASON = {"mta": "no MTA in the default set (operator 2026-12-21)", "share-mk": "share/mk is not default (operator 2026-12-21)"}


def optional_kind(pkg):
    for p in OPTIONAL_MTA:
        if pkg == p or pkg.startswith(p + "/"):
            return "mta"
    if pkg == "share/mk" or pkg.startswith("share/mk/"):
        return "share-mk"
    return None


class Prs:
    """Open pull requests: changed file lists and the provenance of their imports."""

    def __init__(self, files, pending):
        self.files = {}
        for n, p in files.items():
            with open(p, encoding="utf-8") as f:
                self.files[n] = set(l.strip() for l in f if l.strip())
        self.prov = {n: cl.read_tsv_provenance([p]) for n, p in pending.items()}

    def touching(self, prefix):
        return sorted(n for n, fs in self.files.items() if any(f.startswith(prefix) for f in fs))

    def kinds(self, n, prefix):
        return {f[len(prefix):].split("/")[0] for f in self.files[n] if f.startswith(prefix)}

    def imports_old(self, old):
        return sorted(n for n, pv in self.prov.items() if old in pv)


def port_status(inp, prs, origin):
    """(status, owner, detail) for a port origin. Status: unpacked, fetch-pin, wrapper, in monorepo, missing."""
    pkg = "pkgs/" + origin
    base = origin.rsplit("/", 1)[-1]
    wrapper = base.startswith(WRAPPER_PREFIXES)

    def kind_of(path_exists):
        if path_exists("SOURCE.json"):
            return "unpacked"
        bf = cl.build_file(os.path.join(inp.tree, pkg))
        if bf:
            with open(bf, encoding="utf-8", errors="replace") as f:
                t = f.read()
            return "fetch-pin" if "@ports_hub" in t else "in monorepo"
        return None

    k = kind_of(lambda n: os.path.exists(os.path.join(inp.tree, pkg, n)))
    if k:
        return ("wrapper" if wrapper else k), "main", pkg
    pr = prs.touching(pkg + "/")
    if pr:
        kinds = set().union(*(prs.kinds(n, pkg + "/") for n in pr))
        pk = "unpacked" if "SOURCE.json" in kinds else "fetch-pin" if "BUILD.bazel" in kinds else "in monorepo"
        return ("wrapper" if wrapper else pk) + " (open PR)", " ".join("PR #%d" % n for n in pr), pkg
    st, detail = cl.port_state(inp, origin)
    if st == cl.SRC_WINS:
        return "in monorepo", "src", detail
    return "missing", "none visible", detail


def unmet_deps(inp, prs, ports_tree, origin, memo, union=None):
    """Unconditional dependencies (RUN, LIB, BUILD) of an origin that are missing, transitively: (direct, count)."""
    if not ports_tree:
        return None, None
    seen, todo, missing, direct = {origin}, [origin], set(), []
    while todo:
        o = todo.pop()
        d = mw.makefile_deps(os.path.join(ports_tree, o, "Makefile"), True, False)
        if not d:
            continue
        for dep in sorted(d[0] | d[1]):
            if dep in seen:
                continue
            seen.add(dep)
            if dep not in memo:
                memo[dep] = port_status(inp, prs, dep)[0]
            if memo[dep] == "missing":
                missing.add(dep)
                if union is not None:
                    union.setdefault(dep, set()).add(origin)
                if o == origin:
                    direct.append(dep)
            todo.append(dep)
    return direct, len(missing)


def compute(tree, ports_tree, manifest_dir, prs, union=None):
    inp = cl.Inputs(tree, [], ports_tree)
    finder = mf.Finder([manifest_dir])
    rows, memo = {}, {}
    for name in ("base", "desktop"):
        for arch in ARCHES:
            res = mf.resolve(finder, name, arch)
            optional_roots = set()
            for c in res.get("components", []):
                optional_roots.update(c["roots"])
            for root in res["roots"]:
                ref = root["ref"]
                if ref == "world:members":
                    continue
                key = ref
                if key not in rows:
                    rows[key] = {"ref": ref, "manifests": set(), "arches": set(), "conditional": False, "from": root["from"]}
                rows[key]["manifests"].add(name)
                rows[key]["arches"].add(arch)
                if ref in optional_roots:
                    rows[key]["conditional"] = True
    out = []
    for r in rows.values():
        ref = r["ref"]
        if ref.startswith("port:"):
            origin = ref[5:]
            status, owner, detail = port_status(inp, prs, origin)
            direct, count = (unmet_deps(inp, prs, ports_tree, origin, memo, union) if status.startswith("missing") or "open PR" in status else (None, None))
            src = "ports"
        else:
            st, detail = cl.bazel_ref(inp, ref[len("bazel:"):])
            status = "in monorepo" if st == cl.IMPORTED else "missing"
            owner = "main" if st == cl.IMPORTED else "none visible"
            origin, src, direct, count = ref[len("bazel:"):], "monorepo", None, None
        out.append({"component": ref, "origin": origin, "source": src, "status": status, "owner": owner, "detail": detail,
                    "arches": sorted(r["arches"]), "manifests": sorted(r["manifests"]), "conditional": r["conditional"],
                    "blocking_direct": direct, "blocking_total": count})
    members = []
    for row in inp.classes:
        pkg = cl.package_of(row["label"])[0]
        old = pkg + "/BUILD.bazel"
        st, detail = cl.world_member(inp, row["label"])
        owner = "main" if st == cl.IMPORTED else ""
        if st != cl.IMPORTED:
            p = prs.imports_old(old)
            if p:
                st, owner = cl.PENDING, " ".join("PR #%d" % n for n in p)
        members.append({"label": row["label"], "pkg": pkg, "state": st, "owner": owner, "tier": cl.tier(row),
                        "disposition": row["disposition"], "arches": list(cl.member_arches(row)), "optional": optional_kind(pkg)})
    return sorted(out, key=lambda x: (x["status"], x["component"])), members


def summarise_members(members):
    groups = {}
    for m in members:
        if m["tier"] != "world":
            continue
        key = ("optional:" + m["optional"]) if m["optional"] else cl.slice_of(m["pkg"])
        g = groups.setdefault(key, {"group": key, "imported": 0, "left-behind": 0, "pending": 0, "not-landed": 0, "unresolved": 0, "owners": set()})
        s = m["state"]
        g[{"imported": "imported", "left-behind": "left-behind", "in-open-pr": "pending", "slice-not-landed": "not-landed"}.get(s, "unresolved")] += 1
        if s == cl.PENDING and m["owner"]:
            g["owners"].add(m["owner"])
    for g in groups.values():
        g["owners"] = sorted(g["owners"])
    return sorted(groups.values(), key=lambda g: (-(g["not-landed"] + g["pending"] + g["unresolved"]), g["group"]))


def to_markdown(rows, groups):
    w = ["| Component | Origin | Arch | Status | Owner | Blocking dependencies |", "|---|---|---|---|---|---|"]
    for r in rows:
        if r["conditional"]:
            continue
        arch = "both" if len(r["arches"]) == 2 else r["arches"][0]
        if r["blocking_total"] is None:
            blk = "none" if not r["status"].startswith("missing") else "ports tree not read"
        else:
            blk = ("%d missing: %s" % (r["blocking_total"], ", ".join(r["blocking_direct"][:6])) + (" ..." if len(r["blocking_direct"]) > 6 else "")) if r["blocking_total"] else "none"
        w.append("| `%s` | %s | %s | %s | %s | %s |" % (r["component"], r["origin"], arch, r["status"], r["owner"], blk))
    w += ["", "| `//:world` group | on main | in open PR | not landed | left behind | PRs |", "|---|---|---|---|---|---|"]
    for g in groups:
        w.append("| %s | %d | %d | %d | %d | %s |" % (g["group"], g["imported"], g["pending"], g["not-landed"] + g["unresolved"], g["left-behind"], ", ".join(g["owners"]) or "-"))
    return "\n".join(w) + "\n"


CANNOT_SEE = [
    "Whether an imported package is wired into //:world or builds: see monorepo-import-status.md and the stagecmp checks.",
    "Which agent owns unmerged work: only open pull requests are visible, so 'none visible' means no open PR touches the package, not that nobody is assigned.",
    "Dependencies named through Makefile variables or USES= implications; option-added dependencies (only unconditional plain *_DEPENDS lines are read).",
    "Hardware- and user-selected components are listed apart and not resolved for dependencies.",
]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--tree", required=True)
    ap.add_argument("--ports-tree")
    ap.add_argument("--manifests")
    ap.add_argument("--pr", action="append", default=[], metavar="N=FILELIST")
    ap.add_argument("--pending", action="append", default=[], metavar="N=DIR")
    ap.add_argument("--format", choices=("json", "md"), default="md")
    a = ap.parse_args(argv)
    try:
        prs = Prs({int(x.split("=", 1)[0]): x.split("=", 1)[1] for x in a.pr}, {int(x.split("=", 1)[0]): x.split("=", 1)[1] for x in a.pending})
        union = {}
        rows, members = compute(a.tree, a.ports_tree, a.manifests or os.path.join(a.tree, "profiles"), prs, union)
    except (mf.ManifestError, OSError, ValueError, KeyError) as e:
        print("default_closure.py: %s" % e, file=sys.stderr)
        return 2
    groups = summarise_members(members)
    if a.format == "json":
        json.dump({"components": rows, "members": members, "groups": groups, "cannot_see": CANNOT_SEE,
                   "unmet": {o: sorted(r) for o, r in sorted(union.items())}}, sys.stdout, indent=1, sort_keys=True)
        print()
    else:
        sys.stdout.write(to_markdown(rows, groups))
    return 0


if __name__ == "__main__":
    sys.exit(main())
