#!/usr/bin/env python3
"""Tests of build/fetch/genindex.py and that the committed pkgs/INDEX is fresh."""
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(HERE, "..", "fetch"))
import genindex as gi  # noqa: E402


def write(p, t=""):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "w").write(t)


class Gen(unittest.TestCase):
    def tree(self, d):
        write(d + "/pkgs/net/tcpdump/BUILD.bazel", "# dump traffic\nx\n")
        write(d + "/pkgs/core/ls/BUILD.bazel", "x\n")
        write(d + "/build/fetch/taxonomy-map.tsv",
              "current\tnew\tcategory\tkind\torigin\trationale\n"
              "pkgs/net/tcpdump\tpkgs/net/tcpdump\tnet\tport\tnet/tcpdump\t\n"
              "pkgs/core/ls\tpkgs/core/ls\tcore\tbase\tsrc:bin/ls\tDEFAULT list files\n")

    def test_lines(self):
        with tempfile.TemporaryDirectory() as d:
            self.tree(d)
            L = gi.lines(d, {"pkgs/core/ls"})
            self.assertEqual(L[1].split("\t"), ["core/ls", "//pkgs/core/ls", "freebsd-src:bin/ls", "src:bin/ls", "default", "list files"])
            self.assertEqual(L[2].split("\t"), ["net/tcpdump", "//pkgs/net/tcpdump", "freebsd-ports:net/tcpdump", "net/tcpdump", "", "dump traffic"])

    def test_check(self):
        with tempfile.TemporaryDirectory() as d:
            self.tree(d)
            self.assertEqual(gi.main(["--root", d, "--check"]), 1)
            self.assertEqual(gi.main(["--root", d]), 0)
            self.assertEqual(gi.main(["--root", d, "--check"]), 0)
            write(d + "/pkgs/net/new/BUILD.bazel", "x\n")
            self.assertEqual(gi.main(["--root", d, "--check"]), 1)


class Repo(unittest.TestCase):
    def test_fresh(self):
        if not os.path.exists(os.path.join(ROOT, "pkgs/INDEX")):
            self.skipTest("not a full checkout")
        self.assertEqual(gi.main(["--root", ROOT, "--check"]), 0)


if __name__ == "__main__":
    unittest.main()
