#!/usr/bin/env python3
"""Tests for build/closure/closure.py on a small synthetic monorepo tree."""
import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
CLOSURE = os.path.join(HERE, "..", "closure", "closure.py")
sys.path.insert(0, os.path.join(HERE, "..", "closure"))
import closure as cl  # noqa: E402


def write(root, rel, text):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8") as f:
        f.write(text)


def manifest(name, roots, includes=(), default=False):
    m = {"format": "daemonarchy-manifest/1", "name": name, "version": "1.7.0", "includes": list(includes),
         "roots": roots, "description": name, "title": name, "arches": ["amd64", "aarch64"]}
    return json.dumps(m)


class Tree(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.TemporaryDirectory()
        r = self.d.name
        self.addCleanup(self.d.cleanup)
        write(r, "pkgs/core/cat/BUILD.bazel", 'cc_binary(name = "cat")\n')
        write(r, "build/fetch/provenance/daemonarchy-src/a.tsv",
              "# source\n# new\told\n"
              "pkgs/core/cat/BUILD.bazel\tbin/cat/BUILD.bazel\tb\ts\t100644\n"
              "pkgs/core/gone/BUILD.bazel\tbin/gone/BUILD.bazel\tb\ts\t100644\n")
        write(r, "pkgs/textproc/jq/BUILD.bazel", "# jq\n")
        write(r, "build/ports/ports_index.json", json.dumps({
            "textproc/jq": {"pkg": "pkgs/textproc/jq"}, "devel/later": {"pkg": "pkgs/dev/later"}}))
        write(r, "build/fetch/freebsd-path-map.json", json.dumps({
            "exclude": [{"from_repo": "daemonarchy-src", "prefix": "stand", "reason": "replaced by BOOT-001"}],
            "prefix_rules": [{"from_repo": "daemonarchy-src", "from_prefix": "bin/", "to_prefix": "pkgs/core/"}]}))
        head = "label\tlist\ttarget\tstratum\tdisposition\tport_or_note\tupstream_in_tree\tnote\n"
        rows = [("//bin/cat:cat", "WORLD_MEMBERS", "move", ""), ("//bin/gone:gone", "WORLD_MEMBERS", "move", ""),
                ("//bin/later:later", "WORLD_MEMBERS", "move", ""), ("//stand/x:x", "WORLD_MEMBERS", "move", ""),
                ("//bin/cat/tests:t", "WORLD_MEMBERS", "move", ""), ("//lib/zz:zz", "WORLD_MEMBERS_AMD64", "move", ""),
                ("//bin/csh:csh", "WORLD_MEMBERS", "dedupe-with-port", "shells/tcsh")]
        write(r, "docs/roadmap/monorepo-world-member-classification.tsv", head + "".join(
            "%s\t%s\tpkgs/core\tcore\t%s\t%s\t\t\n" % (a, b, c, d) for a, b, c, d in rows))
        write(r, "profiles/base.manifest.json", manifest("base", [
            {"ref": "world:members"}, {"ref": "port:textproc/jq"}, {"ref": "port:devel/later"}, {"ref": "port:shells/tcsh"},
            {"ref": "port:devel/nowhere"}, {"ref": "bazel://pkgs/core/cat:cat"}, {"ref": "bazel://pkgs/core/cat:nope"}]))
        write(r, "profiles/desktop.manifest.json", manifest("desktop", [{"ref": "port:x11/foo"}], includes=["base"]))
        self.tree = r

    def run_closure(self, *extra):
        return cl.main(["--tree", self.tree, "--format", "json", "--out", os.path.join(self.tree, "out.json")] + list(extra))

    def result(self, *extra):
        self.assertEqual(self.run_closure(*extra), 0)
        with open(os.path.join(self.tree, "out.json")) as f:
            return json.load(f)

    def test_root_states(self):
        res = self.result()
        st = {r["ref"]: r["state"] for r in res["roots"]}
        self.assertEqual(st["port:textproc/jq"], "imported")
        self.assertEqual(st["port:devel/later"], "slice-not-landed")
        self.assertEqual(st["port:shells/tcsh"], "src-wins")
        self.assertEqual(st["port:devel/nowhere"], "unresolved")
        self.assertEqual(st["bazel://pkgs/core/cat:cat"], "imported")
        self.assertEqual(st["bazel://pkgs/core/cat:nope"], "missing")
        self.assertEqual(st["port:x11/foo"], "unresolved")

    def test_desktop_roots_are_marked_desktop(self):
        res = self.result()
        t = {r["ref"]: r["tier"] for r in res["roots"]}
        self.assertEqual(t["port:x11/foo"], "desktop")
        self.assertEqual(t["port:textproc/jq"], "installer-base")

    def test_member_states(self):
        res = self.result()
        m = {x["label"]: x for x in res["members"]}
        self.assertEqual(m["//bin/cat:cat"]["state"], "imported")
        self.assertEqual(m["//bin/gone:gone"]["state"], "missing")  # provenance says imported, file absent
        self.assertEqual(m["//bin/later:later"]["state"], "slice-not-landed")
        self.assertEqual(m["//stand/x:x"]["state"], "left-behind")
        self.assertEqual(m["//bin/cat/tests:t"]["tier"], "validation")
        self.assertEqual(m["//lib/zz:zz"]["state"], "unresolved")
        self.assertEqual(m["//lib/zz:zz"]["arches"], ["amd64"])

    def test_pending_provenance(self):
        write(self.tree, "pend/p.tsv", "pkgs/core/later/BUILD.bazel\tbin/later/BUILD.bazel\tb\ts\t100644\n")
        res = self.result("--pending", os.path.join(self.tree, "pend"))
        m = {x["label"]: x["state"] for x in res["members"]}
        self.assertEqual(m["//bin/later:later"], "in-open-pr")

    def test_ports_tree_distinguishes_unconverted(self):
        write(self.tree, "ports/devel/nowhere/Makefile", "")
        res = self.result("--ports-tree", os.path.join(self.tree, "ports"))
        st = {r["ref"]: r["state"] for r in res["roots"]}
        self.assertEqual(st["port:devel/nowhere"], "unconverted")
        self.assertEqual(st["port:x11/foo"], "unresolved")

    def test_graph_adds_transitive(self):
        write(self.tree, "g.json", json.dumps({"//pkgs/core/cat:cat": ["//pkgs/core/cat:missing_dep"]}))
        res = self.result("--graph", os.path.join(self.tree, "g.json"))
        labels = {t["label"]: t["state"] for t in res["transitive"]}
        self.assertEqual(labels["//pkgs/core/cat:missing_dep"], "missing")

    def test_cannot_see_and_priorities_listed(self):
        res = self.result()
        self.assertTrue(res["cannot_see"])
        self.assertEqual([p["step"] for p in res["priorities"]], [1, 2, 3, 4, 5, 6])

    def test_text_and_tsv_run(self):
        for fmt in ("text", "tsv"):
            p = subprocess.run([sys.executable, CLOSURE, "--tree", self.tree, "--format", fmt], capture_output=True, text=True)
            self.assertEqual(p.returncode, 0, p.stderr)
            self.assertIn("port:textproc/jq", p.stdout)

    def test_decisions_shim_and_drivers(self):
        write(self.tree, "profiles/desktop.manifest.json", manifest("desktop", [
            {"ref": "port:ports-mgmt/octopkg"}, {"ref": "port:x11/nvidia-kmod"}], includes=["base"]))
        res = self.result()
        r = {x["ref"]: x for x in res["roots"]}
        self.assertEqual(r["port:ports-mgmt/octopkg"]["state"], "replaced-by-shim")
        self.assertEqual(r["port:x11/nvidia-kmod"]["home"], "//pkgs/drivers")
        self.assertIn("//pkgs/drivers", r["port:x11/nvidia-kmod"]["detail"])
        self.assertEqual(r["port:textproc/jq"]["home"], "//pkgs")
        todo = [i for p in res["priorities"] for i in p.get("items", [])]
        self.assertNotIn("port:ports-mgmt/octopkg", todo)

    def test_native_imports_resolve_without_the_index(self):
        # a port origin that is in no index but has a native pkgs/<origin> directory with a BUILD file is imported; so is a
        # moved-category port found by a unique name, a version alias, and a kernel module under drivers/; ambiguity is not guessed
        for rel in ("pkgs/x11-wm/hypr/BUILD.bazel", "pkgs/net/moved/BUILD.bazel", "pkgs/a/dup/BUILD.bazel", "pkgs/b/dup/BUILD.bazel",
                    "pkgs/lang/lua/BUILD.bazel", "drivers/brcm/BUILD.bazel"):
            write(self.tree, rel, "")
        write(self.tree, "pkgs/x11-wm/nobuild/README", "")
        write(self.tree, "profiles/desktop.manifest.json", manifest("desktop", [
            {"ref": "port:x11-wm/hypr"}, {"ref": "port:www/moved"}, {"ref": "port:lang/lua54"}, {"ref": "port:net/brcm-kmod"},
            {"ref": "port:misc/dup"}, {"ref": "port:x11-wm/nobuild"}], includes=["base"]))
        st = {x["ref"]: x["state"] for x in self.result()["roots"]}
        self.assertEqual(st["port:x11-wm/hypr"], "imported")
        self.assertEqual(st["port:www/moved"], "imported")
        self.assertEqual(st["port:lang/lua54"], "imported")
        self.assertEqual(st["port:misc/dup"], "unresolved")
        self.assertEqual(st["port:x11-wm/nobuild"], "unresolved")
        det = {x["ref"]: x["detail"] for x in self.result()["roots"]}
        self.assertIn("pkgs/net/moved", det["port:www/moved"])

    def test_kmod_resolves_under_drivers(self):
        write(self.tree, "pkgs/drivers/foo/BUILD.bazel", "")
        write(self.tree, "profiles/desktop.manifest.json", manifest("desktop", [{"ref": "port:net/foo-kmod"}], includes=["base"]))
        r = {x["ref"]: x for x in self.result()["roots"]}
        self.assertEqual(r["port:net/foo-kmod"]["state"], "imported")
        self.assertIn("pkgs/drivers/foo", r["port:net/foo-kmod"]["detail"])

    def test_bad_input_is_an_error(self):
        os.remove(os.path.join(self.tree, "build/ports/ports_index.json"))
        self.assertEqual(cl.main(["--tree", self.tree]), 2)


if __name__ == "__main__":
    unittest.main()
