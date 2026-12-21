#!/usr/bin/env python3
"""Apply build/fetch/taxonomy-map.tsv mechanically (MONO-001, docs/roadmap/monorepo-taxonomy.md).

    rename_taxonomy.py --dry-run            report moves, rewritten files and references that would break; change nothing
    rename_taxonomy.py --apply              rewrite references in place, move the component directories, stage with git add -A
    rename_taxonomy.py --check [--bazel]    verify a renamed tree: every new path exists, no old path remains, every label in
                                            the tree resolves (statically, and with --bazel through `bazel query`)

References rewritten: Bazel labels (//pkgs/core/ls:ls, @//pkgs/kernel/core:x), repo relative paths (provenance TSVs, genpathmap output, the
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
# In BUILD files and .bzl a component is also spelled after a compiler flag, a $(BINDIR) generated-file prefix, or as a workspace-absolute
# string ("/kernel/core" in strip_include_prefix); these are not rewritten in other text, where "/usr/src/kernel/core" must stay.
CAND_BUILD = re.compile(
    r"(?:(?<=//)|(?<![\w./+@-])|(?<=-I)|(?<=-iquote)|(?<=-isystem)|(?<=-L)|(?<=\$\(BINDIR\)/)|(?<=\$\(GENDIR\)/)|(?<=:tree/)|(?<=[\"\']/))"
    r"(pkgs/[\w.+-]+/[\w.+-]+|drivers/[\w.+-]+/[\w.+-]+|(?:kernel|system|apps|third_party)/[\w.+-]+)"
    r"(?![\w.+-])")
# A relative path up out of a package ("../../../third_party/libyaml/include"): resolved against the file's old directory.
REL = re.compile(r"(?:(?<![\w./+-])|(?<=-I))((?:\.\./)+)([\w+-][\w./+-]*)")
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


def moved(path, comp):
    """The new location of a repository path: the longest component prefix of the map (pkgs/kernel/core, pkgs/<domain>/<name>) replaced."""
    parts = path.split("/")
    for k in (3, 2):
        c = "/".join(parts[:k])
        if len(parts) >= k and c in comp:
            return "/".join([comp[c]] + parts[k:])
    return path


def is_build_file(p):
    b = os.path.basename(p)
    return b.startswith("BUILD") or b.endswith(".bzl")


def rewrite_relative(text, old_path, comp):
    """Rewrite ../ paths of a BUILD or .bzl file that leave its component so that they still reach the same file after both moved."""
    old_dir, new_dir = os.path.dirname(old_path), os.path.dirname(moved(old_path, comp))
    n = [0]

    def sub(m):
        ups, rest = m.group(1), m.group(2)
        target = os.path.normpath(os.path.join(old_dir, ups + rest))
        if target.startswith(".."):
            return m.group(0)
        rel = os.path.relpath(moved(target, comp), new_dir)
        if rest.endswith("/"):
            rel += "/"
        if os.path.normpath(rel) == os.path.normpath(ups + rest):
            return m.group(0)
        n[0] += 1
        return rel
    return REL.sub(sub, text), n[0]


def rewrite_text(text, comp, label_pairs=(), build=False, old_path=None):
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
    out = (CAND_BUILD if build else CAND).sub(sub, text)
    if build and old_path:
        out, k = rewrite_relative(out, old_path, comp)
        n[0] += k
    for old, new in label_pairs:
        if old in out:
            n[0] += out.count(old)
            out = out.replace(old, new)
    return out, n[0], seen


LIMIT = 1000
MAP_FILE = "build/fetch/taxonomy-map.tsv"
KEEP_OLD = {MAP_FILE, "build/tests/test_taxonomy.py"}  # records and fixtures of the old layout: rewriting them erases what they describe


def tracked_text_files(root):
    res = subprocess.run(["git", "-C", root, "ls-files", "-z"], capture_output=True, check=True)
    for p in res.stdout.decode().split("\0"):
        if not p:
            continue
        if p in KEEP_OLD:
            continue
        base = os.path.basename(p)
        if base in TEXT_NAMES or os.path.splitext(base)[1] in TEXT_EXT or base.startswith("BUILD"):
            fp = os.path.join(root, p)
            try:
                if os.path.isfile(fp) and not os.path.islink(fp) and os.path.getsize(fp) <= MAX_SIZE:
                    yield p
            except OSError:
                pass


SOURCE_EXT = {".c", ".h", ".S", ".s", ".cc", ".cpp", ".cxx", ".hpp", ".y", ".l", ".m4", ".inc"}
INCLUDE_REL = re.compile(r'^(\s*#\s*include\s*["<])((?:\.\./)+[^">\n]*)', re.M)


def source_files(root):
    res = subprocess.run(["git", "-C", root, "ls-files", "-z"], capture_output=True, check=True)
    for p in res.stdout.decode().split("\0"):
        if p and os.path.splitext(p)[1] in SOURCE_EXT:
            yield p


def rewrite_source_includes(text, old_path, comp):
    """#include "../../../kernel/core/amd64/include/minidump.h": a relative include that leaves the component must still reach the same file."""
    def sub(m):
        out, _ = rewrite_relative(m.group(2), old_path, comp)
        return m.group(1) + out
    return INCLUDE_REL.sub(sub, text)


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
        out, n, seen = rewrite_text(text, comp, pairs, is_build_file(p), p)
        for c in seen & pruned:
            pruned_refs.setdefault(c, []).append(p)
        if out != text:
            changes[p] = out
            total += n
    for p in source_files(root):
        fp = os.path.join(root, p)
        try:
            if os.path.islink(fp) or os.path.getsize(fp) > MAX_SIZE:
                continue
            with open(fp, encoding="utf-8") as f:
                text = f.read()
        except (UnicodeDecodeError, OSError):
            continue
        if "../" not in text:
            continue
        out = rewrite_source_includes(text, p, comp)
        if out != text:
            changes[p] = out
            total += 1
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


LABEL_OK = re.compile(r"^//[A-Za-z0-9_.+-]+(/[A-Za-z0-9_.+-]+)*(:[A-Za-z0-9_.+-]+(/[A-Za-z0-9_.+-]+)*)?$")


def translate_label(lab, rows):
    """An old label spelled with the new component path (longest component prefix of the map)."""
    mp = {r["current"]: r["new"] for r in rows if r["new"]}
    pkg, _, tgt = lab[2:].partition(":")
    parts = pkg.split("/")
    for n in (3, 2, 1):
        if "/".join(parts[:n]) in mp:
            pkg = "/".join([mp["/".join(parts[:n])]] + parts[n:])
            break
    return "//" + pkg + (":" + tgt if tgt else "")


def bazel_failures(root, labels=None):
    """Query every label (quoted: names such as atf-c++ are not query words) in batches with --keep_going.
    Returns ({(label, kind)}, [other error lines], labels queried)."""
    if labels is None:
        labels = set()
        for p in tracked_text_files(root):
            if os.path.basename(p).startswith("BUILD") or p.endswith(".bzl"):
                with open(os.path.join(root, p), encoding="utf-8", errors="replace") as f:
                    labels.update(LABEL.findall(f.read()))
    lst = sorted(l for l in labels if not l.endswith(".bzl") and LABEL_OK.match(l))
    fails, other = set(), []
    for i in range(0, len(lst), 400):
        q = "set(%s)" % " ".join('"%s"' % l for l in lst[i:i + 400])
        res = subprocess.run(["bazel", "query", "--keep_going", "--noshow_progress", "--output=label", q], cwd=root, capture_output=True, text=True)
        for line in res.stderr.splitlines():
            m = re.match(r"ERROR: Skipping '(//[^']*)': (no such \w+|[a-z ]{0,12})", line.strip())
            if m:
                fails.add((m.group(1), m.group(2)))
            elif "ERROR" in line:
                other.append(re.sub(re.escape(os.path.abspath(root)) + "/", "", line.strip())[:200])
    return fails, sorted(set(other)), len(lst)


def baseline_other(baseline):
    return set(bazel_failures(baseline)[1])


JOINER = re.compile(r"join\(|get_child\(|Path\(|Label\(|\"\s*/\s*\"|\'\s*/\s*\'")
SEGMENTS = re.compile(r"""["']([\w.+-]+)["']\s*[,/]\s*["']([\w.+-]+)["'](?:\s*[,/]\s*["']([\w.+-]+)["'])?""")


def stale_segments(root, rows):
    """Paths built from adjacent string literals ("kernel", "core", ...) are invisible to the text rewrite: list the ones that still spell a
    component of the old layout (a root and a name, or pkgs/<domain>/<name>) that is not somebody's new path."""
    new = {r["new"] for r in rows if r["new"]}
    old = {r["current"] for r in rows if r["new"] and r["current"] != r["new"] and r["current"] not in new and r["kind"] in ("base", "port")}
    two = {tuple(o.split("/")) for o in old if o.split("/")[0] in ("kernel", "system", "apps", "third_party")}
    three = {tuple(o.split("/")) for o in old if o.startswith(("pkgs/", "drivers/"))}
    out = []
    for p in tracked_text_files(root):
        if p in KEEP_OLD or not p.endswith((".py", ".bzl", ".bazel", ".sh", ".nix", ".tpl")):
            continue
        with open(os.path.join(root, p), encoding="utf-8", errors="replace") as f:
            text = f.read()
        for m in SEGMENTS.finditer(text):
            a, b, c = m.groups()
            line = text[text.rfind("\n", 0, m.start()) + 1:m.end()]
            if not JOINER.search(line):  # a list such as ["bootstrap", "kernel", "core"] is not a path
                continue
            if (a, b) in two or (c and (a, b, c) in three):
                out.append((p, text.count("\n", 0, m.start()) + 1, "/".join(x for x in (a, b, c) if x)))
    return out


def cmd_check(root, rows, use_bazel, baseline=None):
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
        if lab.startswith("//:pkgs/"):  # the root package does not export pkgs/**: a file of a moved legacy directory needs its own package
            bad.append("label %s: root package file under pkgs/ (not exported)" % lab)
            continue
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
    for f, ln, seg in stale_segments(root, rows):
        bad.append("computed path %s:%d spells the old layout %s" % (f, ln, seg))
    print("%d labels checked statically: %d point at not-yet-imported ports, %d at pruned wrappers (both already unresolved before the rename), %d problems"
          % (len(labels), info["pending"], info["pruned"], len(bad)))
    if use_bazel:
        fails, other, nq = bazel_failures(root, labels)
        print("bazel query over %d labels: %d unresolved labels" % (nq, len(fails)))
        if baseline:
            old = {(translate_label(l, rows), k) for l, k in bazel_failures(baseline)[0]}
            introduced = sorted(fails - old)
            print("bazel: %d unresolved before the rename (translated), %d introduced, %d fixed" % (len(old), len(introduced), len(old - fails)))
            bad = [b for b in bad if not b.startswith("label ")]  # static findings are judged by the bazel comparison
            bad.extend("bazel: %s %s" % (l, k) for l, k in introduced)
            old_other = {re.sub(r"^ERROR: ([\w./+-]+?)/(BUILD)", lambda m: "ERROR: %s/%s" % (translate_label("//" + m.group(1), rows)[2:], m.group(2)), o)
                         for o in baseline_other(baseline)}
            bad.extend("bazel: " + o for o in other if o not in old_other)
        else:
            bad.extend("bazel: %s %s" % (l, k) for l, k in sorted(fails))
            bad.extend("bazel: " + o for o in other)
    for b in bad[:LIMIT]:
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
    ap.add_argument("--baseline", default=None, help="with --check --bazel: an unrenamed checkout of the same commit; only labels that fail after the rename and not before count")
    a = ap.parse_args(argv)
    rows = load_map(a.map or os.path.join(a.root, "build/fetch/taxonomy-map.tsv"))
    if a.check:
        return cmd_check(a.root, rows, a.bazel, a.baseline)
    return cmd_plan(a.root, rows, a.apply)


if __name__ == "__main__":
    sys.exit(main())
