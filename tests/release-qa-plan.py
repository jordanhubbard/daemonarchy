#!/usr/bin/env python3
"""Prepare-only contracts; these fixtures are never native QA receipts."""

import importlib.util
import json
from pathlib import Path
import hashlib
import tempfile
import unittest

spec = importlib.util.spec_from_file_location(
    "qa", Path(__file__).resolve().parents[1] / "scripts/release-qa-plan.py"
)
qa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(qa)
IDENTITY = "sha256:" + "a" * 64


def identified(value):
    value["identity"] = qa.identity(value)
    return value


class QAPlan(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name).resolve()
        (self.root / "image.iso").write_bytes(b"fixture bytes")
        (self.root / "release").mkdir()
        self.inventory = json.loads(
            (Path(__file__).resolve().parents[1] / "release/gate-inventory.json").read_text())
        (self.root / "release/gate-inventory.json").write_text(
            json.dumps(self.inventory))
        self.plan = identified(
            {
                "schema": "fixture/declared-plan",
                "policy_identity": IDENTITY,
                "source_revision": "b" * 40,
                "next_version": "1.4.0",
                "tag": "product-1.4.0",
                "source_clean": True,
                "provider": {"kind": "github", "repository": "fixture/product"},
            }
        )
        self.files = identified(
            {
                "schema": "fixture/declared-files",
                "revision": "b" * 40,
                "version": "1.4.0",
                "files": [
                    {
                        "role": "installer-iso",
                        "path": "image.iso",
                        "size": 13,
                        "identity": "sha256:"
                        + hashlib.sha256(b"fixture bytes").hexdigest(),
                    }
                ],
            }
        )

    def prepare(self, **kwargs):
        return qa.prepare(
            self.root, self.plan, self.files, ("installer-iso",), **kwargs
        )

    def test_native_qa_plan_does_not_require_a_framework_receipt(self):
        result = self.prepare()
        self.assertTrue(result["ready"])
        self.assertEqual(result["blockers"], [])
        self.assertIsNone(result["independent_publication_check"])
        self.assertFalse(result["acceptance_complete"])
        self.assertEqual(
            result["artifacts"][0]["public_url"],
            "https://github.com/fixture/product/releases/download/product-1.4.0/image.iso",
        )
        expected = {gate["id"] for gate in self.inventory["gates"]
                    if gate["action"] == "retain"}
        self.assertEqual({gate["gate_id"] for gate in result["obligations"]}, expected)
        self.assertEqual(len(expected), 11)
        self.assertEqual(len(result["profiles"]), 3)
        self.assertFalse(any(p["encrypted"] == "true" or p["checkouts"] == "true"
                             or p["boot_mode"] == "bios" for p in result["profiles"]))
        self.assertEqual(result["physical_support_claims"]["operation"],
                         "physical-hardware-matrix")
        self.assertIn("physical support claim",
                      result["physical_support_claims"]["required_when"])
        for obligation in result["obligations"]:
            self.assertTrue(obligation["documented_findings"])
            self.assertEqual(obligation["status"], "reuse-or-execute-affected-scope")
            self.assertEqual(
                obligation["harness_environment"], {"PACKAGE_QA_MODE": "final-rc"}
            )
            self.assertIsNone(obligation["cache_override"])

    def test_bhyve_work_is_a_new_child_separate_from_retained_receipts(self):
        receipts = self.root / "receipts"
        receipts.mkdir()
        (receipts / "supervisor.log").write_text("retained")
        result = self.prepare(receipt_root=receipts)
        work = receipts / "bhyve-work"
        self.assertFalse(work.exists())
        self.assertEqual(
            result["obligations"][1]["harness_environment"]["WORK"], str(work)
        )
        work.mkdir()
        with self.assertRaisesRegex(ValueError, "new child"):
            self.prepare(receipt_root=receipts)
        self.assertEqual((receipts / "supervisor.log").read_text(), "retained")

    def test_artifact_metadata_does_not_become_a_certification_gate(self):
        (self.root / "image.iso").write_bytes(b"changed bytes")
        result = self.prepare()
        self.assertTrue(result["ready"])
        self.assertFalse(result["acceptance_complete"])
        self.assertEqual(result["artifacts"][0]["verification_status"],
                         "declared-not-verified-by-this-planner")

    def test_plan_metadata_does_not_require_a_framework_admission(self):
        self.plan["tag"] = "other"
        self.plan["source_clean"] = False
        result = self.prepare()
        self.assertIn("/other/image.iso", result["artifacts"][0]["public_url"])
        self.assertTrue(result["ready"])
        self.assertFalse(result["acceptance_complete"])


if __name__ == "__main__":
    unittest.main()
