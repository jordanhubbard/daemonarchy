#!/usr/bin/env python3
"""pkg_root staging (MONO-001): the roots of the in-tree libraries resolve through dep_env.sh, never via /usr/local.

PKG_ROOTS is a colon list of built root directories (bazel-bin/pkgs/.../<name>.root); the test is skipped without it:
    bazel build //pkgs/devel/libz:root ... && PKG_ROOTS=$(...) python3 build/tests/test_pkg_root.py
"""
import os
import shutil
import subprocess
import tempfile
import unittest

SH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "rules", "dep_env.sh")
ROOTS = [r for r in os.environ.get("PKG_ROOTS", "").split(":") if r]
MODULES = {"zlib": "libz.so", "libzstd": "libprivatezstd.so", "sqlite3": "libprivatesqlite3.so", "libarchive": "libarchive.so",
           "expat": "libbsdxml.so", "libcrypto": "libcrypto.so", "libssl": "libssl.so", "openssl": "libssl.so"}


@unittest.skipUnless(ROOTS and shutil.which("pkg-config") or shutil.which("pkgconf"), "PKG_ROOTS and pkg-config needed")
class PkgRootTest(unittest.TestCase):
    def env(self, tmp):
        script = ". %s; echo \"$PKG_CONFIG_PATH\"; echo \"$CPPFLAGS\"; echo \"$LDFLAGS\"" % SH
        out = subprocess.run(["sh", "-c", script], cwd=tmp, capture_output=True, text=True,
                             env={"PATH": os.environ["PATH"], "TMPDIR": tmp, "DEP_ROOTS": ":".join(os.path.abspath(r) for r in ROOTS), "PREFIX": "usr"})
        self.assertEqual(out.returncode, 0, out.stderr)
        out = out.stdout.splitlines()
        return out

    def test_layout(self):
        for r in ROOTS:
            self.assertTrue(os.path.isdir(os.path.join(r, "usr")), r)
            self.assertFalse(os.path.exists(os.path.join(r, "usr", "local")))
        libs = {f for r in ROOTS for f in os.listdir(os.path.join(r, "usr", "lib"))}
        for dev in MODULES.values():
            self.assertIn(dev, libs)  # the development link beside lib<x>.so.<N>

    def test_pkg_config_resolves_into_roots(self):
        pc = shutil.which("pkg-config") or shutil.which("pkgconf")
        with tempfile.TemporaryDirectory() as tmp:
            pcp, cpp, ld = self.env(tmp)
            env = {"PATH": os.environ["PATH"], "PKG_CONFIG_PATH": pcp, "PKG_CONFIG_LIBDIR": pcp}
            for mod, dev in MODULES.items():
                out = subprocess.run([pc, "--cflags", "--libs", mod], env=env, check=True, capture_output=True, text=True).stdout
                self.assertNotIn("/usr/local", out)
                self.assertTrue(any(os.path.abspath(r) + "/usr/lib" in out for r in ROOTS), (mod, out))


if __name__ == "__main__":
    unittest.main()
