#!/usr/bin/env python3
"""Tests of build/fetch/monoimport.py: path map, label and path rewriting, determinism, minimal re-import, stage comparison."""

import contextlib
import io
import json
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "fetch"))
import monoimport as mi  # noqa: E402

SRC = "daemonarchy-src"
MAP = {
    "schema": mi.MAP_SCHEMA,
    "imports": [],
    "exclude": [{"from_repo": SRC, "prefix": "stand", "reason": "obsolete"}, {"from_repo": SRC, "prefix": "usr.sbin/pkg", "reason": "no pkg"}],
    "file_excludes": [
        {"from_repo": SRC, "glob": "Makefile", "unless_prefix": ["contrib"], "reason": "no make"},
        {"from_repo": SRC, "glob": "*/i386/*", "reason": "arch"},
    ],
    "prefix_rules": [
        {"from_repo": SRC, "from_prefix": "bin/", "to_prefix": "pkgs/core/"},
        {"from_repo": SRC, "from_prefix": "lib/libc/", "to_prefix": "pkgs/libc/libc/"},
        {"from_repo": SRC, "from_prefix": "lib/libm/", "to_prefix": "pkgs/libs/libm/"},
        {"from_repo": SRC, "from_prefix": "contrib/", "to_prefix": "third_party/"},
        {"from_repo": SRC, "from_prefix": "sys/", "to_prefix": "pkgs/kernel/core/"},
        {"from_repo": SRC, "from_prefix": "build/", "to_prefix": "build/"},
        {"from_repo": SRC, "from_prefix": "usr.bin/", "to_prefix": "pkgs/core/"},
    ],
}


def wr(path, text):
    with open(path, "w") as f:
        f.write(text)


def write(root, rel, text="", mode=0o644):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w") as f:
        f.write(text)
    os.chmod(p, mode)


class PathMapTest(unittest.TestCase):
    def setUp(self):
        self.pm = mi.PathMap(MAP)

    def test_longest_prefix_and_dir_boundary(self):
        self.assertEqual(self.pm.map(SRC, "lib/libc/stdio/x.c"), "pkgs/libc/libc/stdio/x.c")
        self.assertEqual(self.pm.map(SRC, "lib/libm"), "pkgs/libs/libm")
        self.assertIsNone(self.pm.map(SRC, "lib/libcrypt/x.c"))  # lib/libc/ must not match lib/libcrypt
        self.assertEqual(self.pm.map(SRC, "bin/echo"), "pkgs/core/echo")

    def test_exclusion_exceptions(self):
        m = json.loads(json.dumps(MAP))
        m["exclude"][0]["except"] = ["stand/efi/include"]
        m["prefix_rules"].append({"from_repo": SRC, "from_prefix": "stand/efi/include/", "to_prefix": "pkgs/boot/efi/include/"})
        pm = mi.PathMap(m)
        self.assertEqual(pm.map(SRC, "stand/efi/include/efi.h"), "pkgs/boot/efi/include/efi.h")
        self.assertIsNone(pm.map(SRC, "stand/efi/loader/x.c"))

    def test_exclusions_win(self):
        self.assertIsNone(self.pm.map(SRC, "stand/efi/x.c"))
        self.assertEqual(self.pm.excluded(SRC, "stand/efi/x.c"), "obsolete")
        self.assertIsNotNone(self.pm.excluded(SRC, "usr.sbin/pkg/main.c"))
        self.assertIsNone(self.pm.excluded(SRC, "usr.sbin/pkgconf/main.c"))  # directory boundary
        self.assertIsNotNone(self.pm.excluded(SRC, "bin/echo/Makefile"))
        self.assertIsNone(self.pm.excluded(SRC, "contrib/zlib/Makefile"))  # third party keeps its own files
        self.assertIsNotNone(self.pm.excluded(SRC, "lib/libc/i386/gen/x.S"))
        self.assertIsNone(self.pm.excluded(SRC, "lib/libc/arm64/gen/x.S"))


class StarlarkTest(unittest.TestCase):
    def test_string_spans_skip_comments(self):
        t = '# "no"\nx = ["a", \'b\', """c//d"""]  # "e"\n'
        self.assertEqual([t[a:b] for a, b in mi.string_spans(t)], ["a", "b", "c//d"])

    def test_drop_calls_and_loads(self):
        t = 'load("//nix:defs.bzl", "nix_package", "other")\nload("//nix:image.bzl", "fs_image")\n\ncc_binary(name = "x")\n\nnix_package(\n    name = "x_nix",\n    cmd = "a)b",\n)\n\nfs_image(name = "i", files = {"a": ":x"})\n\nexports_files(["a"])\n'
        out, n = mi._drop_calls(t, ["nix_package", "fs_image"])
        self.assertEqual(n, 2)
        self.assertNotIn("nix_package(", out)
        self.assertNotIn("fs_image", out)
        self.assertIn('load("//nix:defs.bzl", "other")', out)
        self.assertNotIn("image.bzl", out)
        self.assertIn("cc_binary", out)
        self.assertIn("exports_files", out)


class RewriteTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        r = self.tmp.name
        write(r, "lib/libc/BUILD.bazel")
        write(r, "lib/libc/lib/x.c")  # a package-relative path that starts with a top-level name
        write(r, "contrib/zlib/zlib.h")
        write(r, "sys/sys/param.h")
        write(r, "stand/x.c")
        self.rw = mi.Rewriter(mi.PathMap(MAP), SRC, r, ["bin", "lib", "contrib", "sys", "stand"], None)

    def tearDown(self):
        self.tmp.cleanup()

    def test_labels(self):
        t = 'deps = ["//lib/libc:libc.so.7", "//lib/libm", "//conditions:default", ":local", "@platforms//cpu:x86_64"]\n'
        o = self.rw.text(t, "bin/ls/BUILD.bazel")
        self.assertIn('"//pkgs/libc/libc:libc.so.7"', o)
        self.assertIn('"//pkgs/libs/libm"', o)
        self.assertIn('"//conditions:default"', o)
        self.assertIn('":local"', o)
        self.assertIn('"@platforms//cpu:x86_64"', o)

    def test_labels_inside_commands(self):
        o = self.rw.text('cmd = "$(location //lib/libc:Versions.def) $(location //lib/libm:x) -o $@"\n', "bin/a/BUILD.bazel")
        self.assertIn("$(location //pkgs/libc/libc:Versions.def)", o)
        self.assertIn("$(location //pkgs/libs/libm:x)", o)

    def test_include_flags_and_root_relative(self):
        o = self.rw.text('copts = ["-Icontrib/zlib", "-I", "-isystem sys/sys", "-Wall"]\n', "bin/a/BUILD.bazel")
        self.assertIn('"-Ithird_party/zlib"', o)
        self.assertIn('"-isystem pkgs/kernel/core/sys"', o)
        o = self.rw.text('cmd = "cp contrib/zlib/zlib.h $@ && $(GENDIR)/lib/libc/x"\n', "bin/a/BUILD.bazel")
        self.assertIn("cp third_party/zlib/zlib.h $@", o)

    def test_bare_include_flag(self):
        o = self.rw.text('copts = ["-Isys", "-Isys/sys", "-Isysroot", "-Ibin"]\n', "bin/a/BUILD.bazel")
        self.assertIn('"-Ipkgs/kernel/core"', o)
        self.assertIn('"-Ipkgs/kernel/core/sys"', o)
        self.assertIn('"-Isysroot"', o)  # another name that merely starts with sys

    def test_package_relative_path_is_kept(self):
        o = self.rw.text('srcs = ["lib/x.c"]\n', "lib/libc/BUILD.bazel")
        self.assertIn('"lib/x.c"', o)
        self.assertEqual(self.rw.stats.get("path-package-relative-kept"), 1)

    def test_strings_with_escapes(self):
        o = self.rw.text('cmd = "awk \'$$1 == \\"#define\\"\' $(location //lib/libm:x) contrib/zlib/zlib.h"\n', "bin/a/BUILD.bazel")
        self.assertIn("$(location //pkgs/libs/libm:x)", o)
        self.assertIn("third_party/zlib/zlib.h", o)
        self.assertIn('\\"#define\\"', o)

    def test_sysroot_tree_label(self):
        o = self.rw.text('srcs = ["@freebsd_sysroot//:tree/contrib/zlib/zlib.h"]\n', "sysroot/BUILD.bazel")
        self.assertIn('"@freebsd_sysroot//:tree/third_party/zlib/zlib.h"', o)

    def test_docstrings_untouched(self):
        o = self.rw.text('"""Doc: contrib/zlib/zlib.h and //lib/libc:x."""\nx = "contrib/zlib/zlib.h"\n', "bin/a/x.bzl")
        self.assertIn('"""Doc: contrib/zlib/zlib.h and //lib/libc:x."""', o)
        self.assertIn('x = "third_party/zlib/zlib.h"', o)

    def test_comments_untouched_and_excluded_reported(self):
        o = self.rw.text('# see //lib/libc:x and contrib/zlib/zlib.h\nx = "//stand/foo:bar"\n', "bin/a/BUILD.bazel")
        self.assertIn("# see //lib/libc:x", o)
        self.assertIn('"//stand/foo:bar"', o)
        self.assertIn("stand/foo", self.rw.dangling)

    def test_prune_excluded_dependency(self):
        rw = mi.Rewriter(mi.PathMap(MAP), SRC, self.tmp.name, ["stand"], None, prune=True)
        o = rw.text('deps = [\n    "//stand/foo:bar",\n    "//lib/libc:c",\n],\n', "bin/a/BUILD.bazel")
        self.assertNotIn("stand", o)
        self.assertIn('"//pkgs/libc/libc:c"', o)


class PortsIndexTest(unittest.TestCase):
    def test_pkg_added_labels_mapped_unmapped_dropped(self):
        pm = mi.PathMap({"prefix_rules": [
            {"from_repo": "daemonarchy-ports", "from_prefix": "net/foo/", "to_prefix": "pkgs/net/foo/"},
            {"from_repo": "daemonarchy-ports", "from_prefix": "bazel/", "to_prefix": "build/ports/"}]})
        rw = mi.Rewriter(pm, "daemonarchy-ports", "/nonexistent", set())
        idx = {"net/foo": {"dists": [], "golock": "//bazel/golock:net_foo.json"}, "ports-mgmt/pkg": {"dists": []}}
        out = json.loads(mi.rewrite_ports_index(json.dumps(idx), pm, "daemonarchy-ports", rw))
        self.assertEqual(list(out), ["net/foo"])
        self.assertEqual(out["net/foo"]["pkg"], "pkgs/net/foo")
        self.assertEqual(out["net/foo"]["golock"], "//build/ports/golock:net_foo.json")


class OriginsBzlTest(unittest.TestCase):
    def test_table(self):
        self.assertIn('"net/foo": "//pkgs/net/foo",', mi.origins_bzl(json.dumps({"net/foo": {"pkg": "pkgs/net/foo"}}), {"ports-mgmt": "no pkg"}))
        self.assertIn('EXCLUDED_ORIGIN_PREFIXES = {\n    "ports-mgmt": "no pkg",', mi.origins_bzl("{}", {"ports-mgmt": "no pkg"}))


class ImportTest(unittest.TestCase):
    def make_src(self, root, echo_c="int main(){return 0;}\n"):
        write(root, "bin/echo/BUILD.bazel", 'load("//nix:defs.bzl", "nix_package")\ncc_binary(name = "echo", srcs = ["echo.c"], deps = ["//lib/libc:c"])\nnix_package(name = "echo_nix")\n')
        write(root, "bin/echo/echo.c", echo_c)
        write(root, "bin/echo/Makefile", "PROG=echo\n")
        write(root, "bin/echo/i386/x.S")
        write(root, "bin/echo/tests/t.sh")
        write(root, "bin/ls/BUILD.bazel", "")
        write(root, "build/BUILD.bazel", 'exports_files(["lib.bzl"])\n')
        write(root, "build/world_members.bzl", 'WORLD_MEMBERS = [\n    "//bin/echo:echo",\n    "//bin/ls:ls",\n    "//stand/x:x",\n]\n')
        os.symlink("echo.c", os.path.join(root, "bin/echo/echo2.c"))

    def imports(self, mapfile):
        with open(mapfile) as f:
            return json.load(f)["imports"]

    def run_import(self, src, dest, mapfile, slice_file, commit="a" * 40):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = mi.main(["import", "--repo", SRC, "--source", src, "--commit", commit, "--slice", slice_file, "--dest", dest, "--path-map", mapfile])
        self.assertFalse(rc)
        return json.loads(out.getvalue())

    def test_replace_text_per_file_and_require(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            write(src, "bin/echo/BUILD.bazel", "x = 1\n")
            write(src, "bin/echo/b.bzl", "x = 1\n")
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            sl = os.path.join(t, "r.json")
            wr(sl, json.dumps({"select": ["bin/echo"], "replace_text": [{"file": "bin/echo/b.bzl", "from": "x = 1", "to": "x = 2", "require": True}]}))
            self.run_import(src, dest, mapfile, sl)
            with open(os.path.join(dest, "pkgs/core/echo/b.bzl")) as f:
                self.assertEqual(f.read(), "x = 2\n")
            with open(os.path.join(dest, "pkgs/core/echo/BUILD.bazel")) as f:
                self.assertEqual(f.read(), "x = 1\n")
            wr(sl, json.dumps({"select": ["bin/echo"], "replace_text": [{"file": "bin/echo/b.bzl", "from": "nope", "to": "y", "require": True}]}))
            with self.assertRaises(SystemExit):
                self.run_import(src, dest, mapfile, sl)

    def test_labels_only_keeps_origin_names(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            write(src, "bin/echo/BUILD.bazel", "")
            write(src, "bin/x.bzl", 'ROWS = ["bin/echo|1"]\nL = "//bin/echo:echo"\n')
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            sl = os.path.join(t, "lo.json")
            wr(sl, json.dumps({"select": ["bin/echo", "bin/x.bzl"], "labels_only": ["bin/x.bzl"]}))
            self.run_import(src, dest, mapfile, sl)
            with open(os.path.join(dest, "pkgs/core/x.bzl")) as f:
                body = f.read()
            self.assertIn('"bin/echo|1"', body)
            self.assertIn('"//pkgs/core/echo:echo"', body)

    def test_replace_text_header(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            write(src, "bin/echo/BUILD.bazel", "# Generated. Do not edit; edit the Makefile.\n")
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            sl = os.path.join(t, "hdr.json")
            wr(sl, json.dumps({"select": ["bin/echo"], "replace_text": [{"from": "Do not edit; edit the Makefile.", "to": "Imported from daemonarchy-ports."}]}))
            self.run_import(src, dest, mapfile, sl)
            with open(os.path.join(dest, "pkgs/core/echo/BUILD.bazel")) as f:
                self.assertEqual(f.read(), "# Generated. Imported from daemonarchy-ports.\n")

    def test_end_to_end_deterministic_and_minimal(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            self.make_src(src)
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            sl = os.path.join(t, "echo.json")
            wr(sl, json.dumps({"select": ["bin/echo", "build/BUILD.bazel"], "skip": ["bin/echo/tests"], "drop_calls": ["nix_package"], "filter_member_lists": [{"from": "build/world_members.bzl", "to": "build/world_members.bzl"}]}))
            s1 = self.run_import(src, dest, mapfile, sl)
            with open(os.path.join(dest, "pkgs/core/echo/BUILD.bazel")) as f:
                build = f.read()
            self.assertIn('"//pkgs/libc/libc:c"', build)
            self.assertNotIn("nix_package", build)
            self.assertFalse(os.path.exists(os.path.join(dest, "pkgs/core/echo/Makefile")))
            self.assertFalse(os.path.exists(os.path.join(dest, "pkgs/core/echo/i386")))
            self.assertFalse(os.path.exists(os.path.join(dest, "pkgs/core/echo/tests")))
            self.assertTrue(os.path.islink(os.path.join(dest, "pkgs/core/echo/echo2.c")))
            with open(os.path.join(dest, "build/world_members.bzl")) as f:
                self.assertEqual(f.read(), 'WORLD_MEMBERS = [\n    "//pkgs/core/echo:echo",\n]\n')
            with open(os.path.join(dest, "build/fetch/provenance", SRC, "echo.tsv")) as f:
                prov = f.read()
            self.assertIn("pkgs/core/echo/echo.c\tbin/echo/echo.c", prov)
            self.assertIn("commit " + "a" * 40, prov)
            self.assertEqual(self.imports(mapfile)[0]["commit"], "a" * 40)
            # a second run changes nothing; a changed source file changes only that file
            s2 = self.run_import(src, dest, mapfile, sl)
            self.assertEqual(s2["written"], 0)
            write(src, "bin/echo/echo.c", "int main(){return 1;}\n")
            s3 = self.run_import(src, dest, mapfile, sl, commit="b" * 40)
            self.assertEqual(s3["written"], 1)
            # a deleted source file is removed from the monorepo
            os.remove(os.path.join(src, "bin/echo/echo.c"))
            s4 = self.run_import(src, dest, mapfile, sl, commit="c" * 40)
            self.assertEqual(s4["removed"], 1)
            self.assertFalse(os.path.exists(os.path.join(dest, "pkgs/core/echo/echo.c")))
            self.assertEqual(len(self.imports(mapfile)), 1)

    def test_tsv_paths_select_and_rewrite(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            write(src, "sys/sys/param.h", "p\n")
            write(src, "sys/sys/other.h", "o\n")
            write(src, "contrib/x/a.h", "a\n")
            write(src, "sysroot/manifest.txt", "F\tsys/param.h\tsys/sys/param.h\nA\tamd64\tx.h\tcontrib/x/a.h\nL\ta.h\tb.h\nF\tarm/x.h\tstand/x.h\n")
            mapfile = os.path.join(t, "map.json")
            m = json.loads(json.dumps(MAP))
            m["prefix_rules"].append({"from_repo": SRC, "from_prefix": "sysroot/", "to_prefix": "build/sysroot/"})
            wr(mapfile, json.dumps(m))
            sl = os.path.join(t, "sysroot.json")
            wr(sl, json.dumps({"select": ["sysroot"], "tsv_paths": [{"file": "sysroot/manifest.txt", "columns": {"F": [2], "A": [3]}}]}))
            s = self.run_import(src, dest, mapfile, sl)
            self.assertTrue(os.path.exists(os.path.join(dest, "pkgs/kernel/core/sys/param.h")))
            self.assertTrue(os.path.exists(os.path.join(dest, "third_party/x/a.h")))
            self.assertFalse(os.path.exists(os.path.join(dest, "pkgs/kernel/core/sys/other.h")))
            with open(os.path.join(dest, "build/sysroot/manifest.txt")) as f:
                self.assertEqual(f.read(), "F\tsys/param.h\tpkgs/kernel/core/sys/param.h\nA\tamd64\tx.h\tthird_party/x/a.h\nL\ta.h\tb.h\n")
            self.assertEqual(self.run_import(src, dest, mapfile, sl)["written"], 0)

    def test_select_list_skips_files_of_other_slices(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            write(src, "bin/a/x", "1")
            write(src, "bin/b/y", "2")
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            one = os.path.join(t, "one.json")
            wr(one, json.dumps({"select": ["bin/a"]}))
            two = os.path.join(t, "two.json")
            wr(two, json.dumps({"select_list": ["two.files"]}))
            wr(os.path.join(t, "two.files"), "bin/a/x\nbin/b/y\nbin/missing\n")
            self.run_import(src, dest, mapfile, one)
            s = self.run_import(src, dest, mapfile, two)
            self.assertEqual(s["files"], 1)
            with open(os.path.join(dest, "build/fetch/provenance", SRC, "two.tsv")) as f:
                self.assertNotIn("bin/a/x", f.read())

    def test_select_list_rerun_keeps_its_own_files(self):
        # a closure-list slice must not mistake the files of its own previous run for another slice's
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            write(src, "bin/a/x", "1")
            write(src, "bin/b/y", "2")
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            two = os.path.join(t, "two.json")
            wr(two, json.dumps({"select_list": ["two.files"]}))
            wr(os.path.join(t, "two.files"), "bin/a/x\n")
            self.run_import(src, dest, mapfile, two)
            wr(os.path.join(t, "two.files"), "bin/a/x\nbin/b/y\n")
            s = self.run_import(src, dest, mapfile, two)
            self.assertEqual((s["files"], s["removed"]), (2, 0))
            self.assertTrue(os.path.exists(os.path.join(dest, "pkgs/core/a/x")))

    def test_member_lists_accumulate_over_slices(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            self.make_src(src)
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            flt = [{"from": "build/world_members.bzl", "to": "build/world_members.bzl"}]
            one = os.path.join(t, "one.json")
            wr(one, json.dumps({"select": ["bin/echo"], "skip": ["bin/echo/tests"], "filter_member_lists": flt}))
            two = os.path.join(t, "two.json")
            wr(two, json.dumps({"select": ["bin/ls"], "filter_member_lists": flt}))
            self.run_import(src, dest, mapfile, one)
            self.run_import(src, dest, mapfile, two)
            with open(os.path.join(dest, "build/world_members.bzl")) as f:
                self.assertEqual(f.read(), 'WORLD_MEMBERS = [\n    "//pkgs/core/echo:echo",\n    "//pkgs/core/ls:ls",\n]\n')

    def test_member_roots_limit_the_members_a_slice_adds(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            self.make_src(src)
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            def flt(*roots):
                return [{"from": "build/world_members.bzl", "to": "build/world_members.bzl", "roots": list(roots)}]
            one = os.path.join(t, "one.json")
            wr(one, json.dumps({"select": ["bin/echo", "bin/ls"], "skip": ["bin/echo/tests"], "filter_member_lists": flt("bin/echo")}))
            two = os.path.join(t, "two.json")
            wr(two, json.dumps({"select": ["bin/ls"], "filter_member_lists": flt("bin/ls")}))
            self.run_import(src, dest, mapfile, one)
            with open(os.path.join(dest, "build/world_members.bzl")) as f:
                self.assertEqual(f.read(), 'WORLD_MEMBERS = [\n    "//pkgs/core/echo:echo",\n]\n')
            self.run_import(src, dest, mapfile, two)
            with open(os.path.join(dest, "build/world_members.bzl")) as f:
                self.assertEqual(f.read(), 'WORLD_MEMBERS = [\n    "//pkgs/core/echo:echo",\n    "//pkgs/core/ls:ls",\n]\n')

    def test_label_cut_by_a_format_directive_keeps_its_slash(self):
        rw = mi.Rewriter(mi.PathMap(MAP), SRC, "/nonexistent", [], None)
        self.assertEqual(rw.text('x = ["//bin/%s/include:h" % a]', "a/BUILD.bazel"), 'x = ["//pkgs/core/%s/include:h" % a]')

    def test_netbsd_dir_value_is_not_rewritten(self):
        with tempfile.TemporaryDirectory() as t:
            write(t, "bin/gen/x")
            rw = mi.Rewriter(mi.PathMap(MAP), SRC, t, ["bin", "lib"], None)
            self.assertEqual(rw.text('t = atf_tests("x", netbsd_dir = "bin/gen")', "a/BUILD.bazel"), 't = atf_tests("x", netbsd_dir = "bin/gen")')
            self.assertEqual(rw.text('t = f("bin/gen")', "a/BUILD.bazel"), 't = f("pkgs/core/gen")')
            self.assertEqual(rw.text('t = [_N + "bin/gen/x.c"]', "a/BUILD.bazel"), 't = [_N + "bin/gen/x.c"]')
            self.assertEqual(rw.text('c = "$(location " + _N + "bin/gen/x) $(location //bin/echo:e)"', "a/BUILD.bazel"), 'c = "$(location " + _N + "bin/gen/x) $(location //pkgs/core/echo:e)"')

    def test_include_that_climbs_to_a_moved_file_is_rewritten(self):
        with tempfile.TemporaryDirectory() as t:
            write(t, "bin/a/x.c", '#include "../../lib/libm/m.h"\n#include "../b/y.h"\n')
            write(t, "lib/libm/m.h")
            write(t, "bin/b/y.h")
            rw = mi.Rewriter(mi.PathMap(MAP), SRC, t, ["bin", "lib"], None)
            out = mi.rewrite_includes(open(os.path.join(t, "bin/a/x.c"), "rb").read(), "bin/a/x.c", "pkgs/core/a/x.c", mi.PathMap(MAP), SRC, t, rw)
            self.assertEqual(out, b'#include "../../libs/libm/m.h"\n#include "../b/y.h"\n')

    def test_flag_naming_a_top_directory_alone_is_mapped(self):
        with tempfile.TemporaryDirectory() as t:
            write(t, "bin/gen/x")
            rw = mi.Rewriter(mi.PathMap(MAP), SRC, t, ["bin", "lib"], None)
            self.assertEqual(rw.text('c = ["-Ibin", "-I", "-Ibin/gen", "-Ibinx"]', "a/BUILD.bazel"), 'c = ["-Ipkgs/core", "-I", "-Ipkgs/core/gen", "-Ibinx"]')

    def test_climbing_package_relative_path_is_rewritten(self):
        with tempfile.TemporaryDirectory() as t:
            write(t, "bin/a/BUILD.bazel")
            write(t, "lib/libm/m.h")
            rw = mi.Rewriter(mi.PathMap(MAP), SRC, t, ["bin", "lib"], None)
            out = rw.text('x = cc_library(includes = [".", "../../lib/libm"])', "bin/a/BUILD.bazel", "pkgs/core/a/BUILD.bazel")
            self.assertEqual(out, 'x = cc_library(includes = [".", "../../libs/libm"])')
    def test_component_lists_keep_only_imported_entries(self):
        m = json.loads(json.dumps(MAP))
        m["prefix_rules"].append({"from_repo": SRC, "from_prefix": "nix/", "to_prefix": "build/nix/world/"})
        pm = mi.PathMap(m)
        text = (
            'COMPONENTS = [\n    # echo\n    {\n        "dir": "bin/echo",\n        "files": {\n            "//bin/echo:echo": "bin:555",\n        },\n'
            '        "man": [\n            "//bin/echo:echo.1",\n        ],\n    },\n'
            '    {\n        "dir": "bin/ls",\n        "files": {"//bin/ls:ls": "bin:555"},\n    },\n'
            '    # boot\n    {\n        "dir": "stand/x",\n        "files": {"//stand/x:x": "boot:555"},\n    },\n]\n'
        )
        rw = mi.Rewriter(pm, SRC, "/nonexistent", [], {"bin/echo"})
        out, kept, dropped = mi.filter_component_text(text, pm, SRC, {"bin/echo"}, rw, "nix/comp_bin.bzl")
        self.assertEqual(kept, 1)
        self.assertEqual(dropped, {"not-yet-imported": 1, "excluded": 1})
        self.assertIn('"//pkgs/core/echo:echo": "bin:555"', out)
        self.assertIn('"//pkgs/core/echo:echo.1"', out)
        self.assertIn('"dir": "bin/echo"', out)  # the identity of the component does not move with the layout
        out2, _, _ = mi.filter_component_text(text, pm, SRC, {"bin/echo"}, rw, "nix/comp_bin.bzl", lambda l: l.replace("//pkgs/core/", "//pkgs/sysutils/"))
        self.assertIn('"//pkgs/sysutils/echo:echo": "bin:555"', out2)
        self.assertIn("# echo", out)
        self.assertNotIn("# boot", out)
        self.assertNotIn("bin/ls", out)
        self.assertTrue(out.startswith("COMPONENTS = [") and out.endswith("]\n"))

    def test_strip_include_prefix_root_path_is_mapped(self):
        with tempfile.TemporaryDirectory() as t:
            write(t, "bin/gen/x")
            rw = mi.Rewriter(mi.PathMap(MAP), SRC, t, ["bin", "lib"], None)
            self.assertEqual(rw.text('cc_library(strip_include_prefix = "/bin")', "a/BUILD.bazel"), 'cc_library(strip_include_prefix = "/pkgs/core")')

    def test_damaged_provenance_table_stops_the_import(self):
        with tempfile.TemporaryDirectory() as t:
            write(t, "build/fetch/provenance/%s/other.tsv" % SRC, "")
            with self.assertRaises(mi.MapError):
                mi.check_provenance(t)
            write(t, "build/fetch/provenance/%s/other.tsv" % SRC, "# source repo x commit y slice other\n")
            mi.check_provenance(t)

    def test_hand_written_file_is_not_overwritten(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            self.make_src(src)
            write(dest, "pkgs/core/echo/echo.c", "hand written\n")
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            sl = os.path.join(t, "echo.json")
            wr(sl, json.dumps({"select": ["bin/echo"]}))
            rc = mi.main(["import", "--repo", SRC, "--source", src, "--commit", "a" * 40, "--slice", sl, "--dest", dest, "--path-map", mapfile])
            self.assertEqual(rc, 2)
            with open(os.path.join(dest, "pkgs/core/echo/echo.c")) as f:
                self.assertEqual(f.read(), "hand written\n")

    def test_collision_with_another_slice_is_fatal(self):
        with tempfile.TemporaryDirectory() as t:
            src, dest = os.path.join(t, "src"), os.path.join(t, "mono")
            write(src, "bin/a/x", "1")
            write(src, "usr.bin/a/x", "2")
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            for name, sel in (("one", "bin"), ("two", "usr.bin")):
                sl = os.path.join(t, name + ".json")
                wr(sl, json.dumps({"select": [sel]}))
                rc = mi.main(["import", "--repo", SRC, "--source", src, "--commit", "a" * 40, "--slice", sl, "--dest", dest, "--path-map", mapfile])
            self.assertEqual(rc, 2)

    def test_collision_is_fatal(self):
        with tempfile.TemporaryDirectory() as t:
            src = os.path.join(t, "src")
            write(src, "bin/a/x", "1")
            write(src, "usr.bin/a/x", "2")
            m = json.loads(json.dumps(MAP))
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(m))
            sl = os.path.join(t, "s.json")
            wr(sl, json.dumps({"select": ["bin", "usr.bin"]}))
            rc = mi.main(["import", "--repo", SRC, "--source", src, "--commit", "a" * 40, "--slice", sl, "--dest", os.path.join(t, "d"), "--path-map", mapfile])
            self.assertEqual(rc, 2)


class StagecmpTest(unittest.TestCase):
    def test_equal_modulo_map(self):
        with tempfile.TemporaryDirectory() as t:
            mapfile = os.path.join(t, "map.json")
            wr(mapfile, json.dumps(MAP))
            b, a = os.path.join(t, "b"), os.path.join(t, "a")
            wr(b, "h1\tworld/usr/src/amd64.amd64/bin/echo/echo\n")
            wr(a, "h1\tworld/usr/src/amd64.amd64/pkgs/core/echo/echo\n")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(mi.main(["stagecmp", "--map", mapfile, "--repo", SRC, b, a]), 0)
                wr(a, "h1\tworld/usr/src/amd64.amd64/pkgs/core/echo/echo\nh2\tworld/usr/src/amd64.amd64/pkgs/core/extra/x\n")
                self.assertEqual(mi.main(["stagecmp", "--map", mapfile, "--repo", SRC, b, a]), 1)

    def test_kernel_stage_layout_is_not_a_package(self):
        # sys/GENERIC (kernel) and sys/GENERIC/modules/usr/src/<package> (modules) are where make stages them in both trees
        with tempfile.TemporaryDirectory() as t:
            mapfile = os.path.join(t, "map.json")
            m = dict(MAP)
            m["prefix_rules"] = MAP["prefix_rules"] + [{"from_repo": SRC, "from_prefix": "sys/modules/", "to_prefix": "drivers/native/"}]
            wr(mapfile, json.dumps(m))
            b, a = os.path.join(t, "b"), os.path.join(t, "a")
            wr(b, "h1\tw/usr/src/amd64.amd64/sys/GENERIC/kernel\nh2\tw/usr/src/amd64.amd64/sys/GENERIC/modules/usr/src/sys/modules/aac/aac.ko\n")
            wr(a, "h1\tw/usr/src/amd64.amd64/sys/GENERIC/kernel\nh2\tw/usr/src/amd64.amd64/sys/GENERIC/modules/usr/src/drivers/native/aac/aac.ko\n")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(mi.main(["stagecmp", "--map", mapfile, "--repo", SRC, "--require-same-content", b, a]), 0)
                wr(a, "h1\tw/usr/src/amd64.amd64/sys/GENERIC/kernel\nh3\tw/usr/src/amd64.amd64/sys/GENERIC/modules/usr/src/drivers/native/aac/aac.ko\n")
                self.assertEqual(mi.main(["stagecmp", "--map", mapfile, "--repo", SRC, "--require-same-content", b, a]), 1)


if __name__ == "__main__":
    unittest.main()
