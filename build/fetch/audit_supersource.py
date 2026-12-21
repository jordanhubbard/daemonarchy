#!/usr/bin/env python3
"""Classify all ports_index.json entries for the MONO-001 super-source + lockfile architecture.

Usage:
    python3 build/fetch/audit_supersource.py \\
        --ports-index build/ports/ports_index.json \\
        --path-map build/fetch/freebsd-path-map.json \\
        [--ports-git /path/to/daemonarchy-ports] \\
        --out docs/roadmap/monorepo-supersource-manifest.tsv

Reads `ports_index.json`, `freebsd-path-map.json`, and (when `--ports-git` is supplied, else
the already-imported `pkgs/` directories in the monorepo) the `files/patch-*` list of every
port to classify each entry into one deterministic disposition:

  - `deduped_in_tree`        : superseded by canonical base/third_party source (`PORT_IN_TREE`)
  - `prune_to_lockfile`      : unpatched (or build-metadata-only) PyPI / CPAN / RubyGem wrapper
                               port to remove from `pkgs/` and solve via `uv.lock` /
                               `cpanfile.snapshot` / `Gemfile.lock`
  - `lockfile_with_override` : PyPI / CPAN / RubyGem module carrying a genuine C/XS/OS patch;
                               prune the port wrapper and record the patch/FFI binding in
                               `build/deps/overrides/<ecosystem>/<name>`
  - `leaf_app_lockfile`      : standalone Cargo or Go application/CLI; keep `//pkgs/<domain>/<app>`
                               for the application source, solve crates/modules via `Cargo.lock` /
                               `go.sum` (`build/deps/`), never per-crate port wrappers
  - `unpack_super_source`    : native C/C++/system/desktop/data component; unpack upstream archive,
                               commit patches directly into source in-tree, and emit `PkgOutputInfo`
                               under unified `/usr` (no `@ports_hub` tarball/patch indirection)
"""

import argparse
import csv
import glob
import json
import os
import subprocess
import sys
from collections import Counter

META_PATCH_SUBSTRINGS = (
    "pyproject.toml",
    "setup.py",
    "setup.cfg",
    "makefile.pl",
    "build.pl",
    "cargo.toml",
    "cargo.lock",
    "gemspec",
)


def classify_ecosystem(origin, entry):
    _, name = origin.split("/", 1)
    dists = entry.get("dists", [])
    src_dists = [d for d in dists if d.get("kind", "src") == "src"]
    urls = [u for d in src_dists for u in d.get("urls", [])]
    u0 = urls[0] if urls else ""

    if any(d.get("kind") == "crate" for d in dists):
        return "cargo"
    if entry.get("golock") or "proxy.golang.org" in u0:
        return "gomod"
    if "pythonhosted.org" in u0 or name.startswith("py-"):
        return "pypi"
    if "cpan.metacpan.org" in u0 or name.startswith("p5-"):
        return "cpan"
    if "rubygems.org" in u0 or name.startswith("rubygem-"):
        return "rubygems"
    return "native"


def is_build_meta_only_patches(patch_names):
    if not patch_names:
        return False
    for pname in patch_names:
        stem = pname[len("patch-"):] if pname.startswith("patch-") else pname
        low = stem.lower()
        if any(tok in low for tok in META_PATCH_SUBSTRINGS):
            continue
        if low.startswith(("test", "tests_", "t_", "t__")):
            continue
        return False
    return True


def classify_patch_status(patch_names, dist_patch_count):
    if not patch_names and dist_patch_count == 0:
        return "unpatched"
    if dist_patch_count == 0 and is_build_meta_only_patches(patch_names):
        return "build_meta_only"
    return "code_or_os_patch"


def classify_disposition(ecosystem, patch_status, excluded_reason):
    if excluded_reason:
        return "deduped_in_tree"
    if ecosystem in ("pypi", "cpan", "rubygems"):
        if patch_status in ("unpatched", "build_meta_only"):
            return "prune_to_lockfile"
        return "lockfile_with_override"
    if ecosystem in ("cargo", "gomod"):
        return "leaf_app_lockfile"
    return "unpack_super_source"


def load_patches_from_ports_git(ports_git, origins):
    out = subprocess.check_output(
        ["git", "--no-lazy-fetch", "-C", ports_git, "ls-tree", "-r", "--name-only", "HEAD"],
        text=True,
    )
    patches = {o: [] for o in origins}
    extras = {o: [] for o in origins}
    for path in out.splitlines():
        parts = path.split("/")
        if len(parts) >= 4 and parts[2] == "files":
            origin = parts[0] + "/" + parts[1]
            if origin in patches:
                fn = "/".join(parts[3:])
                if parts[3].startswith("patch-"):
                    patches[origin].append(fn)
                else:
                    extras[origin].append(fn)
    return patches, extras


def load_patches_from_monorepo(repo_root, index):
    patches = {}
    extras = {}
    for origin, entry in index.items():
        pkg_dir = os.path.join(repo_root, entry.get("pkg", ""))
        p_list, e_list = [], []
        files_dir = os.path.join(pkg_dir, "files")
        if os.path.isdir(files_dir):
            for p in sorted(glob.glob(os.path.join(files_dir, "**"), recursive=True)):
                if not os.path.isfile(p):
                    continue
                rel = os.path.relpath(p, files_dir)
                if rel.split(os.sep)[0].startswith("patch-"):
                    p_list.append(rel)
                else:
                    e_list.append(rel)
        patches[origin] = sorted(p_list)
        extras[origin] = sorted(e_list)
    return patches, extras


def load_port_exclusions(path_map_file):
    if not path_map_file or not os.path.isfile(path_map_file):
        return {}
    pm = json.load(open(path_map_file, encoding="utf-8"))
    excl = {}
    for e in pm.get("exclusions", []):
        if e.get("from_repo") == "daemonarchy-ports":
            excl[e["prefix"]] = e.get("reason", "excluded")
    return excl


def audit_entries(index, patches_by_origin, extras_by_origin, exclusions):
    rows = []
    for origin in sorted(index.keys()):
        entry = index[origin]
        pkg = entry.get("pkg", "")
        eco = classify_ecosystem(origin, entry)
        dists = entry.get("dists", [])
        dist_patches = sum(1 for d in dists if d.get("kind") == "patch")
        pnames = sorted(patches_by_origin.get(origin, []))
        enames = sorted(extras_by_origin.get(origin, []))
        pstat = classify_patch_status(pnames, dist_patches)
        excl_reason = exclusions.get(origin, "")
        disp = classify_disposition(eco, pstat, excl_reason)
        rows.append({
            "origin": origin,
            "monorepo_pkg": pkg,
            "ecosystem": eco,
            "patch_status": pstat,
            "patch_count": len(pnames) + dist_patches,
            "extra_files_count": len(enames),
            "disposition": disp,
            "patches": ",".join(pnames[:5]) + ("..." if len(pnames) > 5 else ""),
        })
    return rows


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--ports-index", required=True)
    ap.add_argument("--path-map", default="")
    ap.add_argument("--ports-git", default="")
    ap.add_argument("--repo-root", default=".")
    ap.add_argument("--out", required=True)
    args = ap.parse_args(argv)

    index = json.load(open(args.ports_index, encoding="utf-8"))
    exclusions = load_port_exclusions(args.path_map)
    if args.ports_git:
        patches, extras = load_patches_from_ports_git(args.ports_git, set(index.keys()))
    else:
        patches, extras = load_patches_from_monorepo(args.repo_root, index)

    rows = audit_entries(index, patches, extras, exclusions)
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    fieldnames = [
        "origin",
        "monorepo_pkg",
        "ecosystem",
        "patch_status",
        "patch_count",
        "extra_files_count",
        "disposition",
        "patches",
    ]
    with open(args.out, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=fieldnames, delimiter="\t", lineterminator="\n")
        w.writeheader()
        w.writerows(rows)

    by_disp = Counter(r["disposition"] for r in rows)
    by_eco = Counter(r["ecosystem"] for r in rows)
    print(f"Classified {len(rows)} ports -> {args.out}", file=sys.stderr)
    print(f"  ecosystems:   {dict(sorted(by_eco.items()))}", file=sys.stderr)
    print(f"  dispositions: {dict(sorted(by_disp.items()))}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
