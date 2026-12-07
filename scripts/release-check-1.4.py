#!/usr/bin/env python3
"""Release gate for stable and explicit RC records (`litai release check`).

It replaces release-check-1.3.1.py, which pins one release's source commits and evidence.
This gate pins nothing: the release record names the inputs, and the gate refuses anything
the record does not prove. It fails closed. It checks, in order:

  1. DAEMONARCHY_RELEASE_RECORD (absolute path) is a release-inputs@1 record for exactly
     VERSION, has its stable or explicitly selected candidate tag, selects this checkout's HEAD as installer_commit,
     and carries no `TODO` placeholder digest (scripts/prepare-release.py writes those).
  2. release/current.json names the same stable version, or the candidate's retained
     stable selection, with no `TODO` placeholder.
  3. `litai verify` authority and locks pass.
  4. The stdlib documentation, version and lifecycle suites pass.
  5. scripts/verify-release-assets.py verifies the staged assets in DAEMONARCHY_RELEASE_ASSETS
     against the record (and DAEMONARCHY_CLOSURE_ASSETS when the record carries closure feeds).

Native ISO runtime, physical hardware, publication and the LitAI test receipt are separate
acceptance gates; passing this gate does not claim them.
"""

import importlib.util
import json
import os
from pathlib import Path
import re
import subprocess
import sys

CONTROL_ROOT = Path(__file__).resolve().parents[1]
ROOT = Path(os.environ.get("DAEMONARCHY_RELEASE_ROOT") or CONTROL_ROOT)
VERSION_RE = re.compile(r"(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\Z")
SUITES = ("tests/docs-release-sync.py", "tests/version-sync.py", "tests/docs-lifecycle.py")
CONTROL_PATHS = {"scripts/release-check-1.4.py", "tests/release-check-1.4.py",
                 "HACKING.md", "docs/roadmap/active-work.md"}
REVIEW_PATH = "docs/architecture/design-traceability.md"
REVIEW_MARKER = re.compile(r"(?m)^<!-- literate-ai:authority-reviewed sha256:[0-9a-f]{64} -->$")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def unique_pairs(pairs):
    value = {}
    for key, item in pairs:
        require(key not in value, "duplicate JSON key: " + key)
        value[key] = item
    return value


def document(path):
    require(path.is_file() and not path.is_symlink(), "missing regular file: " + str(path))
    return json.loads(path.read_text(), object_pairs_hook=unique_pairs)


def external_path(variable, directory=False):
    value = os.environ.get(variable, "")
    require(bool(value), "set " + variable + " to the reviewed " + ("stage" if directory else "record"))
    path = Path(value)
    require(path.is_absolute() and not path.is_symlink(), variable + " must be an absolute, non-symlink path")
    path = path.resolve(strict=True)
    require(path.is_dir() if directory else path.is_file(), variable + " has the wrong kind of path")
    return path


def has_placeholder(value):
    if isinstance(value, str):
        return "TODO" in value
    if isinstance(value, dict):
        return any(has_placeholder(item) for item in value.values())
    if isinstance(value, list):
        return any(has_placeholder(item) for item in value)
    return False


def run(*argv, cwd=None):
    subprocess.run(argv, cwd=ROOT if cwd is None else cwd, check=True)


def authority_identity(root):
    result = json.loads(subprocess.check_output(
        ["litai", "project", "documentation-review"], cwd=root, text=True))
    require(result.get("ok") is True, "cannot inspect documentation authority")
    identity = result["result"]["authority_identity"]
    require(isinstance(identity, str) and re.fullmatch(r"sha256:[0-9a-f]{64}", identity),
            "invalid documentation authority identity")
    return identity


def authority_checkout(head):
    """Admit reviewed operator controls without changing frozen image sources."""
    if ROOT.resolve() == CONTROL_ROOT.resolve():
        return ROOT
    for root in (ROOT, CONTROL_ROOT):
        run("git", "diff", "--exit-code", "--quiet", "HEAD", "--", cwd=root)
    run("git", "merge-base", "--is-ancestor", head, "HEAD", cwd=CONTROL_ROOT)
    changed = set(subprocess.check_output(
        ["git", "diff", "--name-only", head, "HEAD", "--"],
        cwd=CONTROL_ROOT, text=True).splitlines())
    require(changed <= CONTROL_PATHS | {REVIEW_PATH},
            "separate controls change frozen runtime, contracts or locks")
    if REVIEW_PATH in changed:
        original = subprocess.check_output(
            ["git", "show", head + ":" + REVIEW_PATH], cwd=CONTROL_ROOT, text=True)
        reviewed = (CONTROL_ROOT / REVIEW_PATH).read_text()
        require(len(REVIEW_MARKER.findall(original)) == 1
                and len(REVIEW_MARKER.findall(reviewed)) == 1
                and REVIEW_MARKER.sub("", original) == REVIEW_MARKER.sub("", reviewed),
                "separate controls change authority beyond its review marker")
    require(authority_identity(ROOT) == authority_identity(CONTROL_ROOT),
            "separate controls select different documentation authority")
    return CONTROL_ROOT


def check_record(record, version, head):
    require(record.get("schema") == "daemonarchy/release-inputs@1", "not a release-inputs record")
    require(record.get("version") == version, "record is not for release " + version)
    candidate = "candidate" in record
    expected_tag = "daemonarchy-" + version
    if candidate:
        spec = importlib.util.spec_from_file_location(
            "release_asset_selection", Path(__file__).with_name("verify-release-assets.py"))
        require(spec is not None and spec.loader is not None, "release asset verifier is unavailable")
        selection = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(selection)
        expected_tag = selection.expected_release_tag(record)
    require(record.get("tag") == expected_tag,
            "record is not for release " + version)
    require(record.get("installer_commit") == head, "record selects another product commit")
    require(not has_placeholder(record), "record still has TODO placeholders")
    current = document(ROOT / "release/current.json")
    if candidate:
        stable_tag = record["candidate"]["stable_latest_tag"]
        require(current.get("tag") == stable_tag
                and current.get("version") == stable_tag.removeprefix("daemonarchy-"),
                "release/current.json does not retain the candidate's pinned stable selection")
    else:
        require(current.get("version") == version, "release/current.json is not at " + version)
    require(not has_placeholder(current), "release/current.json still has TODO placeholders")


def main():
    version = (ROOT / "VERSION").read_text().strip()
    require(VERSION_RE.fullmatch(version) is not None, "VERSION is not major.minor.patch")
    record_path = external_path("DAEMONARCHY_RELEASE_RECORD")
    record = document(record_path)
    head = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    check_record(record, version, head)
    run("litai", "verify", "--gate", "authority", "--gate", "locks",
        cwd=authority_checkout(head))
    for suite in SUITES:
        run(sys.executable, "-I", suite)
    command = [sys.executable, "scripts/verify-release-assets.py", "--record", str(record_path),
               "--assets", str(external_path("DAEMONARCHY_RELEASE_ASSETS", True))]
    if record.get("closure_feeds"):
        command += ["--closure-assets", str(external_path("DAEMONARCHY_CLOSURE_ASSETS", True))]
    run(*command)
    print(version + " release gate passed: record, authority, locks, documentation and staged assets")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, KeyError, TypeError, subprocess.CalledProcessError) as error:
        sys.exit("release gate refused: " + str(error))
