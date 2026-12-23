#!/usr/bin/env python3
"""Build one unified Nix package closure index across the entire Daemonarchy monorepo (MONO-001).

Replaces both daemonarchy-src's nix_world_index (world.nix) and daemonarchy-ports's
nix_ports_index (ports.nix) plus scripts/gen-pkg-names.py with one global resolver over:
  - ELF DT_NEEDED -> DT_SONAME edges (failing closed on duplicate SONAME providers),
  - explicit runtime package dependencies (rdeps),
  - Kernel Binary Interface bindings (kbi_requires -> kbi_provides),
  - dependency stratum ordering (bootstrap <= kernel <= core <= system <= app),
  - external language ecosystem boundaries (cargo/gomod/pypi/npm/swift forbidden in bootstrap/kernel/core),
  - static-link compile-time SBOM provenance (compiled_deps reverse index and multi-version audit).
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import sys

STRATUM_RANK = {
    "bootstrap": 0,
    "kernel": 1,
    "core": 2,
    "system": 3,
    "app": 4,
}
EXTERNAL_ECOSYSTEMS = {"cargo", "gomod", "pypi", "npm", "swift"}
RESTRICTED_STRATA = {"bootstrap", "kernel", "core"}


def nix_attr(pname: str) -> str:
    return pname.replace("/", "_").replace("-", "_").replace(".", "_")


def parse_compiled_dep(entry: str) -> tuple[str, str, str, str, str]:
    """Parse '<ecosystem>:<name>@<version>[:<license>[:<sha256>]]'."""
    eco, rest = entry.split(":", 1)
    parts = rest.split(":")
    name_ver = parts[0]
    name, ver = name_ver.rsplit("@", 1)
    lic = parts[1] if len(parts) > 1 else ""
    sha = parts[2] if len(parts) > 2 else ""
    return eco, name, ver, lic, sha


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--list", required=True, help="TSV: dir\\tmeta.json")
    ap.add_argument("--out-nix", required=True)
    ap.add_argument("--out-unresolved", required=True)
    ap.add_argument("--out-report", required=True)
    ap.add_argument("--out-names", required=True)
    ap.add_argument("--ignore-soname", action="append", default=[])
    ap.add_argument("--allow-unresolved", action="store_true")
    args = ap.parse_args()

    ignored = set(args.ignore_soname)
    packages: dict[str, dict] = {}
    pkg_dirs: dict[str, str] = {}

    for line in Path(args.list).read_text(encoding="utf-8").splitlines():
        if not line.strip():
            continue
        pkg_dir, meta_path = line.split("\t", 1)
        meta = json.loads(Path(meta_path).read_text(encoding="utf-8"))
        pname = meta["pname"]
        if pname in packages:
            print(f"error: duplicate package pname {pname!r}", file=sys.stderr)
            return 1
        stratum = meta.get("stratum", "system")
        if stratum not in STRATUM_RANK:
            print(f"error: package {pname!r} has unknown stratum {stratum!r}", file=sys.stderr)
            return 1
        meta.setdefault("stratum", stratum)
        meta.setdefault("compiled_deps", [])
        packages[pname] = meta
        pkg_dirs[pname] = pkg_dir

    # Global SONAME -> provider map (fail closed on duplicate providers).
    soname_owner: dict[str, str] = {}
    dup_errors: list[str] = []
    for pname in sorted(packages):
        for so in packages[pname]["provides"]:
            if so in soname_owner and soname_owner[so] != pname:
                dup_errors.append(f"duplicate-soname\t{so}\t{soname_owner[so]}\t{pname}")
            else:
                soname_owner[so] = pname

    # Global KBI (kind:digest) -> provider map.
    kbi_owner: dict[str, list[str]] = {}
    for pname in sorted(packages):
        for kbi in packages[pname]["kbi_provides"]:
            kbi_owner.setdefault(kbi, []).append(pname)

    unresolved: list[str] = list(dup_errors)
    resolved_edges: dict[str, list[str]] = {}
    compiled_index: dict[str, dict] = {}
    versions_by_eco_name: dict[str, set[str]] = {}

    for pname in sorted(packages):
        meta = packages[pname]
        stratum = meta["stratum"]
        rank = STRATUM_RANK[stratum]
        deps: set[str] = set()

        for so in meta["needs"]:
            if so in ignored:
                continue
            provider = soname_owner.get(so)
            if provider is None:
                unresolved.append(f"missing-soname\t{pname}\t{so}")
            elif provider != pname:
                deps.add(provider)

        for rdep in meta["rdeps"]:
            if rdep not in packages:
                unresolved.append(f"missing-rdep\t{pname}\t{rdep}")
            elif rdep != pname:
                deps.add(rdep)

        for kbi in meta["kbi_requires"]:
            providers = kbi_owner.get(kbi, [])
            if not providers:
                unresolved.append(f"missing-kbi\t{pname}\t{kbi}")
            else:
                for prov in providers:
                    if prov != pname:
                        deps.add(prov)

        # Enforce stratum dependency direction (no upward dependencies).
        for dep in sorted(deps):
            dep_stratum = packages[dep]["stratum"]
            if STRATUM_RANK[dep_stratum] > rank:
                unresolved.append(
                    f"stratum-violation\t{pname}({stratum})\t{dep}({dep_stratum})"
                )

        # Enforce stratum external ecosystem boundary and build static SBOM reverse index.
        for entry in meta["compiled_deps"]:
            eco, dep_name, ver, lic, sha = parse_compiled_dep(entry)
            if stratum in RESTRICTED_STRATA and eco in EXTERNAL_ECOSYSTEMS:
                unresolved.append(
                    f"ecosystem-violation\t{pname}({stratum})\t{eco}:{dep_name}@{ver}"
                )
            key = f"{eco}:{dep_name}@{ver}"
            rec = compiled_index.setdefault(
                key,
                {
                    "ecosystem": eco,
                    "name": dep_name,
                    "version": ver,
                    "licenses": [],
                    "sha256s": [],
                    "used_by": [],
                },
            )
            if lic and lic not in rec["licenses"]:
                rec["licenses"].append(lic)
            if sha and sha not in rec["sha256s"]:
                rec["sha256s"].append(sha)
            if pname not in rec["used_by"]:
                rec["used_by"].append(pname)
            versions_by_eco_name.setdefault(f"{eco}:{dep_name}", set()).add(ver)

        resolved_edges[pname] = sorted(deps)

    for rec in compiled_index.values():
        rec["licenses"].sort()
        rec["sha256s"].sort()
        rec["used_by"].sort()

    multi_version_deps = {
        k: sorted(vs)
        for k, vs in sorted(versions_by_eco_name.items())
        if len(vs) > 1
    }

    unresolved.sort()
    Path(args.out_unresolved).write_text(
        "\n".join(unresolved) + ("\n" if unresolved else ""), encoding="utf-8"
    )

    nix_lines = [
        "# Generated by //build/nix:nix_system_index (MONO-001).",
        "# Unified Daemonarchy package graph: in-tree, kernel, driver and upstream packages share one index.",
        '{ system ? builtins.currentSystem, builderShell ? builtins.path { path = /rescue; name = "rescue"; } }:',
        "let self = {",
    ]
    for pname in sorted(packages):
        dep_exprs = " ".join(f'self."{d}"' for d in resolved_edges[pname])
        nix_lines.append(
            f'  "{pname}" = import ./{pkg_dirs[pname]} {{ inherit system builderShell; deps = [ {dep_exprs} ]; }};'
        )
    nix_lines.append("}; in self")
    Path(args.out_nix).write_text("\n".join(nix_lines) + "\n", encoding="utf-8")

    # Unified pkg-names.tsv: canonical pname, origin, and explicit aliases (first-owner deterministic).
    taken: set[str] = set()
    name_rows: list[tuple[str, str, str, str]] = []

    def add_name(key: str, pname: str, version: str) -> None:
        if key and key not in taken:
            taken.add(key)
            name_rows.append((key, nix_attr(pname), pname, version))

    for pname in sorted(packages):
        m = packages[pname]
        add_name(pname, pname, m["version"])
        add_name(m["origin"], pname, m["version"])
    for pname in sorted(packages):
        m = packages[pname]
        for alias in m["aliases"]:
            add_name(alias, pname, m["version"])
    name_rows.sort()
    Path(args.out_names).write_text(
        "\n".join("\t".join(r) for r in name_rows) + ("\n" if name_rows else ""),
        encoding="utf-8",
    )

    owners: dict[str, list[str]] = {}
    strata: dict[str, list[str]] = {}
    for pname in sorted(packages):
        owners.setdefault(packages[pname]["owner"], []).append(pname)
        strata.setdefault(packages[pname]["stratum"], []).append(pname)

    report = {
        "schema": "daemonarchy/unified-package-index@1",
        "package_count": len(packages),
        "unresolved_count": len(unresolved),
        "unresolved": unresolved,
        "soname_providers": dict(sorted(soname_owner.items())),
        "kbi_providers": {k: sorted(v) for k, v in sorted(kbi_owner.items())},
        "owners": {k: sorted(v) for k, v in sorted(owners.items())},
        "strata": {k: sorted(v) for k, v in sorted(strata.items())},
        # LICENSE_PERMS carried from the ports: what the shared cache, release media and installer must not publish.
        "no_redistribute": sorted(
            p for p in packages if {"no-pkg-mirror", "no-dist-mirror"} & set(packages[p].get("license_perms", []))
        ),
        "no_sell": sorted(
            p for p in packages if {"no-pkg-sell", "no-dist-sell"} & set(packages[p].get("license_perms", []))
        ),
        "compiled_deps_index": dict(sorted(compiled_index.items())),
        "multi_version_deps": multi_version_deps,
        "packages": {
            pname: {
                **packages[pname],
                "deps": resolved_edges[pname],
            }
            for pname in sorted(packages)
        },
    }
    Path(args.out_report).write_text(json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")

    if unresolved and not args.allow_unresolved:
        for item in unresolved:
            print(f"error: unresolved closure entry: {item}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
