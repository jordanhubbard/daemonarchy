#!/usr/bin/env python3
"""Tests for build/closure/default_closure.py on a synthetic tree."""
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "closure"))
import default_closure as dc  # noqa: E402


def write(root, rel, text):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8") as f:
        f.write(text)


def manifest(name, roots, includes=()):
    return json.dumps({"format": "daemonarchy-manifest/1", "name": name, "version": "1.7.0", "title": name, "description": name,
                       "arches": ["amd64", "aarch64"], "includes": list(includes), "roots": roots})


class Tree(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.TemporaryDirectory()
        self.addCleanup(self.d.cleanup)
        r = self.tree = self.d.name
        write(r, "pkgs/textproc/jq/BUILD.bazel", 'port(src = "@ports_hub//:textproc_jq_src")\n')
        write(r, "pkgs/devel/boost/SOURCE.json", "{}")
        write(r, "pkgs/devel/py-six/BUILD.bazel", 'port(src = "@ports_hub//:devel_py_six_src")\n')
        write(r, "build/fetch/provenance/daemonarchy-src/a.tsv", "# s\n# n\to\npkgs/core/cat/BUILD.bazel\tbin/cat/BUILD.bazel\tb\ts\t1\n")
        write(r, "pkgs/core/cat/BUILD.bazel", "")
        write(r, "build/ports/ports_index.json", "{}")
        write(r, "build/fetch/freebsd-path-map.json", json.dumps({"exclude": [], "prefix_rules": []}))
        head = "label\tlist\ttarget\tstratum\tdisposition\tport_or_note\tupstream_in_tree\tnote\n"
        rows = [("//bin/cat:cat", "move"), ("//usr.sbin/sendmail:sendmail", "move"), ("//usr.sbin/mailwrapper:mailwrapper", "move"),
                ("//bin/later:later", "move")]
        write(r, "docs/roadmap/monorepo-world-member-classification.tsv", head + "".join(
            "%s\tWORLD_MEMBERS\tpkgs/core\tcore\t%s\t\t\t\n" % x for x in rows))
        write(r, "profiles/base.manifest.json", manifest("base", [
            {"ref": "world:members"}, {"ref": "port:textproc/jq"}, {"ref": "port:devel/boost"}, {"ref": "port:devel/py-six"},
            {"ref": "port:devel/git"}, {"ref": "port:net/pending"}]))
        write(r, "profiles/desktop.manifest.json", manifest("desktop", [{"ref": "port:www/chromium"}], includes=["base"]))
        write(r, "pr/9.txt", "pkgs/net/pending/BUILD.bazel\n")
        write(r, "ports/devel/git/Makefile", "RUN_DEPENDS=\tx:devel/py-six\nLIB_DEPENDS=\tlibz.so:archivers/zlibx\nTEST_DEPENDS=\tt:devel/testonly\n")

    def run_json(self, *extra):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = dc.main(["--tree", self.tree, "--format", "json", "--pr", "9=" + os.path.join(self.tree, "pr/9.txt")] + list(extra))
        self.assertEqual(rc, 0)
        return json.loads(out.getvalue())

    def test_statuses(self):
        res = self.run_json()
        st = {r["origin"]: (r["status"], r["owner"]) for r in res["components"]}
        self.assertEqual(st["textproc/jq"], ("fetch-pin", "main"))
        self.assertEqual(st["devel/boost"], ("unpacked", "main"))
        self.assertEqual(st["devel/py-six"], ("wrapper", "main"))
        self.assertEqual(st["net/pending"], ("fetch-pin (open PR)", "PR #9"))
        self.assertEqual(st["devel/git"], ("missing", "none visible"))

    def test_arch_and_blocking_dependencies(self):
        ports = os.path.join(self.tree, "ports")
        res = self.run_json("--ports-tree", ports)
        git = {r["origin"]: r for r in res["components"]}["devel/git"]
        self.assertEqual(git["blocking_direct"], ["archivers/zlibx"])  # py-six is on main; TEST_DEPENDS ignored
        self.assertEqual(git["blocking_total"], 1)
        self.assertIn("archivers/zlibx", res["unmet"])

    def test_members_and_optional_mta(self):
        res = self.run_json()
        m = {x["label"]: x for x in res["members"]}
        self.assertEqual(m["//bin/cat:cat"]["state"], "imported")
        self.assertEqual(m["//bin/later:later"]["state"], "unresolved")
        self.assertEqual(m["//usr.sbin/sendmail:sendmail"]["optional"], "mta")
        self.assertEqual(m["//usr.sbin/mailwrapper:mailwrapper"]["optional"], "mta")
        groups = {g["group"] for g in res["groups"]}
        self.assertIn("optional:mta", groups)

    def test_markdown(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(dc.main(["--tree", self.tree]), 0)
        self.assertIn("| `port:textproc/jq` |", out.getvalue())

    def test_bad_input(self):
        os.remove(os.path.join(self.tree, "build/ports/ports_index.json"))
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.assertEqual(dc.main(["--tree", self.tree]), 2)


if __name__ == "__main__":
    unittest.main()
