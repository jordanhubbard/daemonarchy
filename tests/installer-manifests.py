#!/usr/bin/env python3
"""Tests for distribution manifests as first-class objects in the installer (INSTALL-001): sources (the medium's default and list,
downloads, a path or URL), verification (signed, unsigned, tampered), the selection flow (default, no default, download failure)
and the unattended configuration path through ``frontend.prepare``.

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
sys.path.insert(0, str(ROOT / "system" / "installer"))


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


def body(name, digest, title=None, arch="amd64"):
    return {"format": catalog.FORMAT, "name": name, "title": title or name.title(),
            "profiles": [{"id": "base", "title": "Base", "arch": arch, "set": digest, "abi": applytest.ABI, "min_disk_gib": 16}]}


def signed(data, seed=SEED, key="rel-1"):
    d = copy.deepcopy(data)
    d["signatures"] = [applytest.sigtext(key, seed, (manifests.MESSAGE % manifests.digest_of(d)).encode())]
    return d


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
        self.digest = "ab" * 32

    def media(self, **named):
        for n, d in named.items():
            put(os.path.join(self.mdir, n + ".json"), d)

    def default(self, name):
        put(os.path.join(self.mdir, "default"), name + "\n")

    def offer(self, **named):
        put(os.path.join(self.src, "manifests", "index.json"), {"format": manifests.INDEX_FORMAT, "manifests": [
            {"name": n, "title": n.title()} for n in named]})
        for n, d in named.items():
            put(os.path.join(self.src, "manifests", n + ".json"), d)


class Prompter(frontend.PlainPrompter):
    def __init__(self, *answers):
        super().__init__(io.StringIO("".join(a + "\n" for a in answers)), io.StringIO())

    def text(self):
        return self.out.getvalue()


class ParseTests(Base):
    def test_signed_unsigned_untrusted_tampered(self):
        d = body("desktop", self.digest)
        ok = manifests.parse_manifest(json.dumps(signed(d)), "file", "x", [TRUSTED])
        self.assertEqual((ok.status, ok.name, [p.id for p in ok.profiles]), ("verified", "desktop", ["base"]))
        self.assertFalse(ok.needs_confirmation)
        un = manifests.parse_manifest(json.dumps(d), "file", "x", [TRUSTED])
        self.assertEqual(un.status, "unverified")
        self.assertTrue(un.needs_confirmation)
        self.assertIn("NOT signed", un.warning())
        stranger = manifests.parse_manifest(json.dumps(signed(d, OTHER, "other")), "file", "x", [TRUSTED])
        self.assertEqual(stranger.status, "unverified")                   # a key nobody trusts is the same as no signature
        tampered = signed(d)
        tampered["profiles"][0]["set"] = "cd" * 32                       # changed after signing
        with self.assertRaisesRegex(manifests.ManifestError, "changed after signing"):
            manifests.parse_manifest(json.dumps(tampered), "file", "x", [TRUSTED])
        wrong_key = signed(d, OTHER, "rel-1")                            # claims the trusted name, signed by another key
        with self.assertRaisesRegex(manifests.ManifestError, "changed after signing"):
            manifests.parse_manifest(json.dumps(wrong_key), "file", "x", [TRUSTED])

    def test_signature_does_not_change_the_digest_and_garbage_is_refused(self):
        d = body("desktop", self.digest)
        self.assertEqual(manifests.digest_of(d), manifests.digest_of(signed(d)))
        for raw, text in (("not json", "not JSON"), ("[]", "not a JSON object"), (json.dumps({"name": "x", "format": "x"}), "expected format"),
                          (json.dumps(dict(body("Bad Name", self.digest))), "needs a name")):
            with self.assertRaisesRegex(manifests.ManifestError, text):
                manifests.parse_manifest(raw, "file", "x", [TRUSTED])

    def test_name_defaults_to_the_file_name(self):
        d = body("x", self.digest)
        del d["name"]
        self.assertEqual(manifests.parse_manifest(json.dumps(d), "file", "x", [], "from-file").name, "from-file")


class MediaTests(Base):
    def test_no_manifests_no_default(self):
        m = manifests.Media(self.medium, [TRUSTED])
        self.assertEqual((m.names(), m.default, m.problems), ([], None, []))

    def test_list_and_one_default(self):
        self.media(desktop=signed(body("desktop", self.digest)), server=body("server", self.digest))
        self.default("desktop")
        m = manifests.Media(self.medium, [TRUSTED])
        self.assertEqual(m.names(), ["desktop", "server"])
        self.assertEqual(m.default.name, "desktop")
        self.assertEqual(m.manifests["server"].status, "unverified")

    def test_a_bad_file_is_reported_not_used(self):
        bad = signed(body("bad", self.digest))
        bad["title"] = "edited"
        self.media(bad=bad, good=signed(body("good", self.digest)))
        self.default("bad")
        m = manifests.Media(self.medium, [TRUSTED])
        self.assertEqual(m.names(), ["good"])
        self.assertIsNone(m.default)
        self.assertTrue(any("changed after signing" in p for p in m.problems))
        self.assertTrue(any("default manifest 'bad'" in p for p in m.problems))


class SelectionTests(Base):
    def test_default_is_used_without_asking_to_change(self):
        self.media(desktop=signed(body("desktop", self.digest)), server=signed(body("server", self.digest)))
        self.default("server")
        p = Prompter("n")
        m = manifests.choose(p, manifests.Media(self.medium, [TRUSTED]), [], self.dist, [TRUSTED])
        self.assertEqual(m.name, "server")
        self.assertIn("Using the default manifest server", p.text())

    def test_default_can_be_replaced(self):
        self.media(desktop=signed(body("desktop", self.digest)), server=signed(body("server", self.digest)))
        self.default("server")
        p = Prompter("y", "1")                  # "use another", then the first listed: desktop
        m = manifests.choose(p, manifests.Media(self.medium, [TRUSTED]), [], self.dist, [TRUSTED])
        self.assertEqual(m.name, "desktop")

    def test_no_default_prompts_from_the_list(self):
        self.media(desktop=signed(body("desktop", self.digest)), server=body("server", self.digest))
        p = Prompter("2")
        m = manifests.choose(p, manifests.Media(self.medium, [TRUSTED]), [], self.dist, [TRUSTED])
        self.assertEqual(m.name, "server")
        self.assertIn("[NOT SIGNED]", p.text())                  # the list says so before the choice
        self.assertNotIn("(download)", p.text() + "")             # no source: nothing to download from

    def test_no_default_no_media_downloads(self):
        self.offer(cloud=signed(body("cloud", self.digest)))
        p = Prompter("1", "1")                   # the only entry is the download, then the only manifest
        m = manifests.choose(p, manifests.Media(self.medium, [TRUSTED]), [self.src], self.dist, [TRUSTED])
        self.assertEqual((m.name, m.origin, m.status), ("cloud", "download", "verified"))

    def test_nothing_anywhere_is_an_error(self):
        with self.assertRaisesRegex(manifests.ManifestError, "no manifest and no source"):
            manifests.choose(Prompter(), manifests.Media(self.medium, []), [], self.dist, [])

    def test_download_failure_returns_to_the_list(self):
        self.media(desktop=signed(body("desktop", self.digest)))
        p = Prompter("2", "1")                   # pick the download (second), it fails, then desktop
        m = manifests.choose(p, manifests.Media(self.medium, [TRUSTED]), [os.path.join(self.tmp, "nowhere")], self.dist, [TRUSTED])
        self.assertEqual(m.name, "desktop")
        self.assertIn("Download failed", p.text())

    def test_download_of_a_tampered_manifest_fails(self):
        t = signed(body("cloud", self.digest))
        t["title"] = "changed"
        self.offer(cloud=t)
        with self.assertRaisesRegex(manifests.ManifestError, "cannot download manifest cloud.*changed after signing"):
            manifests.fetch_remote("cloud", [self.src], self.dist, [TRUSTED])

    def test_remote_index_problems(self):
        with self.assertRaisesRegex(manifests.ManifestError, "cannot list"):
            manifests.remote_index([os.path.join(self.tmp, "nowhere")], self.dist)
        put(os.path.join(self.src, "manifests", "index.json"), {"format": "other"})
        with self.assertRaisesRegex(manifests.ManifestError, "cannot list"):
            manifests.remote_index([self.src], self.dist)
        with self.assertRaisesRegex(manifests.ManifestError, "no source"):
            manifests.remote_index([], self.dist)


class ConfirmTests(Base):
    def test_unverified_needs_an_explicit_yes_and_says_so(self):
        m = manifests.parse_manifest(json.dumps(body("x", self.digest)), "file", "x", [TRUSTED])
        p = Prompter("n")
        with self.assertRaisesRegex(manifests.ManifestError, "not confirmed"):
            manifests.confirm(m, p)
        self.assertIn("WARNING", p.text())
        self.assertIn("NOT signed", p.text())
        self.assertTrue(manifests.confirm(m, Prompter("y")))
        with self.assertRaisesRegex(manifests.ManifestError, "confirm_unverified_manifest"):
            manifests.confirm(m)                                    # unattended, nothing set
        self.assertTrue(manifests.confirm(m, None, True))
        ok = manifests.parse_manifest(json.dumps(signed(body("x", self.digest))), "file", "x", [TRUSTED])
        self.assertTrue(manifests.confirm(ok))                      # a verified one asks nothing


class SpecTests(Base):
    def test_name_path_url(self):
        self.media(desktop=signed(body("desktop", self.digest)))
        media = manifests.Media(self.medium, [TRUSTED])
        self.assertEqual(manifests.from_spec("desktop", media, [], self.dist, [TRUSTED]).origin, "media")
        f = os.path.join(self.tmp, "mine.json")
        put(f, signed(body("mine", self.digest)))
        self.assertEqual(manifests.from_spec(f, media, [], self.dist, [TRUSTED]).origin, "file")
        raw = applytest.read(f, "rb")
        m = manifests.from_spec("https://example.invalid/mine.json", media, [], self.dist, [TRUSTED], lambda url: raw)
        self.assertEqual((m.name, m.origin, m.status), ("mine", "download", "verified"))
        self.offer(cloud=body("cloud", self.digest))
        self.assertEqual(manifests.from_spec("cloud", media, [self.src], self.dist, [TRUSTED]).origin, "download")

    def test_failures(self):
        media = manifests.Media(self.medium, [])
        with self.assertRaisesRegex(manifests.ManifestError, "no manifest 'nope'"):
            manifests.from_spec("nope", media, [], self.dist)
        with self.assertRaisesRegex(manifests.ManifestError, "cannot read manifest"):
            manifests.from_spec("/nonexistent/m.json", media, [], self.dist)

        def boom(url):
            raise OSError("connection refused")
        with self.assertRaisesRegex(manifests.ManifestError, "cannot download https://x.invalid/m.json: connection refused"):
            manifests.from_spec("https://x.invalid/m.json", media, [], self.dist, [], boom)


class ConfigTests(unittest.TestCase):
    def base(self, **kw):
        d = {"disk": "nda0", "profile": "base", "confirm_erase": "nda0"}
        d.update(kw)
        return d

    def test_fields(self):
        c = cfg.parse(self.base(manifest="desktop", confirm_unverified_manifest=True))
        self.assertEqual((c.manifest, c.confirm_unverified_manifest), ("desktop", True))
        self.assertEqual(cfg.parse(self.base()).manifest, "")
        for good in ("/m/x.json", "./x.json", "https://h/x.json"):
            cfg.parse(self.base(manifest=good))
        with self.assertRaises(cfg.ConfigError):
            cfg.parse(self.base(manifest="Bad Name"))


class PrepareTests(Base):
    """The config-file path end to end through ``frontend.prepare`` with a real signed set."""

    def world(self):
        w = applytest.World(self.tmp)
        w.manifest = body("desktop", w.digest)
        return w

    def prepare(self, w, config, **kw):
        return frontend.prepare(config, [model.Disk("nda0", 32 * model.GIB)], "amd64", 8 * model.GIB, dist=self.dist,
                                altroot=w.root, medium=self.medium, **kw)

    def test_config_names_a_downloadable_manifest(self):
        w = self.world()
        self.offer(desktop=signed(w.manifest))
        plan = self.prepare(w, dataclasses.replace(w.config, sources=(self.src, w.dist_dir), manifest="desktop"))
        self.assertEqual(plan.summary["manifest"], "desktop (download, verified)")
        self.assertEqual(plan.warnings, [])

    def test_config_names_a_file_unsigned_is_refused_then_confirmed(self):
        w = self.world()
        f = os.path.join(self.tmp, "m.json")
        put(f, w.manifest)
        c = dataclasses.replace(w.config, manifest=f)
        with self.assertRaisesRegex(manifests.ManifestError, "not signed by a trusted key"):
            self.prepare(w, c)
        plan = self.prepare(w, dataclasses.replace(c, confirm_unverified_manifest=True))
        self.assertEqual(plan.summary["manifest"], "desktop (file, unverified)")
        self.assertTrue(any("NOT signed" in x for x in plan.warnings))

    def test_media_default_is_used_when_the_config_names_none(self):
        w = self.world()
        self.media(desktop=signed(w.manifest))
        self.default("desktop")
        plan = self.prepare(w, w.config)
        self.assertEqual(plan.summary["manifest"], "desktop (media, verified)")

    def test_no_manifest_anywhere_falls_back_to_the_legacy_catalog(self):
        w = self.world()
        put(os.path.join(w.dist_dir, "profiles.json"), {"format": catalog.FORMAT, "profiles": w.manifest["profiles"]})
        plan = self.prepare(w, w.config)
        self.assertNotIn("manifest", plan.summary)

    def test_download_failure_and_tampered_download_refuse_the_install(self):
        w = self.world()
        with self.assertRaisesRegex(manifests.ManifestError, "cannot download manifest desktop"):
            self.prepare(w, dataclasses.replace(w.config, manifest="desktop"))        # the set source has no manifests/
        t = signed(w.manifest)
        t["profiles"][0]["min_disk_gib"] = 1
        self.offer(desktop=t)
        with self.assertRaisesRegex(manifests.ManifestError, "changed after signing"):
            self.prepare(w, dataclasses.replace(w.config, sources=(self.src, w.dist_dir), manifest="desktop"))

    def test_a_manifest_naming_a_set_the_sources_lack_is_refused(self):
        w = self.world()
        m = body("desktop", "cd" * 32)
        self.offer(desktop=signed(m))
        with self.assertRaises(Exception) as cm:
            self.prepare(w, dataclasses.replace(w.config, sources=(self.src, w.dist_dir), manifest="desktop"))
        self.assertEqual(type(cm.exception).__name__, "DistError")

    def test_cli_install_dry_run_with_manifest_option(self):
        w = self.world()
        self.media(desktop=signed(w.manifest))
        cfgf = os.path.join(self.tmp, "c.json")
        d = {"disk": "nda0", "profile": "base", "confirm_erase": "nda0", "root_password_hash": applytest.HASH, "sources": [w.dist_dir],
             "trusted_keys": [TRUSTED]}
        put(cfgf, d)
        disks = os.path.join(self.tmp, "disks.json")
        put(disks, {"disks": [{"name": "nda0", "size": 32 * model.GIB}]})
        out = io.StringIO()
        import contextlib
        with contextlib.redirect_stdout(out):
            status = cli.main(["install", "--config", cfgf, "--dry-run", "--disks", disks, "--arch", "amd64", "--ram-mib", "8192",
                               "--medium", self.medium, "--manifest", "desktop"])
        self.assertEqual(status, 0, out.getvalue())


if __name__ == "__main__":
    unittest.main()
