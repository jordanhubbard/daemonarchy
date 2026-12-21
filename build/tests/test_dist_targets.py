#!/usr/bin/env python3
"""Tests of build/closure/check_targets.py: default manifest entries need a target; tcp_wrappers is not part of 1.7 (DIST-002)."""
import json
import os
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(HERE, "..", "closure"))
import check_targets as ct  # noqa: E402
import manifest as mf  # noqa: E402


def write(root, rel, text):
    p = os.path.join(root, rel)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8") as f:
        f.write(text)


def manifest(name, roots, optional=(), includes=(), components=()):
    m = {"format": "daemonarchy-manifest/1", "name": name, "version": "1.7.0", "title": name, "arches": ["amd64", "aarch64"],
         "includes": list(includes), "roots": [dict(r, default=True) for r in roots],
         "optional": [dict(r, default=False) for r in optional], "components": list(components)}
    return json.dumps(m)


class Tree(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.TemporaryDirectory()
        self.addCleanup(self.d.cleanup)
        self.r = r = self.d.name
        write(r, "pkgs/textproc/jq/BUILD.bazel", "# jq\n")
        write(r, "build/ports/ports_index.json", json.dumps({"textproc/jq": {"pkg": "pkgs/textproc/jq"}, "devel/later": {"pkg": "pkgs/devel/later"}}))
        write(r, "build/fetch/freebsd-path-map.json", json.dumps({"exclude": [], "prefix_rules": []}))
        write(r, "docs/roadmap/monorepo-world-member-classification.tsv",
              "label\tlist\ttarget\tstratum\tdisposition\tport_or_note\tupstream_in_tree\tnote\n")
        write(r, "build/fetch/provenance/daemonarchy-src/a.tsv", "# x\n")
        write(r, "build/world_members.bzl", 'WORLD_MEMBERS = [\n    "//pkgs/core/cat:cat",\n]\n')
        self.base = [{"ref": "world:members"}, {"ref": "port:textproc/jq"}]
        self.put(self.base)

    def put(self, base_roots, optional=(), components=(), desktop_roots=()):
        write(self.r, "profiles/base.manifest.json", manifest("base", base_roots, optional, components=components))
        write(self.r, "profiles/desktop.manifest.json", manifest("desktop", list(desktop_roots), includes=["base"]))

    def pending(self, *refs):
        write(self.r, "build/closure/pending-targets.txt", "".join("%s\tnot converted yet\n" % x for x in refs))

    def run_check(self):
        return ct.check(self.r, os.path.join(self.r, "profiles"), os.path.join(self.r, "build/closure/pending-targets.txt"))[0]

    def test_all_default_entries_have_targets(self):
        self.pending()
        self.assertEqual(self.run_check(), [])

    def test_default_entry_without_target_fails(self):
        self.put(self.base + [{"ref": "port:devel/later"}])
        self.pending()
        probs = self.run_check()
        self.assertEqual(len(probs), 1)
        self.assertIn("port:devel/later", probs[0])
        self.assertIn("has no target", probs[0])

    def test_unknown_port_and_missing_bazel_target_fail(self):
        self.put(self.base + [{"ref": "port:devel/nowhere"}, {"ref": "bazel://pkgs/textproc/jq:nope"}])
        self.pending()
        self.assertEqual(len(self.run_check()), 2)

    def test_pending_list_covers_a_gap_and_must_shrink(self):
        self.put(self.base + [{"ref": "port:devel/later"}])
        self.pending("port:devel/later")
        self.assertEqual(self.run_check(), [])
        write(self.r, "pkgs/devel/later/BUILD.bazel", "# now there\n")
        probs = self.run_check()
        self.assertEqual(len(probs), 1)
        self.assertIn("now has a target", probs[0])

    def test_stale_pending_entry_fails(self):
        self.pending("port:x11/gone")
        self.assertIn("not a default entry", self.run_check()[0])

    def test_optional_entries_need_no_target(self):
        self.put(self.base, optional=[{"ref": "port:devel/nowhere"}])
        self.pending()
        self.assertEqual(self.run_check(), [])

    def test_default_component_is_checked_non_default_is_not(self):
        comps = [{"id": "hw", "title": "hw", "default": True, "when": "hardware:x", "roots": [{"ref": "port:devel/nowhere"}]},
                 {"id": "lab", "title": "lab", "default": False, "roots": [{"ref": "port:devel/nowhere2"}]}]
        self.put(self.base, components=comps)
        self.pending()
        probs = self.run_check()
        self.assertEqual(len(probs), 1)
        self.assertIn("port:devel/nowhere", probs[0])

    def test_world_members_needs_members(self):
        write(self.r, "build/world_members.bzl", "WORLD_MEMBERS = []\n")
        self.pending()
        self.assertIn("world:members", self.run_check()[0])

    def test_tcp_wrappers_in_manifest_fails(self):
        for ref in ("port:security/tcp_wrappers", "port:net/libwrap", "bazel://pkgs/net/tcpd:tcpd"):
            self.put(self.base, optional=[{"ref": ref}])
            self.pending()
            self.assertTrue(any("tcp_wrappers" in p for p in self.run_check()), ref)

    def test_mta_and_share_mk_are_never_default(self):
        for ref in ("port:mail/postfix", "bazel://pkgs/mail/dma/dmagent:dma", "bazel://pkgs/mail/mailwrapper:mailwrapper",
                    "bazel://pkgs/core/share/mk:mk"):
            self.put(self.base + [{"ref": ref}])
            self.pending()
            self.assertTrue(any("local MTA or share/mk" in p for p in self.run_check()), ref)
        self.put(self.base, optional=[{"ref": "bazel://pkgs/mail/dma/dmagent:dma"}])
        self.assertEqual(self.run_check(), [])

    def test_mta_in_world_must_be_listed(self):
        write(self.r, "build/world_members.bzl", 'W = [\n    "//pkgs/core/cat:cat",\n    "//pkgs/mail/dma/dmagent:dma",\n]\n')
        self.pending()
        self.assertIn("local MTA in the default set", self.run_check()[0])
        write(self.r, "build/closure/pending-targets.txt", "world-member://pkgs/mail/dma/dmagent:dma\tbuilt into world\n")
        self.assertEqual(self.run_check(), [])
        write(self.r, "build/world_members.bzl", 'W = [\n    "//pkgs/core/cat:cat",\n]\n')
        self.assertIn("not a default entry", self.run_check()[0])

    def test_hosts_allow_in_default_config_fails(self):
        self.pending()
        write(self.r, "overlay-1.7/etc/hosts.allow", "ALL : ALL\n")
        self.assertTrue(any("tcp_wrappers" in p for p in self.run_check()))

    def test_default_config_must_not_start_an_mta_or_use_libwrap(self):
        self.pending()
        write(self.r, "pkgs/sysutils/rc/rc.conf", 'sendmail_enable="NONE"\nsendmail_submit_enable="NO"\ninetd_flags="-C 60"\n')
        write(self.r, "pkgs/sysutils/periodic/periodic.conf", 'daily_output="/var/log/daily.log"\ndaily_queuerun_enable="NO"\n')
        self.assertEqual(self.run_check(), [])
        write(self.r, "pkgs/sysutils/rc/rc.conf", 'sendmail_msp_queue_enable="YES"\ninetd_flags="-wW -C 60"\n')
        write(self.r, "pkgs/sysutils/periodic/periodic.conf", 'daily_output="root"\ndaily_status_mailq_enable="YES"\n')
        self.assertEqual(len(self.run_check()), 4)

    def test_kerberos_and_python_are_never_default(self):
        self.pending()
        write(self.r, "build/world_members.bzl", 'W = [\n    "//pkgs/core/cat:cat",\n    "//pkgs/security/krb5/lib/krb5:libkrb5.so.122",\n]\n')
        self.assertTrue(any("Kerberos" in p for p in self.run_check()))
        write(self.r, "build/world_members.bzl", 'W = [\n    "//pkgs/core/cat:cat",\n]\n')
        write(self.r, "pkgs/sysutils/rc/rc.conf", 'kdc_enable="YES"\n')
        self.assertTrue(any("Kerberos" in p for p in self.run_check()))
        write(self.r, "pkgs/sysutils/rc/rc.conf", 'kdc_enable="NO"\n')
        self.put(self.base + [{"ref": "port:lang/python3"}])
        self.assertTrue(any("Python" in p for p in self.run_check()))

    def test_default_accounts_and_mtree_have_no_mta(self):
        self.pending()
        write(self.r, "pkgs/core/etc/master.passwd", "root:*:0:0::0:0:Charlie &:/root:/bin/sh\n")
        write(self.r, "pkgs/core/etc/mtree/BSD.root.dist", "    etc\n        dma             tags=package=dma\n")
        self.assertEqual(len(self.run_check()), 1)
        write(self.r, "pkgs/core/etc/mtree/BSD.root.dist", "    etc\n")
        write(self.r, "pkgs/core/etc/group", "smmsp:*:25:\n")
        self.assertEqual(len(self.run_check()), 1)

    def test_desktop_python_needs_an_allowlist(self):
        self.pending()
        self.put(self.base, desktop_roots=[{"ref": "port:lang/python3"}])
        self.assertTrue(any("allowlist is empty" in p for p in self.run_check()))
        write(self.r, "build/closure/python-allowlist.txt", "port:textproc/jq\tneeds it\n")
        self.assertTrue(any("not in the base" not in p and "base set" in p for p in self.run_check()))  # jq is a base entry
        write(self.r, "build/closure/python-allowlist.txt", "port:devel/later\tdesktop only\n")
        self.put(self.base, desktop_roots=[{"ref": "port:lang/python3"}, {"ref": "port:devel/later"}])
        self.assertFalse(any("Python" in p for p in self.run_check()))


class Schema(unittest.TestCase):
    def test_default_flag_must_match_the_list(self):
        m = json.loads(manifest("x", [{"ref": "port:a/b"}], optional=[{"ref": "port:c/d"}]))
        self.assertEqual(mf.problems_of(m), [])
        m["roots"][0]["default"] = False
        self.assertTrue(any("holds default entries" in p for p in mf.problems_of(m)))
        m["roots"][0]["default"] = True
        m["optional"][0]["default"] = True
        self.assertTrue(any("holds optional entries" in p for p in mf.problems_of(m)))

    def test_ref_in_both_lists_is_an_error(self):
        m = json.loads(manifest("x", [{"ref": "port:a/b"}], optional=[{"ref": "port:a/b"}]))
        self.assertTrue(any("both a default root and optional" in p for p in mf.problems_of(m)))

    def test_resolve_keeps_optional_apart_from_roots(self):
        with tempfile.TemporaryDirectory() as d:
            write(d, "base.manifest.json", manifest("base", [{"ref": "port:a/b"}], optional=[{"ref": "port:c/d", "note": "later"}]))
            write(d, "desk.manifest.json", manifest("desk", [{"ref": "port:e/f"}], includes=["base"]))
            res = mf.resolve(mf.Finder([d]), "desk", "amd64")
            self.assertEqual([r["ref"] for r in res["roots"]], ["port:a/b", "port:e/f"])
            self.assertEqual([o["ref"] for o in res["optional"]], ["port:c/d"])


class Shipped(unittest.TestCase):
    """The shipped base and desktop manifests mark every entry, and (on a full checkout) every default entry has a target."""

    def test_every_entry_is_marked(self):
        for name in ("base", "desktop"):
            m = mf.load(os.path.join(ROOT, "profiles", name + ".manifest.json"))
            for r in m["roots"]:
                self.assertIs(r.get("default"), True, "%s root %s is not marked default" % (name, r["ref"]))
            for r in m.get("optional", []):
                self.assertIs(r.get("default"), False, "%s optional %s is not marked default false" % (name, r["ref"]))

    def test_default_entries_have_targets(self):
        need = [os.path.join(ROOT, p) for p in ("build/ports/ports_index.json", "build/world_members.bzl", "pkgs/core", "build/closure/pending-targets.txt")]
        if not all(os.path.exists(p) for p in need):
            self.skipTest("not run from a full checkout")
        problems, _ = ct.check(ROOT, os.path.join(ROOT, "profiles"), os.path.join(ROOT, "build/closure/pending-targets.txt"))
        self.assertEqual(problems, [])


if __name__ == "__main__":
    unittest.main()
