#!/usr/bin/env python3
"""Tests for the monorepo source tree in the installer (INSTALL-001): the dataset and plan of a new install, the compatibility view generated
from the taxonomy map, and the migration of an installed machine from the old /usr/src and /usr/ports (never destroys).

Run: python3 tests/installer-source.py   (also registered as //tests:installer_source_py)."""
import contextlib
import copy
import dataclasses
import importlib.util
import io
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).absolute().parents[1]
sys.path.insert(0, str(ROOT / "pkgs" / "sysutils" / "daemonarchy-install"))


def load(name, *parts):
    spec = importlib.util.spec_from_file_location(name, ROOT.joinpath(*parts))
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


applytest = load("installer_apply_tests", "tests", "installer-apply.py")
from daemonarchy_install import (apply as ap, catalog, cli, config as cfg, frontend, layout, migrate, model, plan as planner,  # noqa: E402
                                 render, source)

GIB = model.GIB
TRUSTED = applytest.keytext("rel-1")
HEAD = "current\tnew\tcategory\tkind\torigin\trationale\n"


def row(new, kind, origin, current="x"):
    return "%s\t%s\t%s\t%s\t%s\t\n" % (current, new, new.split("/")[1] if new else "", kind, origin)


MAP = HEAD + "".join([
    row("pkgs/sysutils/apply", "base", "src:usr.bin/apply"),
    row("pkgs/kernel/core", "base", "src:sys"),
    row("pkgs/kernel/linuxabi", "base", "src:sys/compat/linux"),          # below sys: no link
    row("pkgs/security/opendoas", "port", "security/opendoas"),
    row("pkgs/www/chromium", "port", "www/chromium"),
    row("", "port", "devel/rubygem-x"),                                  # no destination
    row("pkgs/dev/x", "port-pending", "devel/x"),                          # not installed
    row("pkgs/evil/x", "port", "../etc/passwd"),                           # unsafe origin
    row("../evil", "port", "devel/y"),                                     # unsafe destination
    row("pkgs/security/opendoas2", "port", "security/opendoas"),           # conflicting duplicate
    row("pkgs/www/chromium", "port", "www/chromium"),                      # identical duplicate
    row("usr.sbin/same", "base", "src:usr.sbin/same"),                     # already at its old path: nothing to link
])


class CompatTests(unittest.TestCase):
    def test_links_from_the_map(self):
        links, skipped = source.compat_links(source.parse_map(MAP))
        d = dict(links)
        self.assertEqual(d["/usr/ports/security/opendoas"], "/usr/src/pkgs/security/opendoas")
        self.assertEqual(d["/usr/ports/www/chromium"], "/usr/src/pkgs/www/chromium")
        self.assertEqual(d["/usr/src/usr.bin/apply"], "/usr/src/pkgs/sysutils/apply")
        self.assertEqual(d["/usr/src/sys"], "/usr/src/pkgs/kernel/core")
        self.assertNotIn("/usr/src/sys/compat/linux", d)              # would resolve into the tree
        self.assertEqual(len(links), 4)
        for why in ("already at the old path", "below another link", "no destination", "kind port-pending", "unsafe origin", "unsafe destination", "conflict", "duplicate"):
            self.assertIn(why, skipped, why)

    def test_bad_maps(self):
        for text in ("", "a\tb\n1\t2\n"):
            with self.assertRaises(source.MapError):
                source.parse_map(text)

    def test_the_repositorys_own_map(self):
        rows = source.parse_map((ROOT / "build" / "fetch" / "taxonomy-map.tsv").read_text())
        links, skipped = source.compat_links(rows)
        self.assertGreater(len(links), 500)
        self.assertTrue(any(l.startswith("/usr/ports/") for l, _t in links))
        self.assertTrue(all(t.startswith("/usr/src/") and ".." not in t for _l, t in links))
        paths = [l for l, _t in links]
        self.assertFalse(any(b.startswith(a + "/") for a in paths for b in paths[:0]))            # sorted, checked below
        s = set(paths)
        for l in paths:
            parent = l.rsplit("/", 1)[0]
            while parent.count("/") > 2:
                self.assertNotIn(parent, s, l)
                parent = parent.rsplit("/", 1)[0]


def have_git():
    return shutil.which("git") is not None


def git(cwd, *args):
    r = subprocess.run(["git", "-C", cwd] + list(args), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                       env=dict(os.environ, GIT_CONFIG_GLOBAL="/dev/null", GIT_CONFIG_SYSTEM="/dev/null", GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@e",
                                GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@e"))
    assert r.returncode == 0, r.stdout
    return r.stdout


class LinkTests(unittest.TestCase):
    """The old-path links inside /usr/src: conflicts, the git exclude block, regeneration."""

    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="installer-source-")
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.src = self.tmp + "/usr/src"
        os.makedirs(self.src)
        self.rows = source.parse_map(MAP)

    def put(self, rel, data="x\n"):
        p = self.src + "/" + rel
        os.makedirs(os.path.dirname(p), exist_ok=True)
        applytest.write(p, data)

    def test_links_inside_the_tree_and_ports_outside_without_git(self):
        rep = source.regenerate(self.tmp, self.rows)
        self.assertEqual(len(rep["made"]), 4)
        self.assertFalse(rep["exclude"])                                       # no .git: nothing to exclude
        self.assertEqual(os.readlink(self.src + "/usr.bin/apply"), "/usr/src/pkgs/sysutils/apply")
        self.assertEqual(os.readlink(self.src + "/sys"), "/usr/src/pkgs/kernel/core")
        self.assertEqual(os.readlink(self.tmp + "/usr/ports/www/chromium"), "/usr/src/pkgs/www/chromium")
        self.assertFalse(os.path.exists(self.tmp + "/usr/compat"))
        rec = json.loads(applytest.read(self.tmp + "/" + source.RECORD))
        self.assertEqual(len(rec["links"]), 4)

    def test_existing_paths_are_conflicts_never_replaced(self):
        self.put("usr.bin/apply/Makefile", "real\n")                           # a directory is in the way
        self.put("sys", "a file\n")                                           # a file is in the way
        os.symlink("/elsewhere", self.src + "/foreign") if False else None
        rep = source.regenerate(self.tmp, self.rows)
        why = {c["link"]: c["why"] for c in rep["conflicts"]}
        self.assertEqual(why["/usr/src/usr.bin/apply"], "exists")
        self.assertEqual(why["/usr/src/sys"], "exists")
        self.assertEqual(applytest.read(self.src + "/sys"), "a file\n")
        self.assertEqual(applytest.read(self.src + "/usr.bin/apply/Makefile"), "real\n")
        self.assertEqual(len(rep["made"]), 2)                                  # the two ports links

    def test_a_file_where_a_directory_is_needed(self):
        self.put("usr.bin", "a file\n")
        rep = source.regenerate(self.tmp, self.rows)
        self.assertEqual({c["link"]: c["why"] for c in rep["conflicts"]}["/usr/src/usr.bin/apply"], "usr.bin is not a directory")
        self.assertEqual(applytest.read(self.src + "/usr.bin"), "a file\n")

    def test_dry_run_changes_nothing(self):
        rep = source.regenerate(self.tmp, self.rows, dry_run=True)
        self.assertEqual(len(rep["made"]), 4)
        self.assertEqual(os.listdir(self.src), [])
        self.assertFalse(os.path.exists(self.tmp + "/usr/ports"))

    @unittest.skipUnless(have_git(), "git is not installed")
    def test_git_status_stays_clean_and_tracked_paths_are_never_touched(self):
        self.put("README", "r\n")
        self.put("usr.bin/ls/ls.c", "tracked\n")
        self.put("sys", "tracked file named sys\n")
        self.put("usr.bin/apply", "tracked file at a link path\n")
        git(self.src, "init", "-q")
        git(self.src, "add", "-A")
        git(self.src, "commit", "-q", "-m", "x")
        os.unlink(self.src + "/usr.bin/apply")                                   # tracked, but deleted from the work tree: still a conflict
        git(self.src, "checkout", "-q", "--", ".") if False else None
        applytest.write(self.src + "/.git/info/exclude", applytest.read(self.src + "/.git/info/exclude") + "my-own-pattern\n")
        rep = source.regenerate(self.tmp, self.rows)
        why = {c["link"]: c["why"] for c in rep["conflicts"]}
        self.assertEqual(why["/usr/src/sys"], "tracked by git")
        self.assertEqual(why["/usr/src/usr.bin/apply"], "tracked by git")
        self.assertEqual(len(rep["made"]), 2)                                  # ports only: both src links conflict
        self.assertEqual(applytest.read(self.src + "/sys"), "tracked file named sys\n")

    @unittest.skipUnless(have_git(), "git is not installed")
    def test_exclude_block_keeps_git_status_clean_and_survives_regeneration(self):
        self.put("README", "r\n")
        git(self.src, "init", "-q")
        git(self.src, "add", "-A")
        git(self.src, "commit", "-q", "-m", "x")
        ex = self.src + "/.git/info/exclude"
        applytest.write(ex, applytest.read(ex) + "my-own-pattern\n")
        rep = source.regenerate(self.tmp, self.rows)
        self.assertTrue(rep["exclude"])
        self.assertEqual(git(self.src, "status", "--porcelain", "--untracked-files=all"), "")
        text = applytest.read(ex)
        self.assertIn("my-own-pattern", text)
        self.assertIn("/usr.bin/apply\n", text)
        self.assertIn("/sys\n", text)
        self.assertNotIn("opendoas", text)                                     # ports links are outside the tree
        self.assertEqual(git(self.src, "ls-files"), "README\n")                 # the index and tracked files are untouched
        # the map changes: one link goes, one appears; the old one is removed, the exclude block follows, status stays clean
        rows = source.parse_map(MAP.replace("src:usr.bin/apply", "src:usr.bin/apply2"))
        rep = source.regenerate(self.tmp, rows)
        self.assertFalse(os.path.lexists(self.src + "/usr.bin/apply"))
        self.assertTrue(os.path.islink(self.src + "/usr.bin/apply2"))
        text = applytest.read(ex)
        self.assertIn("/usr.bin/apply2\n", text)
        self.assertNotIn("/usr.bin/apply\n", text)
        self.assertEqual(text.count("BEGIN daemonarchy"), 1)
        self.assertEqual(text.count("my-own-pattern"), 1)
        self.assertEqual(git(self.src, "status", "--porcelain", "--untracked-files=all"), "")
        source.regenerate(self.tmp, rows)                                      # again: identical
        self.assertEqual(git(self.src, "status", "--porcelain", "--untracked-files=all"), "")

    def test_regeneration_removes_only_links_it_made(self):
        source.regenerate(self.tmp, self.rows)
        os.unlink(self.src + "/usr.bin/apply")
        self.put("usr.bin/apply/mine.c", "my work now lives here\n")              # the user replaced our link by a real directory
        rows = source.parse_map(MAP.replace("src:usr.bin/apply", "src:usr.bin/apply2"))
        rep = source.regenerate(self.tmp, rows)
        self.assertEqual(applytest.read(self.src + "/usr.bin/apply/mine.c"), "my work now lives here\n")
        self.assertTrue(os.path.islink(self.src + "/usr.bin/apply2"))
        self.assertEqual(rep["conflicts"], [])

    def test_special_characters_are_escaped_in_the_exclude(self):
        self.assertEqual(source._glob_escape("a[1]*?"), "a\\[1]\\*\\?")
        self.assertEqual(source._glob_escape("x"), "x")

    def test_cli_verb_dry_run_and_real(self):
        self.put("build/fetch/taxonomy-map.tsv", MAP)
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(cli.main(["compat-links", "--root", self.tmp, "--dry-run"]), 0)
        self.assertIn("would make 4 links", out.getvalue())
        self.assertFalse(os.path.lexists(self.src + "/sys"))
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            self.assertEqual(cli.main(["compat-links", "--root", self.tmp]), 0)
        self.assertIn("made 4 links", out.getvalue())
        self.assertTrue(os.path.islink(self.src + "/sys"))
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.assertEqual(cli.main(["compat-links", "--root", self.tmp + "/nowhere"]), 2)


def source_set(tmp, signed_set=True, with_map=True):
    """A signed DIST-001 set that carries a tiny monorepo: dest paths under usr/src."""
    store = os.path.join(tmp, "mono-store")
    os.makedirs(store)
    base = "d" * 32 + "-monorepo-1"
    files = {"usr/src/README": (0o444, b"the monorepo\n")}
    manifest = ["f 0444 0644 usr/src/README"]
    if with_map:
        files["usr/src/build/fetch/taxonomy-map.tsv"] = (0o444, MAP.encode())
        manifest.append("f 0444 0644 usr/src/build/fetch/taxonomy-map.tsv")
    applytest.write_pkg(store, base, manifest, files)
    out, digest = applytest.pack_set(os.path.join(tmp, "srcdist"), store, [base], sign_set=signed_set) if os.makedirs(os.path.join(tmp, "srcdist")) is None else None
    return out, digest


class PlanTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="installer-source-")
        self.addCleanup(shutil.rmtree, self.tmp, True)

    def world(self, **kw):
        return applytest.World(self.tmp)

    def make(self, w, source_cfg, signature="verified"):
        c = dataclasses.replace(w.config, **source_cfg)
        info = None
        if c.source == "set":
            info = model.SetInfo(c.source_set, "monorepo", "1", 1, 1 << 20, "amd64", applytest.ABI, signature)
        profiles = catalog.parse_catalog({"format": catalog.FORMAT, "profiles": [
            {"id": "base", "title": "Base", "arch": "amd64", "set": w.digest, "abi": applytest.ABI, "min_disk_gib": 16}]})
        return planner.build_plan(c, model.Disk("nda0", 32 * GIB), profiles, w.info, "amd64", 8 * GIB, altroot=w.root, source_info=info)

    def test_no_source_no_dataset(self):
        w = self.world()
        p = self.make(w, {})
        self.assertFalse(any("monorepo" in s.id for s in p.steps))
        self.assertEqual(p.summary["source"], "none")
        self.assertEqual([d.name for d in layout.datasets("default")].count("monorepo"), 0)

    def test_dataset_is_created_with_u_and_mounted_in_order(self):
        w = self.world()
        p = self.make(w, {"source": "set", "source_set": "ab" * 32})
        ids = [s.id for s in p.steps]
        create = {s.id: s for s in p.steps}["zfs-monorepo"]
        self.assertEqual(create.argv[:3], ["zfs", "create", "-u"])
        self.assertIn("mountpoint=/usr/src", create.argv)
        self.assertIn("canmount=on", create.argv)
        self.assertLess(ids.index("mount-root"), ids.index("mount-monorepo"))
        self.assertLess(ids.index("mount-monorepo"), ids.index("fetch-source"))
        self.assertLess(ids.index("fetch-source"), ids.index("unpack-source"))
        self.assertLess(ids.index("unpack-source"), ids.index("layout-source"))
        self.assertLess(ids.index("layout-source"), ids.index("compat-links"))
        self.assertLess(ids.index("compat-links"), ids.index("verify"))
        self.assertFalse(any("ports" in s.id or "usr/ports" in " ".join(s.argv) for s in p.steps), "the ports option is retired")
        self.assertIn("monorepo from set abababababab", p.summary["source"])

    def test_git_option_is_marked_unverified(self):
        w = self.world()
        p = self.make(w, {"source": "git", "source_git": "https://example.invalid/mono.git"})
        step = {s.id: s for s in p.steps}["clone-source"]
        self.assertEqual(step.argv[:4], ["git", "clone", "--depth", "1"])
        self.assertTrue(step.argv[-1].endswith("/usr/src"))
        self.assertTrue(any("NOT signature-checked" in x for x in p.warnings))

    def test_refusals(self):
        w = self.world()
        with self.assertRaisesRegex(planner.PlanError, "no source set was resolved"):
            planner.build_plan(dataclasses.replace(w.config, source="set"), model.Disk("nda0", 32 * GIB), catalog.parse_catalog(
                {"format": catalog.FORMAT, "profiles": [{"id": "base", "title": "B", "arch": "amd64", "set": w.digest, "abi": applytest.ABI}]}),
                w.info, "amd64", 8 * GIB, altroot=w.root)
        with self.assertRaisesRegex(planner.PlanError, "source set's signature was not verified"):
            self.make(w, {"source": "set", "source_set": "ab" * 32}, "unverified")
        with self.assertRaisesRegex(planner.PlanError, "source set's signature was not verified"):
            self.make(w, {"source": "set", "source_set": "ab" * 32}, "unsigned-dev")
        p = self.make(w, {"source": "set", "source_set": "ab" * 32, "allow_unsigned_dev": True}, "unsigned-dev")
        self.assertTrue(any("source set is not signed" in x for x in p.warnings))

    def test_config_fields(self):
        base = {"disk": "nda0", "profile": "base"}
        self.assertEqual(cfg.parse(base).source, "none")
        cfg.parse(dict(base, source="set", source_set="ab" * 32))
        cfg.parse(dict(base, source="git", source_git="https://h/x.git"))
        for bad in (dict(source="tar"), dict(source="git", source_git="http://h/x"), dict(source="git"), dict(source="set", source_git="https://h/x"),
                    dict(source="none", source_set="ab" * 32), dict(source="set", source_set="zz")):
            with self.assertRaises(cfg.ConfigError, msg=str(bad)):
                cfg.parse(dict(base, **bad))

    def test_catalog_source_set(self):
        d = {"format": catalog.FORMAT, "profiles": [{"id": "a", "title": "A", "arch": "amd64", "set": "ab" * 32, "source_set": "cd" * 32}]}
        self.assertEqual(catalog.parse_catalog(d)[0].source_set, "cd" * 32)
        d["profiles"][0]["source_set"] = "x"
        with self.assertRaises(catalog.CatalogError):
            catalog.parse_catalog(d)


class InstallRunTests(applytest.Base):
    """The whole source path on a scratch target: a real signed source set, laid out into /usr/src, the links generated from its map."""

    def run_install(self, signed_set=True, with_map=True):
        w = applytest.World(self.tmp)
        sdist, sdigest = source_set(self.tmp, signed_set, with_map)
        c = dataclasses.replace(w.config, source="set", source_set=sdigest, sources=(w.dist_dir, sdist), allow_unsigned_dev=not signed_set)
        info = model.SetInfo(sdigest, "monorepo", "1.7.0", 1, 1 << 20, "amd64", applytest.ABI, "verified" if signed_set else "unsigned-dev")
        profiles = catalog.parse_catalog({"format": catalog.FORMAT, "profiles": [
            {"id": "base", "title": "Base", "arch": "amd64", "set": w.digest, "abi": applytest.ABI, "min_disk_gib": 16}]})
        w.config = c
        w.plan = planner.build_plan(c, model.Disk("nda0", 32 * GIB), profiles, w.info, "amd64", 8 * GIB, altroot=w.root, source_info=info)
        w.runner().run(w.plan)
        return w

    def test_source_and_links_land_in_the_target(self):
        w = self.run_install()
        self.assertEqual(applytest.read(w.root + "/usr/src/README"), "the monorepo\n")
        self.assertEqual(os.readlink(w.root + "/usr/ports/www/chromium"), "/usr/src/pkgs/www/chromium")
        self.assertEqual(os.readlink(w.root + "/usr/src/usr.bin/apply"), "/usr/src/pkgs/sysutils/apply")
        self.assertTrue(any("compatibility links" in m for m in w.logs))
        zfs_creates = [c for c in w.rec.calls if c[:2] == ["zfs", "create"]]
        self.assertTrue(any(c[-1].endswith("/monorepo") for c in zfs_creates))

    def test_a_source_set_without_a_map_installs_without_links(self):
        w = self.run_install(with_map=False)
        self.assertTrue(os.path.isfile(w.root + "/usr/src/README"))
        self.assertFalse(os.path.exists(w.root + "/usr/ports"))
        self.assertTrue(any("no taxonomy map" in m for m in w.logs))

    def test_an_unsigned_source_set_installs_only_as_a_development_install(self):
        w = self.run_install(signed_set=False)
        self.assertTrue(any("source set is not signed" in x for x in w.plan.warnings))

    def test_a_bad_map_fails_the_step(self):
        w = applytest.World(self.tmp)
        sdist, sdigest = source_set(self.tmp)
        os.makedirs(w.root + "/usr/src/build/fetch")
        applytest.write(w.root + "/usr/src/build/fetch/taxonomy-map.tsv", "not\ta\tmap\n1\t2\t3\n")
        with self.assertRaisesRegex(ap.StepError, "expected columns"):
            ap.h_compat_links(ap.Context(w.config), {"target": w.root, "map": source.MAP_PATH})


# ------------------------------------------------------------------ migration

ZFS_LIST = "zroot\t/zroot\nzroot/ROOT/default\t/\nzroot/usr/src\t/usr/src\nzroot/usr/ports\t/usr/ports\nzroot/home\t/home\n"


class FakeRun:
    prefix = ""                          # the altroot: zfs shows every mountpoint under it

    def __init__(self, zfs=ZFS_LIST, git=None):
        self.zfs, self.git, self.calls = zfs, git or {}, []

    def __call__(self, argv, cwd=None):
        self.calls.append(argv)
        if argv[:2] == ["zfs", "list"]:
            out = []
            for line in self.zfs.splitlines():
                name, mp = line.split("\t")
                if mp.startswith("/") and self.prefix:
                    mp = self.prefix + (mp if mp != "/" else "")
                out.append("%s\t%s" % (name, mp))
            return 0, "\n".join(out) + "\n"
        if argv[0] == "git":
            return self.git.get(argv[2], (128, ""))
        raise AssertionError("unexpected command %r" % argv)


class MigrateBase(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="installer-source-")
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.root = os.path.join(self.tmp, "root")
        FakeRun.prefix = self.root
        self.addCleanup(setattr, FakeRun, "prefix", "")
        for rel, files in (("usr/src", {"Makefile": "all:\n", ".git/HEAD": "ref\n", "sys/x.c": "int x;\n"}),
                           ("usr/ports", {"INDEX": "i\n", "www/chromium/Makefile": "m\n"})):
            for f, data in files.items():
                p = os.path.join(self.root, rel, f)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                applytest.write(p, data)

    def tree(self, sv, kind):
        return [t for t in sv.trees if t.kind == kind][0]


class SurveyTests(MigrateBase):
    def test_git_tree_reports_modified_and_untracked(self):
        run = FakeRun(git={self.root + "/usr/src": (0, " M sys/x.c\n?? notes.txt\nA  new.c\n")})
        sv = migrate.survey(self.root, "zroot", run=run)
        src, ports = self.tree(sv, "src"), self.tree(sv, "ports")
        self.assertEqual((sv.pool, src.dataset, src.method), ("zroot", "zroot/usr/src", "git status"))
        self.assertEqual((src.modified, src.untracked), (["sys/x.c", "new.c"], ["notes.txt"]))
        self.assertTrue(src.dirty())
        self.assertEqual((ports.dataset, ports.method), ("zroot/usr/ports", "checksum scan"))      # no .git: no pristine source
        self.assertEqual(ports.files, 2)
        self.assertEqual(len(ports.digest), 64)
        self.assertIn("possibly modified", ports.note)
        text = migrate.report_text(sv)
        self.assertIn("2 modified, 1 untracked", text)
        self.assertIn("modified sys/x.c", text)
        self.assertIn("untracked notes.txt", text)

    def test_a_failing_git_falls_back_to_a_checksum_scan(self):
        sv = migrate.survey(self.root, "zroot", run=FakeRun())
        src = self.tree(sv, "src")
        self.assertEqual(src.method, "checksum scan")
        self.assertIn("git status failed", src.note)

    def test_the_checksum_changes_with_the_content(self):
        a = migrate.checksum_scan(self.root + "/usr/ports")
        applytest.write(self.root + "/usr/ports/INDEX", "changed\n")
        self.assertNotEqual(a[1], migrate.checksum_scan(self.root + "/usr/ports")[1])

    def test_only_the_named_pools_datasets_are_considered(self):
        other = ZFS_LIST + "backup/usr/src\t/usr/src\nbackup/usr/ports\t/usr/ports\n"
        sv = migrate.survey(self.root, "zroot", FakeRun(zfs=other))
        self.assertEqual((self.tree(sv, "src").dataset, self.tree(sv, "ports").dataset), ("zroot/usr/src", "zroot/usr/ports"))
        sv = migrate.survey(self.root, "newpool", FakeRun(zfs=other))                  # the host's datasets are another pool's: not ours
        self.assertEqual((self.tree(sv, "src").dataset, self.tree(sv, "src").exists), ("", True))

    def test_a_live_system_names_no_pool_only_when_it_is_unambiguous(self):
        self.assertEqual(migrate.survey(self.root, run=FakeRun()).pool, "zroot")          # the pool that holds the (alt)root
        with self.assertRaisesRegex(migrate.MigrateError, "which pool holds the root"):
            migrate.survey(self.root, run=FakeRun(zfs=ZFS_LIST + "other/ROOT\t/\n"))

    def test_plain_directories_need_a_pool(self):
        with self.assertRaisesRegex(migrate.MigrateError, "name it in the configuration"):
            migrate.survey(self.root, run=FakeRun(zfs="zroot\t/zroot\n"))
        sv = migrate.survey(self.root, "zroot", FakeRun(zfs="zroot\t/zroot\n"))
        self.assertEqual(self.tree(sv, "src").dataset, "")

    def test_absent_trees_and_an_existing_premono(self):
        shutil.rmtree(self.root + "/usr/ports")
        sv = migrate.survey(self.root, "zroot", run=FakeRun(zfs=ZFS_LIST.replace("zroot/usr/ports\t/usr/ports", "zroot/usr-ports.pre-mono\t/usr/old/ports")))
        self.assertFalse(self.tree(sv, "ports").exists)
        self.assertTrue(self.tree(sv, "ports").already)
        self.assertIn("not present", migrate.report_text(sv))

    def test_an_altroot_shows_mountpoints_under_it(self):
        sv = migrate.survey(self.root, "", FakeRun())
        self.assertEqual((sv.pool, self.tree(sv, "src").dataset, self.tree(sv, "src").mountpoint), ("zroot", "zroot/usr/src", "/usr/src"))

    def test_not_zfs(self):
        class NoZfs(FakeRun):
            def __call__(self, argv, cwd=None):
                return (1, "") if argv[0] == "zfs" else super().__call__(argv, cwd)
        with self.assertRaisesRegex(migrate.MigrateError, "ZFS"):
            migrate.survey(self.root, "zroot", run=NoZfs())


def mig_config(**kw):
    d = {"pool": "zroot", "source": "set", "source_set": "ab" * 32, "sources": ["/srv/dist"], "trusted_keys": [TRUSTED]}
    d.update(kw)
    return migrate.migrate_config(d)


def info(signature="verified"):
    return model.SetInfo("ab" * 32, "monorepo", "1", 1, 1 << 20, "amd64", "", signature)


class MigratePlanTests(MigrateBase):
    def plan(self, git=None, zfs=ZFS_LIST, config=None, root=None, signature="verified"):
        sv = migrate.survey(self.root, "zroot", run=FakeRun(zfs=zfs, git=git or {self.root + "/usr/src": (0, " M a\n?? b\n")}))
        c = config or mig_config()
        return migrate.build_plan(c, sv, info(signature) if c.source == "set" else None, "amd64", root or self.root), sv

    def test_order_and_nothing_is_destroyed(self):
        p, _sv = self.plan()
        ids = [s.id for s in p.steps]
        for kind in ("src", "ports"):
            self.assertEqual({s.id: s for s in p.steps}["mount-old-" + kind].argv[-1], "zroot/usr-%s.pre-mono" % kind)
            order = [ids.index(i + "-" + kind) for i in ("snapshot", "unmount", "rename", "readonly", "mountpoint", "mount-old")]
            self.assertEqual(order, sorted(order), kind)
        self.assertLess(ids.index("mount-old-ports"), ids.index("create-monorepo"))
        self.assertLess(ids.index("mount-monorepo"), ids.index("fetch-source"))
        self.assertLess(ids.index("compat-links"), ids.index("verify-migration"))
        self.assertEqual(ids[0], "report")
        for s in p.steps:
            self.assertNotIn("destroy", s.argv, s.id)
            self.assertNotIn("rm", s.argv[:1], s.id)
            self.assertNotIn("-f", s.argv, s.id)
        by = {s.id: s for s in p.steps}
        self.assertEqual(by["snapshot-src"].argv, ["zfs", "snapshot", "-r", "zroot/usr/src@pre-mono"])
        self.assertEqual(by["rename-src"].argv, ["zfs", "rename", "-u", "zroot/usr/src", "zroot/usr-src.pre-mono"])
        self.assertEqual(by["rename-ports"].argv, ["zfs", "rename", "-u", "zroot/usr/ports", "zroot/usr-ports.pre-mono"])
        self.assertEqual(by["readonly-src"].argv, ["zfs", "set", "readonly=on", "zroot/usr-src.pre-mono"])
        self.assertEqual(by["mountpoint-src"].argv[-2:], ["mountpoint=/usr/old/src", "zroot/usr-src.pre-mono"])
        self.assertEqual(by["mountpoint-ports"].argv[-2:], ["mountpoint=/usr/old/ports", "zroot/usr-ports.pre-mono"])
        self.assertEqual(by["rename-src"].undo, [["zfs", "rename", "-u", "zroot/usr-src.pre-mono", "zroot/usr/src"]])
        self.assertEqual(by["mountpoint-src"].undo, [["zfs", "set", "mountpoint=/usr/src", "zroot/usr-src.pre-mono"]])
        self.assertEqual(by["create-monorepo"].argv[:3], ["zfs", "create", "-u"])
        self.assertEqual(p.summary["destroys"], 0)
        self.assertEqual(p.summary["kept"], {"src": "zroot/usr-src.pre-mono", "ports": "zroot/usr-ports.pre-mono"})

    def test_modifications_are_warned_about_before_anything_runs(self):
        p, _ = self.plan()
        self.assertTrue(any("/usr/src has 1 modified and 1 untracked" in w and "never destroyed" in w for w in p.warnings))
        self.assertTrue(any("/usr/ports could not be compared" in w for w in p.warnings))

    def test_plain_directories_are_moved_not_deleted(self):
        p, _ = self.plan(zfs="zroot\t/zroot\n")
        by = {s.id: s for s in p.steps}
        self.assertEqual(by["move-src"].argv, ["mv", self.root + "/usr/src", self.root + "/usr/old/src"])
        self.assertEqual(by["move-src"].undo, [["mv", self.root + "/usr/old/src", self.root + "/usr/src"]])
        self.assertFalse(any(s.argv[:2] == ["zfs", "rename"] for s in p.steps))

    def test_refusals(self):
        with self.assertRaisesRegex(migrate.MigrateError, "looks migrated"):
            self.plan(zfs=ZFS_LIST + "zroot/monorepo\t/usr/src\n")
        with self.assertRaisesRegex(migrate.MigrateError, "never overwritten"):
            self.plan(zfs=ZFS_LIST + "zroot/usr-src.pre-mono\t/usr/old/src\n")
        with self.assertRaisesRegex(migrate.MigrateError, "signature was not verified"):
            self.plan(signature="unverified")
        with self.assertRaisesRegex(migrate.MigrateError, "signature was not verified"):
            self.plan(signature="unsigned-dev")
        p, _ = self.plan(config=mig_config(allow_unsigned_dev=True), signature="unsigned-dev")
        self.assertTrue(any("DEVELOPMENT" in w for w in p.warnings))
        with self.assertRaisesRegex(cfg.ConfigError, "needs source set or git"):
            migrate.migrate_config({"pool": "zroot"})
        with self.assertRaisesRegex(cfg.ConfigError, "unknown field"):
            migrate.migrate_config({"pool": "zroot", "source": "git", "source_git": "https://h/x", "disk": "nda0"})

    def test_git_content(self):
        p, _ = self.plan(config=mig_config(source="git", source_set="", source_git="https://example.invalid/m.git"))
        self.assertTrue(any(s.id == "clone-source" and s.argv[-1] == self.root + "/usr/src" for s in p.steps))
        self.assertTrue(any("NOT signature-checked" in w for w in p.warnings))

    def test_nothing_to_migrate_still_creates_the_monorepo(self):
        shutil.rmtree(self.root + "/usr/src")
        shutil.rmtree(self.root + "/usr/ports")
        p, _ = self.plan(zfs="zroot\t/zroot\n")
        self.assertEqual(p.summary["kept"], {})
        self.assertTrue(any(s.id == "create-monorepo" for s in p.steps))


class MigrateRunTests(MigrateBase):
    """Run a migration of plain directories for real in a scratch root, with a real signed source set."""

    def test_directories_are_moved_and_the_monorepo_arrives(self):
        sdist, sdigest = source_set(self.tmp)
        c = mig_config(source_set=sdigest, sources=[sdist])
        sv = migrate.survey(self.root, "zroot", FakeRun(zfs="zroot\t/zroot\n"))
        plan = migrate.build_plan(c, sv, model.SetInfo(sdigest, "monorepo", "1.7.0", 1, 1 << 20, "amd64", applytest.ABI, "verified"), "amd64", self.root)
        calls = []

        def exec_fn(argv, input=None):
            calls.append(list(argv))
            if argv[0] in ("mv", "mkdir"):
                ap.Context._exec(argv)
            elif argv[:2] == ["zfs", "mount"]:
                os.makedirs(self.root + "/usr/src", exist_ok=True)            # what mounting the dataset does
        ctx = ap.Context(c, exec_fn=exec_fn, events=io.StringIO(), log=lambda m: None)
        ap.Runner(ctx).run(plan)
        self.assertEqual(applytest.read(self.root + "/usr/old/src/Makefile"), "all:\n")                     # kept intact
        self.assertEqual(applytest.read(self.root + "/usr/old/ports/www/chromium/Makefile"), "m\n")
        self.assertEqual(applytest.read(self.root + "/usr/src/README"), "the monorepo\n")
        self.assertFalse(os.path.exists(self.root + "/usr/src/Makefile"))
        self.assertEqual(os.readlink(self.root + "/usr/ports/www/chromium"), "/usr/src/pkgs/www/chromium")
        self.assertIn("survey", applytest.read(self.root + "/var/db/daemonarchy/migration/source-report.txt").lower())
        self.assertFalse(any(c[0] == "rm" or "destroy" in c for c in calls))

    def test_a_failure_undoes_the_moves(self):
        sdist, sdigest = source_set(self.tmp)
        c = mig_config(source_set=sdigest, sources=[os.path.join(self.tmp, "nowhere")])
        sv = migrate.survey(self.root, "zroot", FakeRun(zfs="zroot\t/zroot\n"))
        plan = migrate.build_plan(c, sv, model.SetInfo(sdigest, "monorepo", "1.7.0", 1, 1 << 20, "amd64", applytest.ABI, "verified"), "amd64", self.root)

        def exec_fn(argv, input=None):
            if argv[0] in ("mv", "mkdir"):
                ap.Context._exec(argv)
            elif argv[:2] == ["zfs", "mount"]:
                os.makedirs(self.root + "/usr/src", exist_ok=True)
            elif argv[:2] == ["zfs", "unmount"] or argv[:2] == ["zfs", "destroy"]:
                shutil.rmtree(self.root + "/usr/src", ignore_errors=True)        # unmounting the (empty) new dataset
        with self.assertRaises(ap.InstallFailed):
            ap.Runner(ap.Context(c, exec_fn=exec_fn, events=io.StringIO(), log=lambda m: None)).run(plan)
        self.assertEqual(applytest.read(self.root + "/usr/src/Makefile"), "all:\n")                         # put back where it was
        self.assertEqual(applytest.read(self.root + "/usr/ports/INDEX"), "i\n")

    def test_verify_checks_the_kept_trees(self):
        with self.assertRaisesRegex(ap.StepError, "kept tree /usr/old/src is missing"):
            ap.h_verify_migration(ap.Context(), {"target": self.root, "kept": ["/usr/old/src"], "map": source.MAP_PATH})


class CliTests(MigrateBase):
    def test_dry_run_prints_the_survey_and_changes_nothing(self):
        sdist, sdigest = source_set(self.tmp)
        cfgf = os.path.join(self.tmp, "m.json")
        applytest.write(cfgf, json.dumps({"pool": "zroot", "source": "set", "source_set": sdigest, "sources": [sdist], "trusted_keys": [TRUSTED]}))
        out, err = io.StringIO(), io.StringIO()
        before = migrate.checksum_scan(self.root)
        from unittest import mock
        with mock.patch.object(migrate, "_run", FakeRun(zfs="zroot\t/zroot\n")), contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = cli.main(["migrate-source", "--config", cfgf, "--root", self.root, "--arch", "amd64", "--dry-run"])
        self.assertEqual(status, 0, err.getvalue())
        text = out.getvalue()
        self.assertIn("Old source trees", text)
        self.assertIn("Migration plan (dry run", text)
        self.assertIn("mv ", text)
        self.assertIn("No step destroys anything", text)
        self.assertEqual(migrate.checksum_scan(self.root), before)

    def test_a_refusal_is_exit_2(self):
        cfgf = os.path.join(self.tmp, "m.json")
        applytest.write(cfgf, json.dumps({"pool": "zroot"}))
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.assertEqual(cli.main(["migrate-source", "--config", cfgf, "--root", self.root, "--dry-run"]), 2)
        self.assertIn("migration refused", err.getvalue())


class InterviewTests(unittest.TestCase):
    def ask(self, *source_answers, chosen=None):
        disks = [model.Disk("nda0", 256 * GIB, "Fast")]
        profiles = catalog.parse_catalog({"format": catalog.FORMAT, "profiles": [
            {"id": "base", "title": "Base", "arch": "amd64", "set": "a" * 64, "source_set": "cd" * 32}]})
        answers = ([] if chosen else ["1"]) + ["1", "nda0", "box", "alice", "", ""] + list(source_answers) + ["", ""]
        from unittest import mock
        p = frontend.PlainPrompter(io.StringIO("".join(a + "\n" for a in answers)), io.StringIO(), secret=lambda _p: "pw")
        with mock.patch.object(frontend, "hash_password", lambda pw: applytest.HASH):
            return frontend.interview(p, disks, profiles, "amd64", chosen=chosen)

    def test_default_is_no_source(self):
        self.assertNotIn("source", self.ask(""))

    def test_set_uses_the_profiles_source_set_and_git_asks_for_a_url(self):
        profiles = catalog.parse_catalog({"format": catalog.FORMAT, "profiles": [
            {"id": "base", "title": "Base", "arch": "amd64", "set": "a" * 64, "source_set": "cd" * 32}]})
        out = self.ask("y", "1", chosen=profiles[0])
        self.assertEqual(out["source"], "set")
        self.assertNotIn("source_set", out)
        out = self.ask("y", "2", "https://example.invalid/m.git")
        self.assertEqual((out["source"], out["source_git"]), ("git", "https://example.invalid/m.git"))
        cfg.parse(out)
        out = self.ask("y", "1", "ef" * 32)
        self.assertEqual(out["source_set"], "ef" * 32)


class MigrateFrontEndTests(MigrateBase):
    """The interactive migration: survey, questions, the plan, a confirmation before anything changes."""

    def prompter(self, text):
        return frontend.PlainPrompter(io.StringIO(text), io.StringIO())

    def test_interview_set_and_git(self):
        d = frontend.migrate_interview(self.prompter("1\n" + "cd" * 32 + "\n"), ["/srv/dist"], [TRUSTED])
        self.assertEqual(d, {"source": "set", "sources": ["/srv/dist"], "trusted_keys": [TRUSTED], "source_set": "cd" * 32})
        d = frontend.migrate_interview(self.prompter("2\nhttps://example.invalid/r.git\n"))
        self.assertEqual((d["source"], d["source_git"]), ("git", "https://example.invalid/r.git"))
        migrate.migrate_config(dict(d, pool="zroot"))                       # the answers are a valid migration configuration

    def run_cli(self, answers, extra=()):
        sv = migrate.survey(self.root, "zroot", run=FakeRun(git={self.root + "/usr/src": (0, "")}))
        out, err = io.StringIO(), io.StringIO()
        orig_in, orig_survey = sys.stdin, migrate.survey
        sys.stdin = io.StringIO(answers)
        migrate.survey = lambda root="/", pool="", run=None: sv
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                rc = cli.main(["migrate-source", "--interactive", "--root", self.root, "--arch", "amd64", "--state", self.root + "/state.json"] + list(extra))
        finally:
            sys.stdin, migrate.survey = orig_in, orig_survey
        return rc, out.getvalue(), err.getvalue()

    def test_needs_exactly_one_of_config_and_interactive(self):
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            self.assertEqual(cli.main(["migrate-source", "--root", self.root]), 2)
        self.assertIn("either --config or --interactive", err.getvalue())

    def test_declining_changes_nothing(self):
        rc, out, err = self.run_cli("2\nhttps://example.invalid/r.git\nn\n")
        self.assertEqual(rc, 3)
        self.assertIn("nothing was changed", err)
        self.assertIn("pre-mono", out)                                       # the survey and the plan were shown first

    def test_end_of_input_cancels(self):
        rc, _out, err = self.run_cli("")
        self.assertEqual(rc, 3)
        self.assertIn("cancelled", err)


if __name__ == "__main__":
    unittest.main()
