#!/usr/bin/env python3
"""Tests of build/gen_world_members.py with a stub `bazel query`: generation, per-CPU split, exclusions, the check."""

import contextlib
import io
import os
import stat
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import gen_world_members as g  # noqa: E402

STUB = """#!/bin/sh
for last; do :; done
case "$last" in
  attr*x86_64*) echo //pkgs/core/ipt:libipt.so.0 ;;
  attr*aarch64*) echo //drivers/native/aw_mmc:aw_mmc ;;
  *) printf '%s\\n' //pkgs/core/echo:echo //pkgs/core/ipt:libipt.so.0 //drivers/native/aw_mmc:aw_mmc //pkgs/shells/sh:mknodes //pkgs/core/share/syscons:mkscrfil_a //drivers/native/aout/x:x ;;
esac
"""


class GenTest(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory()
        d = self.t.name
        self.stub = os.path.join(d, "bazel")
        with open(self.stub, "w") as f:
            f.write(STUB)
        os.chmod(self.stub, os.stat(self.stub).st_mode | stat.S_IXUSR)
        self.members = os.path.join(d, "world_members.bzl")
        self.excl = os.path.join(d, "excl.txt")
        with open(self.excl, "w") as f:
            f.write("//pkgs/shells/sh:mknodes  # generator\n//pkgs/core/share/syscons:mkscrfil_*  # generators\n//drivers/native/aout/...  # no\n")
        g.PARTIAL.clear()
        g.MEMBERS, g.EXCLUSIONS = self.members, self.excl
        self.addCleanup(self.t.cleanup)

    def run_main(self, *args):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = g.main(["--bazel", self.stub] + list(args))
        return rc, out.getvalue()

    def test_generate_then_check(self):
        rc, _ = self.run_main()
        self.assertEqual(rc, 0)
        with open(self.members) as f:
            text = f.read()
        want = g.parse(text)
        self.assertEqual(want["WORLD_MEMBERS"], {"//pkgs/core/echo:echo"})
        self.assertEqual(want["WORLD_MEMBERS_AMD64"], {"//pkgs/core/ipt:libipt.so.0"})
        self.assertEqual(want["WORLD_MEMBERS_AARCH64"], {"//drivers/native/aw_mmc:aw_mmc"})
        rc, out = self.run_main("--check")
        self.assertEqual(rc, 0, out)

    def test_check_fails_on_unlisted_and_stale(self):
        self.run_main()
        with open(self.members) as f:
            text = f.read()
        text = text.replace('    "//pkgs/core/echo:echo",\n', '    "//pkgs/core/gone:gone",\n')
        with open(self.members, "w") as f:
            f.write(text)
        rc, out = self.run_main("--check")
        self.assertEqual(rc, 1)
        self.assertIn("//pkgs/core/echo:echo is in the tree but not in WORLD_MEMBERS", out)
        self.assertIn("//pkgs/core/gone:gone is listed but is not a native target", out)

    def test_partial_tree_refuses_to_write(self):
        with open(self.stub, "w") as f:
            f.write("#!/bin/sh\necho 'ERROR: package contains errors: pkgs/core/x' >&2\necho //pkgs/core/echo:echo\nexit 3\n")
        g.PARTIAL.clear()
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc, _ = self.run_main()
        self.assertEqual(rc, 2)
        self.assertIn("pkgs/core/x", err.getvalue())
        self.assertFalse(os.path.exists(self.members))
        self.assertEqual(self.run_main("--allow-partial")[0], 0)

    def test_exclusion_forms(self):
        exact, trees, globs = g.read_exclusions(self.excl)
        self.assertTrue(g.excluded("//pkgs/shells/sh:mknodes", exact, trees, globs))
        self.assertTrue(g.excluded("//pkgs/core/share/syscons:mkscrfil_b", exact, trees, globs))
        self.assertTrue(g.excluded("//drivers/native/aout/y:z", exact, trees, globs))
        self.assertFalse(g.excluded("//drivers/native/aoutx:z", exact, trees, globs))

    def test_kernel_is_queried_by_its_rule_kind(self):
        # kernel_build is a macro; the kernel target it creates has the rule kind kernel_link, which `kind()` must match
        self.assertIn("kernel_link", g.KINDS.split("|"))
        self.assertNotIn("kernel_build", g.KINDS.split("|"))


if __name__ == "__main__":
    unittest.main()
