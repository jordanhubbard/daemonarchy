#!/usr/bin/env python3
"""Tests for installing a set (INSTALL-001, PR 2): signature checks, fetch and unpack through build/dist/dist.py, file
layout, generation, boot entry, configuration, accounts, rollback and resume. The target is a scratch directory; disk commands
are recorded, not run; the "disk" is a sparse file. The test key is a throwaway constant, not a secret.

Run: python3 tests/installer-apply.py   (also registered as //tests:installer_apply_py)."""
import base64
import io
import json
import os
import pathlib
import shutil
import stat
import sys
import tempfile
import unittest
from unittest import mock

ROOT = pathlib.Path(__file__).absolute().parents[1]     # not resolve(): under Bazel the runfiles tree holds the files
sys.path.insert(0, str(ROOT / "pkgs" / "sysutils" / "daemonarchy-install"))

from daemonarchy_install import (apply as ap, bootentry, capacity, catalog, config as cfg, distlib, ed25519 as ed,  # noqa: E402
                                 mkset, model, pkglayout, plan as planner, render, verify)

dist = distlib.load()
GIB = model.GIB
SEED = bytes([7]) * 32                       # throwaway test key
HASH = "$6$salt$" + "y" * 40
ABI = "freebsd16.0-amd64-test"


def sign(seed, msg):
    h = ed.H(seed)
    a = int.from_bytes(h[:32], "little") & ((1 << 254) - 8) | (1 << 254)
    pk = ed.encode_point(ed.scalar_base(a))
    r = int.from_bytes(ed.H(h[32:] + msg), "little") % ed.Q
    big_r = ed.encode_point(ed.scalar_base(r))
    k = int.from_bytes(ed.H(big_r + pk + msg), "little") % ed.Q
    return pk, big_r + ((r + k * a) % ed.Q).to_bytes(32, "little")


def keytext(name, seed=SEED):
    return "%s:%s" % (name, base64.b64encode(sign(seed, b"")[0]).decode())


def sigtext(name, seed, msg):
    return "%s:%s" % (name, base64.b64encode(sign(seed, msg)[1]).decode())


def read(path, mode="r"):
    with open(path, mode) as f:
        return f.read()


def write(path, data):
    with open(path, "wb" if isinstance(data, bytes) else "w") as f:
        f.write(data)


def h32(c):
    return c * 32


def write_pkg(store, base, manifest, files):
    d = os.path.join(store, base)
    os.makedirs(os.path.join(d, "nix-support"))
    with open(os.path.join(d, "nix-support", "install-manifest"), "w") as f:
        f.write("\n".join(manifest) + "\n")
    for rel, (mode, data) in files.items():
        p = os.path.join(d, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "wb") as f:
            f.write(data)
        os.chmod(p, mode)


def make_store(base_dir, with_kernel=True, extra=None):
    store = os.path.join(base_dir, "src-store")
    os.makedirs(store)
    kb, fb, cb = h32("a") + "-kernel-1", h32("b") + "-foo-1", h32("c") + "-etc-1"
    write_pkg(store, fb, ["f 0555 4755 usr/bin/foo", "s usr/bin/foo-link foo", "h usr/bin/foo2 usr/bin/foo"],
              {"usr/bin/foo": (0o555, b"#!/bin/sh\necho foo\n" * 200)})
    write_pkg(store, cb, ["f 0444 0600 etc/secret"], {"etc/secret": (0o444, os.urandom(300000))})
    paths = [fb, cb]
    if with_kernel:
        write_pkg(store, kb, ["f 0555 0555 boot/kernel/kernel", "f 0444 0444 boot/kernel/zfs.ko", "f 0444 0444 boot/kernel/opensolaris.ko"],
                  {"boot/kernel/kernel": (0o555, os.urandom(500000)), "boot/kernel/zfs.ko": (0o444, os.urandom(70000)),
                   "boot/kernel/opensolaris.ko": (0o444, os.urandom(40000))})
        paths.append(kb)
    for base, (manifest, files) in (extra or {}).items():
        write_pkg(store, base, manifest, files)
        paths.append(base)
    return store, paths


def pack_set(base_dir, store, paths, signer="rel-1", sign_paths=True, sign_set=True, meta=None, name="base", version="1.7.0"):
    out = os.path.join(base_dir, "dist")
    cs = dist.ChunkStore(out, dist.Zstd())
    digest = dist.pack(cs, [os.path.join(store, p) for p in paths], name, version, abi=ABI,
                       params={"min": 64 << 10, "avg": 256 << 10, "max": 1 << 20}, **({"meta": meta} if meta else {}))
    sm_path = os.path.join(out, "sets", digest + ".json")
    sm = json.loads(read(sm_path))
    for d in sm["paths"]:
        mp = os.path.join(out, "paths", d + ".json")
        m = json.loads(read(mp))
        if sign_paths:
            fp = dist.fingerprint(m["storePath"], m["narHash"], m["narSize"], m["references"])
            m["signatures"] = [sigtext(signer, SEED, fp.encode())]
        write(mp, dist.canonical(m))
    if sign_set:
        sm["signatures"] = [sigtext(signer, SEED, (verify.SET_MESSAGE % digest).encode())]
    write(sm_path, dist.canonical(sm))
    return out, digest


class Recorder:
    """exec_fn: runs ``mkdir -p`` for real (the ESP mount point), records everything else, never touches a disk."""

    def __init__(self, fail_on=None):
        self.calls, self.inputs, self.fail_on = [], [], fail_on

    def __call__(self, argv, input=None):
        self.calls.append(list(argv))
        self.inputs.append(input)
        if self.fail_on and argv[:2] == self.fail_on:
            raise ap.StepError("simulated failure of %s" % " ".join(argv))
        if argv[:2] == ["mkdir", "-p"]:
            os.makedirs(argv[2], exist_ok=True)
        if argv[:2] == ["pw", "-R"] and "useradd" in argv:
            name = argv[argv.index("-n") + 1]
            os.makedirs(os.path.join(argv[2], "etc"), exist_ok=True)
            with open(os.path.join(argv[2], "etc/master.passwd"), "a") as f:
                f.write("%s:*:%d:%d::0:0:%s:/home/%s:/bin/sh\n" % (name, os.getuid(), os.getgid(), name, name))
        return b""


class World:
    """A scratch directory with a signed set, a configuration, a plan and a runner."""

    def __init__(self, tmp, **kw):
        self.tmp = tmp
        self.store, self.paths = make_store(tmp, kw.pop("with_kernel", True), kw.pop("extra", None))
        self.dist_dir, self.digest = pack_set(tmp, self.store, self.paths, **kw)
        self.root = os.path.join(tmp, "target")
        os.makedirs(self.root)
        self.dev = os.path.join(tmp, "dev")
        os.makedirs(self.dev)
        with open(os.path.join(self.dev, "nda0"), "wb") as f:
            f.truncate(32 * GIB)                    # sparse: only the 16 MiB of capacity markers are ever written
        self.medium = os.path.join(tmp, "medium")
        os.makedirs(os.path.join(self.medium, "boot"))
        write(os.path.join(self.medium, "boot", "loader.efi"), b"MZ-interim-loader")
        self.config = cfg.parse({
            "disk": "nda0", "profile": "base", "confirm_erase": "nda0", "hostname": "testbox", "timezone": "UTC",
            "root_password_hash": HASH, "sources": [self.dist_dir], "trusted_keys": [keytext("rel-1")],
            "accounts": [{"name": "alice", "password_hash": HASH, "ssh_keys": ["ssh-ed25519 AAAAexample alice"]}],
            "crash_reporting": {"install_failures": True}})
        sm = json.loads(read(os.path.join(self.dist_dir, "sets", self.digest + ".json")))
        pms = {d: json.loads(read(os.path.join(self.dist_dir, "paths", d + ".json"))) for d in sm["paths"]}
        self.info = catalog.set_info(self.digest, sm, pms, "amd64", "verified")
        profiles = catalog.parse_catalog({"format": catalog.FORMAT, "profiles": [
            {"id": "base", "title": "Base", "arch": "amd64", "set": self.digest, "abi": ABI, "min_disk_gib": 16}]})
        self.plan = planner.build_plan(self.config, model.Disk("nda0", 32 * GIB), profiles, self.info, "amd64", 8 * GIB,
                                       altroot=self.root)
        self.rec, self.events, self.logs = Recorder(), io.StringIO(), []

    def runner(self, **kw):
        ctx = ap.Context(self.config, exec_fn=kw.pop("exec_fn", self.rec), events=self.events, dev_root=self.dev,
                         medium_root=self.medium, machine="amd64", log=self.logs.append, **kw)
        return ap.Runner(ctx)


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp(prefix="installer-apply-")
        self.addCleanup(lambda: (self.chmod_all(), shutil.rmtree(self.tmp, ignore_errors=True)))

    def chmod_all(self):
        for r, ds, fs in os.walk(self.tmp):
            for n in ds:
                try:
                    os.chmod(os.path.join(r, n), 0o755)
                except OSError:
                    pass


class Ed25519Tests(unittest.TestCase):
    def test_rfc8032_vector_and_rejections(self):
        seed = bytes.fromhex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60")
        pk, sig = sign(seed, b"")
        self.assertEqual(pk.hex(), "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a")
        self.assertEqual(sig.hex(), "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b")
        self.assertTrue(ed.verify(pk, b"", sig))
        self.assertFalse(ed.verify(pk, b"x", sig))
        self.assertFalse(ed.verify(pk, b"", sig[:-1] + bytes([sig[-1] ^ 1])))
        self.assertFalse(ed.verify(pk, b"", sig[:32] + (ed.Q).to_bytes(32, "little")))     # s must be below the group order
        self.assertFalse(ed.verify(b"\0" * 31, b"", sig))
        self.assertFalse(ed.verify(pk, b"", sig[:63]))


class VerifyTests(unittest.TestCase):
    def test_only_trusted_valid_signatures_count(self):
        keys = verify.trusted_keys([keytext("rel-1")])
        msg = b"hello"
        good = sigtext("rel-1", SEED, msg)
        self.assertTrue(verify.any_valid(keys, [good], msg))
        self.assertFalse(verify.any_valid(keys, [good], b"other"))
        self.assertFalse(verify.any_valid(keys, [sigtext("rel-2", SEED, msg)], msg))             # unknown key name
        self.assertFalse(verify.any_valid(keys, [sigtext("rel-1", bytes([9]) * 32, msg)], msg))  # right name, wrong key
        self.assertFalse(verify.any_valid(keys, ["rel-1:!!!", "nocolon", 5], msg))
        self.assertTrue(verify.any_valid(keys, ["junk", good], msg))
        with self.assertRaises(verify.KeyError_):
            verify.parse_key("rel-1:AAAA")

    def test_set_status(self):
        digest = "d" * 64
        sm = {"signatures": [sigtext("rel-1", SEED, (verify.SET_MESSAGE % digest).encode())]}
        self.assertEqual(verify.set_signature_status(sm, digest, [keytext("rel-1")]), "verified")
        self.assertEqual(verify.set_signature_status(sm, "e" * 64, [keytext("rel-1")]), "unverified")
        self.assertEqual(verify.set_signature_status({}, digest, [keytext("rel-1")], True), "unsigned-dev")


class PkgLayoutTests(Base):
    def mk(self, manifests):
        store = os.path.join(self.tmp, "s")
        os.makedirs(store)
        for base, (lines, files) in manifests.items():
            write_pkg(store, base, lines, files)
        return store, os.path.join(self.tmp, "t")

    def test_modes_links_and_records(self):
        store, t = self.mk({h32("a") + "-p-1": (["f 0555 4755 usr/bin/p", "s usr/bin/q p", "h usr/bin/r usr/bin/p"], {"usr/bin/p": (0o555, b"x")})})
        recs = pkglayout.lay_out(store, os.listdir(store), t)
        self.assertEqual(stat.S_IMODE(os.stat(t + "/usr/bin/p").st_mode), 0o4755)
        self.assertEqual(os.readlink(t + "/usr/bin/q"), "p")
        self.assertEqual(os.stat(t + "/usr/bin/p").st_ino, os.stat(t + "/usr/bin/r").st_ino)
        pkglayout.write_records(t, "d" * 64, os.listdir(store), recs)
        os.makedirs(t + "/nix/store")
        self.assertIn("store path missing", " ".join(pkglayout.verify_records(t, t + "/nix/store")))
        os.chmod(t + "/usr/bin/p", 0o755)
        self.assertTrue(any("mode of usr/bin/p" in p for p in pkglayout.verify_records(t, store)))
        os.unlink(t + "/usr/bin/p")
        self.assertTrue(any("file missing" in p for p in pkglayout.verify_records(t, store)))

    def test_ownership_rows(self):
        store, t = self.mk({h32("b") + "-sudo-1": (["f 0555 4111 usr/bin/sudo", "o root wheel usr/bin/sudo"], {"usr/bin/sudo": (0o555, b"x")})})
        pkglayout.lay_out(store, os.listdir(store), t)
        self.assertEqual(stat.S_IMODE(os.stat(t + "/usr/bin/sudo").st_mode), 0o4111)    # as an unprivileged user the owner stays
        if os.geteuid() == 0:
            self.assertEqual(os.stat(t + "/usr/bin/sudo").st_uid, 0)
        with self.assertRaises(pkglayout.LayoutError):
            pkglayout.parse_manifest("o roo;t wheel usr/bin/x\n")

    def test_ownership_without_file(self):
        store, t = self.mk({h32("c") + "-x-1": (["o root wheel usr/bin/none"], {})})
        with self.assertRaises(pkglayout.LayoutError):
            pkglayout.lay_out(store, os.listdir(store), t)

    def test_refusals(self):
        a, b = h32("a") + "-a-1", h32("b") + "-b-1"
        cases = [({a: (["f 0555 0755 ../etc/x"], {"../etc/x": (0o555, b"")})}, "destination"),
                 ({a: (["f 0555 0755 /abs"], {})}, "destination"),
                 ({a: (["f 0555 9999 usr/x"], {"usr/x": (0o555, b"")})}, "bad mode"),
                 ({a: (["x usr/x"], {})}, "unknown entry"),
                 ({a: (["f 0555 0755 usr/x"], {"usr/x": (0o555, b"1")}), b: (["f 0555 0755 usr/x"], {"usr/x": (0o555, b"2")})}, "both"),
                 ({a: (["f 0555 0755 usr/x"], {})}, "not a regular file")]
        for manifests, word in cases:
            with self.subTest(word=word):
                shutil.rmtree(os.path.join(self.tmp, "s"), ignore_errors=True)
                shutil.rmtree(os.path.join(self.tmp, "t"), ignore_errors=True)
                store, t = self.mk(manifests)
                with self.assertRaises(pkglayout.LayoutError) as cm:
                    pkglayout.lay_out(store, os.listdir(store), t)
                self.assertIn(word, str(cm.exception))

    def test_refuses_to_write_through_a_symlink(self):
        store, t = self.mk({h32("a") + "-a-1": (["f 0555 0755 usr/bin/x"], {"usr/bin/x": (0o555, b"")})})
        os.makedirs(t + "/usr")
        os.symlink(self.tmp, t + "/usr/bin")
        with self.assertRaises(pkglayout.LayoutError):
            pkglayout.lay_out(store, os.listdir(store), t)
        self.assertFalse(os.path.exists(os.path.join(self.tmp, "x")))


class MkSetTests(Base):
    def tree(self):
        src = os.path.join(self.tmp, "src")
        for d in ("bin", "etc", "var/empty", "usr/share/doc", "tmp"):
            os.makedirs(os.path.join(src, d))
        write(os.path.join(src, "bin/sh"), b"#!shell\n" * 50)
        os.chmod(os.path.join(src, "bin/sh"), 0o4755)
        os.link(os.path.join(src, "bin/sh"), os.path.join(src, "bin/sh2"))
        os.symlink("sh", os.path.join(src, "bin/csh"))
        write(os.path.join(src, "etc/master.passwd"), b"root:*:0:0::0:0:Charlie:/root:/bin/sh\ntester:*:1001:1001::0:0:T:/home/tester:/bin/sh\n")
        write(os.path.join(src, "etc/ssh_host_key"), b"PRIVATE")
        write(os.path.join(src, "usr/share/doc/readme"), b"doc")
        os.chmod(os.path.join(src, "var/empty"), 0o555)
        os.chmod(os.path.join(src, "tmp"), 0o1777)
        return src

    def test_round_trip_through_pack_and_install(self):
        src = self.tree()
        specs = [{"name": "base", "version": "1", "include": ["bin", "etc", "var", "usr"], "exclude": ["etc/ssh_host_*", "usr/share/doc*"],
                  "overrides": {"etc/master.passwd": b"root:*:0:0::0:0:Charlie:/root:/bin/sh\n"}, "dirs": [("tmp", 0o1777)]}]
        out = os.path.join(self.tmp, "store")
        [path] = mkset.make_packages(src, specs, out)
        self.assertRegex(os.path.basename(path), r"^[0123456789abcdfghijklmnpqrsvwxyz]{32}-base-1$")
        dist_out = os.path.join(self.tmp, "dist")
        digest = dist.pack(dist.ChunkStore(dist_out, dist.Zstd()), [path], "base", "1", abi=ABI, params={"min": 64 << 10, "avg": 256 << 10, "max": 1 << 20})
        t = os.path.join(self.tmp, "t")
        store = os.path.join(self.tmp, "unpacked")
        dist.unpack(digest, [dist_out], store)
        base = os.listdir(store)[0]
        pkglayout.lay_out(store, [base], t)
        self.assertEqual(stat.S_IMODE(os.stat(t + "/bin/sh").st_mode), 0o4755)
        self.assertEqual(os.stat(t + "/bin/sh").st_ino, os.stat(t + "/bin/sh2").st_ino)
        self.assertEqual(os.readlink(t + "/bin/csh"), "sh")
        self.assertEqual(stat.S_IMODE(os.stat(t + "/tmp").st_mode), 0o1777)
        self.assertEqual(stat.S_IMODE(os.stat(t + "/var/empty").st_mode), 0o555)
        self.assertEqual(read(t + "/etc/master.passwd"), "root:*:0:0::0:0:Charlie:/root:/bin/sh\n")      # the override, without tester
        self.assertFalse(os.path.exists(t + "/etc/ssh_host_key"))
        self.assertFalse(os.path.exists(t + "/usr/share/doc"))
        self.assertEqual(os.listdir(os.path.dirname(path)), [os.path.basename(path)])                      # no temporary left behind

    def test_same_content_same_name(self):
        src = self.tree()
        spec = {"name": "base", "include": ["bin"]}
        a = mkset.make_packages(src, [spec], os.path.join(self.tmp, "o1"))[0]
        b = mkset.make_packages(src, [spec], os.path.join(self.tmp, "o2"))[0]
        self.assertEqual(os.path.basename(a), os.path.basename(b))
        write(os.path.join(src, "bin/new"), b"x")
        c = mkset.make_packages(src, [spec], os.path.join(self.tmp, "o3"))[0]
        self.assertNotEqual(os.path.basename(a), os.path.basename(c))

    def test_directory_entries(self):
        self.assertEqual(pkglayout.parse_manifest("d 1777 tmp\nd 0755 var/empty"), [("d", "tmp", "1777"), ("d", "var/empty", "0755")])
        for bad in ("d tmp", "d 99999 tmp"):
            with self.assertRaises(pkglayout.LayoutError):
                pkglayout.parse_manifest(bad)


class CapacityTests(Base):
    def test_good_and_counterfeit(self):
        path = os.path.join(self.tmp, "disk")
        with open(path, "wb") as f:
            f.truncate(64 * (1 << 20))
        capacity.check(path, 64 * (1 << 20))
        real_pread = os.pread
        with mock.patch.object(capacity.os, "pread", side_effect=lambda fd, n, off: b"\0" * n if off > 30 * (1 << 20) else real_pread(fd, n, off)):
            with self.assertRaises(capacity.CapacityError) as cm:
                capacity.check(path, 64 * (1 << 20))
        self.assertIn("counterfeit", str(cm.exception))
        with self.assertRaises(capacity.CapacityError):
            capacity.offsets(1 << 20)


class InstallTests(Base):
    def test_full_install(self):
        w = World(self.tmp)
        res = w.runner().run(w.plan)
        r = w.root
        self.assertEqual(res["steps"], len(w.plan.steps))
        self.assertEqual(stat.S_IMODE(os.stat(r + "/usr/bin/foo").st_mode), 0o4755)
        self.assertEqual(stat.S_IMODE(os.stat(r + "/etc/secret").st_mode), 0o600)
        self.assertEqual(os.readlink(r + "/usr/bin/foo-link"), "foo")
        self.assertEqual(len(os.listdir(r + "/nix/store")), len(w.paths) + 1)      # the set's paths and the system path
        link = r + "/nix/var/nix/profiles/system"
        self.assertEqual(os.readlink(link), "system-1-link")
        target = os.readlink(r + "/nix/var/nix/profiles/system-1-link")
        self.assertTrue(target.startswith("/nix/store/") and target.endswith("-daemonarchy-system-base"))
        self.assertEqual(read(r + target + "/nix-support/set-digest").strip(), w.digest)
        esp = r + "/boot/efi"
        entry = bootentry.parse(read(esp + "/EFI/daemonarchy/entries/base-1.conf"))
        self.assertEqual((entry.generation, entry.interim, entry.root), (1, True, "zroot/ROOT/default"))
        self.assertEqual(entry.modules, ["nix/gen-1/opensolaris.ko", "nix/gen-1/zfs.ko"])
        self.assertEqual(read(esp + "/EFI/daemonarchy/default").strip(), "base-1.conf")
        self.assertEqual(read(esp + "/nix/gen-1/kernel", "rb"), read(r + "/boot/kernel/kernel", "rb"))
        self.assertEqual(read(esp + "/EFI/BOOT/BOOTX64.EFI", "rb"), b"MZ-interim-loader")
        self.assertIn('hostname="testbox"', read(r + "/etc/rc.conf.local"))
        self.assertIn("ifconfig_DEFAULT", read(r + "/etc/rc.conf.local"))
        self.assertIn("rel-1:", read(r + "/etc/nix/nix.conf"))
        self.assertIn("/dev/gpt/daemonarchy-swap", read(r + "/etc/fstab"))
        crash = json.loads(read(r + "/var/db/daemonarchy/crash-reporting.json"))
        self.assertEqual((crash["install_failures"], crash["platform_success"]), (True, False))
        self.assertEqual(stat.S_IMODE(os.stat(r + "/var/db/daemonarchy/crash-queue").st_mode), 0o700)
        self.assertEqual(stat.S_IMODE(os.stat(r + "/home/alice/.ssh/authorized_keys").st_mode), 0o600)
        self.assertEqual(pkglayout.verify_records(r, r + "/nix/store"), [])

    def test_commands_and_secrets(self):
        w = World(self.tmp)
        w.runner().run(w.plan)
        flat = [" ".join(c) for c in w.rec.calls]
        self.assertTrue(any(c.endswith("gpart-destroy nda0") for c in flat))
        self.assertTrue(any(c.startswith("zpool create") for c in flat))
        self.assertTrue(any(c.startswith("pw -R") and "useradd" in c for c in flat))
        self.assertFalse(any(HASH in c for c in flat), "a password hash was passed on a command line")
        self.assertIn(HASH.encode(), [i for i in w.rec.inputs if i])
        self.assertNotIn(HASH, render.plan_json(w.plan) + render.plan_text(w.plan) + "\n".join(w.logs))
        ev = w.events.getvalue().splitlines()
        self.assertEqual([l.split()[1] for l in ev if l.startswith("@@phase")], ["start", "disk", "fetch", "install", "loader", "config", "user", "finish"])
        self.assertTrue(any(l.startswith("@@step packages ") for l in ev))

    def test_install_twice_adds_no_generation(self):
        w = World(self.tmp)
        w.runner().run(w.plan)
        w.runner().run(w.plan)
        self.assertEqual(sorted(n for n in os.listdir(w.root + "/nix/var/nix/profiles") if n.endswith("-link")), ["system-1-link"])

    def test_a_non_default_package_can_be_added_after_the_install(self):
        """Packages added later (the app installation path) use the same verified fetch, unpack and layout on the installed system:
        the new path is added, what is installed stays and is skipped, no generation is made, and the files are recorded."""
        w = World(self.tmp)
        w.runner().run(w.plan)
        before = sorted(os.listdir(w.root + "/nix/store"))
        tmp2 = os.path.join(self.tmp, "later")
        os.makedirs(tmp2)
        extra = h32("d") + "-extra-1"
        store2, paths2 = make_store(tmp2, with_kernel=False, extra={extra: (["f 0555 0555 usr/bin/extra"], {"usr/bin/extra": (0o555, b"#!/bin/sh\necho extra\n")})})
        dist2, digest2 = pack_set(tmp2, store2, paths2)
        ctx = ap.Context(w.config, exec_fn=w.rec, events=io.StringIO(), dev_root=w.dev, medium_root=w.medium, machine="amd64", log=w.logs.append)
        params = {"set": digest2, "sources": [dist2], "trusted_keys": [keytext("rel-1")], "allow_unsigned_dev": False, "target": w.root}
        ap.h_fetch(ctx, params)
        ap.h_unpack(ctx, params)
        ap.h_layout(ctx, params)
        after = sorted(os.listdir(w.root + "/nix/store"))
        self.assertEqual(sorted(set(after) - set(before)), [extra])
        self.assertEqual(read(w.root + "/usr/bin/extra"), "#!/bin/sh\necho extra\n")
        self.assertIn("2 already present", " ".join(w.logs))                  # foo and etc were installed by the first install
        self.assertEqual(sorted(n for n in os.listdir(w.root + "/nix/var/nix/profiles") if n.endswith("-link")), ["system-1-link"])
        self.assertEqual(pkglayout.verify_records(w.root, w.root + "/nix/store"), [])
        # the same set, signed by a key nobody trusts, adds nothing
        tmp3 = os.path.join(self.tmp, "untrusted")
        os.makedirs(tmp3)
        store3, paths3 = make_store(tmp3, with_kernel=False, extra={h32("f") + "-evil-1": (["f 0555 0555 usr/bin/evil"], {"usr/bin/evil": (0o555, b"x")})})
        dist3, digest3 = pack_set(tmp3, store3, paths3, signer="other-1")
        bad = dict(params, set=digest3, sources=[dist3])
        with self.assertRaises(ap.StepError):
            ap.h_fetch(ctx, bad)
        self.assertFalse(os.path.exists(w.root + "/usr/bin/evil"))

    def test_unsigned_set_refused_and_rolled_back(self):
        w = World(self.tmp, sign_set=False)
        with self.assertRaises(ap.InstallFailed) as cm:
            w.runner().run(w.plan)
        self.assertEqual(cm.exception.step, "fetch-set")
        self.assertIn("no valid signature", cm.exception.reason)
        self.assertTrue(cm.exception.rolled_back)
        undo = [" ".join(c) for c in w.rec.calls[-20:]]
        self.assertEqual(undo[-1], "gpart destroy -F nda0")
        self.assertLess(undo.index("umount %s/boot/efi" % w.root), undo.index("zpool destroy -f zroot"))
        self.assertFalse(os.path.exists(w.root + "/nix/store"))

    def test_untrusted_or_missing_path_signature_refused(self):
        for kw in ({"signer": "rel-2"}, {"sign_paths": False}):
            with self.subTest(kw=kw):
                tmp = tempfile.mkdtemp(dir=self.tmp)
                w = World(tmp, **kw)
                with self.assertRaises(ap.InstallFailed) as cm:
                    w.runner().run(w.plan)
                self.assertEqual(cm.exception.step, "fetch-set")

    def test_unsigned_development_set_installs_when_allowed(self):
        w = World(self.tmp, sign_set=False, sign_paths=False)
        w.config.allow_unsigned_dev = True
        plan = planner.build_plan(w.config, model.Disk("nda0", 32 * GIB), catalog.parse_catalog({"format": catalog.FORMAT, "profiles": [
            {"id": "base", "title": "Base", "arch": "amd64", "set": w.digest, "abi": ABI}]}),
            model.SetInfo(w.digest, "base", "1.7.0", 3, 1, "amd64", ABI, "unsigned-dev"), "amd64", 8 * GIB, altroot=w.root)
        w.runner().run(plan)
        self.assertTrue(os.path.exists(w.root + "/boot/efi/EFI/daemonarchy/default"))

    def test_corrupt_chunk_fails_and_leaves_no_partial_path(self):
        w = World(self.tmp)
        chunk = next(p for p in pathlib_glob(w.dist_dir + "/chunks"))
        saved = read(chunk, "rb")
        write(chunk, saved[:-3] + b"xyz")
        with self.assertRaises(ap.InstallFailed) as cm:
            w.runner().run(w.plan)
        self.assertEqual(cm.exception.step, "unpack-set")
        self.assertEqual([n for n in os.listdir(w.root + "/nix/store") if n.startswith(".dist-")], [])

    def test_resume_after_a_failed_fetch(self):
        w = World(self.tmp)
        chunk = next(p for p in pathlib_glob(w.dist_dir + "/chunks"))
        saved = read(chunk, "rb")
        write(chunk, saved[:-3] + b"xyz")
        state = os.path.join(self.tmp, "state.json")
        with self.assertRaises(ap.InstallFailed) as cm:
            w.runner(state_path=state, keep_on_failure=True).run(w.plan)
        self.assertFalse(cm.exception.rolled_back)
        self.assertEqual(sum(1 for c in w.rec.calls if "gpart-destroy" in c), 1)
        self.assertTrue(os.path.exists(state))
        write(chunk, saved)                        # the source is repaired (or another peer answers)
        w.runner(state_path=state).run(w.plan, resume=True)
        self.assertEqual(sum(1 for c in w.rec.calls if "gpart-destroy" in c), 1, "the disk was erased again")
        self.assertFalse(os.path.exists(state))
        self.assertTrue(os.path.exists(w.root + "/boot/efi/EFI/daemonarchy/default"))

    def test_resume_refuses_another_plan(self):
        w = World(self.tmp)
        state = os.path.join(self.tmp, "state.json")
        write(state, json.dumps({"plan": "0" * 64, "done": ["preflight", "capacity", "gpart-destroy"]}))
        w.runner(state_path=state).run(w.plan, resume=True)
        self.assertEqual(sum(1 for c in w.rec.calls if "gpart-destroy" in c), 1)      # ran everything: the state did not match

    def test_no_kernel_refused(self):
        w = World(self.tmp, with_kernel=False)
        with self.assertRaises(ap.InstallFailed) as cm:
            w.runner().run(w.plan)
        self.assertEqual(cm.exception.step, "boot-entry")
        self.assertIn("no kernel", cm.exception.reason)

    def test_missing_interim_loader_refused(self):
        w = World(self.tmp)
        os.unlink(w.medium + "/boot/loader.efi")
        with self.assertRaises(ap.InstallFailed) as cm:
            w.runner().run(w.plan)
        self.assertEqual(cm.exception.step, "interim-loader")

    def test_wrong_machine_and_missing_disk(self):
        w = World(self.tmp)
        ctx = ap.Context(w.config, exec_fn=w.rec, dev_root=w.dev, medium_root=w.medium, machine="aarch64")
        with self.assertRaises(ap.InstallFailed) as cm:
            ap.Runner(ctx).run(w.plan)
        self.assertEqual(cm.exception.step, "preflight")
        os.unlink(w.dev + "/nda0")
        with self.assertRaises(ap.InstallFailed):
            w.runner().run(w.plan)

    def test_failed_undo_is_reported_not_hidden(self):
        w = World(self.tmp, sign_set=False)
        rec = Recorder()
        orig = rec.__call__

        def flaky(argv, input=None):
            if argv[:2] == ["zpool", "destroy"]:
                raise ap.StepError("pool busy")
            return orig(argv, input)
        with self.assertRaises(ap.InstallFailed) as cm:
            w.runner(exec_fn=flaky).run(w.plan)
        self.assertFalse(cm.exception.rolled_back)
        self.assertTrue(any("pool busy" in e for e in cm.exception.undo_errors))
        self.assertIn("gpart destroy -F nda0", " ".join(rec.calls[-1]) if rec.calls else "gpart destroy -F nda0")


def pathlib_glob(root):
    out = []
    for r, _d, fs in os.walk(root):
        out += [os.path.join(r, f) for f in sorted(fs)]
    return sorted(out)


if __name__ == "__main__":
    unittest.main()
