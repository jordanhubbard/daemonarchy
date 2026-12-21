#!/usr/bin/env python3
"""Tests for the 1.7 installer's plan model (INSTALL-001, PR 1): configuration, catalog, layout, boot entries, plan and
dry-run output. No disk, no network, no subprocess: a plan is data.

Run: python3 tests/installer-plan.py   (also registered as //tests:installer_plan_py)."""
import copy
import io
import json
import pathlib
import contextlib
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).absolute().parents[1]     # not resolve(): under Bazel the runfiles tree holds the files
sys.path.insert(0, str(ROOT / "pkgs" / "sysutils" / "daemonarchy-install"))

from daemonarchy_install import bootentry, catalog, cli, config as cfg, layout, model, plan as planner, render  # noqa: E402

GIB, MIB = model.GIB, model.MIB
SET = "a" * 64
HASH = "$6$salt$" + "x" * 40
PUBKEY = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIexample alice@example"


def config_dict(**over):
    d = {"disk": "nda0", "profile": "base", "confirm_erase": "nda0", "hostname": "box", "timezone": "Europe/Berlin",
         "root_password_hash": HASH,
         "accounts": [{"name": "alice", "password_hash": HASH, "ssh_keys": [PUBKEY], "groups": ["wheel"]}],
         "sources": ["discover", "https://cache.example/dist"], "trusted_keys": ["daemonarchy-release-1:AAAA+/=="]}
    d.update(over)
    return d


def catalog_dict():
    return {"format": catalog.FORMAT, "profiles": [
        {"id": "base", "title": "Base system", "arch": "amd64", "set": SET, "abi": "freebsd16.0-amd64-x", "min_disk_gib": 16},
        {"id": "base-arm", "title": "Base system (arm64)", "arch": "aarch64", "set": "b" * 64, "abi": "freebsd16.0-aarch64-x"}]}


def disk(**over):
    d = dict(name="nda0", size=256 * GIB, model="TestDisk")
    d.update(over)
    return model.Disk(**d)


def set_info(**over):
    d = dict(digest=SET, name="base", version="1.7.0", paths=120, nar_bytes=3 * GIB, arch="amd64",
             abi="freebsd16.0-amd64-x", signature="verified")
    d.update(over)
    return model.SetInfo(**d)


def make_plan(config=None, d=None, info=None, arch="amd64", ram=8 * GIB):
    return planner.build_plan(config or cfg.parse(config_dict()), d or disk(), catalog.parse_catalog(catalog_dict()),
                              info or set_info(), arch, ram)


class ConfigTests(unittest.TestCase):
    def test_defaults_and_values(self):
        c = cfg.parse(config_dict())
        self.assertEqual((c.pool, c.boot_environment, c.esp_mib, c.swap_mib), ("zroot", "default", 1024, 4096))
        self.assertFalse(c.crash_reporting.install_failures or c.crash_reporting.platform_success)
        self.assertEqual(c.accounts[0].name, "alice")

    def test_refusals(self):
        for over, word in [({"disk": "/dev/nda0"}, "disk"), ({"hostname": "bad host"}, "hostname"),
                           ({"root_password_hash": "hunter2"}, "root_password_hash"), ({"pool": "mirror"}, "pool"),
                           ({"esp_mib": 100}, "esp_mib"), ({"compression": "gzip"}, "compression"),
                           ({"timezone": "../etc"}, "timezone"), ({"surprise": 1}, "surprise"),
                           ({"sources": ["ftp://x"]}, "sources"), ({"trusted_keys": ["nokey"]}, "trusted_keys"),
                           ({"accounts": [{"name": "root"}]}, "accounts"), ({"accounts": [{"name": "Bad Name"}]}, "accounts"),
                           ({"accounts": [{"name": "a", "password_hash": "plain"}]}, "password_hash"),
                           ({"accounts": [{"name": "a", "ssh_keys": ["-----BEGIN OPENSSH PRIVATE KEY-----"]}]}, "ssh_keys"),
                           ({"accounts": [{"name": "a"}, {"name": "a"}]}, "duplicate"),
                           ({"network": {"mode": "static"}}, "static"), ({"crash_reporting": {"x": True}}, "crash_reporting")]:
            with self.subTest(over=over), self.assertRaises(cfg.ConfigError) as cm:
                cfg.parse(config_dict(**over))
            self.assertIn(word, str(cm.exception))

    def test_redaction(self):
        shown = json.dumps(cfg.parse(config_dict()).redacted())
        self.assertNotIn(HASH, shown)
        self.assertIn("<set>", shown)

    def test_load_reports_bad_json(self):
        with tempfile.NamedTemporaryFile("w", suffix=".json") as f:
            f.write("{nope")
            f.flush()
            with self.assertRaises(cfg.ConfigError):
                cfg.load(f.name)


class CatalogTests(unittest.TestCase):
    def test_parse_and_select(self):
        profiles = catalog.parse_catalog(catalog_dict())
        self.assertEqual(catalog.select_profile(profiles, "base", "amd64").min_disk, 16 * GIB)
        with self.assertRaises(catalog.CatalogError) as cm:
            catalog.select_profile(profiles, "base", "aarch64")
        self.assertIn("amd64", str(cm.exception))
        with self.assertRaises(catalog.CatalogError) as cm:
            catalog.select_profile(profiles, "nope", "amd64")
        self.assertIn("base", str(cm.exception))

    def test_bad_catalogs(self):
        bad = catalog_dict()
        bad["profiles"][0]["set"] = "xyz"
        for data in (bad, {"format": "other"}, {"format": catalog.FORMAT, "profiles": [
                {"id": "a", "arch": "i386", "set": SET}]}, {"format": catalog.FORMAT, "profiles": [
                {"id": "a", "arch": "amd64", "set": SET}, {"id": "a", "arch": "amd64", "set": SET}]}):
            with self.assertRaises(catalog.CatalogError):
                catalog.parse_catalog(data)

    def test_set_info_sums_and_refuses_mixed_abi(self):
        sm = {"kind": "set", "name": "base", "version": "1", "paths": ["p1", "p2"]}
        pm = {"p1": {"narSize": 10, "abi": "x"}, "p2": {"narSize": 32, "abi": "x"}}
        info = catalog.set_info(SET, sm, pm, "amd64", "verified")
        self.assertEqual((info.paths, info.nar_bytes, info.abi), (2, 42, "x"))
        pm["p2"]["abi"] = "y"
        with self.assertRaises(catalog.CatalogError):
            catalog.set_info(SET, sm, pm, "amd64")
        with self.assertRaises(catalog.CatalogError):
            catalog.set_info(SET, sm, {"p1": pm["p1"]}, "amd64")


class LayoutTests(unittest.TestCase):
    def lay(self, d=None, **over):
        return layout.plan_layout(cfg.parse(config_dict(**over)), d or disk(), 16 * GIB)

    def test_stable_partition_numbers_and_no_bios(self):
        with_swap = self.lay()
        no_swap = self.lay(swap_mib=0)
        self.assertEqual([(p.index, p.type) for p in with_swap.partitions], [(1, "efi"), (2, "freebsd-swap"), (3, "freebsd-zfs")])
        self.assertEqual([(p.index, p.type) for p in no_swap.partitions], [(1, "efi"), (3, "freebsd-zfs")])
        self.assertFalse(any(p.type == "freebsd-boot" for p in with_swap.partitions))

    def test_store_and_home_outside_the_boot_environment(self):
        ds = {d.name: d for d in self.lay().datasets}
        self.assertFalse(ds["nix"].in_boot_environment)
        self.assertTrue(ds["ROOT/default"].in_boot_environment)
        self.assertEqual((ds["ROOT/default"].mountpoint, ds["ROOT/default"].canmount), ("/", "noauto"))

    def test_refusals(self):
        part = model.Partition("nda0p2", GIB, "freebsd-zfs", "/mnt/data")
        for kw, over, word in [({"is_install_medium": True}, {}, "medium"), ({"partitions": (part,)}, {}, "mounted"),
                               ({"size": 10 * GIB}, {}, "at least"), ({}, {"confirm_erase": ""}, "confirm_erase"),
                               ({}, {"confirm_erase": "nda1"}, "confirm_erase"), ({"size": 17 * GIB}, {"esp_mib": 4096, "swap_mib": 8192}, "pool"),
                               ({"name": "nda1"}, {}, "names nda0")]:
            with self.subTest(kw=kw, over=over), self.assertRaises(layout.LayoutError) as cm:
                self.lay(disk(**kw), **over)
            self.assertIn(word, str(cm.exception))

    def test_warnings(self):
        self.assertTrue(any("removable" in w for w in self.lay(disk(removable=True)).warnings))
        self.assertTrue(any("swap" in w for w in self.lay(disk(size=40 * GIB), swap_mib=20480).warnings))


class BootEntryTests(unittest.TestCase):
    def entry(self, **over):
        d = dict(profile="base", generation=2, title="Base (generation 2)", set_digest=SET, kernel="nix/gen-2/kernel",
                 root="zroot/ROOT/default", modules=["nix/gen-2/zfs.ko", "nix/gen-2/opensolaris.ko"], env={"console": "efi,comconsole"})
        d.update(over)
        return bootentry.BootEntry(**d)

    def test_round_trip_and_mountfrom(self):
        e = self.entry(dtb="nix/gen-2/board.dtb", interim=True)
        text = e.render()
        self.assertIn("env vfs.root.mountfrom=zfs:zroot/ROOT/default", text)
        self.assertEqual(bootentry.parse(text), e)
        self.assertEqual((e.name, e.path), ("base-2.conf", "EFI/daemonarchy/entries/base-2.conf"))

    def test_custom_mountfrom_survives(self):
        e = self.entry(env={"vfs.root.mountfrom": "zfs:zroot/ROOT/other"})
        self.assertEqual(bootentry.parse(e.render()), e)

    def test_refusals(self):
        for over in ({"kernel": "/abs/kernel"}, {"kernel": "../up"}, {"title": "two\nlines"}, {"generation": 0},
                     {"set_digest": "short"}, {"root": "zroot"}, {"modules": ["a b"]}, {"env": {"bad name": "x"}}, {"profile": "Bad"}):
            with self.subTest(over=over), self.assertRaises(bootentry.EntryError):
                self.entry(**over)

    def test_parse_refusals(self):
        text = self.entry().render()
        for bad in (text.replace("daemonarchy-boot-entry/1", "x/2"), text + "kernel again\n", text + "bogus line\n",
                    text.replace("root zroot/ROOT/default\n", "")):
            with self.assertRaises(bootentry.EntryError):
                bootentry.parse(bad)


class PlanTests(unittest.TestCase):
    def test_order_and_phases(self):
        p = make_plan()
        ids = [s.id for s in p.steps]
        for a, b in [("preflight", "capacity"), ("capacity", "gpart-destroy"), ("gpart-create", "pool"), ("pool", "mount-root"),
                     ("mount-root", "esp-mount"), ("esp-mount", "fetch-set"), ("fetch-set", "unpack-set"),
                     ("unpack-set", "layout-files"), ("layout-files", "generation"), ("generation", "boot-entry"), ("boot-entry", "configure"),
                     ("accounts", "verify"), ("verify", "esp-unmount"), ("esp-unmount", "pool-export")]:
            self.assertLess(ids.index(a), ids.index(b), (a, b))
        self.assertEqual(len(ids), len(set(ids)))
        phases = [s.phase for s in p.steps]
        self.assertEqual(phases, sorted(phases, key=["start", "disk", "fetch", "install", "loader", "config", "user", "finish"].index))

    def test_only_disk_erasing_steps_are_destructive(self):
        p = make_plan()
        self.assertEqual(p.summary["destructive"], ["capacity", "gpart-destroy"])
        self.assertTrue(all(s.phase in ("disk",) for s in p.steps if s.destructive))

    def test_exec_steps_are_argv_lists(self):
        for s in make_plan().steps:
            if s.kind == "exec":
                self.assertIsInstance(s.argv, list)
                self.assertTrue(all(isinstance(a, str) for a in s.argv))
            else:
                self.assertTrue(s.name and not s.argv)

    def test_commands(self):
        by = {s.id: s for s in make_plan().steps}
        self.assertEqual(by["gpart-add-1"].argv[:8], ["gpart", "add", "-i", "1", "-t", "efi", "-a", "1m"])
        self.assertIn("1024m", by["gpart-add-1"].argv)
        self.assertEqual(by["gpart-add-3"].argv[-1], "nda0")
        self.assertNotIn("-s", by["gpart-add-3"].argv)
        self.assertEqual(by["pool"].argv[-2:], ["zroot", "/dev/nda0p3"])
        self.assertIn("altroot=/mnt", by["pool"].argv)
        self.assertEqual(by["bootfs"].argv[-2:], ["bootfs=zroot/ROOT/default", "zroot"])
        self.assertEqual(by["zfs-nix"].argv[-1], "zroot/nix")

    def test_datasets_are_mounted_one_by_one(self):
        argvs = [s.argv for s in make_plan().steps]
        self.assertNotIn(["zfs", "mount", "-a"], argvs)
        self.assertNotIn(["zfs", "unmount", "-a"], [u for s in make_plan().steps for u in s.undo])
        mounted = [a[2] for a in argvs if a[:2] == ["zfs", "mount"]]
        self.assertEqual(mounted[0], "zroot/ROOT/default")
        self.assertEqual(sorted(mounted[1:]), ["zroot/home", "zroot/nix", "zroot/tmp", "zroot/var/log", "zroot/var/tmp"])

    def test_undo_returns_target_to_clean(self):
        undo = [u for s in reversed(make_plan().steps) for u in s.undo]
        self.assertIn(["zpool", "destroy", "-f", "zroot"], undo)
        self.assertEqual(undo[-1], ["gpart", "destroy", "-F", "nda0"])
        self.assertLess(undo.index(["umount", "/mnt/boot/efi"]), undo.index(["zpool", "destroy", "-f", "zroot"]))

    def test_boot_entry_params(self):
        by = {s.id: s for s in make_plan().steps}
        entry = bootentry.parse(by["boot-entry"].params["entry"])
        self.assertTrue(entry.interim)
        self.assertEqual((entry.root, entry.generation), ("zroot/ROOT/default", 1))
        self.assertEqual(by["interim-loader"].params["dest"], "/mnt/boot/efi/EFI/BOOT/BOOTX64.EFI")
        arm = make_plan(info=set_info(digest="b" * 64, arch="aarch64", abi="freebsd16.0-aarch64-x"), arch="aarch64",
                        config=cfg.parse(config_dict(profile="base-arm")))
        self.assertTrue({s.id: s for s in arm.steps}["interim-loader"].params["dest"].endswith("BOOTAA64.EFI"))

    def test_refusals(self):
        for kwargs, word in [({"arch": "i386"}, "unsupported"), ({"ram": 512 * MIB}, "memory"),
                             ({"info": set_info(digest="c" * 64)}, "catalog"), ({"info": set_info(arch="aarch64")}, "aarch64"),
                             ({"info": set_info(abi="freebsd15.0-amd64-x")}, "ABI"), ({"info": set_info(signature="unverified")}, "signature"),
                             ({"info": set_info(signature="unsigned-dev")}, "allow_unsigned_dev"),
                             ({"info": set_info(nar_bytes=200 * GIB)}, "pool needs"), ({"d": disk(size=8 * GIB)}, "at least")]:
            with self.subTest(kwargs=kwargs), self.assertRaises(planner.PlanError) as cm:
                make_plan(**kwargs)
            self.assertIn(word, str(cm.exception))

    def test_unsigned_development_set_is_marked(self):
        p = make_plan(cfg.parse(config_dict(allow_unsigned_dev=True)), info=set_info(signature="unsigned-dev"))
        self.assertTrue(any("DEVELOPMENT" in w for w in p.warnings))
        self.assertEqual(p.summary["set_signature"], "unsigned-dev")

    def test_partial_set_is_called_out_and_the_manifest_must_match(self):
        self.assertTrue(any("PARTIAL" in w for w in make_plan(info=set_info(name="base-partial")).warnings))
        self.assertFalse(any("PARTIAL" in w for w in make_plan().warnings))
        d = catalog_dict()
        d["profiles"][0]["manifest"] = "cd" * 32
        args = (cfg.parse(config_dict()), disk(), catalog.parse_catalog(d))
        ok = planner.build_plan(*args, set_info(manifest="cd" * 32), "amd64", 8 * GIB)
        rec = {s.id: s for s in ok.steps}["configure"].params["record"]
        self.assertEqual((rec["manifest"], rec["set"]), ("cd" * 32, SET))
        for bad in ("", "ee" * 32):
            with self.assertRaisesRegex(planner.PlanError, "not made from the manifest"):
                planner.build_plan(*args, set_info(manifest=bad), "amd64", 8 * GIB)

    def test_crash_choices_are_stored_not_filed(self):
        c = cfg.parse(config_dict(crash_reporting={"install_failures": True}))
        step = {s.id: s for s in make_plan(c).steps}["crash-settings"]
        self.assertEqual((step.params["install_failures"], step.params["platform_success"]), (True, False))


class RenderAndCliTests(unittest.TestCase):
    def test_dry_run_has_no_secrets(self):
        p = make_plan()
        for out in (render.plan_text(p), render.plan_json(p)):
            self.assertNotIn(HASH, out)
            self.assertNotIn(PUBKEY, out)
        text = render.plan_text(p)
        self.assertIn("dry run: nothing has been changed", text)
        self.assertIn("! ", text)
        self.assertEqual(json.loads(render.plan_json(p))["summary"]["destructive"], ["capacity", "gpart-destroy"])

    def run_cli(self, **over):
        with tempfile.TemporaryDirectory() as t:
            t = pathlib.Path(t)
            files = {"c.json": config_dict(**over.get("config", {})), "d.json": {"disks": [{"name": "nda0", "size": 256 * GIB}]},
                     "cat.json": catalog_dict(), "s.json": {"digest": SET, "name": "base", "version": "1.7.0", "paths": 120,
                                                             "nar_bytes": 3 * GIB, "arch": "amd64", "abi": "freebsd16.0-amd64-x",
                                                             "signature": over.get("signature", "verified")}}
            for n, v in files.items():
                (t / n).write_text(json.dumps(v))
            argv = ["plan", "--config", str(t / "c.json"), "--disks", str(t / "d.json"), "--catalog", str(t / "cat.json"),
                    "--set-info", str(t / "s.json"), "--arch", "amd64", "--ram-mib", "8192"] + over.get("extra", [])
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                rc = cli.main(argv)
            return rc, out.getvalue(), err.getvalue()

    def test_cli_plan(self):
        rc, out, _ = self.run_cli()
        self.assertEqual(rc, 0)
        self.assertIn("Install plan", out)
        rc, out, _ = self.run_cli(extra=["--json"])
        self.assertEqual(json.loads(out)["disk"], "nda0")

    def test_cli_refuses_with_status_2(self):
        rc, out, err = self.run_cli(signature="unverified")
        self.assertEqual((rc, out), (2, ""))
        self.assertIn("install refused", err)
        rc, _, err = self.run_cli(config={"hostname": "bad host"})
        self.assertEqual(rc, 2)
        self.assertIn("hostname", err)

    def test_package_does_not_touch_the_system(self):
        pure = ("model", "config", "catalog", "layout", "bootentry", "plan", "render", "cli")     # not apply, which runs a plan
        src = "".join((ROOT / "pkgs/sysutils/daemonarchy-install/daemonarchy_install" / ("%s.py" % n)).read_text() for n in pure)
        for word in ("import subprocess", "import socket", "urllib", "os.system", "shutil.rmtree"):
            self.assertNotIn(word, src)


if __name__ == "__main__":
    unittest.main()
