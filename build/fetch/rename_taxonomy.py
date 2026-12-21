#!/usr/bin/env python3
"""Apply build/fetch/taxonomy-map.tsv mechanically (MONO-001, docs/roadmap/monorepo-taxonomy.md).

    rename_taxonomy.py --dry-run            report moves, rewritten files and references that would break; change nothing
    rename_taxonomy.py --apply              rewrite references in place, move the component directories, stage with git add -A
    rename_taxonomy.py --check [--bazel]    verify a renamed tree: every new path exists, no old path remains, every label in
                                            the tree resolves (statically, and with --bazel through `bazel query`)

References rewritten: Bazel labels (//pkgs/core/ls:ls, @//kernel/core:x), repo relative paths (provenance TSVs, genpathmap output, the
path map, ports_index, manifests), world_members and nix lists.  Only text files with a known extension are touched.  A component is
the directory pkgs/<domain>/<name>, kernel/<name>, drivers/<group>/<name>, system|apps|third_party/<name>; everything below moves with it.
Standard library only.  Do not run --apply on main until the operator approves the map.
"""
import argparse
import csv
import os
import re
import subprocess
import sys
import tempfile
import time

TEXT_EXT = {".bazel", ".bzl", ".json", ".tsv", ".nix", ".tpl", ".py", ".sh", ".md", ".txt", ".yml", ".yaml", ".toml", ".files", ".lock", ".cfg"}
TEXT_NAMES = {"BUILD", "WORKSPACE"}
MAX_SIZE = 4 << 20
# A component path as it appears in a label or path: the (bounded) set of shapes of current components.
CAND = re.compile(
    r"(?:(?<=//)|(?<![\w./+@-]))"
    r"(pkgs/[\w.+-]+/[\w.+-]+|drivers/[\w.+-]+/[\w.+-]+|(?:kernel|system|apps|third_party)/[\w.+-]+)"
    r"(?![\w.+-])")
ROOTS = {"pkgs", "kernel", "drivers", "system", "apps", "third_party"}
LABEL = re.compile(r'"(//[\w./+-]+(?::[\w./+=-]+)?)"')


def load_map(path):
    with open(path, encoding="utf-8") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def reference_maps(rows):
    """(component path -> new path for every component that changes, pruned set, file label rewrites)."""
    comp, pruned, files = {}, set(), {}
    for r in rows:
        if r["kind"] == "pruned":
            pruned.add(r["current"])
        elif r["kind"] == "file":
            if r["current"] != r["new"]:
                files[r["current"]] = r["new"]
        elif r["current"] != r["new"]:
            comp[r["current"]] = r["new"]
    return comp, pruned, files


def file_label_pairs(files):
    out = []
    for old, new in files.items():
        out.append(("%s:%s" % (os.path.dirname(old), os.path.basename(old)), "%s:%s" % (os.path.dirname(new), os.path.basename(new))))
    return out


def rewrite_text(text, comp, label_pairs=()):
    """Return (new text, rewrite count, set of unmapped component paths referenced)."""
    n = [0]
    seen = set()

    def sub(m):
        c = m.group(1)
        if c in comp:
            n[0] += 1
            return comp[c]
        seen.add(c)
        return c
    out = CAND.sub(sub, text)
    for old, new in label_pairs:
        if old in out:
            n[0] += out.count(old)
            out = out.replace(old, new)
    return out, n[0], seen


def tracked_text_files(root):
    res = subprocess.run(["git", "-C", root, "ls-files", "-z"], capture_output=True, check=True)
    for p in res.stdout.decode().split("\0"):
        if not p:
            continue
        base = os.path.basename(p)
        if base in TEXT_NAMES or os.path.splitext(base)[1] in TEXT_EXT or base.startswith("BUILD"):
            fp = os.path.join(root, p)
            try:
                if os.path.isfile(fp) and not os.path.islink(fp) and os.path.getsize(fp) <= MAX_SIZE:
                    yield p
            except OSError:
                pass


def plan(root, rows):
    comp, pruned, files = reference_maps(rows)
    pairs = file_label_pairs(files)
    changes, total, pruned_refs, unmapped = {}, 0, {}, {}
    for p in tracked_text_files(root):
        try:
            with open(os.path.join(root, p), encoding="utf-8") as f:
                text = f.read()
        except (UnicodeDecodeError, OSError):
            continue
        out, n, seen = rewrite_text(text, comp, pairs)
        for c in seen & pruned:
            pruned_refs.setdefault(c, []).append(p)
        if out != text:
            changes[p] = out
            total += n
    return comp, pruned, files, changes, total, pruned_refs


def moves_of(root, comp, files):
    mv = [(o, n) for o, n in sorted(comp.items()) if os.path.isdir(os.path.join(root, o))]
    mv += [(o, n) for o, n in sorted(files.items()) if os.path.isfile(os.path.join(root, o))]
    return mv


def apply_moves(root, mv):
    """Two phase so a new name that is another component's old name cannot collide."""
    stage = tempfile.mkdtemp(prefix=".taxmv-", dir=root)
    try:
        for i, (o, n) in enumerate(mv):
            os.rename(os.path.join(root, o), os.path.join(stage, str(i)))
        for i, (o, n) in enumerate(mv):
            dst = os.path.join(root, n)
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            if os.path.exists(dst):
                raise SystemExit("destination exists: %s" % n)
            os.rename(os.path.join(stage, str(i)), dst)
    finally:
        try:
            os.rmdir(stage)
        except OSError:
            print("left staging directory %s (a move failed midway)" % stage, file=sys.stderr)


def cmd_plan(root, rows, apply):
    t0 = time.time()
    comp, pruned, files, changes, total, pruned_refs = plan(root, rows)
    mv = moves_of(root, comp, files)
    t1 = time.time()
    dup = {}
    for _, n in mv:
        dup[n] = dup.get(n, 0) + 1
    clash = [n for n, c in dup.items() if c > 1]
    print("directories to move: %d (%d components renamed incl. not yet imported), file moves: %d, files rewritten: %d, references rewritten: %d, scan %.1fs"
          % (len(mv) - len(files), len(comp), len(files), len(changes), total, t1 - t0))
    if clash:
        print("ERROR duplicate destinations: %s" % clash[:10])
        return 1
    if pruned_refs:
        print("references to pruned wrapper ports (these labels will not resolve): %d components in %d files"
              % (len(pruned_refs), len({f for v in pruned_refs.values() for f in v})))
        for c in sorted(pruned_refs)[:15]:
            print("   %s  <- %s" % (c, ", ".join(pruned_refs[c][:2])))
    if not apply:
        print("dry run: nothing changed")
        return 0
    for p, out in changes.items():
        with open(os.path.join(root, p), "w", encoding="utf-8") as f:
            f.write(out)
    apply_moves(root, mv)
    subprocess.run(["git", "-C", root, "add", "-A"], check=True)
    print("applied in %.1fs; run --check" % (time.time() - t0))
    return 0


def cmd_check(root, rows, use_bazel):
    comp, pruned, files = reference_maps(rows)
    bad = []
    newpaths = {r["new"] for r in rows if r["new"]}
    for r in rows:
        if r["kind"] in ("pruned", "port-pending"):
            continue
        if not os.path.exists(os.path.join(root, r["new"])):
            bad.append("missing new path %s" % r["new"])
        if r["current"] != r["new"] and r["current"] not in newpaths and os.path.exists(os.path.join(root, r["current"])):
            bad.append("old path still present %s" % r["current"])
    pending = {r["new"] for r in rows if r["kind"] == "port-pending"}
    pruned_set = {r["current"] for r in rows if r["kind"] == "pruned"}
    labels = set()
    info = {"pending": 0, "pruned": 0}
    for p in tracked_text_files(root):
        if os.path.basename(p).startswith("BUILD") or p.endswith(".bzl"):
            with open(os.path.join(root, p), encoding="utf-8", errors="replace") as f:
                labels.update(LABEL.findall(f.read()))
    for lab in sorted(labels):
        pkg = lab[2:].split(":")[0]
        if not pkg or pkg.split("/")[0] not in ROOTS or pkg.count("/") < 1:
            continue
        d = os.path.join(root, pkg)
        tgt = lab.split(":", 1)[1] if ":" in lab else os.path.basename(pkg)
        if os.path.isdir(d) and not any(os.path.exists(os.path.join(d, b)) for b in ("BUILD.bazel", "BUILD")):
            bad.append("label %s: no BUILD file in %s" % (lab, pkg))
        elif not os.path.isdir(d) and not os.path.isfile(os.path.join(root, pkg.rsplit("/", 1)[0], tgt)):
            comp_path = "/".join(pkg.split("/")[:3])
            if comp_path in pending:  # imported later, straight into the new place
                info["pending"] += 1
                continue
            if comp_path in pruned_set or comp_path.rsplit("/", 1)[-1].startswith(("py-", "p5-", "rubygem-")):  # wrapper pruned to a lockfile: the dependent must stop referencing it
                info["pruned"] += 1
                continue
            bad.append("label %s: no such package" % lab)
    print("%d labels checked statically: %d point at not-yet-imported ports, %d at pruned wrappers (both already unresolved before the rename), %d problems"
          % (len(labels), info["pending"], info["pruned"], len(bad)))
    if use_bazel:
        lst = sorted(l for l in labels if not l.endswith(".bzl"))
        for i in range(0, len(lst), 400):
            q = "set(%s)" % " ".join(lst[i:i + 400])
            res = subprocess.run(["bazel", "query", "--keep_going", "--noshow_progress", "--output=label", q], cwd=root, capture_output=True, text=True)
            for line in res.stderr.splitlines():
                if "no such" in line or "ERROR" in line:
                    bad.append("bazel: " + line.strip()[:200])
        print("bazel query over %d labels done" % len(lst))
    for b in bad[:50]:
        print("  " + b)
    return 1 if bad else 0


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", default=".")
    ap.add_argument("--map", default=None)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--dry-run", action="store_true")
    g.add_argument("--apply", action="store_true")
    g.add_argument("--check", action="store_true")
    ap.add_argument("--bazel", action="store_true", help="with --check: also resolve labels with bazel query")
    a = ap.parse_args(argv)
    rows = load_map(a.map or os.path.join(a.root, "build/fetch/taxonomy-map.tsv"))
    if a.check:
        return cmd_check(a.root, rows, a.bazel)
    return cmd_plan(a.root, rows, a.apply)


if __name__ == "__main__":
    sys.exit(main())
