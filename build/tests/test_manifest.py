#!/usr/bin/env python3
"""Tests for build/closure/manifest.py and mkdist.py: distribution manifests (DIST-002).

Run: python3 build/tests/test_manifest.py   (also registered as //build/tests:manifest_test)."""
import copy
import importlib.util
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).absolute().parents[2]


def load(name, rel):
    spec = importlib.util.spec_from_file_location(name, ROOT / rel)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


sys.path.insert(0, str(ROOT / "build" / "closure"))
mf = load("manifest", "build/closure/manifest.py")
dist = load("dist", "build/dist/dist.py")
mk = load("mkdist", "build/closure/mkdist.py")


def read(path):
    with open(path) as f:
        return f.read()


def read_json(path):
    return json.loads(read(path))


def manifest(name="m", **kw):
    m = {"format": mf.FORMAT, "name": name, "version": "1.0.0", "title": name.title(), "arches": ["amd64", "aarch64"]}
    m.update(kw)
    return m


def ref(r, **kw):
    d = {"ref": r}
    d.update(kw)
    return d


class Dirs(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="mf-")
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.finder = mf.Finder([self.tmp])

    def put(self, m, d=None):
        p = os.path.join(d or self.tmp, m["name"] + mf.SUFFIX)
        with open(p, "w") as f:
            json.dump(m, f)
        return p


class Validation(unittest.TestCase):
    def test_minimal_is_valid(self):
        self.assertEqual(mf.problems_of(manifest()), [])

    def test_reports_every_problem(self):
        bad = {"format": "x", "name": "Bad Name", "version": "one", "arches": ["sparc"], "extra": 1,
               "roots": [{"ref": "pkg:thing"}, {"ref": "port:a/b"}, {"ref": "port:a/b"}]}
        p = mf.problems_of(bad)
        for needle in ("format must be", "name must match", "version must match", "arches must be", "unknown key 'extra'",
                       "title is required", "bad ref", "duplicate ref"):
            self.assertTrue(any(needle in x for x in p), needle + " in " + repr(p))

    def test_refs(self):
        for good in ("bazel://pkgs/core/echo", "bazel://pkgs/core/echo:echo", "port:devel/git", "port:x11-wm/hyprland", "world:members"):
            self.assertEqual(mf.problems_of(manifest(roots=[ref(good)])), [], good)
        for bad in ("bazel:pkgs/core/echo", "port:git", "port:a/b c", "nix:foo", "world:everything", ""):
            self.assertTrue(mf.problems_of(manifest(roots=[ref(bad)])), bad)

    def test_same_ref_for_disjoint_arches_is_allowed(self):
        m = manifest(roots=[ref("port:a/b", arch=["amd64"]), ref("port:a/b", arch=["aarch64"])])
        self.assertEqual(mf.problems_of(m), [])

    def test_floats_and_bad_types_refused(self):
        self.assertTrue(mf.problems_of(manifest(installer={"min_disk_gib": 1.5})))
        self.assertTrue(mf.problems_of(manifest(installer={"min_ram_mib": True})))
        self.assertTrue(mf.problems_of(manifest(default="yes")))
        self.assertTrue(mf.problems_of(manifest(signatures=["nokey"])))
        self.assertTrue(mf.problems_of([]))

    def test_components(self):
        c = {"id": "gpu", "title": "GPU", "when": "hardware:nvidia", "roots": [ref("port:x/y")]}
        self.assertEqual(mf.problems_of(manifest(components=[c])), [])
        self.assertTrue(mf.problems_of(manifest(components=[c, c])))
        self.assertTrue(mf.problems_of(manifest(components=[dict(c, when="sometimes")])))
        self.assertTrue(mf.problems_of(manifest(components=[dict(c, title="")])))

    def test_cannot_include_itself(self):
        self.assertTrue(mf.problems_of(manifest("a", includes=["a"])))


class SchemaFile(unittest.TestCase):
    """The JSON Schema shipped for other tools names exactly the keys and patterns the validator enforces."""

    def test_in_step_with_the_validator(self):
        sch = read_json(ROOT / "build/closure/manifest.schema.json")
        self.assertEqual(set(sch["properties"]), mf.TOP_KEYS)
        self.assertEqual(set(sch["properties"]["installer"]["properties"]), mf.INSTALLER_KEYS)
        self.assertEqual(set(sch["properties"]["components"]["items"]["properties"]), mf.COMPONENT_KEYS)
        self.assertEqual(set(sch["properties"]["roots"]["items"]["properties"]), mf.ROOT_KEYS)
        self.assertEqual(sch["properties"]["format"]["const"], mf.FORMAT)
        self.assertEqual(sch["properties"]["name"]["pattern"], mf.NAME.pattern)
        self.assertEqual(sch["properties"]["roots"]["items"]["properties"]["ref"]["pattern"], mf.REF.pattern)
        self.assertEqual(sch["properties"]["version"]["pattern"], mf.VERSION.pattern)
        self.assertEqual(sorted(sch["required"]), ["arches", "format", "name", "title", "version"])


class Identity(unittest.TestCase):
    def test_digest_ignores_signatures_and_key_order(self):
        m = manifest(roots=[ref("port:a/b")])
        d = mf.digest(m)
        signed = dict(m, signatures=["release:AAAA"])
        self.assertEqual(mf.digest(signed), d)
        reordered = dict(reversed(list(m.items())))
        self.assertEqual(mf.digest(reordered), d)
        self.assertNotEqual(mf.digest(manifest(roots=[ref("port:a/c")])), d)

    def test_canonical_form_is_distpys(self):
        m = manifest(roots=[ref("port:a/b", note="é")])
        self.assertEqual(mf.canonical(m), dist.canonical(m))
        self.assertEqual(mf.digest(m), dist.manifest_digest(m))


class Composition(Dirs):
    def test_include_order_and_dedupe(self):
        self.put(manifest("base", roots=[ref("port:a/one"), ref("port:a/two")]))
        self.put(manifest("desktop", includes=["base"], roots=[ref("port:a/two"), ref("port:a/three")]))
        r = mf.resolve(self.finder, "desktop", "amd64")
        self.assertEqual([x["ref"] for x in r["roots"]], ["port:a/one", "port:a/two", "port:a/three"])
        self.assertEqual({x["ref"]: x["from"] for x in r["roots"]}["port:a/two"], "base")
        self.assertEqual([i["name"] for i in r["includes"]], ["base"])

    def test_diamond_and_cycle(self):
        self.put(manifest("core", roots=[ref("port:a/core")]))
        self.put(manifest("left", includes=["core"]))
        self.put(manifest("right", includes=["core"]))
        self.put(manifest("top", includes=["left", "right"]))
        r = mf.resolve(self.finder, "top", "amd64")
        self.assertEqual([x["ref"] for x in r["roots"]], ["port:a/core"])
        self.assertEqual([i["name"] for i in r["includes"]], ["core", "left", "right"])
        self.put(manifest("x", includes=["y"]))
        self.put(manifest("y", includes=["x"]))
        with self.assertRaises(mf.ManifestError) as cm:
            mf.resolve(self.finder, "x", "amd64")
        self.assertIn("cycle", str(cm.exception))

    def test_arch_filtering(self):
        self.put(manifest("m", roots=[ref("port:a/all"), ref("port:a/x86", arch=["amd64"]), ref("port:a/arm", arch=["aarch64"])]))
        names = lambda a: [x["ref"] for x in mf.resolve(self.finder, "m", a)["roots"]]
        self.assertEqual(names("amd64"), ["port:a/all", "port:a/x86"])
        self.assertEqual(names("aarch64"), ["port:a/all", "port:a/arm"])
        self.put(manifest("only", arches=["amd64"]))
        with self.assertRaises(mf.ManifestError):
            mf.resolve(self.finder, "only", "aarch64")

    def test_exclude_removes_included_roots(self):
        self.put(manifest("base", roots=[ref("port:a/keep"), ref("port:a/drop")]))
        self.put(manifest("slim", includes=["base"], exclude=["port:a/drop"]))
        self.assertEqual([x["ref"] for x in mf.resolve(self.finder, "slim", "amd64")["roots"]], ["port:a/keep"])

    def test_components(self):
        comps = [{"id": "d", "title": "D", "default": True, "roots": [ref("port:c/d")]},
                 {"id": "o", "title": "O", "roots": [ref("port:c/o")]},
                 {"id": "x", "title": "X", "arch": ["amd64"], "default": True, "roots": [ref("port:c/x")]}]
        self.put(manifest("m", roots=[ref("port:a/b")], components=comps))
        refs = lambda r: [x["ref"] for x in r["roots"]]
        self.assertEqual(refs(mf.resolve(self.finder, "m", "amd64")), ["port:a/b", "port:c/d", "port:c/x"])
        self.assertEqual(refs(mf.resolve(self.finder, "m", "aarch64")), ["port:a/b", "port:c/d"])
        self.assertEqual(refs(mf.resolve(self.finder, "m", "amd64", components=["o"])), ["port:a/b", "port:c/o"])
        self.assertEqual(refs(mf.resolve(self.finder, "m", "amd64", components=[])), ["port:a/b"])
        with self.assertRaises(mf.ManifestError):
            mf.resolve(self.finder, "m", "amd64", components=["nope"])

    def test_build_dependencies_are_separate(self):
        self.put(manifest("base", roots=[ref("port:a/run")], build_dependencies=[ref("port:b/bazel")]))
        self.put(manifest("desk", includes=["base"], build_dependencies=[ref("port:b/jdk")]))
        r = mf.resolve(self.finder, "desk", "amd64")
        self.assertEqual([x["ref"] for x in r["roots"]], ["port:a/run"])
        self.assertEqual([(x["ref"], x["from"]) for x in r["build_dependencies"]], [("port:b/bazel", "base"), ("port:b/jdk", "desk")])

    def test_installer_hints_merge(self):
        self.put(manifest("base", installer={"min_disk_gib": 16, "min_ram_mib": 2048}))
        self.put(manifest("desk", includes=["base"], installer={"min_disk_gib": 32, "desktop": True}))
        self.assertEqual(mf.resolve(self.finder, "desk", "amd64")["installer"],
                         {"min_disk_gib": 32, "min_ram_mib": 2048, "desktop": True})

    def test_shadowing_directory_wins(self):
        other = tempfile.mkdtemp(prefix="mf2-")
        self.addCleanup(shutil.rmtree, other, True)
        self.put(manifest("m", roots=[ref("port:a/shipped")]))
        self.put(manifest("m", roots=[ref("port:a/mine")]), other)
        r = mf.resolve(mf.Finder([other, self.tmp]), "m", "amd64")
        self.assertEqual([x["ref"] for x in r["roots"]], ["port:a/mine"])
        self.assertEqual(list(mf.Finder([other, self.tmp]).all()), ["m"])

    def test_missing_manifest_names_the_search_path(self):
        with self.assertRaises(mf.ManifestError) as cm:
            mf.resolve(self.finder, "ghost", "amd64")
        self.assertIn(self.tmp, str(cm.exception))


class Shipped(unittest.TestCase):
    """The base and desktop manifests of this repository are valid and resolve on both architectures."""

    def setUp(self):
        self.finder = mf.Finder([ROOT / "profiles"])

    def test_valid(self):
        names = self.finder.all()
        self.assertIn("base", names)
        self.assertIn("desktop", names)
        for p in names.values():
            mf.load(p)

    def test_desktop_includes_base_and_resolves(self):
        for arch in mf.ARCHES:
            r = mf.resolve(self.finder, "desktop", arch)
            self.assertEqual([i["name"] for i in r["includes"]], ["base"])
            self.assertEqual(r["roots"][0]["ref"], "world:members")
            self.assertTrue(r["installer"]["desktop"])
            self.assertFalse([b for b in r["build_dependencies"] if b["ref"] in [x["ref"] for x in r["roots"]]],
                             "build dependencies must not be runtime roots")


def make_store(tmp, name, content, link=None):
    """A tiny store path: <32 nix32 chars>-<name> holding one file."""
    h = (name.encode().hex() + "0" * 32)[:32].translate(str.maketrans("eotu", "abcd"))
    h = "".join(c if c in dist.NIX32 else "a" for c in h)
    p = os.path.join(tmp, "%s-%s" % (h, name))
    os.makedirs(os.path.join(p, "bin"))
    with open(os.path.join(p, "bin", name), "w") as f:
        f.write(content)
    return p


SMALL = {"min": 1024, "avg": 4096, "max": 16384}


class MkDist(Dirs):
    def setUp(self):
        super().setUp()
        self.stores = tempfile.mkdtemp(prefix="mfs-")
        self.addCleanup(shutil.rmtree, self.stores, True)
        self.a = make_store(self.stores, "alpha", "alpha\n" * 50)
        self.b = make_store(self.stores, "beta", "beta\n" * 50)
        self.c = make_store(self.stores, "gamma", "gamma\n" * 50)
        self.index = {"format": mk.INDEX_FORMAT, "world": ["bazel://w/a"],
                      "packages": {"bazel://w/a": {"store": self.a, "requires": ["port:x/b"]},
                                   "port:x/b": {"store": self.b, "requires": []},
                                   "port:x/c": {"store": self.c, "requires": ["port:x/missing"]}}}
        self.put(manifest("base", roots=[ref("world:members")], default=True))
        self.put(manifest("desk", includes=["base"], roots=[ref("port:x/c")]))

    def test_closure_follows_requires_and_world(self):
        res = mf.resolve(self.finder, "base", "amd64")
        pkgs, missing = mk.closure(res, self.index)
        self.assertEqual([p["ref"] for p in pkgs], ["bazel://w/a", "port:x/b"])
        self.assertEqual(missing, [])
        self.assertTrue(pkgs[0]["root"])
        self.assertFalse(pkgs[1]["root"])

    def test_missing_is_an_error_unless_partial(self):
        res = mf.resolve(self.finder, "desk", "amd64")
        with self.assertRaises(mf.ManifestError) as cm:
            mk.closure(res, self.index)
        self.assertIn("port:x/missing", str(cm.exception))
        pkgs, missing = mk.closure(res, self.index, partial=True)
        self.assertEqual(missing, ["port:x/missing"])
        self.assertEqual(len(pkgs), 3)

    def test_set_records_manifest_and_unpacks(self):
        out = os.path.join(self.tmp, "store")
        os.makedirs(out)
        res = mk.make_set(self.finder, "base", "amd64", self.index, out, "freebsd16.0-amd64-test")
        self.assertEqual(res["packages"], 2)
        sm = read_json(os.path.join(out, "sets", res["set"] + ".json"))
        self.assertEqual(sm["manifest"], {"name": "base", "version": "1.0.0", "digest": mf.digest(self.finder.get("base"))})
        self.assertEqual(sm["name"], "base")
        self.assertEqual(sm["signatures"], [])
        stored = os.path.join(out, "manifests", res["manifest"] + ".json")
        self.assertEqual(mf.digest(read_json(stored)), res["manifest"])
        target = os.path.join(self.tmp, "target")
        r = dist.unpack(res["set"], dist.Sources([out]), target)
        self.assertEqual(r["paths"], 2)
        self.assertEqual(read(os.path.join(target, os.path.basename(self.a), "bin", "alpha")), "alpha\n" * 50)

    def test_partial_set_is_named_partial(self):
        out = os.path.join(self.tmp, "store")
        os.makedirs(out)
        res = mk.make_set(self.finder, "desk", "amd64", self.index, out, "abi", partial=True)
        sm = read_json(os.path.join(out, "sets", res["set"] + ".json"))
        self.assertEqual(sm["name"], "desk-partial")
        self.assertEqual(res["missing"], ["port:x/missing"])

    def test_same_manifest_same_set(self):
        o1, o2 = os.path.join(self.tmp, "s1"), os.path.join(self.tmp, "s2")
        os.makedirs(o1)
        os.makedirs(o2)
        r1 = mk.make_set(self.finder, "base", "amd64", self.index, o1, "abi")
        r2 = mk.make_set(self.finder, "base", "amd64", self.index, o2, "abi")
        self.assertEqual(r1["set"], r2["set"])

    def test_dist_pack_refuses_to_replace_reserved_meta(self):
        store = dist.ChunkStore(os.path.join(self.tmp, "s"), dist.Zstd(3))
        os.makedirs(store.root)
        with self.assertRaises(dist.DistError):
            dist.pack(store, [self.a], "n", "1", meta={"paths": []})

    def test_restricted_packages_stay_off_a_release_set(self):
        """LICENSE_PERMS: no-*-mirror packages are left out of the set (and named in it); no-*-sell ones are packed and marked."""
        self.index["packages"]["port:x/b"]["license_perms"] = ["no-pkg-mirror", "dist-sell"]
        self.index["packages"]["bazel://w/a"]["license_perms"] = ["dist-mirror", "no-dist-sell", "auto-accept"]
        out = os.path.join(self.tmp, "store")
        os.makedirs(out)
        res = mk.make_set(self.finder, "base", "amd64", self.index, out, "abi")
        self.assertEqual((res["packages"], res["paths"]), (1, 1))
        self.assertEqual(res["withheld"], ["port:x/b"])
        self.assertEqual(res["no_sell"], ["bazel://w/a"])
        sm = read_json(os.path.join(out, "sets", res["set"] + ".json"))
        self.assertEqual(sm["name"], "base")
        self.assertEqual(sm["license"], {"withheld": [{"ref": "port:x/b", "name": os.path.basename(self.b)}], "no_sell": ["bazel://w/a"]})
        self.assertEqual(dist.unpack(res["set"], dist.Sources([out]), os.path.join(self.tmp, "t"))["paths"], 1)
        self.assertFalse(os.path.exists(os.path.join(self.tmp, "t", os.path.basename(self.b))))
        # kept on request: a private set, named so that nobody publishes it
        out2 = os.path.join(self.tmp, "private")
        os.makedirs(out2)
        res2 = mk.make_set(self.finder, "base", "amd64", self.index, out2, "abi", include_restricted=True)
        sm2 = read_json(os.path.join(out2, "sets", res2["set"] + ".json"))
        self.assertEqual((res2["paths"], sm2["name"]), (2, "base-private"))
        self.assertEqual(sm2["license"]["private"], ["port:x/b"])
        self.assertNotIn("withheld", sm2["license"])
        # an index may state the lists itself
        del self.index["packages"]["port:x/b"]["license_perms"]
        self.index["no_redistribute"] = ["port:x/b"]
        self.assertEqual(mk.make_set(self.finder, "base", "amd64", self.index, os.path.join(self.tmp, "s3"), "abi")["withheld"], ["port:x/b"])
        # a set with nothing it may carry is an error, not an empty set
        self.index["packages"]["bazel://w/a"]["license_perms"] = ["no-pkg-mirror"]
        with self.assertRaises(mf.ManifestError):
            mk.make_set(self.finder, "base", "amd64", self.index, os.path.join(self.tmp, "s4"), "abi")

    def test_restricted_verb_lists_what_a_publisher_must_not_copy(self):
        import contextlib, io
        self.index["packages"]["port:x/b"]["license_perms"] = ["no-pkg-mirror"]
        self.index["packages"]["port:x/c"]["license_perms"] = ["no-dist-sell"]
        ip = os.path.join(self.tmp, "index.json")
        with open(ip, "w") as f:
            json.dump(self.index, f)
        for argv, want in ((["restricted", "--index", ip], [os.path.basename(self.b)]),
                           (["restricted", "--index", ip, "--no-sell"], [os.path.basename(self.c)])):
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                self.assertEqual(mk.main(argv), 0)
            self.assertEqual(buf.getvalue().split(), want)

    def test_apps_catalog_marks_no_sell_and_names_withheld(self):
        self.put(manifest("lic", includes=["base"], roots=[ref("port:x/b")],
                          optional=[ref("port:x/c", default=False, note="free to mirror, not to sell"), ref("bazel://w/a", default=False, note="not redistributable")]))
        self.index["packages"]["port:x/c"]["requires"] = []
        self.index["packages"]["port:x/c"]["license_perms"] = ["dist-mirror", "no-pkg-sell"]
        self.index["packages"]["bazel://w/a"]["license_perms"] = ["no-dist-mirror"]
        self.index["packages"]["bazel://w/a"]["requires"] = []
        out = os.path.join(self.tmp, "apps")
        os.makedirs(out)
        cat, _ = mk.make_apps(self.finder, ["lic"], "amd64", self.index, out, "abi")
        self.assertEqual([a["name"] for a in cat["apps"]], ["c"])
        self.assertTrue(cat["apps"][0]["no_sell"])
        self.assertEqual(cat["withheld"], [{"name": "a", "packages": [os.path.basename(self.a)]}])

    def test_apps_catalog(self):
        """One set per optional entry and unselected component; the catalog names them; an entry not built yet is reported."""
        self.put(manifest("withopt", includes=["base"], roots=[ref("port:x/b")],
                          optional=[ref("port:x/c", default=False, note="not default; goes with gamma"), ref("port:x/b2", default=False, note="later")],
                          components=[{"id": "extras", "title": "Extras", "description": "more", "default": False, "when": "user",
                                       "roots": [ref("bazel://w/a")]}]))
        self.index["packages"]["port:x/c"]["requires"] = []          # gamma is complete in this index
        out = os.path.join(self.tmp, "apps")
        os.makedirs(out)
        cat, skipped = mk.make_apps(self.finder, ["withopt"], "amd64", self.index, out, "abi")
        self.assertEqual(cat["format"], "daemonarchy-apps/1")
        self.assertEqual(cat["arch"], "amd64")
        self.assertEqual([a["name"] for a in cat["apps"]], ["c", "extras"])
        self.assertEqual(skipped, [{"name": "b2", "missing": ["port:x/b2"]}])
        by = {a["name"]: a for a in cat["apps"]}
        self.assertEqual(by["c"]["kind"], "optional")
        self.assertEqual(by["c"]["category"], "x")
        self.assertEqual(by["c"]["comment"], "not default")
        self.assertEqual(by["extras"]["kind"], "component")
        # each set is in the store, named for its app, and unpacks to its closure
        sm = read_json(os.path.join(out, "sets", by["c"]["set"] + ".json"))
        self.assertEqual((sm["name"], sm["version"]), ("c", "1.0.0"))
        self.assertEqual(sm["app"], {"name": "c", "kind": "optional"})
        target = os.path.join(self.tmp, "t2")
        self.assertEqual(dist.unpack(by["c"]["set"], dist.Sources([out]), target)["paths"], 1)
        em = read_json(os.path.join(out, "sets", by["extras"]["set"] + ".json"))
        self.assertEqual(len(em["paths"]), 2)                       # alpha and its requirement beta
        # the same inputs give the same catalog
        out2 = os.path.join(self.tmp, "apps2")
        os.makedirs(out2)
        cat2, _ = mk.make_apps(self.finder, ["withopt"], "amd64", self.index, out2, "abi")
        self.assertEqual(cat, cat2)
        # two entries of one name are refused
        self.put(manifest("dup", optional=[ref("port:x/c", default=False, note="a"), ref("port:y/c", default=False, note="b")]))
        with self.assertRaises(mf.ManifestError):
            mk.make_apps(self.finder, ["dup"], "amd64", self.index, out, "abi")

    def test_catalog(self):
        a, d = mf.digest(self.finder.get("base")), mf.digest(self.finder.get("desk"))
        cat = mk.catalog(["base:amd64:%s:%s" % ("1" * 64, a), "desk:aarch64:%s:%s" % ("2" * 64, d)], self.finder)
        self.assertEqual(cat["format"], "daemonarchy-profiles/1")
        self.assertEqual([p["id"] for p in cat["profiles"]], ["base-amd64", "desk-aarch64"])
        self.assertTrue(cat["profiles"][0]["default"])
        self.assertEqual(cat["profiles"][0]["manifest"], a)
        with self.assertRaises(mf.ManifestError):
            mk.catalog(["base:amd64:%s:%s" % ("1" * 64, "0" * 64)], self.finder)
        self.put(manifest("other", default=True))
        o = mf.digest(self.finder.get("other"))
        with self.assertRaises(mf.ManifestError):
            mk.catalog(["base:amd64:%s:%s" % ("1" * 64, a), "other:amd64:%s:%s" % ("3" * 64, o)], self.finder)

    def test_catalog_has_the_shape_the_installer_reads(self):
        """The catalog this tool writes has the fields the installer's parser (cc/plan.cc parse_catalog) requires."""
        a = mf.digest(self.finder.get("base"))
        cat = mk.catalog(["base:amd64:%s:%s" % ("1" * 64, a)], self.finder)
        self.assertEqual(cat["format"], "daemonarchy-profiles/1")
        p = cat["profiles"][0]
        self.assertEqual((p["id"], p["arch"], p["set"], p["manifest"]), ("base-amd64", "amd64", "1" * 64, a))
        self.assertTrue(p["title"])

    def test_cli(self):
        out = subprocess.run([sys.executable, str(ROOT / "build/closure/manifest.py"), "validate",
                              str(ROOT / "profiles" / "base.manifest.json")], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stderr)
        bad = os.path.join(self.tmp, "bad.manifest.json")
        with open(bad, "w") as f:
            f.write('{"format": "nope"}')
        out = subprocess.run([sys.executable, str(ROOT / "build/closure/manifest.py"), "validate", bad],
                             capture_output=True, text=True)
        self.assertEqual(out.returncode, 1)
        self.assertIn("FAIL", out.stderr)


if __name__ == "__main__":
    unittest.main()
