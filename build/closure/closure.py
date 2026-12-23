#!/usr/bin/env python3
"""Required-closure status for Daemonarchy 1.7 (DIST-002 / MONO-001).

The required closure is the union of the roots of the ``base`` and ``desktop`` manifests (desktop includes base),
resolved for each architecture. This tool reads those manifests with ``manifest.py`` and says, for every root and every
``world:members`` member, where it stands in the monorepo: imported, in an open pull request, slice not landed, kept
out on purpose, provided by source (source wins over ports), unconverted, or unresolved.

It only states what its inputs show and lists what it cannot see. It never guesses: a root it cannot find in any input
is "unresolved", never "imported".

Inputs (all optional except --tree):
  --tree DIR          checkout of the monorepo (main). Presence of files is checked here.
  --manifests DIR     directory with *.manifest.json (default: DIR/profiles).
  --pending PATH      provenance TSV (or directory of them) taken from an open pull request branch; repeatable.
  --ports-tree DIR    a ports tree, to tell "port exists but is not converted" from "port not found anywhere".
  --graph FILE        JSON {label: [dep labels]} dumped from Bazel; adds the transitive Bazel closure.
Stdlib only.
"""
import argparse
import csv
import glob
import json
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import manifest as mf  # noqa: E402

REQUIRED = ("base", "desktop")
ARCHES = ("amd64", "aarch64")

# Order of states from "done" to "unknown". Anything not "imported" needs work or a decision.
IMPORTED = "imported"
PENDING = "in-open-pr"
NOT_LANDED = "slice-not-landed"
LEFT = "left-behind"
SRC_WINS = "src-wins"
UNCONVERTED = "unconverted"
UNRESOLVED = "unresolved"
MISSING = "missing"
STATES = (IMPORTED, SRC_WINS, PENDING, NOT_LANDED, UNCONVERTED, MISSING, LEFT, UNRESOLVED)

# Operator decisions, 2026-12-20: kernel-module ports live under //pkgs/drivers, and the package-manager ports are replaced
# by the make and pkg shims instead of being imported.
REPLACED_BY_SHIM = {"ports-mgmt/daemonarchy-pkg", "ports-mgmt/octopkg"}
REPLACED = "replaced-by-shim"
STATES = STATES + (REPLACED,)


def is_kmod(origin):
    """Kernel-module ports (name contains kmod) are homed under //pkgs/drivers, not elsewhere in //pkgs."""
    return "kmod" in origin.rsplit("/", 1)[-1]


# Classification dispositions (docs/roadmap/monorepo-world-member-classification.tsv). Proposals, not operator decisions.
VALIDATION_ONLY = ("test-only",)
NEEDS_DECISION = ("drop-candidate", "replace-by-intent")


def read_tsv_provenance(paths):
    """Return {old_path: (new_path, source_file)} from importer provenance TSVs."""
    out = {}
    files = []
    for p in paths:
        files.extend(sorted(glob.glob(os.path.join(p, "**", "*.tsv"), recursive=True)) if os.path.isdir(p) else [p])
    for f in files:
        with open(f, encoding="utf-8") as fh:
            for line in fh:
                if line.startswith("#") or not line.strip():
                    continue
                cols = line.rstrip("\n").split("\t")
                if len(cols) >= 2:
                    out[cols[1]] = (cols[0], os.path.basename(f))
    return out


def load_json(path):
    with open(path, encoding="utf-8") as fh:
        return json.load(fh)


def load_classification(path):
    with open(path, encoding="utf-8") as fh:
        return list(csv.DictReader(fh, delimiter="\t"))


class Inputs:
    def __init__(self, tree, pending=(), ports_tree=None, graph=None):
        self.tree = tree
        self.ports_tree = ports_tree
        self.prov = read_tsv_provenance([os.path.join(tree, "build/fetch/provenance")])
        self.pending = read_tsv_provenance(list(pending)) if pending else {}
        self.pending = {k: v for k, v in self.pending.items() if k not in self.prov}
        self.ports = load_json(os.path.join(tree, "build/ports/ports_index.json"))
        self.pathmap = load_json(os.path.join(tree, "build/fetch/freebsd-path-map.json"))
        self.classes = load_classification(os.path.join(tree, "docs/roadmap/monorepo-world-member-classification.tsv"))
        self.by_label = {}
        for row in self.classes:
            self.by_label.setdefault(row["label"], []).append(row)
        # port origins whose job a source component does (disposition dedupe-with-port): "source wins over ports".
        self.src_wins = {}
        for row in self.classes:
            if row["disposition"] == "dedupe-with-port" and row["port_or_note"]:
                self.src_wins.setdefault(row["port_or_note"], row["label"])
        self.graph = load_json(graph) if graph else None
        self._rules = sorted(
            (r for r in self.pathmap["prefix_rules"] if r["from_repo"] == "daemonarchy-src"),
            key=lambda r: -len(r["from_prefix"]),
        )

    def exists(self, rel):
        return os.path.exists(os.path.join(self.tree, rel))

    def excluded(self, old):
        for e in self.pathmap["exclude"]:
            if e["from_repo"] == "daemonarchy-src" and (old == e["prefix"] or old.startswith(e["prefix"] + "/")):
                if not any(old.startswith(x) for x in e.get("except", [])):
                    return e["reason"]
        return None

    def rule_target(self, old):
        for r in self._rules:
            if old.startswith(r["from_prefix"]):
                return r["to_prefix"]
        return None


def package_of(label):
    m = re.match(r"^//([^:]*)(?::(.*))?$", label)
    if not m:
        return None, None
    pkg = m.group(1)
    return pkg, m.group(2) or pkg.rsplit("/", 1)[-1]


def build_file(directory):
    for n in ("BUILD.bazel", "BUILD"):
        if os.path.exists(os.path.join(directory, n)):
            return os.path.join(directory, n)
    return None


def world_member(inp, label):
    """State of one old-layout world member label such as //bin/cat:cat."""
    pkg, _ = package_of(label)
    old = pkg + "/BUILD.bazel"
    if old in inp.prov:
        new = inp.prov[old][0]
        if inp.exists(new):
            return IMPORTED, new
        return MISSING, "provenance says %s but the file is not in the tree" % new
    if old in inp.pending:
        return PENDING, inp.pending[old][0]
    why = inp.excluded(pkg)
    if why:
        return LEFT, why
    tgt = inp.rule_target(old)
    if tgt:
        return NOT_LANDED, "maps to %s" % tgt
    return UNRESOLVED, "no import slice or path rule covers %s" % pkg


def bazel_ref(inp, label):
    pkg, name = package_of(label)
    if pkg is None:
        return UNRESOLVED, "label %s is not a //pkg:name label this tool can evaluate" % label
    d = os.path.join(inp.tree, pkg)
    bf = build_file(d)
    if not bf:
        # a new-layout label that names a package not yet imported might still be an old-layout member
        st, detail = world_member(inp, label)
        if st != UNRESOLVED:
            return st, detail
        return MISSING, "no BUILD file in %s" % pkg
    with open(bf, encoding="utf-8", errors="replace") as fh:
        text = fh.read()
    if re.search(r'name\s*=\s*"%s"' % re.escape(name), text) or re.search(r"exports_files\([^)]*\"%s\"" % re.escape(name), text):
        return IMPORTED, "%s defines %s" % (os.path.relpath(bf, inp.tree), name)
    return MISSING, "%s has no target %s" % (os.path.relpath(bf, inp.tree), name)


def port_ref(inp, origin):
    if origin in REPLACED_BY_SHIM:
        return REPLACED, "replaced by the make and pkg shims; not imported (operator decision)"
    st, detail = port_state(inp, origin)
    if is_kmod(origin) and st not in (IMPORTED, SRC_WINS):
        detail += "; belongs under //pkgs/drivers (operator decision)"
    return st, detail


# Port origins that are a version alias of a differently named native package (the ports tree has a meta or versioned port; the
# monorepo imports the one component it points at).  Each entry is checked for a BUILD file like any other candidate.
NATIVE_ALIASES = {
    "lang/lua54": "pkgs/lang/lua",  # pkgs/lang/lua builds Lua 5.4.8 (lua54, luac54, liblua-5.4)
    "lang/python3": "pkgs/lang/python312",  # the ports meta port lang/python3 points at python312
}


def native_dir(inp, origin):
    """The native pkgs/ (or drivers/) directory that provides a port origin, or None.

    Mapping rule, first hit wins, and only a directory with a BUILD file counts: (1) pkgs/<origin> (category/name as in the ports
    tree); (1b) an explicit alias for a version-alias origin (NATIVE_ALIASES); (2) pkgs/drivers/<name>, with and without the -kmod suffix, for kernel-module origins (the sys/modules layout); (3) pkgs/<category>/<name> for the one category that holds a unique
    directory called <name> (a port moved to another category while keeping its name). A name found in several categories is
    ambiguous and is not guessed.
    """
    name = origin.rsplit("/", 1)[-1]
    cands = ["pkgs/" + origin]
    if origin in NATIVE_ALIASES:
        cands.append(NATIVE_ALIASES[origin])
    if is_kmod(origin):
        cands += ["pkgs/drivers/" + name, "pkgs/drivers/" + name.replace("-kmod", "")]
    for c in cands:
        if build_file(os.path.join(inp.tree, c)):
            return c
    found = []
    pk = os.path.join(inp.tree, "pkgs")
    if os.path.isdir(pk):
        for cat in sorted(os.listdir(pk)):
            c = "pkgs/%s/%s" % (cat, name)
            if build_file(os.path.join(inp.tree, c)):
                found.append(c)
    return found[0] if len(found) == 1 else None


def port_state(inp, origin):
    ent = inp.ports.get(origin)
    if ent:
        pkg = ent.get("pkg")
        if pkg and build_file(os.path.join(inp.tree, pkg)):
            return IMPORTED, pkg
        newb = (pkg or "") + "/BUILD.bazel"
        for old, (new, _) in inp.pending.items():
            if new == newb:
                return PENDING, pkg
        return NOT_LANDED, "index converts it to %s but the package is not in the tree" % pkg
    native = native_dir(inp, origin)
    if native:
        return IMPORTED, "%s (native import)" % native
    if origin in inp.src_wins:
        return SRC_WINS, "source component %s provides it (source wins over ports)" % inp.src_wins[origin]
    if inp.ports_tree and os.path.exists(os.path.join(inp.ports_tree, origin, "Makefile")):
        return UNCONVERTED, "port exists in the ports tree, not in the converted index"
    where = "converted index and classification" + ("" if inp.ports_tree else " (no --ports-tree given)")
    return UNRESOLVED, "not in %s" % where


def eval_ref(inp, ref):
    if ref.startswith("bazel:"):
        return bazel_ref(inp, ref[len("bazel:"):])
    if ref.startswith("port:"):
        return port_ref(inp, ref[len("port:"):])
    return UNRESOLVED, "unknown ref scheme"


def member_arches(row):
    return {"WORLD_MEMBERS": ARCHES, "WORLD_MEMBERS_AMD64": ("amd64",), "WORLD_MEMBERS_AARCH64": ("aarch64",)}[row["list"]]


TESTPKG = re.compile(r"(^|/)tests?(/|$)")


def tier(row):
    """world = needed by the world build; validation = tests; decision = the classification asks the operator.
    A package under a tests/ directory is validation even when the classification says "move" (heuristic, reported)."""
    d = row["disposition"]
    if d in VALIDATION_ONLY or TESTPKG.search(package_of(row["label"])[0] or ""):
        return "validation"
    if d in NEEDS_DECISION:
        return "decision"
    return "world"


def compute(inp, manifest_dir):
    finder = mf.Finder([manifest_dir])
    rows = []  # one dict per (ref, arch)
    resolved = {}
    for name in REQUIRED:
        for arch in ARCHES:
            resolved[(name, arch)] = mf.resolve(finder, name, arch)
    # manifest roots (non-world)
    seen = {}
    for (name, arch), res in sorted(resolved.items()):
        for root in res["roots"]:
            ref = root["ref"]
            if ref == "world:members":
                continue
            key = ref
            if key not in seen:
                st, detail = eval_ref(inp, ref)
                kind = "port" if ref.startswith("port:") else "bazel"
                seen[key] = {"ref": ref, "kind": kind, "state": st, "detail": detail, "from": root["from"],
                             "manifests": set(), "arches": set(), "tier": "installer-base" if root["from"] == "base" else "desktop",
                             "home": "//pkgs/drivers" if ref.startswith("port:") and is_kmod(ref[5:]) else "//pkgs"}
            seen[key]["manifests"].add(name)
            seen[key]["arches"].add(arch)
    roots = []
    for r in seen.values():
        r["manifests"] = sorted(r["manifests"])
        r["arches"] = sorted(r["arches"])
        roots.append(r)
    bdeps = {}
    for (name, arch), res in resolved.items():
        for b in res["build_dependencies"]:
            e = bdeps.setdefault(b["ref"], {"ref": b["ref"], "arches": set()})
            e["arches"].add(arch)
    builddeps = []
    for ref, e in sorted(bdeps.items()):
        st, detail = eval_ref(inp, ref)
        builddeps.append({"ref": ref, "state": st, "detail": detail, "arches": sorted(e["arches"])})
    # world members
    members = []
    for row in inp.classes:
        st, detail = world_member(inp, row["label"])
        members.append({"label": row["label"], "state": st, "detail": detail, "tier": tier(row),
                        "disposition": row["disposition"], "stratum": row["stratum"], "arches": list(member_arches(row)),
                        "pkg": package_of(row["label"])[0]})
    return roots, builddeps, members, resolved


def transitive(inp, roots, members):
    """Bazel dependency closure from the imported/known roots over --graph; returns labels with state."""
    if inp.graph is None:
        return None
    start = [r["ref"][len("bazel:"):] for r in roots if r["ref"].startswith("bazel:")] + [m["label"] for m in members if m["tier"] == "world"]
    seen, todo, out = set(), list(start), []
    while todo:
        lab = todo.pop()
        if lab in seen:
            continue
        seen.add(lab)
        st, detail = bazel_ref(inp, lab)
        out.append({"label": lab, "state": st, "detail": detail})
        todo.extend(d for d in inp.graph.get(lab, []) if d.startswith("//"))
    return sorted(out, key=lambda x: x["label"])


def slice_of(pkg):
    """Old top-level directory (bin, sbin, lib, usr.bin, cddl, ...) used to group missing members; sys splits into
    sys/modules (kernel modules) and the rest of sys."""
    parts = pkg.split("/")
    if parts[0] == "sys":
        return "sys/modules" if parts[1:2] == ["modules"] else "sys"
    return parts[0]


def summarize(roots, builddeps, members):
    def count(items, key="state"):
        c = {}
        for i in items:
            c[i[key]] = c.get(i[key], 0) + 1
        return c

    out = {"roots": count(roots), "build_dependencies": count(builddeps)}
    out["world_members"] = {}
    for t in ("world", "validation", "decision"):
        out["world_members"][t] = count([m for m in members if m["tier"] == t])
    return out


def priorities(roots, builddeps, members):
    """Ordered work list. First world build = world-tier members; first installer closure = base roots + world;
    desktop = desktop roots; validation = test-only and decision items."""
    todo_states = (NOT_LANDED, PENDING, MISSING, UNCONVERTED, UNRESOLVED)
    p = []
    groups = {}
    for m in members:
        if m["tier"] == "world" and m["state"] in todo_states:
            g = groups.setdefault(slice_of(m["pkg"]), {"slice": slice_of(m["pkg"]), "missing": 0, "pending": 0, "unresolved": 0})
            g["pending" if m["state"] == PENDING else "unresolved" if m["state"] == UNRESOLVED else "missing"] += 1
    world = sorted(groups.values(), key=lambda g: -(g["missing"] + g["pending"] + g["unresolved"]))
    p.append({"step": 1, "for": "first world build", "what": "world-tier members not on main, grouped by source directory", "groups": world})
    p.append({"step": 2, "for": "first installer closure (base)", "what": "base roots not imported",
              "items": [r["ref"] for r in roots if r["tier"] == "installer-base" and r["state"] not in (IMPORTED, SRC_WINS, REPLACED)]})
    p.append({"step": 3, "for": "build tooling for the builders", "what": "build dependencies not imported",
              "items": [b["ref"] for b in builddeps if b["state"] not in (IMPORTED, SRC_WINS)]})
    p.append({"step": 4, "for": "first desktop closure", "what": "desktop roots not imported",
              "items": [r["ref"] for r in roots if r["tier"] == "desktop" and r["state"] not in (IMPORTED, SRC_WINS, REPLACED)]})
    p.append({"step": 5, "for": "validation only", "what": "test-only members not on main",
              "count": sum(1 for m in members if m["tier"] == "validation" and m["state"] not in (IMPORTED, LEFT))})
    p.append({"step": 6, "for": "operator decision", "what": "drop-candidate and replace-by-intent members",
              "items": [m["label"] for m in members if m["tier"] == "decision" and m["state"] not in (IMPORTED, LEFT)]})
    return p


CANNOT_SEE = [
    "Bazel dependencies between targets: without --graph (a bazel query dump) only the manifest roots and world members are evaluated, not what they depend on.",
    "Whether an imported package builds or its outputs match the old tree (that is the stagecmp check, not this tool).",
    "Open pull requests unless their provenance TSVs are given with --pending.",
    "Ports not in the converted index unless --ports-tree is given; a port in neither is reported unresolved, not guessed.",
    "Runtime dependencies of ports roots (their pkg-plist and run depends); the closure here is the roots the manifests name.",
]


def render_text(roots, builddeps, members, summary, prios, trans):
    w = []
    w.append("REQUIRED CLOSURE = union of manifests %s, for %s" % (" + ".join(REQUIRED), ", ".join(ARCHES)))
    w.append("")
    w.append("Manifest roots (%d)" % len(roots))
    for st in STATES:
        grp = [r for r in roots if r["state"] == st]
        for r in sorted(grp, key=lambda r: r["ref"]):
            w.append("  %-17s %-9s %-34s %s" % (st, r["tier"], r["ref"], r["detail"]))
    w.append("")
    w.append("Build dependencies (separate; not part of the shipped closure)")
    for b in builddeps:
        w.append("  %-17s %-34s %s" % (b["state"], b["ref"], b["detail"]))
    w.append("")
    w.append("world:members (%d classified)" % len(members))
    for t, c in summary["world_members"].items():
        w.append("  %-11s %s" % (t, ", ".join("%s=%d" % (k, v) for k, v in sorted(c.items())) or "none"))
    w.append("")
    w.append("Summary: roots %s" % ", ".join("%s=%d" % kv for kv in sorted(summary["roots"].items())))
    if trans is not None:
        c = {}
        for t in trans:
            c[t["state"]] = c.get(t["state"], 0) + 1
        w.append("Transitive Bazel closure (%d labels): %s" % (len(trans), ", ".join("%s=%d" % kv for kv in sorted(c.items()))))
    w.append("")
    w.append("Priorities (order confirmed by the operator, 2026-12-20)")
    for s in prios:
        w.append("  %d. %s: %s" % (s["step"], s["for"], s["what"]))
        for g in s.get("groups", [])[:40]:
            w.append("       %-22s missing=%d in-open-pr=%d unresolved=%d" % (g["slice"], g["missing"], g["pending"], g["unresolved"]))
        for i in s.get("items", [])[:60]:
            w.append("       %s" % i)
        if "count" in s:
            w.append("       %d members" % s["count"])
    w.append("")
    w.append("Not visible to this tool")
    for c in CANNOT_SEE:
        w.append("  - " + c)
    return "\n".join(w) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--tree", required=True)
    ap.add_argument("--manifests")
    ap.add_argument("--pending", action="append", default=[])
    ap.add_argument("--ports-tree")
    ap.add_argument("--graph")
    ap.add_argument("--format", choices=("text", "json", "tsv"), default="text")
    ap.add_argument("--out")
    a = ap.parse_args(argv)
    try:
        inp = Inputs(a.tree, a.pending, a.ports_tree, a.graph)
        roots, builddeps, members, _ = compute(inp, a.manifests or os.path.join(a.tree, "profiles"))
    except (mf.ManifestError, OSError, ValueError, KeyError) as e:
        print("closure.py: %s" % e, file=sys.stderr)
        return 2
    trans = transitive(inp, roots, members)
    summary = summarize(roots, builddeps, members)
    prios = priorities(roots, builddeps, members)
    if a.format == "json":
        text = json.dumps({"required": list(REQUIRED), "arches": list(ARCHES), "roots": roots, "build_dependencies": builddeps,
                           "members": members, "transitive": trans, "summary": summary, "priorities": prios,
                           "cannot_see": CANNOT_SEE}, indent=1, sort_keys=True) + "\n"
    elif a.format == "tsv":
        lines = ["kind\tref\tstate\ttier\tdetail"]
        lines += ["root\t%s\t%s\t%s\t%s" % (r["ref"], r["state"], r["tier"], r["detail"]) for r in roots]
        lines += ["builddep\t%s\t%s\t-\t%s" % (b["ref"], b["state"], b["detail"]) for b in builddeps]
        lines += ["member\t%s\t%s\t%s\t%s" % (m["label"], m["state"], m["tier"], m["detail"]) for m in members]
        text = "\n".join(lines) + "\n"
    else:
        text = render_text(roots, builddeps, members, summary, prios, trans)
    if a.out:
        with open(a.out, "w", encoding="utf-8") as fh:
            fh.write(text)
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
