#!/usr/bin/env python3
"""Tests for build/deps/measure_wrappers.py on a synthetic tree."""
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "deps"))
import measure_wrappers as mw  # noqa: E402


def write(root, rel, text):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8") as f:
        f.write(text)


def port(system):
    return 'load("//build/ports:ports.bzl", "port")\nport(\n    name = "pkg",\n    system = "%s",\n)\n' % system


PYPROJECT = ("--- pyproject.toml.orig\n+++ pyproject.toml\n@@ -1,3 +1,3 @@\n [build-system]\n"
             '-requires = ["setuptools>=77"]\n+requires = ["setuptools"]\n')
OSPATCH = ("--- serial/tools/list_ports_posix.py.orig\n+++ serial/tools/list_ports_posix.py\n@@ -1,3 +1,4 @@\n"
           '+    return glob.glob("/dev/cuaU*")\n')
TESTPATCH = "--- tests/test_x.py.orig\n+++ tests/test_x.py\n@@ -1 +1 @@\n-a\n+b\n"


class Measure(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.TemporaryDirectory()
        self.addCleanup(self.d.cleanup)
        r = self.tree = self.d.name
        write(r, "build/ports/ports_index.json", json.dumps({
            "devel/py-six": {"dists": [], "pkg": "pkgs/dev/py-six"},
            "devel/p5-Foo": {"dists": [], "pkg": "pkgs/dev/p5-Foo"},
            "devel/rubygem-rake": {"dists": [], "pkg": "pkgs/dev/rubygem-rake"},
            "net/gemserv": {"dists": [{"name": "x.crate", "urls": ["https://static.crates.io/x"]}], "pkg": "pkgs/net/gemserv"},
            "archivers/tool": {"dists": [{"name": "t.tgz", "urls": ["https://example.org/t.tgz"]}], "pkg": "pkgs/libs/tool"},
            "sysutils/gotool": {"dists": [], "golock": "x", "pkg": "pkgs/sys/gotool"}}))
        write(r, "pkgs/dev/py-six/BUILD.bazel", port("python_pep517"))
        write(r, "pkgs/dev/py-six/files/patch-pyproject.toml", PYPROJECT)
        write(r, "pkgs/comms/py-pyserial/BUILD.bazel", port("python_distutils"))
        write(r, "pkgs/comms/py-pyserial/files/patch-serial_tools_list__ports__posix.py", OSPATCH)
        write(r, "pkgs/dev/py-t/BUILD.bazel", port("python_pep517"))
        write(r, "pkgs/dev/py-t/files/patch-tests_test__x.py", TESTPATCH)
        write(r, "pkgs/dev/p5-Foo/BUILD.bazel", port("perl_mm"))
        write(r, "pkgs/libs/tool/BUILD.bazel", port("cmake"))
        write(r, "pkgs/libs/tool/files/patch-src_a.c", "--- src/a.c.orig\n+++ src/a.c\n@@ -1 +1 @@\n-a\n+b\n")

    def test_index_counts(self):
        i = mw.measure_index(self.tree)
        self.assertEqual(i["total"], 6)
        self.assertEqual(i["by_ecosystem"], {"python": 1, "perl": 1, "ruby": 1, "rust": 1, "native/other": 1, "go": 1})
        self.assertEqual(i["wrappers"], 5)

    def test_imported_wrappers_and_patch_classes(self):
        m = mw.measure_imported(self.tree)
        self.assertEqual(m["port_packages"], 5)
        self.assertEqual(m["wrapper_packages"], 4)
        self.assertEqual(m["wrappers_by_ecosystem"], {"python": 3, "perl": 1})
        self.assertEqual(m["wrappers_with_patches"], 3)  # the cmake port is not a wrapper
        cls = {p["pkg"]: (p["class"], p["os_marker"]) for p in m["patched"]}
        self.assertEqual(cls["pkgs/dev/py-six"], ("build-compat", False))
        self.assertEqual(cls["pkgs/comms/py-pyserial"], ("source", True))
        self.assertEqual(cls["pkgs/dev/py-t"][0], "tests-only")

    def test_makefile_deps(self):
        write(self.tree, "ports/a/b/Makefile",
              "RUN_DEPENDS=\tx:devel/py-six@${PY_FLAVOR} \\\n\t\ty:devel/p5-Foo\n"
              "BUILD_DEPENDS=\tz:devel/py-wheel\n"
              "DOCS_BUILD_DEPENDS=\tq:textproc/py-sphinx\n"
              ".if defined(X)\nRUN_DEPENDS+=\tw:devel/py-opt\n.endif\n")
        path = os.path.join(self.tree, "ports/a/b/Makefile")
        run, build = mw.makefile_deps(path)
        self.assertEqual(run, {"devel/py-six", "devel/p5-Foo", "devel/py-opt"})
        self.assertEqual(build, {"devel/py-wheel", "textproc/py-sphinx"})
        run, build = mw.makefile_deps(path, unconditional=True)
        self.assertEqual(run, {"devel/py-six", "devel/p5-Foo"})
        self.assertEqual(build, {"devel/py-wheel"})
        self.assertIsNone(mw.makefile_deps(os.path.join(self.tree, "nope")))

    def test_cli_json(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(mw.main(["--tree", self.tree, "--format", "json"]), 0)
        self.assertEqual(json.loads(out.getvalue())["index"]["total"], 6)


if __name__ == "__main__":
    unittest.main()
