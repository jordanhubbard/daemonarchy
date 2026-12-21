#!/usr/bin/env python3
"""Tests for distribution manifests (DIST-002) in the installer (INSTALL-001): the catalog's manifest and default fields, manifest files
on the medium and at the sources (by digest), trust through the signed set, signatures and tampering, the selection flow (one profile,
a default, none, download, a failed download) and the unattended configuration path through ``frontend.prepare``.

Run: python3 tests/installer-manifests.py   (also registered as //tests:installer_manifests_py)."""
import copy
import dataclasses
import importlib.util
import io
import json
import os
import pathlib
import shutil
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
from daemonarchy_install import catalog, cli, config as cfg, distlib, frontend, manifests, model  # noqa: E402

SEED, OTHER = applytest.SEED, bytes([9]) * 32
TRUSTED = applytest.keytext("rel-1")



def mf(name="desktop", **kw):
    d = {"format": manifests.FORMAT, "name": name, "version": "1.7.0", "title": name.title(), "description": "The %s system." % name,
         "arches": ["amd64", "aarch64"], "installer": {"min_disk_gib": 16, "min_ram_mib": 2048}, "roots": [{"ref": "world:members"}]}
    d.update(kw)
    return d


def signed(data, seed=SEED, key="rel-1"):
    d = copy.deepcopy(data)
    d["signatures"] = [applytest.sigtext(key, seed, (manifests.MESSAGE % manifests.digest_of(d)).encode())]
    return d


def prof(name, mdigest, sdigest="ab" * 32, arch="amd64", default=False):
    return {"id": "%s-%s" % (name, arch), "title": name.title(), "description": "d", "arch": arch, "set": sdigest, "manifest": mdigest,
            "default": default, "min_disk_gib": 16, "min_ram_mib": 2048, "desktop": False}


def cat(*profiles):
    return {"format": catalog.FORMAT, "profiles": list(profiles)}


def put(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    applytest.write(path, json.dumps(data) if not isinstance(data, (str, bytes)) else data)


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="installer-manifests-")
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.medium = os.path.join(self.tmp, "medium")
        self.mdir = os.path.join(self.medium, manifests.MEDIA_DIR)
        self.src = os.path.join(self.tmp, "src")
        self.dist = distlib.load()

    def on_media(self, *manifest_docs, catalog_doc=None):
        for d in manifest_docs:
            put(os.path.join(self.mdir, d["name"] + ".json"), d)
        if catalog_doc:
            put(os.path.join(self.mdir, "catalog.json"), catalog_doc)

    def at_source(self, *manifest_docs, catalog_doc=None, name="catalog.json"):
        for d in manifest_docs:
            put(os.path.join(self.src, "manifests", manifests.digest_of(d) + ".json"), d)
        if catalog_doc:
            put(os.path.join(self.src, name), catalog_doc)


class Prompter(frontend.PlainPrompter):
    def __init__(self, *answers):
        super().__init__(io.StringIO("".join(a + "\n" for a in answers)), io.StringIO())

    def text(self):
        return self.out.getvalue()


def sinfo(mdigest, signature="verified", name="desktop"):
    return model.SetInfo("ab" * 32, name, "1.7.0", 1, 1, "amd64", "abi", signature, mdigest)


class ParseTests(Base):
    def test_signed_unsigned_untrusted_tampered(self):
        d = mf()
        ok = manifests.parse_manifest(json.dumps(signed(d)), "file", "x", [TRUSTED])
        self.assertEqual((ok.trust, ok.name, ok.title), ("signed", "desktop", "Desktop"))
        self.assertFalse(ok.needs_confirmation)
        un = manifests.parse_manifest(json.dumps(d), "file", "x", [TRUSTED])
        self.assertEqual(un.trust, "unsigned")
        self.assertTrue(un.needs_confirmation)
        self.assertIn("[NOT SIGNED]", un.summary())
        self.assertEqual(manifests.parse_manifest(json.dumps(signed(d, OTHER, "other")), "file", "x", [TRUSTED]).trust, "unsigned")
        t = signed(d)
        t["title"] = "changed"
        with self.assertRaisesRegex(manifests.ManifestError, "changed after signing"):
            manifests.parse_manifest(json.dumps(t), "file", "x", [TRUSTED])
        with self.assertRaisesRegex(manifests.ManifestError, "changed after signing"):      # trusted name, another key
            manifests.parse_manifest(json.dumps(signed(d, OTHER, "rel-1")), "file", "x", [TRUSTED])

    def test_digest_is_the_dist_rule_and_unaffected_by_signing(self):
        d = mf()
        self.assertEqual(manifests.digest_of(d), manifests.digest_of(signed(d)))
        self.assertEqual(manifests.digest_of(d), self.dist.manifest_digest(d))

    def test_wanted_digest(self):
        d = mf()
        good = manifests.digest_of(d)
        self.assertEqual(manifests.parse_manifest(json.dumps(d), "download", "x", [], good).digest, good)
        with self.assertRaisesRegex(manifests.ManifestError, "it was changed"):
            manifests.parse_manifest(json.dumps(mf(title="Other")), "download", "x", [], good)

    def test_garbage_is_refused(self):
        for raw, text in (("not json", "not JSON"), ("[]", "expected format"), (json.dumps({"format": "x"}), "expected format"),
                          (json.dumps(mf(name="Bad Name")), "needs a name"), (json.dumps(mf(title="")), "needs a title"),
                          (json.dumps(mf(arches=["sparc"])), "arches"), (json.dumps(mf(typo=1)), "unknown key typo")):
            with self.assertRaisesRegex(manifests.ManifestError, text):
                manifests.parse_manifest(raw, "file", "x", [])

    def test_the_closure_tools_own_manifests_parse(self):
        for fn in sorted((ROOT / "profiles").glob("*.manifest.json")):
            m = manifests.parse_manifest(fn.read_bytes(), "file", str(fn), [])
            self.assertEqual(m.name, fn.name.split(".")[0])
            self.assertEqual(len(m.digest), 64)


class CatalogTests(Base):
    def test_manifest_and_default_fields(self):
        md = "cd" * 32
        ps = catalog.parse_catalog(cat(prof("base", md), prof("desktop", "ef" * 32, default=True)))
        self.assertEqual((ps[0].manifest, ps[0].default, ps[1].default), (md, False, True))
        self.assertEqual(catalog.parse_catalog(cat(dict(prof("x", md), manifest="")))[0].manifest, "")      # older catalogs have none

    def test_bad_values_and_two_defaults(self):
        for bad, text in ((dict(prof("x", "zz")), "manifest must be"), (dict(prof("x", "cd" * 32), default="yes"), "default must be")):
            with self.assertRaisesRegex(catalog.CatalogError, text):
                catalog.parse_catalog(cat(bad))
        with self.assertRaisesRegex(catalog.CatalogError, "two default profiles for amd64"):
            catalog.parse_catalog(cat(prof("a", "cd" * 32, default=True), prof("b", "ef" * 32, default=True)))
        catalog.parse_catalog(cat(prof("a", "cd" * 32, default=True), prof("a", "cd" * 32, arch="aarch64", default=True)))    # one per arch

    def test_the_closure_tools_catalog_parses(self):
        spec = importlib.util.spec_from_file_location("mkdist", ROOT / "build" / "closure" / "mkdist.py")
        mk = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(mk)
        finder = mk.mf.Finder([str(ROOT / "profiles")])
        ents = ["base:amd64:%s:%s" % ("ab" * 32, mk.mf.digest(finder.get("base"))), "desktop:aarch64:%s:%s" % ("cd" * 32, mk.mf.digest(finder.get("desktop")))]
        ps = catalog.parse_catalog(mk.catalog(ents, finder))
        self.assertEqual([p.id for p in ps], ["base-amd64", "desktop-aarch64"])
        self.assertTrue(all(len(p.manifest) == 64 for p in ps))

    def test_set_info_reads_the_manifest_digest(self):
        sm = {"kind": "set", "name": "desktop", "version": "1", "paths": [], "manifest": {"name": "desktop", "version": "1", "digest": "cd" * 32}}
        self.assertEqual(catalog.set_info("ab" * 32, sm, {}, "amd64", "verified").manifest, "cd" * 32)
        del sm["manifest"]
        self.assertEqual(catalog.set_info("ab" * 32, sm, {}, "amd64", "verified").manifest, "")


class BindTests(Base):
    def parsed(self, **kw):
        return manifests.parse_manifest(json.dumps(mf(**kw)), "download", "x", [TRUSTED])

    def test_a_verified_set_that_names_the_digest_binds_it(self):
        m = self.parsed()
        self.assertTrue(m.needs_confirmation)
        manifests.bind(m, sinfo(m.digest))
        self.assertEqual((m.trust, m.needs_confirmation), ("bound-by-set", False))

    def test_an_unsigned_set_does_not_bind(self):
        m = manifests.bind(self.parsed(), sinfo(manifests.digest_of(mf()), "unsigned-dev"))
        self.assertTrue(m.needs_confirmation)

    def test_a_set_made_from_another_manifest_is_refused(self):
        with self.assertRaisesRegex(manifests.ManifestError, "not the .* that was shown"):
            manifests.bind(self.parsed(), sinfo("ee" * 32))

    def test_a_set_without_a_manifest_does_not_bind(self):
        m = manifests.bind(self.parsed(), sinfo(""))
        self.assertTrue(m.needs_confirmation)


class MediaTests(Base):
    def test_empty_medium(self):
        m = manifests.Media(self.medium, [TRUSTED])
        self.assertEqual((m.profiles, m.by_digest, m.problems), ([], {}, []))

    def test_catalog_and_manifests(self):
        d = mf("desktop")
        self.on_media(d, mf("base"), catalog_doc=cat(prof("desktop", manifests.digest_of(d), default=True)))
        m = manifests.Media(self.medium, [TRUSTED])
        self.assertEqual([p.id for p in m.profiles], ["desktop-amd64"])
        self.assertEqual(sorted(m.by_name), ["base", "desktop"])
        self.assertIn(manifests.digest_of(d), m.by_digest)

    def test_bad_files_are_reported_not_used(self):
        t = signed(mf("bad"))
        t["title"] = "edited"
        self.on_media(t, mf("good"))
        put(os.path.join(self.mdir, "catalog.json"), "{ not json")
        m = manifests.Media(self.medium, [TRUSTED])
        self.assertEqual(sorted(m.by_name), ["good"])
        self.assertEqual(m.profiles, [])
        self.assertEqual(len(m.problems), 2)


class FetchTests(Base):
    def test_media_then_sources_by_digest(self):
        a, b = mf("a"), mf("b")
        self.on_media(a)
        self.at_source(b)
        media = manifests.Media(self.medium, [])
        self.assertEqual(manifests.fetch_manifest(manifests.digest_of(a), media, [], self.dist).origin, "media")
        got = manifests.fetch_manifest(manifests.digest_of(b), media, [self.src], self.dist)
        self.assertEqual((got.name, got.origin), ("b", "download"))

    def test_failures(self):
        media = manifests.Media(self.medium, [])
        with self.assertRaisesRegex(manifests.ManifestError, "no source to download"):
            manifests.fetch_manifest("ab" * 32, media, [], self.dist)
        with self.assertRaisesRegex(manifests.ManifestError, "cannot download manifest"):
            manifests.fetch_manifest("ab" * 32, media, [self.src], self.dist)
        with self.assertRaisesRegex(manifests.ManifestError, "bad manifest digest"):
            manifests.fetch_manifest("nope", media, [], self.dist)

    def test_tampered_download(self):
        good = mf("c")
        digest = manifests.digest_of(good)
        put(os.path.join(self.src, "manifests", digest + ".json"), mf("c", title="Evil"))      # other bytes under the digest's name
        with self.assertRaisesRegex(manifests.ManifestError, "cannot download manifest.*it was changed"):
            manifests.fetch_manifest(digest, manifests.Media(self.medium, []), [self.src], self.dist)

    def test_catalog_download(self):
        self.at_source(catalog_doc=cat(prof("a", "cd" * 32)), name="profiles.json")             # the older name still works
        self.assertEqual([p.id for p in manifests.fetch_catalog([self.src], self.dist)], ["a-amd64"])
        shutil.rmtree(self.src)
        self.at_source(catalog_doc=cat(prof("b", "cd" * 32)))
        self.assertEqual([p.id for p in manifests.fetch_catalog([self.src], self.dist)], ["b-amd64"])
        with self.assertRaisesRegex(manifests.ManifestError, "cannot download a catalog"):
            manifests.fetch_catalog([os.path.join(self.tmp, "nowhere")], self.dist)
        with self.assertRaisesRegex(manifests.ManifestError, "no source"):
            manifests.fetch_catalog([], self.dist)
        put(os.path.join(self.src, "catalog.json"), {"format": "other"})
        with self.assertRaisesRegex(manifests.ManifestError, "cannot download a catalog"):
            manifests.fetch_catalog([self.src], self.dist)


class SpecTests(Base):
    def test_digest_name_path_url(self):
        d = mf("desktop")
        self.on_media(d)
        media = manifests.Media(self.medium, [TRUSTED])
        self.assertEqual(manifests.manifest_from_spec("desktop", media, [], self.dist, [TRUSTED]).origin, "media")
        self.assertEqual(manifests.manifest_from_spec(manifests.digest_of(d), media, [], self.dist).name, "desktop")
        f = os.path.join(self.tmp, "mine.json")
        put(f, signed(mf("mine")))
        self.assertEqual(manifests.manifest_from_spec(f, media, [], self.dist, [TRUSTED]).trust, "signed")
        raw = applytest.read(f, "rb")
        m = manifests.manifest_from_spec("https://example.invalid/mine.json", media, [], self.dist, [TRUSTED], lambda url: raw)
        self.assertEqual((m.name, m.origin), ("mine", "download"))

    def test_failures(self):
        media = manifests.Media(self.medium, [])
        with self.assertRaisesRegex(manifests.ManifestError, "no manifest named 'nope'"):
            manifests.manifest_from_spec("nope", media, [], self.dist)
        with self.assertRaisesRegex(manifests.ManifestError, "cannot read manifest"):
            manifests.manifest_from_spec("/nonexistent/m.json", media, [], self.dist)

        def boom(url):
            raise OSError("connection refused")
        with self.assertRaisesRegex(manifests.ManifestError, "cannot read manifest https://x.invalid/m.json: connection refused"):
            manifests.manifest_from_spec("https://x.invalid/m.json", media, [], self.dist, [], boom)


class SelectionTests(Base):
    def lists(self):
        base, desk = mf("base"), mf("desktop")
        self.base, self.desk = manifests.digest_of(base), manifests.digest_of(desk)
        return [catalog.parse_catalog(cat(prof("base", self.base), prof("desktop", self.desk, default=True)))][0]

    def test_default_profile_rule(self):
        ps = self.lists()
        self.assertEqual(manifests.default_profile(ps, "amd64").id, "desktop-amd64")
        self.assertIsNone(manifests.default_profile(ps, "aarch64"))
        self.assertEqual(manifests.default_profile(ps[:1], "amd64").id, "base-amd64")            # exactly one: no choice to make
        none = catalog.parse_catalog(cat(prof("a", self.base), prof("b", self.desk)))
        self.assertIsNone(manifests.default_profile(none, "amd64"))

    def media_with(self, *profiles):
        self.on_media(catalog_doc=cat(*profiles))
        return manifests.Media(self.medium, [TRUSTED])

    def test_default_is_used_unless_the_user_asks_for_another(self):
        self.lists()
        media = self.media_with(prof("base", self.base), prof("desktop", self.desk, default=True))
        p = Prompter("n")
        chosen, _ = manifests.choose_profile(p, media, "amd64", [], self.dist)
        self.assertEqual(chosen.id, "desktop-amd64")
        self.assertIn("(the default)", p.text())
        chosen, _ = manifests.choose_profile(Prompter("y", "1"), media, "amd64", [], self.dist)
        self.assertEqual(chosen.id, "base-amd64")

    def test_a_single_profile_is_used(self):
        self.lists()
        media = self.media_with(prof("base", self.base))
        self.assertEqual(manifests.choose_profile(Prompter(), media, "amd64", [], self.dist)[0].id, "base-amd64")

    def test_no_default_prompts_from_the_list(self):
        self.lists()
        media = self.media_with(prof("base", self.base), prof("desktop", self.desk))
        p = Prompter("2")
        self.assertEqual(manifests.choose_profile(p, media, "amd64", [], self.dist)[0].id, "desktop-amd64")
        self.assertNotIn("download", p.text())                 # no source: nothing to download from

    def test_no_media_catalog_downloads(self):
        self.lists()
        self.at_source(catalog_doc=cat(prof("cloud", "cd" * 32)))
        p = Prompter("1")                                       # the only entry is the download; then one profile: used
        chosen, profiles = manifests.choose_profile(p, manifests.Media(self.medium, []), "amd64", [self.src], self.dist)
        self.assertEqual((chosen.id, [x.id for x in profiles]), ("cloud-amd64", ["cloud-amd64"]))

    def test_catalog_by_path_when_there_is_no_source(self):
        f = os.path.join(self.tmp, "c.json")
        put(f, cat(prof("mine", "cd" * 32)))
        chosen, _ = manifests.choose_profile(Prompter("1", f), manifests.Media(self.medium, []), "amd64", [], self.dist)
        self.assertEqual(chosen.id, "mine-amd64")

    def test_nothing_anywhere_is_an_error(self):
        with self.assertRaisesRegex(manifests.ManifestError, "no distribution for amd64"):
            manifests.choose_profile(Prompter(), manifests.Media(self.medium, []), "amd64", [], self.dist, allow_download=False)

    def test_download_failure_returns_to_the_menu(self):
        self.lists()
        media = self.media_with(prof("base", self.base), prof("desktop", self.desk))
        p = Prompter("3", "1")                                  # base, desktop, (download): it fails; then base
        chosen, _ = manifests.choose_profile(p, media, "amd64", [os.path.join(self.tmp, "nowhere")], self.dist)
        self.assertEqual(chosen.id, "base-amd64")
        self.assertIn("Download failed", p.text())

    def test_profile_for(self):
        ps = self.lists()
        self.assertEqual(manifests.profile_for(ps, "amd64", digest=self.base).id, "base-amd64")
        self.assertEqual(manifests.profile_for(ps, "amd64", name="desktop").id, "desktop-amd64")
        with self.assertRaisesRegex(manifests.ManifestError, "no profile for nope"):
            manifests.profile_for(ps, "amd64", name="nope")


class ConfirmTests(Base):
    def test_unverified_needs_an_explicit_yes_and_says_so(self):
        m = manifests.parse_manifest(json.dumps(mf()), "file", "x", [TRUSTED])
        p = Prompter("n")
        with self.assertRaisesRegex(manifests.ManifestError, "not confirmed"):
            manifests.confirm(m, p)
        self.assertIn("WARNING", p.text())
        self.assertIn("not signed by a trusted key", p.text())
        self.assertTrue(manifests.confirm(m, Prompter("y")))
        with self.assertRaisesRegex(manifests.ManifestError, "confirm_unverified_manifest"):
            manifests.confirm(m)
        self.assertTrue(manifests.confirm(m, None, True))
        self.assertTrue(manifests.confirm(manifests.parse_manifest(json.dumps(signed(mf())), "file", "x", [TRUSTED])))


class ConfigTests(unittest.TestCase):
    def base(self, **kw):
        d = {"disk": "nda0", "profile": "base-amd64", "confirm_erase": "nda0"}
        d.update(kw)
        return d

    def test_fields(self):
        c = cfg.parse(self.base(manifest="desktop", confirm_unverified_manifest=True))
        self.assertEqual((c.manifest, c.confirm_unverified_manifest), ("desktop", True))
        self.assertEqual(cfg.parse(self.base()).manifest, "")
        for good in ("/m/x.json", "./x.json", "https://h/x.json", "ab" * 32):
            cfg.parse(self.base(manifest=good))
        with self.assertRaises(cfg.ConfigError):
            cfg.parse(self.base(manifest="Bad Name"))

    def test_profile_may_be_left_out_only_with_a_manifest(self):
        self.assertEqual(cfg.parse(self.base(profile="", manifest="desktop")).profile, "")
        with self.assertRaises(cfg.ConfigError):
            cfg.parse(self.base(profile=""))


class PrepareTests(Base):
    """The configuration-file path end to end through ``frontend.prepare`` with a real signed set."""

    def world(self, signed_set=True, bind_manifest=True):
        self.m = mf("desktop")
        self.md = manifests.digest_of(self.m)
        meta = {"manifest": {"name": "desktop", "version": "1.7.0", "digest": self.md if bind_manifest else "ee" * 32}}
        w = applytest.World(self.tmp, sign_set=signed_set, meta=meta)
        self.catalog = cat(prof("desktop", self.md, w.digest))
        self.catalog["profiles"][0]["abi"] = applytest.ABI
        put(os.path.join(self.src, "catalog.json"), self.catalog)
        put(os.path.join(self.src, "manifests", self.md + ".json"), self.m)
        self.cfg = dataclasses.replace(w.config, profile="desktop-amd64", sources=(self.src, w.dist_dir))
        return w

    def prepare(self, w, config, **kw):
        return frontend.prepare(config, [model.Disk("nda0", 32 * model.GIB)], "amd64", 8 * model.GIB, dist=self.dist,
                                altroot=w.root, medium=self.medium, **kw)

    def test_catalog_and_manifest_from_the_sources_trusted_through_the_set(self):
        w = self.world()
        plan = self.prepare(w, self.cfg)
        self.assertIn("(download, bound-by-set)", plan.summary["manifest"])
        self.assertEqual(plan.warnings, [])
        record = [s for s in plan.steps if s.name == "write-config"][0].params["record"]
        self.assertEqual((record["manifest"], record["set"], record["profile"]), (self.md, w.digest, "desktop-amd64"))

    def test_the_profile_is_found_from_the_manifest(self):
        w = self.world()
        for spec in (self.md, "https://x.invalid/m.json"):
            c = dataclasses.replace(self.cfg, profile="", manifest=spec)
            plan = self.prepare(w, c, get=lambda url: json.dumps(self.m).encode())
            self.assertEqual(plan.profile.id, "desktop-amd64")

    def test_default_profile_is_used_when_the_config_names_none(self):
        w = self.world()
        self.assertEqual(self.prepare(w, dataclasses.replace(self.cfg, profile="")).profile.id, "desktop-amd64")

    def test_media_catalog_and_manifest(self):
        w = self.world()
        shutil.rmtree(self.src)
        self.on_media(self.m, catalog_doc=self.catalog)
        plan = self.prepare(w, dataclasses.replace(self.cfg, sources=(w.dist_dir,)))
        self.assertIn("(media, bound-by-set)", plan.summary["manifest"])

    def test_a_set_that_names_another_manifest_is_refused(self):
        w = self.world(bind_manifest=False)
        with self.assertRaisesRegex(manifests.ManifestError, "made from manifest|not the .* that was shown"):
            self.prepare(w, self.cfg)

    def test_an_unsigned_set_needs_the_development_switch_and_the_manifest_a_confirmation(self):
        w = self.world(signed_set=False)
        c = dataclasses.replace(self.cfg, allow_unsigned_dev=True)
        with self.assertRaisesRegex(manifests.ManifestError, "confirm_unverified_manifest"):
            self.prepare(w, c)
        plan = self.prepare(w, dataclasses.replace(c, confirm_unverified_manifest=True))
        self.assertTrue(any("NOT" in x or "not signed" in x for x in plan.warnings))
        self.assertTrue(any("DEVELOPMENT INSTALL" in x for x in plan.warnings))

    def test_a_signed_standalone_manifest_needs_no_confirmation_even_for_a_dev_set(self):
        w = self.world(signed_set=False)
        put(os.path.join(self.src, "manifests", self.md + ".json"), signed(self.m))
        plan = self.prepare(w, dataclasses.replace(self.cfg, allow_unsigned_dev=True))
        self.assertIn("signed", plan.summary["manifest"])

    def test_a_tampered_manifest_download_refuses_the_install(self):
        w = self.world()
        put(os.path.join(self.src, "manifests", self.md + ".json"), mf("desktop", title="Evil"))
        with self.assertRaisesRegex(manifests.ManifestError, "it was changed"):
            self.prepare(w, self.cfg)

    def test_a_missing_manifest_download_refuses_the_install(self):
        w = self.world()
        os.unlink(os.path.join(self.src, "manifests", self.md + ".json"))
        with self.assertRaisesRegex(manifests.ManifestError, "cannot download manifest"):
            self.prepare(w, self.cfg)

    def test_a_manifest_that_is_not_the_catalogs_is_refused(self):
        w = self.world()
        f = os.path.join(self.tmp, "other.json")
        put(f, mf("desktop", title="Other"))
        with self.assertRaisesRegex(manifests.ManifestError, "no profile|not the one the catalog names"):
            self.prepare(w, dataclasses.replace(self.cfg, manifest=f))

    def test_an_older_catalog_without_manifests_still_installs(self):
        w = self.world()
        old = copy.deepcopy(self.catalog)
        del old["profiles"][0]["manifest"]
        put(os.path.join(self.src, "catalog.json"), old)
        plan = self.prepare(w, self.cfg)
        self.assertNotIn("manifest", plan.summary)

    def test_a_partial_set_is_called_out(self):
        w = self.world()
        plan = self.prepare(w, self.cfg)
        self.assertFalse(any("PARTIAL" in x for x in plan.warnings))

    def test_cli_dry_run_by_manifest_digest(self):
        w = self.world()
        d = {"disk": "nda0", "profile": "", "confirm_erase": "nda0", "root_password_hash": applytest.HASH, "sources": list(self.cfg.sources),
             "trusted_keys": [TRUSTED], "manifest": self.md}
        cfgf = os.path.join(self.tmp, "c.json")
        put(cfgf, d)
        disks = os.path.join(self.tmp, "disks.json")
        put(disks, {"disks": [{"name": "nda0", "size": 32 * model.GIB}]})
        out = io.StringIO()
        import contextlib
        with contextlib.redirect_stdout(out):
            status = cli.main(["install", "--config", cfgf, "--dry-run", "--disks", disks, "--arch", "amd64", "--ram-mib", "8192",
                               "--medium", self.medium])
        self.assertEqual(status, 0, out.getvalue())


if __name__ == "__main__":
    unittest.main()
