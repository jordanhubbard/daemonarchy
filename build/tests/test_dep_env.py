#!/usr/bin/env python3
"""build/rules/dep_env.sh: the environment derived from dependency roots never names /usr/local or the host."""
import os
import subprocess
import tempfile
import unittest

SH = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "rules", "dep_env.sh")


def run(env, cwd):
    script = ". %s; printf '%%s\\n' \"PATH=$PATH\" \"PCP=$PKG_CONFIG_PATH\" \"CMP=${CMAKE_PREFIX_PATH:-}\" \"CPP=$CPPFLAGS\" \"LD=$LDFLAGS\" \"LLP=${LD_LIBRARY_PATH:-}\" \"DRD=$DEP_ROOT_DIRS\"" % SH
    out = subprocess.run(["sh", "-c", script], env=env, cwd=cwd, capture_output=True, text=True, check=True).stdout
    return dict(line.split("=", 1) for line in out.splitlines())


class DepEnvTest(unittest.TestCase):
    def test_roots(self):
        with tempfile.TemporaryDirectory() as t:
            for r in ("a", "b"):
                os.makedirs(os.path.join(t, r, "usr", "lib", "pkgconfig"))
                os.makedirs(os.path.join(t, r, "usr", "bin"))
            with open(os.path.join(t, "a", "usr", "lib", "pkgconfig", "foo.pc"), "w") as f:
                f.write("prefix=/usr\nlibdir=${prefix}/lib\nincludedir=${prefix}/include\nName: foo\nVersion: 1\nLibs: -L${libdir} -lfoo\nCflags: -I${includedir}\n")
            env = {"PATH": "/usr/bin:/bin", "TMPDIR": t, "DEP_ROOTS": "a:b", "TOOL_ROOTS": "b", "PREFIX": "usr", "CPPFLAGS": "-DX"}
            e = run(env, t)
            self.assertEqual(e["CMP"], "%s/a/usr:%s/b/usr" % (t, t))
            self.assertIn("-I%s/a/usr/include" % t, e["CPP"])
            self.assertTrue(e["CPP"].startswith("-DX"))  # appended, not replaced
            self.assertIn("-L%s/b/usr/lib" % t, e["LD"])
            self.assertTrue(e["PATH"].startswith("%s/b/usr/bin:" % t))
            self.assertTrue(e["LLP"].startswith("%s/a/usr/lib" % t))
            pc = open(os.path.join(e["PCP"], "foo.pc")).read()
            self.assertIn("prefix=%s/a/usr" % t, pc)
            self.assertIn("libdir=%s/a/usr/lib" % t, pc)
            self.assertNotIn("/usr/local", "".join(e.values()))

    def test_empty_is_harmless(self):
        with tempfile.TemporaryDirectory() as t:
            e = run({"PATH": "/usr/bin:/bin", "TMPDIR": t}, t)
            self.assertEqual(e["PATH"], "/usr/bin:/bin")
            self.assertEqual(e["CMP"], "")
            self.assertEqual(e["CPP"], "")
            self.assertEqual(e["DRD"], "")


if __name__ == "__main__":
    unittest.main()
