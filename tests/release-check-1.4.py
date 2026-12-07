#!/usr/bin/env python3
"""The 1.4.x release gate refuses what its record does not prove (no network, no litai)."""

import importlib.util
from contextlib import contextmanager
import json
import os
from pathlib import Path
import subprocess
import sys
import unittest
from unittest import mock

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
        self._control_root = gate.CONTROL_ROOT

    def tearDown(self):
        gate.ROOT = self._root
        gate.CONTROL_ROOT = self._control_root

    def fixture(self, tmp, version="1.5.0"):
        root = Path(tmp)
        (root / "release").mkdir()
        (root / "release/current.json").write_text(json.dumps(
            {"version": version, "tag": "daemonarchy-" + version}))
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

    def candidate(self, **over):
        value = record(version="1.6.0", tag="daemonarchy-1.6.0-rc1",
                       candidate={"milestone": "rc1", "stable_latest_id": 123,
                                  "stable_latest_tag": "daemonarchy-1.5.1"})
        value.update(over)
        return value

    def test_candidate_preserves_stable_current(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            self.fixture(tmp, version="1.5.1")
            before = (gate.ROOT / "release/current.json").read_bytes()
            gate.check_record(self.candidate(), "1.6.0", "a" * 40)
            self.assertEqual((gate.ROOT / "release/current.json").read_bytes(), before)

    def test_candidate_requires_explicit_valid_selection(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            self.fixture(tmp, version="1.5.1")
            valid = self.candidate()["candidate"]
            for change in ({"milestone": "rc0"}, {"stable_latest_id": True},
                           {"stable_latest_id": 0},
                           {"stable_latest_tag": "daemonarchy-1.6.0"}):
                with self.subTest(change), self.assertRaises(ValueError):
                    gate.check_record(self.candidate(candidate={**valid, **change}),
                                      "1.6.0", "a" * 40)
            for bad in (self.candidate(candidate=None),
                        self.candidate(tag="daemonarchy-1.6.0"),
                        self.candidate(installer_commit="b" * 40),
                        self.candidate(assets={"a": [1, "sha256:TODO"]})):
                with self.subTest(bad), self.assertRaises(ValueError):
                    gate.check_record(bad, "1.6.0", "a" * 40)
            implicit = self.candidate()
            del implicit["candidate"]
            with self.assertRaises(ValueError):
                gate.check_record(implicit, "1.6.0", "a" * 40)

    def test_candidate_refuses_promoted_or_other_stable_current(self):
        import tempfile
        for version in ("1.6.0", "1.5.0"):
            with self.subTest(version), tempfile.TemporaryDirectory() as tmp:
                self.fixture(tmp, version=version)
                with self.assertRaises(ValueError):
                    gate.check_record(self.candidate(), "1.6.0", "a" * 40)

    @contextmanager
    def separate_controls(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            product, control = Path(tmp) / "product", Path(tmp) / "control"
            product.mkdir()
            env = {**os.environ, "GIT_CONFIG_GLOBAL": os.devnull, "GIT_CONFIG_NOSYSTEM": "1"}

            def git(root, *args):
                return subprocess.check_output(
                    ["git", "-c", "user.name=Gate Test", "-c", "user.email=gate@example.invalid",
                     "-c", "commit.gpgsign=false", "-c", "core.hooksPath=" + os.devnull, *args],
                    cwd=root, env=env, text=True, stderr=subprocess.PIPE).strip()

            git(product, "init", "-q")
            (product / "scripts").mkdir()
            (product / "scripts/release-check-1.4.py").write_text("original operator control\n")
            (product / gate.REVIEW_PATH).parent.mkdir(parents=True)
            (product / gate.REVIEW_PATH).write_text(
                "authority body\n<!-- literate-ai:authority-reviewed sha256:" + "a" * 64 + " -->\n")
            git(product, "add", ".")
            git(product, "commit", "-qm", "frozen product")
            head = git(product, "rev-parse", "HEAD")
            git(product, "worktree", "add", "--detach", str(control), head)
            (control / "scripts/release-check-1.4.py").write_text("corrected operator control\n")
            git(control, "commit", "-qam", "operator correction")
            gate.ROOT, gate.CONTROL_ROOT = product, control
            yield head, product, control, git

    def test_same_checkout_retains_original_authority_context(self):
        gate.CONTROL_ROOT = gate.ROOT
        with mock.patch.object(gate, "authority_identity") as inspect:
            self.assertEqual(gate.authority_checkout("a" * 40), gate.ROOT)
            inspect.assert_not_called()

    def test_separate_controls_allow_review_marker_only_with_same_authority(self):
        with self.separate_controls() as (head, product, control, git):
            path = control / gate.REVIEW_PATH
            path.write_text(path.read_text().replace("a" * 64, "b" * 64))
            git(control, "commit", "-qam", "record reviewed marker")
            with mock.patch.object(gate, "authority_identity", return_value="sha256:" + "b" * 64) as inspect:
                self.assertEqual(gate.authority_checkout(head), control)
                self.assertEqual(inspect.call_args_list, [mock.call(product), mock.call(control)])

    def test_separate_controls_refuse_runtime_contract_or_authority_changes(self):
        for name in ("runtime.sh", "components/release/lock.json", gate.REVIEW_PATH):
            with self.subTest(name), self.separate_controls() as (head, product, control, git):
                path = control / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(path.read_text() + "changed requirement\n" if path.exists() else "changed\n")
                git(control, "add", ".")
                git(control, "commit", "-qm", "must refuse")
                with self.assertRaises(ValueError):
                    gate.authority_checkout(head)

    def test_separate_controls_refuse_dirty_or_unrelated_checkouts(self):
        for mode in ("dirty-product", "dirty-control", "unrelated-control"):
            with self.subTest(mode), self.separate_controls() as (head, product, control, git):
                if mode.startswith("dirty"):
                    root = product if mode == "dirty-product" else control
                    (root / "scripts/release-check-1.4.py").write_text("uncommitted\n")
                else:
                    unrelated = git(control, "commit-tree", "HEAD^{tree}", "-m", "unrelated root")
                    git(control, "checkout", "--detach", unrelated)
                with self.assertRaises(subprocess.CalledProcessError):
                    gate.authority_checkout(head)

    def test_separate_controls_refuse_changed_authority_identity(self):
        with self.separate_controls() as (head, product, control, git):
            with mock.patch.object(gate, "authority_identity", side_effect=["sha256:" + "a" * 64,
                                                                            "sha256:" + "b" * 64]):
                with self.assertRaisesRegex(ValueError, "different documentation authority"):
                    gate.authority_checkout(head)


if __name__ == "__main__":
    unittest.main()
