#!/usr/bin/env python3
"""List retained native QA work from the operator's gate-value inventory.

This read-only planner neither signs nor publishes and never creates acceptance
receipts. Artifact/plan fields are declared context, not an admission decision.
Reuse applicable native results; execute only work invalidated by actual changes.
"""

from __future__ import annotations

import argparse
import hashlib
import json
from pathlib import Path
from urllib.parse import quote


def identity(value):
    data = json.dumps(value, sort_keys=True, separators=(",", ":")).encode()
    return "sha256:" + hashlib.sha256(data).hexdigest()


def prepare(root, plan, files, required_roles, *, receipt_root=None):
    root = Path(root)
    inventory = json.loads((root / "release/gate-inventory.json").read_text())
    provider = plan["provider"]
    prefix = f"https://github.com/{provider['repository']}/releases/download/{quote(plan['tag'], safe='')}/"
    artifacts = [
        {
            "role": item["role"],
            "identity": item["identity"],
            "size": item["size"],
            "public_url": prefix + quote(Path(item["path"]).name, safe=""),
            "verification_status": "declared-not-verified-by-this-planner",
        }
        for item in files["files"]
        if item["role"] in required_roles
    ]
    harness_environment = {"PACKAGE_QA_MODE": "final-rc"}
    if receipt_root is not None:
        receipt_root = Path(receipt_root)
        if (
            not receipt_root.is_absolute()
            or receipt_root.is_symlink()
            or not receipt_root.is_dir()
        ):
            raise ValueError(
                "receipt root must be an existing owned absolute directory"
            )
        work = receipt_root / "bhyve-work"
        if work.exists() or work.is_symlink():
            raise ValueError(
                "bhyve WORK must be a new child separate from retained receipts"
            )
        harness_environment["WORK"] = str(work)
    obligations = [
        {
            "gate_id": gate["id"],
            "operation": gate["name"],
            "rerun_trigger": gate["rerun_trigger"],
            "documented_findings": gate["documented_unique_findings"],
            "execution_policy": "reuse applicable passing evidence; run only invalidated scope",
            "declared_artifact_manifest_identity": files.get("identity"),
            "cache_override": None,
            "harness_environment": harness_environment,
            "workspace_policy": "new bhyve-work child under existing owned receipt root",
            "forbidden_environment": [
                "PACKAGE_CACHE_URL",
                "PACKAGE_CACHE_META_SHA256",
                "PACKAGE_CACHE_PACKAGESITE_SHA256",
                "PACKAGE_CACHE_DATA_SHA256",
            ],
            "distribution": "public-urls",
            "status": "reuse-or-execute-affected-scope",
        }
        for gate in inventory["gates"]
        if gate["action"] == "retain" and gate["documented_unique_findings"]
    ]
    result = {
        "schema": "daemonarchy/release-qa-plan@2",
        "declared_release_plan_identity": plan.get("identity"),
        "declared_files_identity": files.get("identity"),
        "source_revision": plan["source_revision"],
        "version": plan["next_version"],
        "artifacts": artifacts,
        "obligations": obligations,
        "profiles": [profile for profile in inventory.get("RC1_profiles", [])
                     if not profile["action"].startswith("remove-")],
        "profile_execution_policy": "reuse applicable results; no independent checkout/encryption/BIOS certification",
        "physical_support_claims": {
            "operation": "physical-hardware-matrix",
            "environment": "FreeBSD-physical",
            "required_when": "the release makes the corresponding physical support claim",
            "status": "conditional-not-a-blanket-publication-gate",
        },
        "blockers": [],
        "ready": True,
        "acceptance_complete": False,
        "publication_owner": "native release workflow in HACKING.md",
        "independent_publication_check": None,
    }
    result["identity"] = identity(result)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--project", type=Path, required=True)
    parser.add_argument("--release-plan", type=Path, required=True)
    parser.add_argument("--artifact-manifest", "--qualified-files", dest="artifact_manifest",
                        type=Path, required=True,
                        help="declared artifact context; this planner does not certify it")
    parser.add_argument("--required-role", action="append", required=True)
    parser.add_argument(
        "--receipt-root",
        type=Path,
        help="existing native supervisor receipt root; bhyve-work child must not exist",
    )
    args = parser.parse_args()
    try:
        result = prepare(
            args.project,
            json.loads(args.release_plan.read_text()),
            json.loads(args.artifact_manifest.read_text()),
            args.required_role,
            receipt_root=args.receipt_root,
        )
        print(json.dumps(result, indent=2, sort_keys=True))
        return 0 if result["ready"] else 1
    except (ValueError, KeyError, TypeError, OSError, ImportError) as exc:
        parser.exit(2, f"QA plan refused: {exc}\n")


if __name__ == "__main__":
    raise SystemExit(main())
