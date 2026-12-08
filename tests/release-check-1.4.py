#!/usr/bin/env python3
"""The 1.4.x release gate refuses what its record does not prove (no network, no litai)."""

import importlib.util
import json
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("gate", ROOT / "scripts/release-check-1.4.py")
gate = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gate)


def record(**over):
    value = {"schema": "daemonarchy/release-inputs@1", "version": "1.5.0",
             "tag": "daemonarchy-1.5.0", "installer_commit": "a" * 40}
    value.update(over)
    return value


class Gate(unittest.TestCase):
    def setUp(self):
        self._root = gate.ROOT

    def tearDown(self):
        gate.ROOT = self._root

    def fixture(self, tmp, version="1.5.0"):
        root = Path(tmp)
        (root / "release").mkdir()
        (root / "release/current.json").write_text(json.dumps({"version": version}))
        gate.ROOT = root

    def test_accepts_matching_record(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            self.fixture(tmp)
            gate.check_record(record(), "1.5.0", "a" * 40)

    def test_refuses_each_mismatch(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            self.fixture(tmp)
            for bad in (record(version="1.4.1"), record(tag="daemonarchy-1.4.1"),
                        record(installer_commit="b" * 40), record(schema="x"),
                        record(assets={"a.iso.xz": [1, "sha256:TODO"]})):
                with self.subTest(bad), self.assertRaises(ValueError):
                    gate.check_record(bad, "1.5.0", "a" * 40)

    def test_refuses_placeholder_or_stale_current_json(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            self.fixture(tmp, version="1.4.1")
            with self.assertRaises(ValueError):
                gate.check_record(record(), "1.5.0", "a" * 40)

    def test_refuses_without_evidence_paths(self):
        for variable in ("DAEMONARCHY_RELEASE_RECORD", "DAEMONARCHY_RELEASE_ASSETS"):
            with self.subTest(variable):
                env = {k: v for k, v in __import__("os").environ.items() if k != variable}
                done = subprocess.run([sys.executable, "-I", str(ROOT / "scripts/release-check-1.4.py")],
                                      capture_output=True, text=True, env=env)
                self.assertNotEqual(done.returncode, 0)
                self.assertIn("refused", done.stderr)

    def test_native_release_check_needs_no_framework_and_keeps_asset_refusal(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            self.fixture(tmp)
            root = Path(tmp)
            (root / "VERSION").write_text("1.5.0\n")
            selected = root / "selection.json"
            selected.write_text(json.dumps(record()))
            assets = root / "assets"
            assets.mkdir()
            env = {"DAEMONARCHY_RELEASE_RECORD": str(selected),
                   "DAEMONARCHY_RELEASE_ASSETS": str(assets)}
            with patch.dict("os.environ", env), \
                    patch.object(gate.subprocess, "check_output", return_value="a" * 40), \
                    patch.object(gate, "run") as run:
                gate.main()
                commands = [call.args for call in run.call_args_list]
                self.assertFalse(any("litai" in command for command in commands))
                self.assertFalse(any("tests/docs-lifecycle.py" in command for command in commands))
                self.assertTrue(any("tests/docs-release-sync.py" in command for command in commands))
                self.assertEqual(commands[-1][1], "scripts/verify-release-assets.py")
                def reject_assets(*command):
                    if "scripts/verify-release-assets.py" in command:
                        raise subprocess.CalledProcessError(1, command)
                run.side_effect = reject_assets
                with self.assertRaises(subprocess.CalledProcessError):
                    gate.main()


if __name__ == "__main__":
    unittest.main()
