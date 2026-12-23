#!/usr/bin/env python3
"""Tests of build/fetch/genpathmap.py targeting the package taxonomy pkgs/<category>/<name> (monorepo-taxonomy.md)."""

import csv
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(HERE, "..", "fetch"))
import genpathmap as gp  # noqa: E402

COLS = ["current", "new", "category", "kind", "origin", "rationale"]
RETIRED_DOMAINS = {"apps", "desktop", "libs", "dev", "sys", "storage", "containers", "linux-compat"}

MAP_ROWS = [
    ("pkgs/core/ls", "pkgs/core/ls", "core", "base", "", "POSIX"),
    ("pkgs/core/libutil", "pkgs/libc/libutil", "libc", "base", "", "runtime"),
    ("pkgs/core/jq", "pkgs/devel/jq", "devel", "base", "", "x"),
    ("pkgs/core/curl", "pkgs/ftp/curl", "ftp", "base", "", "x"),
    ("pkgs/core/ifconfig", "pkgs/net/ifconfig", "net", "base", "src:sbin/ifconfig", "x"),
    ("pkgs/net/ifconfig", "pkgs/net/ifconfig-net", "net", "port", "net/ifconfig", "DUPLICATE of pkgs/net/ifconfig (dedupe candidate)"),
    ("pkgs/apps/pending", "pkgs/www/pending", "www", "port-pending", "www/pending", "not yet imported"),
    ("pkgs/dev/p5-Foo", "", "", "pruned", "devel/p5-Foo", "wrapper"),
]


def write_tsv(path, rows, cols):
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, delimiter="\t", lineterminator="\n")
        w.writerow(cols)
        w.writerows(rows)


class GenTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        d = cls.tmp.name
        write_tsv(os.path.join(d, "taxonomy-map.tsv"), MAP_ROWS, COLS)
        with open(os.path.join(d, "taxonomy-base.tsv"), "w", encoding="utf-8") as f:
            f.write("storage\tfilesystems\tdefault\tx\ncore\tsysutils\tdefault\tx\n")
        write_tsv(os.path.join(d, "class.tsv"), [
            ("//bin/ls:ls", "WORLD_MEMBERS", "pkgs/core", "core", "move", "", "", ""),
            ("//lib/libutil:util", "WORLD_MEMBERS", "pkgs/core", "core", "move", "", "", ""),
            ("//usr.bin/jq:jq", "WORLD_MEMBERS", "pkgs/core", "core", "move", "", "", ""),
            ("//usr.bin/unlisted:u", "WORLD_MEMBERS", "pkgs/core", "core", "move", "", "", ""),
            ("//cddl/lib/libctf:ctf", "WORLD_MEMBERS", "pkgs/storage", "core", "move", "", "", ""),
        ], ["label", "list", "target", "stratum", "disposition", "port_or_note", "upstream_in_tree", "note"])
        with open(os.path.join(d, "ports.list"), "w", encoding="utf-8") as f:
            f.write("net/ifconfig\nwww/pending\ndevel/p5-Foo\nlang/newport\ngraphics/nvidia-kmod\nx11-fonts/dejavu\nports-mgmt/pkg\n")
        gp.main(["--classification", os.path.join(d, "class.tsv"), "--ports-list", os.path.join(d, "ports.list"),
                 "--taxonomy", os.path.join(d, "taxonomy-map.tsv"), "--out", os.path.join(d, "map.json")])
        with open(os.path.join(d, "map.json"), encoding="utf-8") as f:
            cls.rules = {(r["from_repo"], r["from_prefix"]): r["to_prefix"] for r in json.load(f)["prefix_rules"]}

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def dest(self, repo, prefix):
        return self.rules[(repo, prefix)]

    def test_base_packages_follow_the_map(self):
        self.assertEqual(self.dest(gp.SRC, "bin/ls/"), "pkgs/core/ls/")
        self.assertEqual(self.dest(gp.SRC, "lib/libutil/"), "pkgs/libc/libutil/")
        self.assertEqual(self.dest(gp.SRC, "usr.bin/jq/"), "pkgs/devel/jq/")

    def test_unmapped_base_package_takes_the_scope_default(self):
        self.assertEqual(self.dest(gp.SRC, "usr.bin/unlisted/"), "pkgs/sysutils/unlisted/")  # scope default of taxonomy-base.tsv
        self.assertEqual(self.dest(gp.SRC, "cddl/lib/libctf/"), "pkgs/filesystems/libctf/")

    def test_ports_land_in_their_category(self):
        self.assertEqual(self.dest(gp.PORTS, "lang/newport/"), "pkgs/lang/newport/")
        self.assertEqual(self.dest(gp.PORTS, "x11-fonts/dejavu/"), "pkgs/x11-fonts/dejavu/")
        self.assertEqual(self.dest(gp.PORTS, "www/pending/"), "pkgs/www/pending/")

    def test_port_row_of_the_map_wins(self):
        self.assertEqual(self.dest(gp.PORTS, "net/ifconfig/"), "pkgs/net/ifconfig-net/")

    def test_kmod_ports_are_drivers(self):
        self.assertEqual(self.dest(gp.PORTS, "graphics/nvidia-kmod/"), "pkgs/drivers-gpu/nvidia-kmod/")

    def test_pkg_mgmt_dropped(self):
        self.assertNotIn((gp.PORTS, "ports-mgmt/pkg/"), self.rules)

    def test_residual_directories_use_taxonomy_categories(self):
        self.assertEqual(self.dest(gp.SRC, "cddl/lib/"), "pkgs/filesystems/")
        self.assertEqual(self.dest(gp.SRC, "secure/usr.bin/"), "pkgs/security/")

    def test_no_retired_domain_in_a_destination(self):
        for (repo, frm), to in self.rules.items():
            if to.startswith("pkgs/"):
                parts = to.split("/")
                self.assertNotIn(parts[1], RETIRED_DOMAINS, (frm, to))


class TaxonomyTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        p = os.path.join(self.tmp.name, "m.tsv")
        write_tsv(p, MAP_ROWS, COLS)
        self.t = gp.Taxonomy(p)

    def tearDown(self):
        self.tmp.cleanup()

    def test_place_keeps_the_tail(self):
        self.assertEqual(self.t.place("pkgs/core/libutil/tests"), "pkgs/libc/libutil/tests")
        self.assertEqual(self.t.place("pkgs/other/x"), "pkgs/other/x")
        self.assertEqual(self.t.place("tests/x/y"), "tests/x/y")

    def test_source_wins_a_port_name(self):
        self.assertEqual(self.t.port_path("net/ifconfig"), "pkgs/net/ifconfig-net")  # map row
        self.assertEqual(self.t.port_path("shells/ifconfig"), "pkgs/shells/ifconfig")

    def test_identity_for_unknown_port(self):
        self.assertEqual(self.t.port_path("games/new"), "pkgs/games/new")

    def test_base_name_owner_qualifies_unmapped_port(self):
        t = self.t
        self.assertEqual(t.port_path("net/ifconfig"), "pkgs/net/ifconfig-net")
        t.port.pop("net/ifconfig")
        self.assertEqual(t.port_path("net/ifconfig"), "pkgs/net/ifconfig-net")  # base pkgs/net/ifconfig owns the name


class CommittedMapTests(unittest.TestCase):
    """The committed path map sends nothing into a retired domain."""

    def test_committed_map(self):
        path = os.path.join(ROOT, "build/fetch/freebsd-path-map.json")
        if not os.path.exists(path):
            self.skipTest("not run from a full checkout")
        with open(path, encoding="utf-8") as f:
            m = json.load(f)
        for r in m["prefix_rules"]:
            if r["to_prefix"].startswith("pkgs/"):
                self.assertNotIn(r["to_prefix"].split("/")[1], RETIRED_DOMAINS, r)


class ReimportTests(unittest.TestCase):
    """contrib/ and crypto/ follow the taxonomy, not third_party/: a re-import leaves already-imported files where they are."""

    def test_vendored_rules_follow_the_taxonomy(self):
        path = os.path.join(ROOT, "build/fetch/freebsd-path-map.json")
        prov = os.path.join(ROOT, "build/fetch/provenance/daemonarchy-src")
        if not (os.path.exists(path) and os.path.isdir(prov)):
            self.skipTest("not run from a full checkout")
        import glob
        import monoimport
        pm = monoimport.PathMap.load(path)
        checked = 0
        for tsv in sorted(glob.glob(os.path.join(prov, "*.tsv"))):
            with open(tsv, encoding="utf-8") as f:
                for line in f:
                    if line.startswith("#"):
                        continue
                    cols = line.split("\t")
                    new, old = cols[0], cols[1]
                    if old.startswith(("contrib/", "crypto/", "lib/libcompiler_rt/", "lib/clang/", "lib/libclang_rt/", "lib/liblua/", "libexec/rtld-elf/", "usr.bin/clang/")):
                        self.assertEqual(pm.map("daemonarchy-src", old), new, old)
                        checked += 1
        self.assertGreater(checked, 0)
        self.assertEqual(pm.map("daemonarchy-src", "crypto/krb5/src/include/krb5.h"), "pkgs/security/krb5-src/src/include/krb5.h")
        self.assertEqual(pm.map("daemonarchy-src", "contrib/libedit/readline/readline.h"), "pkgs/devel/libedit-src/readline/readline.h")

    def test_generated_vendored_rules(self):
        t = gp.Taxonomy.__new__(gp.Taxonomy)
        d = tempfile.TemporaryDirectory()
        write_tsv(os.path.join(d.name, "taxonomy-map.tsv"), [
            ("third_party/krb5", "pkgs/security/krb5-src", "security", "base", "", "x"),
            ("third_party/libedit", "pkgs/devel/libedit-src", "devel", "base", "", "x"),
            ("pkgs/core/clang", "pkgs/toolchain/clang", "toolchain", "base", "", "x"),
        ], COLS)
        write_tsv(os.path.join(d.name, "class.tsv"), [], ["label", "list", "target", "stratum", "disposition", "port_or_note", "upstream_in_tree", "note"])
        with open(os.path.join(d.name, "ports.list"), "w", encoding="utf-8") as f:
            f.write("")
        gp.main(["--classification", os.path.join(d.name, "class.tsv"), "--ports-list", os.path.join(d.name, "ports.list"),
                 "--taxonomy", os.path.join(d.name, "taxonomy-map.tsv"), "--out", os.path.join(d.name, "map.json")])
        with open(os.path.join(d.name, "map.json"), encoding="utf-8") as f:
            rules = {(r["from_repo"], r["from_prefix"]): r["to_prefix"] for r in json.load(f)["prefix_rules"]}
        self.assertEqual(rules[("daemonarchy-src", "crypto/krb5/")], "pkgs/security/krb5-src/")
        self.assertEqual(rules[("daemonarchy-src", "contrib/libedit/")], "pkgs/devel/libedit-src/")
        self.assertEqual(rules[("daemonarchy-src", "lib/libcompiler_rt/")], "pkgs/core/libcompiler_rt/")  # no taxonomy row: unchanged
        # directories that fall to the lib/ default but have a taxonomy home, and the unclassified part of usr.bin/clang
        self.assertEqual(rules[("daemonarchy-src", "lib/clang/")], "pkgs/toolchain/clang/")
        self.assertEqual(rules[("daemonarchy-src", "usr.bin/clang/")], "pkgs/toolchain/clang-dev/")


if __name__ == "__main__":
    unittest.main()
