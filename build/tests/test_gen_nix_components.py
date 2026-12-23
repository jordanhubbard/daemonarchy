#!/usr/bin/env python3
"""Tests of build/nix/gen_nix_components.py: layout from the rule kind, hand entries win, unknown kinds are reported."""

import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "nix"))
import gen_nix_components as g  # noqa: E402


class RenderTest(unittest.TestCase):
    def test_layouts_by_kind(self):
        labels = ["//pkgs/drivers-storage/aac:aac", "//pkgs/core/foo:foo", "//pkgs/libs/libbar:libbar.so.1", "//pkgs/x/weird:w"]
        kinds = {labels[0]: "kmod_rule", labels[1]: "cc_binary", labels[2]: "cc_binary", labels[3]: "other_rule"}
        text, skipped = g.render(labels, kinds, set())
        self.assertIn('"//pkgs/drivers-storage/aac:aac": "boot/modules:555"', text)
        self.assertIn('"//pkgs/core/foo:foo": "usr/bin:555"', text)
        self.assertIn('"//pkgs/libs/libbar:libbar.so.1": "usr/lib:444"', text)
        self.assertEqual(skipped, ["//pkgs/x/weird:w"])
        self.assertNotIn("weird", text)

    def test_data_install_one_component_per_target(self):
        labels = ["//pkgs/core/data:share_zoneinfo", "//pkgs/core/data:share_doc"]
        text, skipped = g.render(labels, {l: "data_install" for l in labels}, {"pkgs/core/data"})
        self.assertIn('"dir": "pkgs/core/data/share_zoneinfo"', text)
        self.assertIn('"tests_tree": "//pkgs/core/data:share_doc"', text)
        self.assertEqual(skipped, [])

    def test_kernel_link_is_a_tree_into_boot_kernel(self):
        labels = ["//pkgs/kernel/core:kernel"]
        text, skipped = g.render(labels, {labels[0]: "kernel_link"}, set())
        self.assertIn('"dir": "pkgs/kernel/core/kernel"', text)
        self.assertIn('"tests_dir": "boot/kernel"', text)
        self.assertEqual(skipped, [])

    def test_hand_entry_wins(self):
        labels = ["//pkgs/core/foo:foo"]
        text, _ = g.render(labels, {labels[0]: "cc_binary"}, {"pkgs/core/foo"})
        self.assertNotIn("foo", text.split("COMPONENTS = [")[1])


if __name__ == "__main__":
    unittest.main()
