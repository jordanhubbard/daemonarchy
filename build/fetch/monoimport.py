#!/usr/bin/env python3
"""Mechanical, deterministic importer of daemonarchy-src / daemonarchy-ports snapshots into the monorepo (MONO-001).

Design: docs/roadmap/monorepo-import-mechanics.md.  Python 3 standard library only.

    monoimport.py import   --repo daemonarchy-src --source CHECKOUT --commit SHA --slice SLICE.json --dest MONOROOT
    monoimport.py map      --repo daemonarchy-src PATH...          # show where a source path goes
    monoimport.py scan     --repo daemonarchy-src --source CHECKOUT  # measure what an import would rewrite
    monoimport.py stagecmp --map MAP --repo R BEFORE.tsv AFTER.tsv   # equivalence of two staged file lists

What it does, and nothing else:
  * copies the files a slice selects, to the path the path map gives, minus the exclusions;
  * rewrites Bazel labels and root-relative path literals in BUILD.bazel, *.bzl, MODULE.bazel with the same map;
  * drops calls to rules the monorepo replaces (slice "drop_calls");
  * filters the world member lists to the imported packages;
  * records provenance: build/fetch/provenance/<repo>/<slice>.tsv and the "imports" array of the path map.
Nothing is edited by hand; re-running on a newer commit rewrites only files whose content changed and removes the
files of the previous run that no longer exist, so the diff of a re-import is the diff of the upstream change.
"""

import argparse
import fnmatch
import hashlib
import json
import os
import re
import subprocess
import sys

MAP_SCHEMA = "daemonarchy/upstream-path-map@2"
BUILD_NAMES = ("BUILD.bazel", "BUILD")
LABEL_RE = re.compile(r"(?<![\w@/.:~+-])//([\w./+-]*)(?::([\w./+@=%,-]*))?")
WHOLE_LABEL_RE = re.compile(r"^//([\w./+-]*)(?::([\w./+@=%,-]*))?$")
# atf_tests(netbsd_dir = "lib/libc/gen") and _NB + "lib/libc/gen/x.c": relative to contrib/netbsd-tests
KEEP_ATTR_RE = re.compile(r"(\bnetbsd_dir\s*=|\b_NB?\s*\+)\s*[\"']?$")
STRIP_ATTR_RE = re.compile(r"\bstrip_include_prefix\s*=\s*[\"']?$")
SKIP_PKGS = ("conditions", "visibility")


class MapError(Exception):
    pass


# ---------------------------------------------------------------- path map


class PathMap:
    """Longest-prefix directory map with exclusions, per source repository."""

    def __init__(self, data):
        self.data = data
        self.rules = {}
        self.excludes = {}
        self.file_excludes = {}
        for r in data.get("prefix_rules", []):
            self.rules.setdefault(r["from_repo"], []).append((_dirp(r["from_prefix"]), _dirp(r["to_prefix"])))
        for r in data.get("exclude", []):
            self.excludes.setdefault(r["from_repo"], []).append((_dirp(r["prefix"]), r.get("reason", ""), [_dirp(e) for e in r.get("except", [])]))
        for r in data.get("file_excludes", []):
            self.file_excludes.setdefault(r["from_repo"], []).append((r["glob"], r.get("reason", ""), [_dirp(u) for u in r.get("unless_prefix", [])]))
        for repo in self.rules:
            self.rules[repo].sort(key=lambda x: (-len(x[0]), x[0]))
        for repo in self.excludes:
            self.excludes[repo].sort(key=lambda x: (-len(x[0]), x[0]))

    @classmethod
    def load(cls, path):
        with open(path, encoding="utf-8") as f:
            return cls(json.load(f))

    def excluded(self, repo, path):
        """Return the reason a path is not imported, or None."""
        p = path.strip("/") + "/"
        for pre, why, exc in self.excludes.get(repo, []):
            if (p.startswith(pre) or p == pre) and not any(p.startswith(e) for e in exc):
                return why or "excluded"
        base = path.rsplit("/", 1)[-1]
        for g, why, unless in self.file_excludes.get(repo, []):
            if any(p.startswith(u) for u in unless):
                continue
            if fnmatch.fnmatchcase(path, g) or ("/" not in g and fnmatch.fnmatchcase(base, g)):
                return why or "excluded"
        return None

    def map(self, repo, path):
        """New path for an old path (file or directory), or None when no rule covers it.  Excluded paths map to None."""
        if self.excluded(repo, path):
            return None
        p = path.strip("/")
        q = p + "/"
        for frm, to in self.rules.get(repo, []):
            if q.startswith(frm):
                rest = q[len(frm):].rstrip("/")
                out = to + rest
                return out.strip("/")
        return None

    def has_rule_under(self, repo, path):
        q = path.strip("/") + "/"
        return any(frm.startswith(q) for frm, _ in self.rules.get(repo, []))


def _dirp(p):
    p = p.strip("/")
    return p + "/" if p else ""


# ---------------------------------------------------------------- Starlark scanning


def string_spans(text, with_triple=False):
    """Yield (body_start, body_end) of every string literal outside comments; with_triple adds a third item."""
    i, n = 0, len(text)
    while i < n:
        c = text[i]
        if c == "#":
            j = text.find("\n", i)
            i = n if j < 0 else j
            continue
        if c in "\"'":
            q = c
            triple = text.startswith(q * 3, i)
            raw = i > 0 and text[i - 1] in "rR"
            ql = 3 if triple else 1
            j = i + ql
            while j < n:
                if text[j] == "\\" and not raw:
                    j += 2
                    continue
                if text.startswith(q * ql, j):
                    break
                if not triple and text[j] == "\n":
                    break
                j += 1
            yield (i + ql, min(j, n), triple) if with_triple else (i + ql, min(j, n))
            i = j + ql
            continue
        i += 1


CLIMB_RE = re.compile(r"(?<![\w./+@%-])((?:\.\./)+[\w.+@%-]+(?:/[\w.+@%-]+)*/?)")
C_EXTS = (".c", ".h", ".cc", ".cpp", ".cxx", ".hpp", ".hh", ".S", ".inc")
INCLUDE_UP_RE = re.compile(rb'^([ \t]*#[ \t]*include[ \t]+")((?:\.\./)+[^"\n]+)(")', re.M)


def rewrite_includes(data, path, new, pm, repo, src_root, rw):
    """A quoted #include that climbs out of its directory ("../../sys/amd64/include/minidump.h") names a file of the source
    tree by its place there.  When the file has moved, the path is rewritten to reach it from the new place."""
    def one(m):
        rel = m.group(2).decode("utf-8", "replace")
        target = os.path.normpath(os.path.join(os.path.dirname(path), rel))
        if target.startswith("..") or not os.path.lexists(os.path.join(src_root, target)):
            return m.group(0)
        moved = pm.map(repo, target)
        if moved is None:
            return m.group(0)
        new_rel = os.path.relpath(moved, os.path.dirname(new))
        if new_rel == rel:
            return m.group(0)
        rw._bump("include-up-rewritten")
        return m.group(1) + new_rel.encode() + m.group(3)
    return INCLUDE_UP_RE.sub(one, data)


def is_bazel_file(name):
    return name in BUILD_NAMES or name.endswith((".bzl", ".bazel")) or name == "MODULE.bazel"


def _drop_calls(text, names):
    """Remove top-level calls `name(...)` and the load() symbols that bound them.  Returns (text, dropped_call_count)."""
    dropped = 0
    out, n = [], len(text)
    pos = 0
    while pos < n:
        m = re.compile(r"^(%s)\(" % "|".join(re.escape(x) for x in names), re.M).search(text, pos) if names else None
        if not m:
            break
        s = m.start()
        # find the end of the balanced call, honouring strings and comments
        depth, j = 0, m.end() - 1
        end = None
        idx = j
        while idx < n:
            ch = text[idx]
            if ch == "#":
                nl = text.find("\n", idx)
                idx = n if nl < 0 else nl
                continue
            if ch in "\"'":
                q = ch
                trip = text.startswith(q * 3, idx)
                ql = 3 if trip else 1
                idx += ql
                while idx < n and not text.startswith(q * ql, idx):
                    idx += 2 if text[idx] == "\\" else 1
                idx += ql
                continue
            if ch == "(":
                depth += 1
            elif ch == ")":
                depth -= 1
                if depth == 0:
                    end = idx + 1
                    break
            idx += 1
        if end is None:
            raise MapError("unbalanced call %s" % m.group(1))
        while end < n and text[end] == "\n":
            end += 1
            if text[end:end + 1] != "\n":
                break
        out.append(text[pos:s])
        pos = end
        dropped += 1
    out.append(text[pos:])
    text = "".join(out)
    if dropped:
        text = _prune_loads(text, names)
        text = re.sub(r"\n{3,}", "\n\n", text)
    return text, dropped


def _prune_loads(text, names):
    def fix(m):
        body = m.group(0)
        strs = [body[a:b] for a, b in string_spans(body)]
        keep = [s for s in strs[1:] if s not in names]
        if len(keep) == len(strs) - 1:
            return body
        if not keep:
            return ""
        return "load(%s)\n" % ", ".join('"%s"' % s for s in [strs[0]] + keep)

    text = re.sub(r"^load\([^)]*\)\n?", fix, text, flags=re.M)
    return text


# ---------------------------------------------------------------- label and path rewriting


class Rewriter:
    PRUNED = "__MONO_PRUNED_LABEL__"

    def __init__(self, pmap, repo, src_root, tops, imported_pkgs=None, prune=False):
        self.pm, self.repo, self.src, self.tops = pmap, repo, src_root, tops
        self.prune = prune
        self.imported = imported_pkgs  # set of source package dirs that are copied, or None (all mapped)
        self.stats = {}
        self.dangling = {}
        self.ambiguous = {}
        top_alt = "|".join(re.escape(t) for t in sorted(tops, key=len, reverse=True))
        self.path_re = re.compile(r"(?:(?<![\w./+@%%-])|(?<=-I)|(?<=-L)|(?<=\)/)|(?<=:tree/))((?:%s)(?:/[\w.+@%%-]+)+/?)" % top_alt) if tops else None
        # a bare top-level directory right after an include flag: "-Isys" (the other pattern wants a path below it)
        self.bare_re = re.compile(r"(?<=-I)((?:%s))(?![\w./+@%%-])" % top_alt) if tops else None
        self.exist_cache = {}
        # a flag naming a top-level directory alone ("-Isys"): the main expression needs a second path component
        self.flag_top_re = re.compile(r"(-I|-isystem ?|-iquote ?|-L)(%s)(?![\w./+@%%-])" % top_alt) if tops else None

    def _bump(self, k):
        self.stats[k] = self.stats.get(k, 0) + 1

    def _exists(self, rel):
        if rel not in self.exist_cache:
            self.exist_cache[rel] = os.path.lexists(os.path.join(self.src, rel))
        return self.exist_cache[rel]

    def label(self, pkg, name, here, whole=False):
        """Rewrite a label //pkg:name; returns the new text or None to leave it."""
        if pkg in SKIP_PKGS:
            return None
        if pkg == "":
            return None  # root package: //:x, handled by explicit root rules if any
        if pkg.endswith("/") and name is None:
            # a label cut by a format directive ("//sys/%s/include:x"): the package is only a prefix, so its slash stays
            r = self.label(pkg.rstrip("/"), None, here)
            return None if r is None else r + "/"
        new = self.pm.map(self.repo, pkg)
        if new is None:
            why = self.pm.excluded(self.repo, pkg)
            self.dangling.setdefault(pkg, []).append(here)
            self._bump("label-dangling-excluded" if why else "label-dangling-unmapped")
            return self.PRUNED if (why and self.prune and whole) else None
        if self.imported is not None and pkg not in self.imported:
            self.dangling.setdefault(pkg, []).append(here)
            self._bump("label-dangling-not-yet-imported")
            return "//%s%s" % (new, (":" + name) if name is not None else "")
        self._bump("label")
        return "//%s%s" % (new, (":" + name) if name is not None else "")

    def string(self, body, here, pkgdir, paths=True):
        if len(body) < 3:
            return body
        m = WHOLE_LABEL_RE.match(body)
        if m:
            r = self.label(m.group(1), m.group(2), here, whole=True)
            return body if r is None else r
        out = body
        if "//" in body:
            def lab(mm):
                r = self.label(mm.group(1), mm.group(2), here)
                return mm.group(0) if r is None else r
            out = LABEL_RE.sub(lab, out)
        if self.path_re and paths:
            out = self.paths(out, here, pkgdir)
        return out

    def paths(self, s, here, pkgdir):
        def one(m):
            tok = m.group(1)
            start = m.start(1)
            pre = s[:start]
            flag = re.search(r"(-I|-isystem ?|-iquote ?|-L)$|\)/$", pre) is not None
            probe = tok.rstrip("/")
            if not flag:
                # a package-relative path that happens to start with a directory name is left alone
                if pkgdir and self._exists(pkgdir + "/" + probe):
                    self._bump("path-package-relative-kept")
                    return tok
                if not self._exists(probe):
                    return tok
            new = self.pm.map(self.repo, probe)
            if new is None:
                if self.pm.excluded(self.repo, probe):
                    self._bump("path-excluded-ref")
                else:
                    self._bump("path-unmapped")
                    self.ambiguous.setdefault(probe, []).append(here)
                return tok
            self._bump("path-include-flag" if flag else "path-rootrel")
            return new + ("/" if tok.endswith("/") else "")
        s = self.path_re.sub(one, s)

        def bare(m):
            new = self.pm.map(self.repo, m.group(1))
            if new is None:
                return m.group(0)
            self._bump("path-include-flag")
            return new
        s = self.bare_re.sub(bare, s)
        s = self.climbing(s, here)

        def top(m):
            new = self.pm.map(self.repo, m.group(2))
            if new is None or not self._exists(m.group(2)):
                return m.group(0)
            self._bump("path-include-flag")
            return m.group(1) + new
        return self.flag_top_re.sub(top, s)

    def climbing(self, s, here):
        """A package-relative path that climbs out of the package ("../../../contrib/libxo/libxo") names a place of the source
        tree; when that place has moved, the path is rewritten to reach it from the package's new directory."""
        if getattr(self, "new_dir", None) is None or "../" not in s:
            return s
        pkgdir = os.path.dirname(here)

        def one(m):
            target = os.path.normpath(os.path.join(pkgdir, m.group(1)))
            if target.startswith("..") or not self._exists(target):
                return m.group(0)
            moved = self.pm.map(self.repo, target)
            if moved is None:
                return m.group(0)
            new_rel = os.path.relpath(moved, self.new_dir)
            if new_rel == m.group(1):
                return m.group(0)
            self._bump("path-climbing-rewritten")
            return new_rel
        return CLIMB_RE.sub(one, s)

    def text(self, text, here, new_here=None):
        pkgdir = os.path.dirname(here)
        self.new_dir = os.path.dirname(new_here) if new_here else None
        out, last = [], 0
        for a, b, triple in string_spans(text, with_triple=True):
            if triple:
                continue  # docstrings are prose: their path mentions are not rewritten
            body = text[a:b]
            # a value relative to a directory of its own, not to the tree root: its labels are mapped, its paths are not
            if STRIP_ATTR_RE.search(text[max(0, a - 40):a]) and body.startswith("/") and self._exists(body.strip("/")):
                moved = self.pm.map(self.repo, body.strip("/"))  # cc_library(strip_include_prefix = "/sys"): a repository-root path
                nb = "/" + moved if moved else body
            else:
                nb = self.string(body, here, pkgdir, paths=not KEEP_ATTR_RE.search(text[max(0, a - 40):a]))
            if nb != body:
                out.append(text[last:a])
                out.append(nb)
                last = b
        out.append(text[last:])
        res = "".join(out)
        if self.PRUNED in res:
            # a list element that was only a label of an excluded package is removed with its line
            res = re.sub(r'^[ \t]*"%s",?[ \t]*(#.*)?\n' % self.PRUNED, "", res, flags=re.M)
            left = res.count(self.PRUNED)
            if left:
                self._bump("prune-left-unremoved")
                res = res.replace(self.PRUNED, "//:pruned-excluded-dependency")
            self._bump("labels-pruned")
        return res


# ---------------------------------------------------------------- listing the source


def source_files(src):
    """[(mode, blob, path)] of the tracked files of a checkout (git ls-files -s), or of the working tree without .git."""
    if os.path.isdir(os.path.join(src, ".git")):
        res = subprocess.run(["git", "-C", src, "ls-files", "-s", "-z"], check=True, capture_output=True)
        rows = []
        for ent in res.stdout.split(b"\0"):
            if not ent:
                continue
            meta, _, path = ent.partition(b"\t")
            mode, blob, _stage = meta.split()
            rows.append((mode.decode(), blob.decode(), path.decode("utf-8", "surrogateescape")))
        return sorted(rows, key=lambda r: r[2])
    rows = []
    for dp, dn, fn in os.walk(src):
        dn[:] = sorted(d for d in dn if d != ".git")
        for f in sorted(fn):
            p = os.path.join(dp, f)
            rel = os.path.relpath(p, src)
            if os.path.islink(p):
                mode = "120000"
            elif os.access(p, os.X_OK):
                mode = "100755"
            else:
                mode = "100644"
            rows.append((mode, "", rel))
    return sorted(rows, key=lambda r: r[2])


def top_dirs(rows):
    return sorted({r[2].split("/", 1)[0] for r in rows if "/" in r[2]})


# ---------------------------------------------------------------- import


def read_slice(path):
    with open(path, encoding="utf-8") as f:
        s = json.load(f)
    s.setdefault("select", [])
    s.setdefault("skip", [])
    s.setdefault("select_list", [])  # text files (relative to the slice file) with one source path per line
    s.setdefault("drop_calls", [])
    s.setdefault("filter_member_lists", [])
    s.setdefault("filter_component_lists", [])  # nix/comp_*.bzl style lists of component dicts: [{"from": src path}], written to the mapped path
    s.setdefault("extra_files", {})
    s.setdefault("tsv_paths", [])  # [{"file": src path, "columns": {"F": [2], "A": [3]}}]: tab-separated tables of source paths
    return s


def check_provenance(dest):
    """A provenance table that is empty or has lost its header was damaged (a bad merge or a hand edit, not an import: an
    import always writes the header): importing over it would treat every file of its slice as not owned."""
    root = os.path.join(dest, "build/fetch/provenance")
    for dp, _, fn in os.walk(root):
        for f in fn:
            q = os.path.join(dp, f)
            if f.endswith(".tsv"):
                with open(q, encoding="utf-8") as fh:
                    if not fh.readline().startswith("# source repo "):
                        raise MapError("provenance table %s is empty or has no header: restore it from git history before importing" % os.path.relpath(q, dest))


def run_import(args):
    pm = PathMap.load(args.path_map)
    check_provenance(args.dest)
    sl = read_slice(args.slice)
    name = os.path.splitext(os.path.basename(args.slice))[0]
    rows = source_files(args.source)
    tops = top_dirs(rows)
    present = {r[2] for r in rows}
    extra = set()
    tsv_specs = {}
    index_specs = {spec["file"]: spec for spec in sl.get("json_index", [])}
    for spec in sl["tsv_paths"]:
        tsv_specs[spec["file"]] = spec
        with open(os.path.join(args.source, spec["file"]), encoding="utf-8") as fh:
            for line in fh:
                f = line.rstrip("\n").split("\t")
                for c in spec["columns"].get(f[0], []):
                    # a table row names a file of the source tree (a path that is not there is a generated one)
                    if f[c] in present:
                        extra.add(f[c])
    for lst in sl["select_list"]:
        with open(os.path.join(os.path.dirname(os.path.abspath(args.slice)), lst), encoding="utf-8") as fh:
            for line in fh:
                line = line.strip()
                if line and not line.startswith("#"):
                    if line in present:
                        extra.add(line)
    already = owned_origin(args.dest, skip=os.path.join(args.dest, "build/fetch/provenance", args.repo, name + ".tsv"))  # not this slice's own earlier run
    selected = []
    skipped_excl, skipped_unmapped = {}, 0
    for mode, blob, path in rows:
        if path not in extra and not any((path + "/").startswith(_dirp(s)) or path == s for s in sl["select"]):
            continue
        if any((path + "/").startswith(_dirp(s)) or path == s for s in sl.get("skip", [])):
            continue
        why = pm.excluded(args.repo, path)
        if why:
            skipped_excl[why] = skipped_excl.get(why, 0) + 1
            continue
        new = pm.map(args.repo, path)
        if new is not None and already.get(new) == path and path in extra and path not in sl_prefix_selected(sl, path):
            continue  # another slice already imported this file (listed by a closure list)
        if new is None:
            skipped_unmapped += 1
            print("unmapped, not imported: %s" % path, file=sys.stderr)
            continue
        selected.append((mode, blob, path, new))
    # destination collisions are fatal
    seen = {}
    for mode, blob, path, new in selected:
        if new in seen:
            raise MapError("two source paths map to %s: %s and %s" % (new, seen[new], path))
        seen[new] = path
    # the importer never overwrites a file it does not own: hand-written files are changed by hand-written commits
    owned = owned_paths(args.dest)
    other = owned_origin(args.dest)
    for _, _, path, new in selected:
        if new in other and other[new] != path:
            raise MapError("%s is already imported from %s, and %s maps to it too" % (new, other[new], path))
    clash = sorted(new for _, _, _, new in selected if os.path.lexists(os.path.join(args.dest, new)) and new not in owned)
    clash += sorted(l["to"] for l in sl["filter_member_lists"] if os.path.lexists(os.path.join(args.dest, l["to"])) and l["to"] not in owned)
    comp_dests = [pm.map(args.repo, l["from"]) for l in sl["filter_component_lists"]]
    clash += sorted(d for d in comp_dests if d and os.path.lexists(os.path.join(args.dest, d)) and d not in owned)
    if clash and not getattr(args, "force", False):
        raise MapError("would overwrite files the importer does not own (hand-written?): %s%s" % (", ".join(clash[:8]), " ..." if len(clash) > 8 else ""))
    imported_pkgs = {os.path.dirname(p) for _, _, p, _ in selected if os.path.basename(p) in BUILD_NAMES}
    # packages of earlier slices count as imported too (the member lists accumulate over slices)
    imported_pkgs |= {os.path.dirname(old) for old in other.values() if os.path.basename(old) in BUILD_NAMES}
    rw = Rewriter(pm, args.repo, args.source, tops, imported_pkgs, prune=sl.get("prune_excluded_labels", False))
    prov = []
    written = 0
    for mode, blob, path, new in selected:
        dst = os.path.join(args.dest, new)
        src = os.path.join(args.source, path)
        base = os.path.basename(path)
        if mode == "120000":
            target = os.readlink(src)
            data = None
            link = target
        else:
            with open(src, "rb") as f:
                data = f.read()
            link = None
            if path in index_specs:
                data = rewrite_ports_index(data.decode("utf-8"), pm, args.repo, rw).encode("utf-8")
                if index_specs[path].get("origins_bzl"):
                    ob = origins_bzl(data.decode("utf-8"), {pre.rstrip("/"): why for pre, why, _ in pm.excludes.get(args.repo, [])}).encode("utf-8")
                    if _write(os.path.join(args.dest, index_specs[path]["origins_bzl"]), ob, None, False):
                        written += 1
                    prov.append((index_specs[path]["origins_bzl"], path, "", hashlib.sha256(ob).hexdigest(), "100644"))
            elif path in tsv_specs:
                data = rewrite_tsv(data.decode("utf-8"), tsv_specs[path], pm, args.repo, rw).encode("utf-8")
            elif base.endswith(C_EXTS) and b"include" in data and b'"../' in data:
                data = rewrite_includes(data, path, new, pm, args.repo, args.source, rw)
            elif is_bazel_file(base):
                text = data.decode("utf-8")
                if sl["drop_calls"]:
                    text, _ = _drop_calls(text, sl["drop_calls"])
                keep = any(fnmatch.fnmatchcase(path, g) for g in sl.get("labels_only", []))
                saved = rw.path_re
                if keep:
                    rw.path_re = None  # origin names in data tables (nix/tables.bzl) are not paths: only labels are rewritten
                text = rw.text(text, path, new)
                rw.path_re = saved
                for rep in sl.get("replace_text", []):
                    if "file" in rep and not fnmatch.fnmatchcase(path, rep["file"]):
                        continue
                    if rep.get("require") and rep["from"] not in text and ("file" in rep):
                        raise SystemExit("replace_text: %r not found in %s" % (rep["from"], path))
                    text = text.replace(rep["from"], rep["to"])
                data = text.encode("utf-8")
        if _write(dst, data, link, mode == "100755"):
            written += 1
        h = hashlib.sha256(data if data is not None else link.encode()).hexdigest()
        prov.append((new, path, blob, h, mode))
    # member lists
    for lst in sl["filter_member_lists"]:
        written += _filter_member_list(args, pm, rw, imported_pkgs, lst, prov)
    for lst in sl["filter_component_lists"]:
        written += _filter_component_list(args, pm, rw, imported_pkgs, lst, prov)
    # files the slice carries verbatim from the monorepo-side description (hand-written, not importer output) are not touched
    prov_path = os.path.join(args.dest, "build/fetch/provenance", args.repo, name + ".tsv")
    old = _read_prov(prov_path)
    new_paths = {p[0] for p in prov}
    removed = 0
    others = owned_paths_except(args.dest, prov_path)
    for np in sorted(set(old) - new_paths - others):
        fp = os.path.join(args.dest, np)
        if os.path.lexists(fp):
            os.remove(fp)
            removed += 1
    header = "# source repo %s commit %s slice %s\n# new_path\told_path\tgit_blob\tsha256\tmode\n" % (args.repo, args.commit, name)
    body = "".join("\t".join(p) + "\n" for p in sorted(prov))
    _write(prov_path, (header + body).encode(), None, False)
    _record_import(args, pm, name, len(prov), rw)
    summary = {
        "repo": args.repo, "commit": args.commit, "slice": name, "files": len(prov), "written": written, "removed": removed,
        "excluded": skipped_excl, "unmapped": skipped_unmapped, "rewrites": rw.stats,
        "dangling_packages": {k: len(v) for k, v in sorted(rw.dangling.items())},
        "unmapped_paths": {k: len(v) for k, v in sorted(rw.ambiguous.items())},
    }
    print(json.dumps(summary, indent=1, sort_keys=True))


def sl_prefix_selected(sl, path):
    """{path} when a prefix of the slice's own select covers the path, else the empty set."""
    return {path} if any((path + "/").startswith(_dirp(s)) or path == s for s in sl["select"]) else set()


def rewrite_ports_index(text, pm, repo, rw):
    """Rewrite the ports index (bazel/ports_index.json): every origin entry gains "pkg", the monorepo package of the port
    (the hub keys stay origin-derived, so @ports_hub//:<cat>_<port>_src references need no rewrite), and its label
    fields (distinfo, build_file, golock) are mapped.  An entry whose origin is not mapped (ports-mgmt) is dropped."""
    data = json.loads(text)
    out = {}
    for origin, e in data.items():
        pkg = pm.map(repo, origin)
        if pkg is None:
            rw._bump("index-entry-dropped")
            continue
        e = dict(e)
        e["pkg"] = pkg
        for k in ("distinfo", "build_file", "golock"):
            m = WHOLE_LABEL_RE.match(e[k]) if k in e else None
            if m:
                new = rw.label(m.group(1), m.group(2), "ports_index.json:" + origin)
                if new:
                    e[k] = new
        out[origin] = e
        rw._bump("index-entry")
    return "{\n" + ",\n".join("%s: %s" % (json.dumps(k), json.dumps(v)) for k, v in out.items()) + "\n}\n"


def origins_bzl(index_text, excluded=None):
    """Starlark tables, derived from the rewritten ports index and the path map (macros cannot read JSON): ORIGIN_PKG
    (origin -> monorepo package) and EXCLUDED_ORIGIN_PREFIXES (origin or category prefix -> reason it is not carried).
    An origin in neither is an error in the Nix glue."""
    data = json.loads(index_text)
    rows = "".join('    %s: %s,\n' % (json.dumps(o), json.dumps("//" + e["pkg"])) for o, e in data.items())
    ex = "".join('    %s: %s,\n' % (json.dumps(k), json.dumps(v)) for k, v in sorted((excluded or {}).items()))
    return ("# Generated by monoimport.py from ports_index.json and the path map. Do not edit.\nORIGIN_PKG = {\n" + rows + "}\n\n"
            "EXCLUDED_ORIGIN_PREFIXES = {\n" + ex + "}\n")


def rewrite_tsv(text, spec, pm, repo, rw):
    """Map the source-path columns of a tab-separated table of paths (sysroot/manifest.txt).  A row whose source is
    excluded (a non-target architecture, a left-behind component) is dropped, as its file is not imported."""
    out = []
    for line in text.split("\n"):
        f = line.split("\t")
        drop = False
        for c in spec["columns"].get(f[0], []) if len(f) > 1 else []:
            new = pm.map(repo, f[c])
            if new is None:
                if pm.excluded(repo, f[c]):
                    drop = True
                    break
                rw._bump("tsv-path-unmapped")
                continue
            f[c] = new
            rw._bump("tsv-path")
        if drop:
            rw._bump("tsv-row-dropped-excluded")
            continue
        out.append("\t".join(f))
    return "\n".join(out)


def owned_paths(dest):
    """Every path some earlier import wrote: the first column of build/fetch/provenance/*/*.tsv."""
    out = set()
    root = os.path.join(dest, "build/fetch/provenance")
    for dp, _, fn in os.walk(root):
        for f in fn:
            if f.endswith(".tsv"):
                out.update(_read_prov(os.path.join(dp, f)))
    return out


def owned_origin(dest, skip=None):
    """{new_path: old_path} over all provenance tables (except the one at path skip)."""
    out = {}
    root = os.path.join(dest, "build/fetch/provenance")
    for dp, _, fn in os.walk(root):
        for f in fn:
            if f.endswith(".tsv") and not (skip and os.path.abspath(os.path.join(dp, f)) == os.path.abspath(skip)):
                for k, v in _read_prov(os.path.join(dp, f)).items():
                    if len(v) > 1:
                        out[k] = v[1]
    return out


def owned_paths_except(dest, skip):
    out = set()
    root = os.path.join(dest, "build/fetch/provenance")
    for dp, _, fn in os.walk(root):
        for f in fn:
            q = os.path.join(dp, f)
            if f.endswith(".tsv") and os.path.abspath(q) != os.path.abspath(skip):
                out.update(_read_prov(q))
    return out


def _read_prov(path):
    out = {}
    if os.path.exists(path):
        with open(path, encoding="utf-8") as fh:
            for line in fh:
                if line.startswith("#") or not line.strip():
                    continue
                f = line.rstrip("\n").split("\t")
                out[f[0]] = f
    return out


def _write(dst, data, link, exe):
    """Write only when the content differs; returns True when it wrote."""
    if link is not None:
        if os.path.islink(dst) and os.readlink(dst) == link:
            return False
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if os.path.lexists(dst):
            os.remove(dst)
        os.symlink(link, dst)
        return True
    if os.path.isfile(dst) and not os.path.islink(dst):
        with open(dst, "rb") as f:
            same = f.read() == data
        if same:
            if exe != os.access(dst, os.X_OK):
                os.chmod(dst, 0o755 if exe else 0o644)
            return False
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if os.path.lexists(dst):
        os.remove(dst)
    with open(dst, "wb") as f:
        f.write(data)
    os.chmod(dst, 0o755 if exe else 0o644)
    return True


def _filter_member_list(args, pm, rw, imported_pkgs, lst, prov):
    """Keep the elements of a members list whose package was imported, mapped to the new labels."""
    src = os.path.join(args.source, lst["from"])
    with open(src, encoding="utf-8") as fh:
        text = fh.read()
    keep_re = re.compile(r'^(\s*)"(//[^"]+)",?[ \t]*(#.*)?$')
    out, kept, dropped = [], 0, 0
    roots = lst.get("roots")  # source directories whose members this slice adds; members kept by earlier slices stay
    before = set()
    dstp = os.path.join(args.dest, lst["to"])
    if roots is not None and os.path.exists(dstp):
        with open(dstp, encoding="utf-8") as fh:
            before = set(re.findall(r'"(//[^"]+)"', fh.read()))
    for line in text.split("\n"):
        m = keep_re.match(line)
        if not m:
            out.append(line)
            continue
        label = m.group(2)
        pkg = WHOLE_LABEL_RE.match(label).group(1)
        in_roots = roots is None or any(pkg == r or pkg.startswith(r.rstrip("/") + "/") for r in roots)
        if pkg in imported_pkgs and (in_roots or rw.label(pkg, WHOLE_LABEL_RE.match(label).group(2), lst["from"]) in before):
            new = rw.label(pkg, WHOLE_LABEL_RE.match(label).group(2), lst["from"])
            out.append('%s"%s",%s' % (m.group(1), new, ("  " + m.group(3)) if m.group(3) else ""))
            kept += 1
        else:
            dropped += 1
    data = "\n".join(out).encode()
    # an empty list is still a list; callers load the names unchanged
    dst = os.path.join(args.dest, lst["to"])
    w = _write(dst, data, None, False)
    prov.append((lst["to"], lst["from"], "", hashlib.sha256(data).hexdigest(), "100644"))
    rw.stats["member-list-kept"] = rw.stats.get("member-list-kept", 0) + kept
    rw.stats["member-list-dropped"] = rw.stats.get("member-list-dropped", 0) + dropped
    return 1 if w else 0


COMP_START_RE = re.compile(r"^    \{$")
COMP_END_RE = re.compile(r"^    \},?$")
COMP_LABEL_RE = re.compile(r'"(//[\w./+-]*(?::[\w./+@=%,-]*)?)"')


def filter_component_text(text, pm, repo, imported_pkgs, rw, here, translate=None):
    """Filter a list of component dicts (nix/comp_*.bzl): an entry stays only when every label it names is a package that
    is imported; the labels are mapped. The `dir` string is the component's identity (pname bin-cat) and is kept as written.
    Returns (text, kept, dropped) with dropped = {reason: count}."""
    out, entry, pending = [], None, []
    kept, dropped = 0, {}
    for line in text.split("\n"):
        if entry is None:
            if COMP_START_RE.match(line):
                entry = [line]
            elif line.startswith("    #"):
                pending.append(line)
            else:
                out.extend(pending)
                pending = []
                out.append(line)
            continue
        entry.append(line)
        if not COMP_END_RE.match(line):
            continue
        reason = None
        new_entry = []
        for el in entry:
            def sub(m):
                nonlocal reason
                lm = WHOLE_LABEL_RE.match(m.group(1))
                pkg = lm.group(1)
                if pkg in imported_pkgs:
                    r = rw.label(pkg, lm.group(2), here)
                    r = r if r else m.group(1)
                    return '"%s"' % (translate(r) if translate else r)
                if reason is None:
                    reason = "excluded" if pm.excluded(repo, pkg) else "not-yet-imported"
                return m.group(0)
            new_entry.append(COMP_LABEL_RE.sub(sub, el))
        if reason is None:
            out.extend(pending)
            out.extend(new_entry)
            kept += 1
        else:
            dropped[reason] = dropped.get(reason, 0) + 1
        entry, pending = None, []
    out.extend(pending)
    return "\n".join(out), kept, dropped


def _filter_component_list(args, pm, rw, imported_pkgs, lst, prov):
    with open(os.path.join(args.source, lst["from"]), encoding="utf-8") as fh:
        text = fh.read()
    translate = None
    if lst.get("taxonomy_map"):
        # the tree has been renamed to pkgs/<category>/<name> (rename_taxonomy.py): the path map still gives the pre-rename component
        import rename_taxonomy as rt
        rows = rt.load_map(os.path.join(args.dest, lst["taxonomy_map"]))

        def translate(lab):
            # the path map may already give the final name (pkgs/net/bluetooth) that is also the pre-rename name of another
            # component: translating it again would move it twice. Keep the spelling that is a package in the tree.
            t = rt.translate_label(lab, rows)
            pkg = lambda l: l[2:].split(":")[0]
            if t != lab and not os.path.exists(os.path.join(args.dest, pkg(t), "BUILD.bazel")) and os.path.exists(os.path.join(args.dest, pkg(lab), "BUILD.bazel")):
                return lab
            return t
    text, kept, dropped = filter_component_text(text, pm, args.repo, imported_pkgs, rw, lst["from"], translate)
    new = pm.map(args.repo, lst["from"])
    if new is None:
        raise MapError("component list %s has no destination in the path map" % lst["from"])
    data = text.encode()
    w = _write(os.path.join(args.dest, new), data, None, False)
    prov.append((new, lst["from"], "", hashlib.sha256(data).hexdigest(), "100644"))
    rw.stats["component-list-kept"] = rw.stats.get("component-list-kept", 0) + kept
    for k, v in dropped.items():
        rw.stats["component-list-dropped-" + k] = rw.stats.get("component-list-dropped-" + k, 0) + v
    return 1 if w else 0


def _record_import(args, pm, slice_name, files, rw):
    path = args.path_map
    with open(path, encoding="utf-8") as fh:
        data = json.load(fh)
    imports = [i for i in data.get("imports", []) if not (i.get("repo") == args.repo and i.get("slice") == slice_name)]
    imports.append({"repo": args.repo, "slice": slice_name, "commit": args.commit, "files": files})
    data["imports"] = sorted(imports, key=lambda i: (i["repo"], i["slice"]))
    with open(path, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=1)
        f.write("\n")


# ---------------------------------------------------------------- scan (measure)


def run_scan(args):
    pm = PathMap.load(args.path_map)
    rows = source_files(args.source)
    tops = top_dirs(rows)
    rw = Rewriter(pm, args.repo, args.source, tops, None, prune=True)
    n_files = n_excl = n_unm = 0
    unmapped_tops = {}
    seen_dest, collisions = {}, []
    for mode, blob, path in rows:
        if pm.excluded(args.repo, path):
            n_excl += 1
            continue
        if pm.map(args.repo, path) is None:
            n_unm += 1
            t = "/".join(path.split("/")[:2])
            unmapped_tops[t] = unmapped_tops.get(t, 0) + 1
            continue
        n_files += 1
        prev = seen_dest.setdefault(pm.map(args.repo, path), path)
        if prev != path:
            collisions.append((pm.map(args.repo, path), prev, path))
        if is_bazel_file(os.path.basename(path)) and mode != "120000":
            rw.text(open(os.path.join(args.source, path), encoding="utf-8", errors="replace").read(), path)
    print(json.dumps({"destination_collisions": len(collisions), "collision_examples": collisions[:5], "mapped_files": n_files, "excluded_files": n_excl, "unmapped_files": n_unm,
                      "unmapped_by_top2": dict(sorted(unmapped_tops.items(), key=lambda x: -x[1])[:40]),
                      "dangling_top": dict(sorted(((k, len(v)) for k, v in rw.dangling.items()), key=lambda x: -x[1])[:25]),
                      "unmapped_path_literals": dict(sorted(((k, len(v)) for k, v in rw.ambiguous.items()), key=lambda x: -x[1])[:15]),
                      "rewrites": rw.stats}, indent=1, sort_keys=True))


# ---------------------------------------------------------------- stage comparison


def read_listing(path):
    """Lines 'sha256<TAB>relative/path' (or just a path) -> {path: sha256|''}."""
    out = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line:
                continue
            if "\t" in line:
                h, p = line.split("\t", 1)
            else:
                h, p = "", line
            out[p] = h
    return out


def run_stagecmp(args):
    """BEFORE is a staged tree listing of the source repository, AFTER of the monorepo.  Every path of the //:world stage is
    <something>/usr/src/<machine>/<package>/<file>; the package is mapped, the rest is kept."""
    pm = PathMap.load(args.path_map)
    before, after = read_listing(args.before), read_listing(args.after)
    pat = re.compile(r"^(.*?usr/src/[^/]+/)(.*)$")
    mapped, unmapped = {}, []
    for p, h in before.items():
        m = pat.match(p)
        if not m:
            mapped[p] = h
            continue
        head, rest = m.groups()
        # The kernel is staged as sys/GENERIC and its modules as sys/GENERIC/modules/usr/src/<package>/<file>, where make
        # puts them: that directory is a stage layout, not a package; only the module's package path is mapped.
        stage = ""
        if rest.startswith("sys/GENERIC/"):
            rest = rest[len("sys/GENERIC/"):]
            stage = "sys/GENERIC/"
            if rest.startswith("modules/usr/src/"):
                stage += "modules/usr/src/"
                rest = rest[len("modules/usr/src/"):]
            else:
                mapped[head + stage + rest] = h
                continue
        head += stage
        parts = rest.split("/")
        newp = None
        for k in range(len(parts) - 1, 0, -1):  # the longest package prefix that maps
            cand = pm.map(args.repo, "/".join(parts[:k]))
            if cand is not None:
                newp = head + cand + "/" + "/".join(parts[k:])
                break
        if newp is None:
            unmapped.append(p)
        else:
            mapped[newp] = h
    missing = sorted(set(mapped) - set(after))
    extra = sorted(set(after) - set(mapped))
    differ = sorted(p for p in set(mapped) & set(after) if mapped[p] and after[p] and mapped[p] != after[p])
    print("before: %d files, after: %d files" % (len(before), len(after)))
    print("missing after import: %d, extra after import: %d, unmapped before-paths: %d" % (len(missing), len(extra), len(unmapped)))
    print("same path, different content hash: %d" % len(differ))
    for tag, lst in (("MISSING", missing), ("EXTRA", extra), ("UNMAPPED", unmapped), ("DIFFERENT", differ)):
        for p in lst[:50]:
            print("  %s %s" % (tag, p))
    ok = not missing and not extra and not unmapped
    print("FILE SETS EQUAL modulo the path map" if ok else "FILE SETS DIFFER")
    if args.require_same_content and differ:
        return 1
    return 0 if ok else 1


# ---------------------------------------------------------------- map lookup


def run_map(args):
    pm = PathMap.load(args.path_map)
    rc = 0
    for p in args.paths:
        why = pm.excluded(args.repo, p)
        new = pm.map(args.repo, p)
        print("%s\t%s" % (p, ("-> " + new) if new else ("EXCLUDED: " + why) if why else "UNMAPPED"))
        rc |= new is None
    return rc


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    for name in ("import", "scan", "map", "stagecmp"):
        p = sub.add_parser(name)
        p.add_argument("--path-map", "--map", dest="path_map", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "freebsd-path-map.json"))
        p.add_argument("--repo", default="daemonarchy-src")
        if name in ("import", "scan"):
            p.add_argument("--source", required=True)
        if name == "import":
            p.add_argument("--commit", required=True)
            p.add_argument("--slice", required=True)
            p.add_argument("--dest", required=True)
            p.add_argument("--force", action="store_true", help="overwrite files the importer does not own")
        if name == "map":
            p.add_argument("paths", nargs="+")
        if name == "stagecmp":
            p.add_argument("before")
            p.add_argument("after")
            p.add_argument("--require-same-content", action="store_true")
    a = ap.parse_args(argv)
    try:
        if a.cmd == "import":
            return run_import(a) or 0
        if a.cmd == "scan":
            return run_scan(a) or 0
        if a.cmd == "map":
            return run_map(a)
        return run_stagecmp(a)
    except MapError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
