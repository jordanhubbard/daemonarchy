#!/usr/bin/env python3
"""build/dist/mkindex.py on a synthetic pair of components: store names, manifests, modes, links and requires edges."""
import json
import os
import stat
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "dist"))
import mkindex  # noqa: E402


def w(path, data=""):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(data)


class MkIndexTest(unittest.TestCase):
    def setUp(self):
        self.t = tempfile.TemporaryDirectory()
        self.addCleanup(self.t.cleanup)
        d = self.t.name
        lib, app = os.path.join(d, "lib"), os.path.join(d, "app")
        w(os.path.join(lib, "usr/lib/libfoo.so.1"), "lib")
        os.chmod(os.path.join(lib, "usr/lib/libfoo.so.1"), 0o555)
        os.symlink("libfoo.so.1", os.path.join(lib, "usr/lib/libfoo.so"))
        w(os.path.join(app, "usr/bin/foo"), "app")
        os.chmod(os.path.join(app, "usr/bin/foo"), 0o555)
        w(os.path.join(d, "lib.list"), "f 0555 555 usr/lib/libfoo.so.1\ns usr/lib/libfoo.so libfoo.so.1\n")
        w(os.path.join(d, "app.list"), "f 0555 4755 usr/bin/foo\n")
        w(os.path.join(d, "lib.needs"), "libc.so.7\n")
        w(os.path.join(d, "lib.provides"), "libfoo.so.1\n")
        w(os.path.join(d, "app.needs"), "libc.so.7\nlibfoo.so.1\n")
        w(os.path.join(d, "app.provides"), "")
        self.rows = [("bazel://p:lib", "lib", "1", lib, os.path.join(d, "lib.list"), os.path.join(d, "lib.needs"), os.path.join(d, "lib.provides")),
                     ("bazel://p:app", "app", "2", app, os.path.join(d, "app.list"), os.path.join(d, "app.needs"), os.path.join(d, "app.provides"))]
        self.store = os.path.join(d, "store")

    def test_store_and_index(self):
        idx = mkindex.build(self.rows, self.store)
        self.assertEqual(idx["format"], "daemonarchy-index/1")
        self.assertEqual(idx["world"], ["bazel://p:app", "bazel://p:lib"])
        self.assertEqual(idx["packages"]["bazel://p:app"]["requires"], ["bazel://p:lib"])   # libc.so.7 is not provided: no edge
        self.assertEqual(idx["packages"]["bazel://p:lib"]["requires"], [])
        lib = idx["packages"]["bazel://p:lib"]["store"]
        self.assertRegex(os.path.basename(lib), r"^[0-9a-df-np-sv-z]{32}-lib-1$")
        self.assertEqual(os.readlink(os.path.join(lib, "usr/lib/libfoo.so")), "libfoo.so.1")
        self.assertEqual(stat.S_IMODE(os.stat(os.path.join(lib, "usr/lib/libfoo.so.1")).st_mode), 0o555)
        with open(os.path.join(idx["packages"]["bazel://p:app"]["store"], "nix-support/install-manifest")) as f:
            self.assertEqual(f.read(), "f 0555 4755 usr/bin/foo\n")        # the real mode stays in the manifest

    def test_license_perms_column(self):
        """An eighth column carries the port's LICENSE_PERMS words into the index; a package without it has none."""
        rows = [self.rows[0] + ("no-pkg-sell,dist-mirror",), self.rows[1] + ("",)]
        idx = mkindex.build(rows, self.store)
        self.assertEqual(idx["packages"]["bazel://p:lib"]["license_perms"], ["dist-mirror", "no-pkg-sell"])
        self.assertNotIn("license_perms", idx["packages"]["bazel://p:app"])

    def test_a_path_installed_twice_with_the_same_bytes_has_one_owner(self):
        """A component left behind by a move installs what another one installs: the first ref (sorted) keeps the path, the other drops it, and
        a package with nothing of its own left is not in the index; different bytes under one path is an error."""
        d = self.t.name
        for n, body in (("dupa", "same"), ("dupb", "same")):
            w(os.path.join(d, n, "usr/share/x"), body)
            w(os.path.join(d, n + ".list"), "f 0444 444 usr/share/x\n")
            w(os.path.join(d, n + ".needs"), "")
            w(os.path.join(d, n + ".provides"), "")
        rows = [("bazel://p:%s" % n, n, "1", os.path.join(d, n), os.path.join(d, n + ".list"), os.path.join(d, n + ".needs"), os.path.join(d, n + ".provides"))
                for n in ("dupb", "dupa")]
        idx = mkindex.build(rows, os.path.join(d, "store2"))
        self.assertEqual(list(idx["packages"]), ["bazel://p:dupa"])
        self.assertEqual(idx["world"], ["bazel://p:dupa"])
        w(os.path.join(d, "dupb", "usr/share/x"), "other")
        with self.assertRaises(SystemExit) as cm:
            mkindex.build(rows, os.path.join(d, "store3"))
        self.assertIn("usr/share/x", str(cm.exception))
        idx = mkindex.build(rows, os.path.join(d, "store4"), allow_conflicts=True)   # the first keeps it, and the index lists the conflict
        self.assertEqual(list(idx["packages"]), ["bazel://p:dupa", "bazel://p:dupb"][:1])
        self.assertEqual(idx["conflicts"], {"usr/share/x": ["bazel://p:dupa", "bazel://p:dupb"]})

    def test_artifact_links_are_followed(self):
        """Bazel hands a directory artifact over as links to its files: those are copied, only install.list's `s` rows stay links."""
        d = self.t.name
        real = os.path.join(d, "real")
        w(real, "payload")
        os.chmod(real, 0o555)
        os.symlink(real, os.path.join(d, "app/usr/bin/linked"))
        with open(os.path.join(d, "app.list"), "a") as f:
            f.write("f 0555 555 usr/bin/linked\n")
        idx = mkindex.build(self.rows, self.store)
        p = os.path.join(idx["packages"]["bazel://p:app"]["store"], "usr/bin/linked")
        self.assertFalse(os.path.islink(p))
        with open(p) as f:
            self.assertEqual(f.read(), "payload")
        self.assertEqual(stat.S_IMODE(os.stat(p).st_mode), 0o555)

    def test_deterministic_names(self):
        a = mkindex.build(self.rows, self.store)
        b = mkindex.build(self.rows, self.store + "2")
        self.assertEqual([os.path.basename(p["store"]) for p in a["packages"].values()],
                         [os.path.basename(p["store"]) for p in b["packages"].values()])

    def test_duplicate_soname_refused(self):
        r = list(self.rows)
        r[1] = r[1][:6] + (r[0][6],)                                          # app also "provides" libfoo.so.1
        with self.assertRaises(SystemExit):
            mkindex.build(r, self.store)

    def test_world_subset(self):
        self.assertEqual(mkindex.build(self.rows, self.store, ["bazel://p:app"])["world"], ["bazel://p:app"])


if __name__ == "__main__":
    unittest.main()
