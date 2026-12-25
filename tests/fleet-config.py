#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""The fleet worker profile is valid and holds no private address. (The shared-cache server is `farmctl cache serve`; see system/farmd-cpp/cache_tools_test.cpp.)"""
import json, re, unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


class ConfigTests(unittest.TestCase):
    def setUp(self):
        self.text = (ROOT / "fleet/config.json").read_text()
        self.cfg = json.loads(self.text)

    def test_shape(self):
        self.assertEqual(self.cfg["schema"], "daemonarchy-fleet-config@1")
        for key in ("packages", "private_bin", "bazel", "vm", "cache"):
            self.assertIn(key, self.cfg)
        self.assertIn("bazel9", self.cfg["packages"])
        for target in self.cfg["bazel"]["excluded_tests"] + self.cfg["bazel"]["verify_tests"]:
            self.assertRegex(target, r"^//tests:[a-z0-9_]+$")

    def test_no_private_addresses_or_secrets(self):
        addresses = [a for a in re.findall(r"\b\d{1,3}(?:\.\d{1,3}){3}\b", self.text) if a != "127.0.0.1"]
        self.assertEqual(addresses, [], "address in config")
        self.assertFalse(re.search(r"\.local\b", self.text), "host name in config")
        self.assertFalse(re.search(r"BEGIN [A-Z ]*PRIVATE|ssh-(rsa|ed25519)|ecdsa-sha2", self.text))

    def test_cache_binds_loopback_by_default(self):
        self.assertEqual(self.cfg["cache"]["bind"], "127.0.0.1")

    def test_skill_names_the_config(self):
        skill = (ROOT / ".claude/skills/fleet-workers/SKILL.md").read_text()
        self.assertIn("fleet/config.json", skill)
        self.assertTrue(skill.startswith("---\nname: fleet-workers\n"))


if __name__ == "__main__":
    unittest.main()
