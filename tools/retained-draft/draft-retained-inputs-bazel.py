#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""DRAFT generator for the daemonarchy retained-project manifest and profile on Bazel and Nix (1.7).

Replaces draft-retained-inputs.py (poudriere, make, pkg).  Run with the Literate AI runtime's
interpreter from the project root, after closure-inventory.py and stage-closure.py have
produced the untracked ./closure directory from closure-spec.bazel.json:

    python tools/retained-draft/draft-retained-inputs-bazel.py \\
        --tests tests.txt --manifest-out /abs/path/outside/tree/manifest.bazel.draft.json

`--tests` lists the Bazel test labels (`bazel query 'kind(test, //tests:all)'`).  It writes the
profile and test policy next to itself and the manifest to --manifest-out.  It reads, hashes and
lists; it runs nothing from the tree and asserts no build, test, signing or acceptance result.
The Nix half is not a profile action yet: see PROVENANCE-bazel.md.
"""
import argparse
import hashlib
import importlib.util
import json
import os
import stat
import sys
from pathlib import Path

from literate_ai.contracts.execution_dispatch import ExecutionWorker, ExecutionWorkerKind
from literate_ai.contracts.retained_project import (
    RetainedProjectLimits,
    RetainedProjectManifest,
    RetainedProjectMember,
    RetainedProjectTreePolicy,
)
from literate_ai.contracts.retained_project_lifecycle import RetainedProjectProfile
from literate_ai.contracts.retained_project_tests import RetainedProjectTestPolicy
from literate_ai.projects import ProjectConfigurationStore

HERE = "tools/retained-draft"
PROFILE = HERE + "/profile.bazel.draft.json"
POLICY = HERE + "/test-policy.bazel.draft.json"
CLOSURE = HERE + "/closure-inventory.bazel.json"
RELEASE = "literate.release.json"
TARGET = "freebsd"
TC = "closure/toolchain/bin/"
EXCLUDED_TOP = {".git", ".literate", "retained-out", "_build", ".litai-cache-locks", "generated", "bazel-bin",
                "bazel-out", "bazel-testlogs", "bazel-daemonarchy"}
# Excluded by run-bazel-tests.sh, in plain view: the first times out natively (undiagnosed), the second needs QEMU.
EXCLUDED_TESTS = ("//tests:installer_progress_py", "//tests:qemu_worker_py", "//tests:vt_console_colors_py")
DOC_INCLUDE = ("docs/**/*.md", "*.md", "components/**/*.md", "secureboot/**/*.md",
               "overlay/**/*.md", "skills/**/*.md", "workflows/**/*.md", "sdk/**/*.md",
               "tools/**/*.md")


def role_of(path: str) -> str:
    if path.startswith("closure/toolchain/"):
        return "toolchain"
    if path.startswith("closure/dependency/"):
        return "dependency"
    if path == RELEASE:
        return "release-policy"
    if path == POLICY:
        return "test-policy"
    if path == PROFILE or path in ("MODULE.bazel", "MODULE.bazel.lock", ".bazelrc", ".bazelversion") \
            or path.startswith(HERE + "/run-") or path == HERE + "/accept-bazel.py" or path.startswith(HERE + "/closure-"):
        return "build-definition"
    if path.startswith("tests/") or path == HERE + "/bazel-report.py":
        return "test-definition"
    if path.startswith("docs/") or path.endswith(".md") and "/" not in path \
            or path == HERE + "/docs-tree-check.py":
        return "docs-definition"
    return "source"


def sha256(path: Path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1 << 20), b""):
            h.update(block)
    return h.hexdigest()




def inventory(root: Path, roots):
    members, dirs = [], []

    def visit(rel: str):
        full = root / rel
        st = os.lstat(full)
        if stat.S_ISLNK(st.st_mode):
            target = os.readlink(full)
            data = target.encode()
            members.append(RetainedProjectMember(rel, len(data), 0o120000,
                hashlib.sha256(data).hexdigest(), role_of(rel), symlink_target=target))
        elif stat.S_ISDIR(st.st_mode):
            dirs.append(rel)
            for name in os.listdir(full):
                visit(rel + "/" + name)
        elif stat.S_ISREG(st.st_mode):
            mode = 0o755 if st.st_mode & 0o111 else 0o644
            members.append(RetainedProjectMember(rel, st.st_size, mode,
                sha256(full), role_of(rel)))
        else:
            raise SystemExit("special file in retained roots: " + rel)

    for r in roots:
        visit(r)
    members.sort(key=lambda m: m.path)
    return tuple(members), tuple(sorted(dirs))




def doc_files(root: Path):
    spec = importlib.util.spec_from_file_location("docs_tree_check", root / HERE / "docs-tree-check.py")
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    found = []
    for base, dirs, names in os.walk(root):
        dirs[:] = sorted(d for d in dirs if d not in (".git", "_build", "closure", "retained-out"))
        for n in sorted(names):
            rel = os.path.relpath(os.path.join(base, n), root)
            if module.matches(rel, DOC_INCLUDE):
                found.append(rel)
    return found




def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--manifest-out", required=True)
    ap.add_argument("--tests", required=True, help="file with one Bazel test label per line")
    args = ap.parse_args()
    root = Path.cwd().resolve()
    labels = sorted(l.strip() for l in Path(args.tests).read_text().splitlines()
                    if l.strip().startswith("//") and l.strip() not in EXCLUDED_TESTS)
    roots = tuple(sorted([n for n in os.listdir(root) if n not in EXCLUDED_TOP | {"verification"}]
                         + ["verification/" + n for n in os.listdir(root / "verification")
                            if n != "retained-project-acceptance.json"]))
    definition = ProjectConfigurationStore(root).read().definition
    closure = json.loads((root / CLOSURE).read_text())
    if closure["problems"]:
        raise SystemExit("closure inventory has unresolved problems")

    policy = RetainedProjectTestPolicy.from_dict({
        "schema": "literate-ai/retained-project-test-policy@1",
        "project_policy_identity": definition.test_receipt_policy.identity.uri,
        "cases": [{"id": l.lstrip("/"), "action": "bazel-test-report", "skip_reason": None} for l in labels],
        "reports": [{"action": "bazel-test-report", "path": "tests-bazel/report.json"}],
    })
    (root / POLICY).write_text(json.dumps(policy.to_dict(), indent=2) + "\n")

    limits = RetainedProjectLimits(100_000, 3758096384, 6 * 1024**3)
    tree = RetainedProjectTreePolicy(case_sensitive=True)
    (root / PROFILE).write_text("{}\n")
    members, dirs = inventory(root, roots)
    provisional = RetainedProjectManifest(roots, members, limits, dirs, (), tree)
    by_path = {m.path: m for m in members}

    def tool(name):
        m = by_path[TC + name]
        return {"name": name, "path": m.path, "identity": "sha256:" + m.sha256}

    worker = ExecutionWorker("local", ExecutionWorkerKind.LOCAL, target_profile=TARGET)
    IR = "{input_root}/"
    py = "python3.12"
    docs_files = doc_files(root)
    profile = {
        "schema": "literate-ai/retained-project-profile@1",
        "authority_mode": "retained-project",
        "target": TARGET,
        "worker_identity": worker.identity.uri,
        "toolchain_identity": provisional.role_identity({"sdk", "toolchain"}).uri,
        "dependency_identity": provisional.role_identity({"dependency"}).uri,
        "test_policy_identity": "sha256:" + by_path[POLICY].sha256,
        "release_policy_identity": "sha256:" + by_path[RELEASE].sha256,
        "acceptance_policy_identity": "sha256:" + hashlib.sha256(
            (root / "verification" / "retained-project-acceptance.json").read_bytes()).hexdigest(),
        "tools": [tool(t["name"]) for t in closure["tools"] if t["role"] == "toolchain"
                  and open(root / (TC + t["name"]), "rb").read(4) == b"\x7fELF"],
        "runtime_library_paths": ["closure/toolchain/lib", "closure/toolchain/openjdk21/lib",
                                  "closure/toolchain/openjdk21/lib/server"],
        "actions": [
            # The repository's Bazel tests with the checked-in `freebsd` config; the build events land
            # in {output_root}/bazel/bep.json.  Excluded labels are listed in EXCLUDED_TESTS.
            {"id": "bazel-tests", "stage": "build", "tool": "sh",
             "argv": [IR + HERE + "/run-bazel-tests.sh", "{output_root}/bazel"],
             "requires": [], "inventory": list(labels), "outputs": ["bazel"],
             "timeout_seconds": 14400},
            # Per-label results from the build events: no outcome is defaulted or reused.
            {"id": "bazel-test-report", "stage": "test", "tool": py,
             "argv": ["-B", IR + HERE + "/bazel-report.py", "--action", "bazel-test-report",
                      "--bep", "{output_root}/bazel/bep.json",
                      "--output", "{output_root}/tests-bazel/report.json"]
                     + [a for l in labels for a in ("--expect", l)],
             "requires": ["bazel-tests"], "inventory": [l.lstrip("/") for l in labels],
             "outputs": ["tests-bazel"], "timeout_seconds": 600},
            # Whole-tree check of every project-authored Markdown file.
            {"id": "docs-tree", "stage": "docs", "tool": py,
             "argv": ["-B", IR + HERE + "/docs-tree-check.py", "--root", "{input_root}"]
                     + [a for p in DOC_INCLUDE for a in ("--include", p)]
                     + ["--output", "{output_root}/docs-tree/report.json"],
             "requires": ["bazel-tests"],
             "inventory": ["docs-tree:" + f for f in docs_files],
             "outputs": ["docs-tree"], "timeout_seconds": 3600},
            # Independent acceptance of the test run: its own parser re-reads the raw build events and
            # the report.  Acceptance of a test run only: no image is produced here.
            {"id": "accept-bazel", "stage": "accept", "tool": py,
             "argv": ["-B", IR + HERE + "/accept-bazel.py", "--bep", "{output_root}/bazel/bep.json",
                      "--report", "{output_root}/tests-bazel/report.json",
                      "--output", "{output_root}/acceptance/bazel.json"]
                     + [a for l in labels for a in ("--expect", l)],
             "requires": ["bazel-tests", "bazel-test-report", "docs-tree"],
             "inventory": ["bazel:" + c for c in ("report-matches-events", "expected-ran",
                                                  "no-extra-failures", "build-succeeded")],
             "outputs": ["acceptance"], "timeout_seconds": 600},
        ],
        "package_inventory": ["bazel"],
    }
    RetainedProjectProfile.from_dict(profile)
    (root / PROFILE).write_text(json.dumps(profile, indent=2) + "\n")

    members, dirs = inventory(root, roots)
    manifest = RetainedProjectManifest(roots, members, limits, dirs, (), tree)
    out = Path(args.manifest_out)
    out.write_text(json.dumps(manifest.to_dict(), separators=(",", ":")) + "\n")
    print(json.dumps({
        "roots": len(roots), "members": len(members), "directories": len(dirs),
        "total_bytes": sum(m.size for m in members), "tools": len(profile["tools"]),
        "bazel_tests": len(labels), "doc_files": len(docs_files),
        "manifest_identity": manifest.identity.uri,
        "profile_identity": RetainedProjectProfile.from_dict(profile).identity.uri,
    }, indent=2))


if __name__ == "__main__":
    sys.exit(main())
