#!/usr/bin/env python3
"""Tests of build/fetch/source_ref.py and tree_digest.py: required fields are hard errors, a tarball is fetched, patched and verified."""
import hashlib
import io
import json
import os
import sys
import tarfile
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "fetch"))
import source_ref as sr  # noqa: E402
import tree_digest as td  # noqa: E402

PATCH = "--- a/hello.txt\n+++ b/hello.txt\n@@ -1 +1 @@\n-hello\n+hello patched\n"


def make_tar(path):
    with tarfile.open(path, "w:gz") as tf:
        data = b"hello\n"
        ti = tarfile.TarInfo("pkg-1.0/hello.txt")
        ti.size = len(data)
        tf.addfile(ti, io.BytesIO(data))


class SourceRefTest(unittest.TestCase):
    def test_required_fields(self):
        self.assertTrue(sr.problems({"kind": "git", "url": "u", "patches": [], "result_digest": "0" * 64}))  # no commit
        self.assertTrue(sr.problems({"kind": "tarball", "url": "u", "patches": [], "result_digest": "0" * 64}))  # no sha256
        self.assertTrue(sr.problems({"kind": "tarball", "url": "u", "sha256": "0" * 64, "patches": []}))  # no result_digest
        self.assertFalse(sr.problems({"kind": "git", "url": "u", "commit": "a" * 40, "patches": [], "result_digest": "0" * 64}))
        self.assertTrue(sr.problems({"kind": "svn"}))

    def test_tarball_patch_and_digest(self):
        with tempfile.TemporaryDirectory() as t:
            tar = os.path.join(t, "p.tar.gz")
            make_tar(tar)
            pk = os.path.join(t, "pkg")
            os.makedirs(os.path.join(pk, "patches"))
            with open(os.path.join(pk, "patches", "a.patch"), "w") as f:
                f.write(PATCH)
            sha = hashlib.sha256(open(tar, "rb").read()).hexdigest()
            d = {"kind": "tarball", "url": "file://" + tar, "sha256": sha, "strip_prefix": "pkg-1.0", "patches": ["patches/a.patch"], "result_digest": "0" * 64}
            dest = os.path.join(t, "o1")
            with self.assertRaises(SystemExit):  # the wrong result_digest is a hard error
                sr.fetch(d, dest, pk)
            self.assertEqual(open(os.path.join(dest, "hello.txt")).read(), "hello patched\n")
            d["result_digest"] = td.tree_digest(dest)
            dest2 = os.path.join(t, "o2")
            sr.fetch(d, dest2, pk)  # reproduces the same bytes
            self.assertEqual(td.tree_digest(dest2), d["result_digest"])
            d["sha256"] = "1" * 64
            with self.assertRaises(SystemExit):
                sr.fetch(d, os.path.join(t, "o3"), pk)

    def test_digest_ignores_dotgit_and_sees_content(self):
        with tempfile.TemporaryDirectory() as t:
            os.makedirs(os.path.join(t, ".git"))
            open(os.path.join(t, ".git", "x"), "w").write("1")
            open(os.path.join(t, "a"), "w").write("1")
            a = td.tree_digest(t)
            open(os.path.join(t, ".git", "x"), "w").write("2")
            self.assertEqual(td.tree_digest(t), a)
            open(os.path.join(t, "a"), "w").write("2")
            self.assertNotEqual(td.tree_digest(t), a)


if __name__ == "__main__":
    unittest.main()
