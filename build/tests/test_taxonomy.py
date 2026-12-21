#!/usr/bin/env python3
"""Tests of build/fetch/gentaxonomy.py and build/fetch/rename_taxonomy.py (monorepo-taxonomy.md)."""

import csv
import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(HERE, "..", "fetch"))
import gentaxonomy as gt  # noqa: E402
import rename_taxonomy as rt  # noqa: E402


def write(path, text=""):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


def fake_tree(d):
    for p in ["pkgs/core/ls", "pkgs/core/libc", "pkgs/libs/libutil", "pkgs/core/libutil", "pkgs/dev/py-foo", "pkgs/dev/jq",
              "pkgs/net/curl", "kernel/core", "third_party/openssl", "pkgs/security/openssl"]:
        write(os.path.join(d, p, "BUILD.bazel"), "# %s\n" % p)
    write(os.path.join(d, "pkgs/storage/zfs.bzl"), "")
    write(os.path.join(d, "build/fetch/freebsd-path-map.json"), json.dumps({"prefix_rules": [
        {"from_repo": "daemonarchy-src", "from_prefix": "bin/ls/", "to_prefix": "pkgs/core/ls/"}]}))
    man = ["origin\tmonorepo_pkg\tdisposition"]
    man.append("devel/py-foo\tpkgs/dev/py-foo\tprune_to_lockfile")
    man.append("devel/jq\tpkgs/dev/jq\tunpack_super_source")
    man.append("ftp/curl\tpkgs/net/curl\tunpack_super_source")
    man.append("www/nginx\tpkgs/apps/nginx\tunpack_super_source")
    write(os.path.join(d, "docs/roadmap/monorepo-supersource-manifest.tsv"), "\n".join(man) + "\n")
    base = [
        "core\tcore\tls\tPOSIX", "core\tlibc\tlibc libutil\truntime", "libs\tlibc\tlibutil\truntime",
        "kernel\tkernel\tcore\tkernel", "third_party\tsecurity\topenssl\tcrypto", "security\tsecurity\topenssl\tcrypto", "libs\tdevel\tdefault\tlibs", "core\tsysutils\tdefault\tbase",
    ]
    write(os.path.join(d, "build/fetch/taxonomy-base.tsv"), "\n".join(base) + "\n")


class GenTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.d = self.tmp.name
        fake_tree(self.d)
        self.rows, self.unres = gt.build(self.d)
        self.by = {r[0]: r for r in self.rows}

    def tearDown(self):
        self.tmp.cleanup()

    def test_kinds(self):
        self.assertEqual(self.by["pkgs/core/ls"][1], "pkgs/core/ls")
        self.assertEqual(self.by["pkgs/dev/py-foo"][3], "pruned")
        self.assertEqual(self.by["pkgs/dev/jq"][1], "pkgs/devel/jq")  # port: origin category
        self.assertEqual(self.by["pkgs/net/curl"][1], "pkgs/ftp/curl")
        self.assertEqual(self.by["kernel/core"][1], "pkgs/kernel/core")
        self.assertEqual(self.by["pkgs/apps/nginx"][3], "port-pending")
        self.assertEqual(self.by["pkgs/apps/nginx"][1], "pkgs/www/nginx")

    def test_collisions_source_wins(self):
        self.assertEqual(self.by["pkgs/core/libutil"][1], "pkgs/libc/libutil")
        self.assertEqual(self.by["pkgs/libs/libutil"][1], "pkgs/libc/libutil-libs")
        self.assertIn("DUPLICATE", self.by["pkgs/libs/libutil"][5])
        self.assertEqual(self.by["pkgs/security/openssl"][1], "pkgs/security/openssl")  # pkgs/ beats third_party/
        self.assertEqual(self.by["third_party/openssl"][1], "pkgs/security/openssl-src")

    def test_source_wins_over_port(self):
        write(os.path.join(self.d, "pkgs/net/libz/BUILD.bazel"))
        write(os.path.join(self.d, "pkgs/core/zip/BUILD.bazel"))
        with open(os.path.join(self.d, "docs/roadmap/monorepo-supersource-manifest.tsv"), "a") as f:
            f.write("archivers/libz\tpkgs/net/libz\tunpack_super_source\n")
        with open(os.path.join(self.d, "build/fetch/taxonomy-base.tsv"), "a") as f:
            f.write("core\tarchivers\tzip->libz\tsrc copy\n")
        by = {r[0]: r for r in gt.build(self.d)[0]}
        self.assertEqual(by["pkgs/core/zip"][1], "pkgs/archivers/libz")
        self.assertEqual(by["pkgs/net/libz"][1], "pkgs/archivers/libz-archivers")

    def test_destinations_unique(self):
        dst = [r[1] for r in self.rows if r[1] and r[3] != "file"]
        self.assertEqual(len(dst), len(set(dst)))

    def test_unknown_category_rejected(self):
        with open(os.path.join(self.d, "build/fetch/taxonomy-base.tsv"), "a") as f:
            f.write("core\tbogus\tls2\tx\n")
        write(os.path.join(self.d, "pkgs/core/ls2/BUILD.bazel"))
        with self.assertRaises(SystemExit):
            gt.build(self.d)

    def test_unresolved_reported(self):
        write(os.path.join(self.d, "pkgs/containers/x/BUILD.bazel"))
        _, unres = gt.build(self.d)
        self.assertEqual(unres, ["pkgs/containers/x"])


class RepoTests(unittest.TestCase):
    """The committed map is what the generator makes from the committed inputs, and is self consistent."""

    @classmethod
    def setUpClass(cls):
        if not os.path.exists(os.path.join(ROOT, "docs/roadmap/monorepo-supersource-manifest.tsv")) or not os.path.exists(os.path.join(ROOT, "pkgs")):
            raise unittest.SkipTest("not run from a full checkout")
        with open(os.path.join(ROOT, "build/fetch/taxonomy-map.tsv"), encoding="utf-8") as f:
            cls.rows = list(csv.DictReader(f, delimiter="\t"))

    def test_fresh(self):
        self.assertEqual(gt.main(["--root", ROOT, "--check"]), 0)

    def test_every_component_mapped(self):
        mapped = {r["current"] for r in self.rows} | {r["new"] for r in self.rows}  # the tree is either before or after the rename
        for _, _, path in gt.current_components(ROOT):
            self.assertIn(path, mapped)

    def test_no_third_party_category(self):
        for r in self.rows:
            if r["kind"] != "pruned":
                self.assertTrue(r["new"].startswith("pkgs/"), r)
                self.assertEqual(len(r["new"].split("/")), 3 if r["kind"] != "file" else 3, r)

    def test_base_rows_have_rationale(self):
        for r in self.rows:
            if r["kind"] == "base":
                self.assertTrue(r["rationale"], r["current"])


class RenameTests(unittest.TestCase):
    def test_rewrite_labels_and_paths(self):
        comp = {"pkgs/core/ls": "pkgs/core/ls", "pkgs/dev/jq": "pkgs/devel/jq", "kernel/core": "pkgs/kernel/core",
                "third_party/openssl": "pkgs/security/openssl-src", "drivers/native/zfs": "pkgs/drivers/zfs"}
        text = ('deps = ["//pkgs/dev/jq:jq", "@//kernel/core/dev:x", "//third_party/openssl:ssl"]\n'
                "pkgs/dev/jq/BUILD.bazel\tbin/jq\n/usr/src/kernel/core x notpkgs/dev/jq pkgs/dev/jqq pkgs/dev/other\n"
                '"//drivers/native/zfs"\n')
        out, n, seen = rt.rewrite_text(text, comp)
        self.assertIn('"//pkgs/devel/jq:jq"', out)
        self.assertIn('"@//pkgs/kernel/core/dev:x"', out)
        self.assertIn('"//pkgs/security/openssl-src:ssl"', out)
        self.assertIn("pkgs/devel/jq/BUILD.bazel\tbin/jq", out)
        self.assertIn("/usr/src/kernel/core x", out)  # an absolute path of another tree is left alone
        self.assertIn("notpkgs/dev/jq pkgs/dev/jqq", out)
        self.assertIn('"//pkgs/drivers/zfs"', out)
        self.assertEqual(seen, {"pkgs/dev/jqq", "pkgs/dev/other"})
        self.assertEqual(n, 5)

    def test_file_label(self):
        out, n, _ = rt.rewrite_text('load("//pkgs/storage:zfs.bzl", "x")', {}, rt.file_label_pairs({"pkgs/storage/zfs.bzl": "pkgs/filesystems/zfs.bzl"}))
        self.assertEqual(out, 'load("//pkgs/filesystems:zfs.bzl", "x")')

    def test_two_phase_move_handles_swaps(self):
        with tempfile.TemporaryDirectory() as d:
            write(os.path.join(d, "pkgs/a/x/f"), "ax")
            write(os.path.join(d, "pkgs/b/x/f"), "bx")
            rt.apply_moves(d, [("pkgs/a/x", "pkgs/b/x"), ("pkgs/b/x", "pkgs/a/x")])
            self.assertEqual(open(os.path.join(d, "pkgs/b/x/f")).read(), "ax")
            self.assertEqual(open(os.path.join(d, "pkgs/a/x/f")).read(), "bx")

    def test_apply_and_check_in_scratch_repo(self):
        with tempfile.TemporaryDirectory() as d:
            for p, t in [("pkgs/dev/jq/BUILD.bazel", "cc_library(name='jq')\n"),
                         ("pkgs/core/ls/BUILD.bazel", 'cc_binary(name="ls", deps=["//pkgs/dev/jq"])\n')]:
                write(os.path.join(d, p), t)
            subprocess.run(["git", "init", "-q", d], check=True)
            subprocess.run(["git", "-C", d, "add", "-A"], check=True)
            rows = [dict(zip(gt.COLS, r)) for r in [("pkgs/dev/jq", "pkgs/devel/jq", "devel", "port", "devel/jq", ""),
                                                      ("pkgs/core/ls", "pkgs/core/ls", "core", "base", "", "x")]]
            self.assertEqual(rt.cmd_plan(d, rows, False), 0)
            self.assertTrue(os.path.isdir(os.path.join(d, "pkgs/dev/jq")))  # dry run changes nothing
            self.assertEqual(rt.cmd_plan(d, rows, True), 0)
            self.assertIn("//pkgs/devel/jq", open(os.path.join(d, "pkgs/core/ls/BUILD.bazel")).read())
            self.assertEqual(rt.cmd_check(d, rows, False), 0)

    def test_map_is_a_record_after_apply(self):
        """Swapped duplicates: the map must still be the old -> new record after apply, and gentaxonomy must not regenerate it."""
        with tempfile.TemporaryDirectory() as d:
            for p in ["pkgs/core/ntp", "pkgs/net/ntp"]:
                write(os.path.join(d, p, "BUILD.bazel"), "# %s\n" % p)
            write(os.path.join(d, "build/fetch/taxonomy-map.tsv"), "")
            subprocess.run(["git", "init", "-q", d], check=True)
            subprocess.run(["git", "-C", d, "add", "-A"], check=True)
            rows = [dict(zip(gt.COLS, r)) for r in [("pkgs/core/ntp", "pkgs/net/ntp", "net", "base", "", "x"),
                                                      ("pkgs/net/ntp", "pkgs/net/ntp-net", "net", "base", "", "DUPLICATE of pkgs/net/ntp (dedupe candidate)")]]
            mapfile = os.path.join(d, "build/fetch/taxonomy-map.tsv")
            gt.write([tuple(r[c] for c in gt.COLS) for r in rows], mapfile)
            self.assertFalse(gt.applied(d, mapfile))
            self.assertEqual(rt.cmd_plan(d, rows, True), 0)
            self.assertTrue(gt.applied(d, mapfile))
            self.assertEqual(open(mapfile).read().count("pkgs/core/ntp"), 1)  # not rewritten
            self.assertEqual(rt.cmd_check(d, rows, False), 0)
            self.assertEqual(gt.main(["--root", d, "--check"]), 0)
            self.assertEqual(gt.main(["--root", d]), 1)  # refuses to regenerate

    def test_translate_label(self):
        rows = [{"current": "pkgs/dev/jq", "new": "pkgs/devel/jq"}, {"current": "pkgs/core/ntp", "new": "pkgs/net/ntp"}]
        self.assertEqual(rt.translate_label("//pkgs/dev/jq:jq", rows), "//pkgs/devel/jq:jq")
        self.assertEqual(rt.translate_label("//pkgs/core/ntp/libntp:x", rows), "//pkgs/net/ntp/libntp:x")
        self.assertEqual(rt.translate_label("//build/sysroot:y", rows), "//build/sysroot:y")
        self.assertTrue(rt.LABEL_OK.match("//pkgs/devel/atf-src:atf-c++/detail/env.cpp"))
        self.assertFalse(rt.LABEL_OK.match("//pkgs/"))


if __name__ == "__main__":
    unittest.main()
