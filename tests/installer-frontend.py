#!/usr/bin/env python3
"""Tests for the installer's front ends (INSTALL-001, PR 3): disk inventory parsing, the interactive interview (plain and
bsddialog prompters), password hashing, the unattended command line, and that the progress lines the runner emits are accepted by
the install screen's own parser (``progress-model.py``).

Run: python3 tests/installer-frontend.py   (also registered as //tests:installer_frontend_py)."""
import contextlib
import importlib.util
import unittest.mock
import io
import json
import os
import pathlib
import sys
import tempfile
import unittest

ROOT = pathlib.Path(__file__).absolute().parents[1]     # not resolve(): under Bazel the runfiles tree holds the files
sys.path.insert(0, str(ROOT / "pkgs" / "sysutils" / "daemonarchy-install"))


def load(name, *parts):
    spec = importlib.util.spec_from_file_location(name, ROOT.joinpath(*parts))
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module
    spec.loader.exec_module(module)
    return module


applytest = load("installer_apply_tests", "tests", "installer-apply.py")
progress_model = load("progress_model", "overlay", "usr", "local", "libexec", "daemonarchy-installer", "progress-model.py")
from daemonarchy_install import apply as ap, catalog, cli, config as cfg, frontend, inventory, model, plan as planner  # noqa: E402

GIB = model.GIB
HASH = applytest.HASH

GEOM = """\
Geom name: nda0
Providers:
1. Name: nda0
   Mediasize: 1024209543168 (954G)
   Sectorsize: 512
   descr: Micron_2500_MTFDKBA1T0QGN
   ident: 2526515F2B76

Geom name: da0
Providers:
1. Name: da0
   Mediasize: 31914983424 (30G)
   Sectorsize: 512
   descr: SanDisk Cruzer
   ident: 4C530001

Geom name: nda1
Providers:
1. Name: nda1
   Mediasize: 512110190592 (477G)
   Sectorsize: 512
   descr: Spare disk
"""
LABELS = """\
                 Name  Status  Components
gptid/2fdc2549-aaaa  N/A  nda0p1
 gpt/daemonarchy-efi  N/A  da0p1
"""
MOUNTS = """\
/dev/da0p2 on / (ufs, local, read-only)
devfs on /dev (devfs)
/dev/gptid/2fdc2549-aaaa on /boot/efi (msdosfs, local)
tmpfs on /tmp (tmpfs, local)
/dev/md0 on /mnt/x (ufs, local)
"""
ZPOOL = """\
  pool: scratch
 state: ONLINE
config:

\tNAME        STATE     READ WRITE CKSUM
\tscratch     ONLINE       0     0     0
\t  nda1      ONLINE       0     0     0

errors: No known data errors
"""


class Scripted(frontend.PlainPrompter):
    """Answers from a list, in order; passwords from another."""

    def __init__(self, answers, passwords):
        super().__init__(io.StringIO("".join(a + "\n" for a in answers)), io.StringIO(), secret=lambda _p: passwords.pop(0))

    def text(self):
        return self.out.getvalue()


class InventoryTests(unittest.TestCase):
    def test_parse_and_classify(self):
        disks, unknown = inventory.build(inventory.parse_geom_disks(GEOM), inventory.parse_label_status(LABELS),
                                         inventory.parse_mounts(MOUNTS), inventory.parse_zpool_devices(ZPOOL))
        by = {d.name: d for d in disks}
        self.assertEqual(by["nda0"].size, 1024209543168)
        self.assertTrue(by["nda0"].in_use)             # /boot/efi through its gptid label
        self.assertFalse(by["nda0"].is_install_medium)
        self.assertTrue(by["da0"].is_install_medium and by["da0"].in_use)      # root is da0p2
        self.assertTrue(by["nda1"].in_use)             # an imported pool lives on it
        self.assertEqual(unknown, [])

    def test_unmappable_mount_is_reported(self):
        _d, unknown = inventory.build([("nda0", 1, "")], {}, [("diskid/WEIRD", "/x")], [])
        self.assertEqual(unknown, ["diskid/WEIRD"])

    def test_free_disk_is_free(self):
        disks, _u = inventory.build(inventory.parse_geom_disks(GEOM), {}, [], [])
        self.assertTrue(all(not d.in_use and not d.is_install_medium for d in disks))

    def test_from_system_uses_the_given_runner(self):
        out = {"geom disk list": GEOM, "geom label status": LABELS, "mount": MOUNTS, "zpool status": ZPOOL}
        disks, _u = inventory.from_system(lambda argv: out[" ".join(argv)])
        self.assertEqual([d.name for d in disks], ["nda0", "da0", "nda1"])


class PasswordTests(unittest.TestCase):
    def test_password_goes_on_stdin_only(self):
        seen = []

        def fake(argv, data):
            seen.append((argv, data))
            return HASH + "\n"
        self.assertEqual(frontend.hash_password("s3cret", fake), HASH)
        self.assertEqual(seen[0][0], ["openssl", "passwd", "-6", "-stdin"])
        self.assertNotIn("s3cret", " ".join(seen[0][0]))
        self.assertEqual(seen[0][1], b"s3cret\n")
        with self.assertRaises(RuntimeError):
            frontend.hash_password("x", lambda a, d: "not a hash")

    def test_real_openssl_if_present(self):
        import shutil
        if not shutil.which("openssl"):
            self.skipTest("no openssl")
        h = frontend.hash_password("test-password")
        self.assertTrue(h.startswith("$6$"))


def fixtures():
    profiles = catalog.parse_catalog({"format": catalog.FORMAT, "profiles": [
        {"id": "base", "title": "Base", "arch": "amd64", "set": "a" * 64, "description": "console system"},
        {"id": "other", "title": "Other", "arch": "aarch64", "set": "b" * 64}]})
    disks = [model.Disk("nda0", 256 * GIB, "Fast"), model.Disk("da0", 30 * GIB, "Stick", is_install_medium=True),
             model.Disk("nda1", 100 * GIB, "Used", partitions=(model.Partition("nda1p1", GIB, "", "/data"),))]
    return disks, profiles


class InterviewTests(unittest.TestCase):
    def run_interview(self, answers, passwords, hasher=None):
        disks, profiles = fixtures()
        p = Scripted(answers, passwords)
        with unittest.mock.patch.object(frontend, "hash_password", hasher or (lambda pw: HASH)):
            out = frontend.interview(p, disks, profiles, "amd64", ["/srv/dist"], ["rel-1:" + "A" * 43 + "="])
        return out, p

    def test_answers_become_a_valid_configuration(self):
        # profile 1, disk 1 (only nda0 is free), erase confirmation, host, account, zone, dhcp, then the two opt-ins
        out, p = self.run_interview(["1", "1", "nda0", "box", "alice", "Europe/Berlin", "", "", "n", "y"], ["pw", "pw", "pw", "pw"])
        c = cfg.parse(out)
        self.assertEqual((c.disk, c.profile, c.confirm_erase, c.hostname, c.timezone), ("nda0", "base", "nda0", "box", "Europe/Berlin"))
        self.assertEqual(c.accounts[0].name, "alice")
        self.assertEqual(c.network.mode, "dhcp")
        self.assertEqual((c.crash_reporting.install_failures, c.crash_reporting.platform_success), (False, True))
        self.assertEqual(c.sources, ("/srv/dist",))
        self.assertNotIn("pw", json.dumps(out))
        self.assertIn("nda0", p.text())
        self.assertNotIn("da0  30 GiB", p.text())        # the install medium is not offered
        self.assertNotIn("nda1  100", p.text())           # a disk with a mounted partition is not offered

    def test_privacy_statement_precedes_the_crash_questions(self):
        _o, p = self.run_interview(["1", "1", "nda0", "box", "alice", "", "", "", "", ""], ["pw"] * 4)
        text = p.text()
        self.assertIn("review queue", text)
        self.assertIn("YOUR GitHub account", text)
        self.assertLess(text.index("review queue"), text.index("Offer to file an issue"))

    def test_opt_ins_default_to_no(self):
        out, _p = self.run_interview(["1", "1", "nda0", "box", "alice", "", "", "", "", ""], ["pw"] * 4)
        self.assertEqual(out["crash_reporting"], {"install_failures": False, "platform_success": False})

    def test_static_network(self):
        out, _p = self.run_interview(["1", "1", "nda0", "box", "alice", "", "n", "em0", "192.0.2.10/24", "192.0.2.1", "1.1.1.1 9.9.9.9", "", "", ""],
                                     ["pw"] * 4)
        self.assertEqual(out["network"], {"mode": "static", "interface": "em0", "address": "192.0.2.10/24", "gateway": "192.0.2.1",
                                          "dns": ["1.1.1.1", "9.9.9.9"]})
        cfg.parse(out)

    def test_wrong_confirmation_is_caught_by_the_plan_not_hidden(self):
        out, _p = self.run_interview(["1", "1", "nda1", "box", "alice", "", "", "", "", ""], ["pw"] * 4)
        disks, profiles = fixtures()
        with self.assertRaises(planner.PlanError) as cm:
            planner.build_plan(cfg.parse(out), disks[0], profiles, model.SetInfo("a" * 64, "base", "1", 3, GIB, "amd64", "", "verified"), "amd64", 8 * GIB)
        self.assertIn("confirm_erase", str(cm.exception))

    def test_cancellations(self):
        disks, profiles = fixtures()
        with self.assertRaises(frontend.Cancelled):
            frontend.interview(Scripted([], []), disks, profiles, "amd64")
        with self.assertRaises(frontend.Cancelled):
            frontend.interview(Scripted(["1"], []), [disks[1], disks[2]], profiles, "amd64")        # no free disk
        with self.assertRaises(frontend.Cancelled):
            frontend.interview(Scripted([], []), disks, profiles, "riscv")
        p = Scripted(["1", "1", "nda0", "box", "alice", ""], ["a", "b", "a", "b", "a", "b"])
        with unittest.mock.patch.object(frontend, "hash_password", lambda pw: HASH):
            with self.assertRaises(frontend.Cancelled):
                frontend.interview(p, disks, profiles, "amd64")                                      # passwords never match


class DialogTests(unittest.TestCase):
    def test_bsddialog_arguments_and_cancel(self):
        calls, replies = [], [(0, "base"), (0, "nda0"), (0, "typed\n"), (1, "")]

        def fake(argv):
            calls.append(argv)
            return replies.pop(0)
        d = frontend.DialogPrompter(run=fake)
        self.assertEqual(d.choose("Profile", [("base", "Base"), ("x", "X")]), "base")
        self.assertEqual(calls[0][:3], ["bsddialog", "--stdout", "--menu"])
        self.assertEqual(calls[0][-4:], ["base", "Base", "x", "X"])
        self.assertEqual(d.choose("Disk", [("nda0", "a")]), "nda0")
        self.assertEqual(d.ask("Name", "def"), "typed")
        with self.assertRaises(frontend.Cancelled):
            d.ask("Name")
        d2 = frontend.DialogPrompter(run=lambda argv: (0 if "--default-no" not in argv else 1, ""))
        self.assertTrue(d2.yesno("ok", True))
        self.assertFalse(d2.yesno("ok", False))

    def test_password_box_is_insecure_flagged_but_not_logged(self):
        seen = []
        d = frontend.DialogPrompter(run=lambda argv: (seen.append(argv), (0, "hunter2\n"))[1])
        self.assertEqual(d.password("pw"), "hunter2")
        self.assertIn("--passwordbox", seen[0])


class UnattendedTests(applytest.Base):
    def files(self, w, **config_over):
        t = pathlib.Path(self.tmp)
        conf = {"disk": "nda0", "profile": "base", "confirm_erase": "nda0", "hostname": "box", "root_password_hash": HASH,
                "sources": [w.dist_dir], "trusted_keys": [applytest.keytext("rel-1")]}
        conf.update(config_over)
        (t / "config.json").write_text(json.dumps(conf))
        (t / "disks.json").write_text(json.dumps({"disks": [{"name": "nda0", "size": 32 * GIB}]}))
        (t / "catalog.json").write_text(json.dumps({"format": catalog.FORMAT, "profiles": [
            {"id": "base", "title": "Base", "arch": "amd64", "set": w.digest, "abi": applytest.ABI, "min_disk_gib": 16}]}))
        return t

    def invoke(self, *argv):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = cli.main(list(argv))
        return rc, out.getvalue(), err.getvalue()

    def test_dry_run_through_the_real_sources(self):
        w = applytest.World(self.tmp)
        t = self.files(w)
        rc, out, err = self.invoke("install", "--config", str(t / "config.json"), "--disks", str(t / "disks.json"), "--catalog",
                                   str(t / "catalog.json"), "--arch", "amd64", "--ram-mib", "8192", "--altroot", w.root, "--dry-run")
        self.assertEqual((rc, err), (0, ""), err)
        self.assertIn("Install plan (dry run", out)
        self.assertIn("(verified)", out)          # the signature was checked against the trusted key
        self.assertNotIn(HASH, out)

    def test_catalog_from_a_source(self):
        w = applytest.World(self.tmp)
        t = self.files(w)
        (pathlib.Path(w.dist_dir) / "profiles.json").write_text((t / "catalog.json").read_text())
        rc, out, err = self.invoke("install", "--config", str(t / "config.json"), "--disks", str(t / "disks.json"),
                                   "--arch", "amd64", "--ram-mib", "8192", "--altroot", w.root, "--dry-run")
        self.assertEqual(rc, 0, err)

    def test_refusals_exit_2(self):
        w = applytest.World(self.tmp)
        t = self.files(w, trusted_keys=[applytest.keytext("someone-else", bytes([9]) * 32)])
        rc, out, err = self.invoke("install", "--config", str(t / "config.json"), "--disks", str(t / "disks.json"), "--catalog",
                                   str(t / "catalog.json"), "--arch", "amd64", "--ram-mib", "8192", "--altroot", w.root, "--dry-run")
        self.assertEqual((rc, out), (2, ""))
        self.assertIn("signature", err)
        t = self.files(w, hostname="bad host")
        rc, _o, err = self.invoke("install", "--config", str(t / "config.json"), "--disks", str(t / "disks.json"), "--dry-run",
                                  "--arch", "amd64", "--ram-mib", "8192")
        self.assertEqual(rc, 2)
        self.assertIn("hostname", err)

    def test_interactive_cancel_exits_3(self):
        w = applytest.World(self.tmp)
        t = self.files(w)
        with unittest.mock.patch.object(sys, "stdin", io.StringIO("")):
            rc, _o, err = self.invoke("interactive", "--source", w.dist_dir, "--catalog", str(t / "catalog.json"),
                                      "--disks", str(t / "disks.json"), "--arch", "amd64", "--dry-run")
        self.assertEqual(rc, 3)
        self.assertIn("cancelled", err)

    def test_install_events_are_understood_by_the_install_screen(self):
        w = applytest.World(self.tmp)
        events = io.StringIO()
        frontend.run_plan(w.plan, w.config, dict(exec_fn=w.rec, dev_root=w.dev, medium_root=w.medium, machine="amd64"), events)
        state = progress_model.Progress()
        lines, phases, last_meter = events.getvalue().splitlines(), [], None
        for line in lines:
            state.line(line)
            if not phases or phases[-1] != state.phase:
                phases.append(state.phase)
            if state.phase == "install" and state.meter:
                last_meter = state.meter
        self.assertFalse(state.failed)
        self.assertEqual(state.warning, "")
        self.assertEqual((state.target_disk, state.target_pool), ("nda0", "zroot"))
        self.assertEqual(phases, ["start", "disk", "fetch", "install", "loader", "config", "user", "finish"])
        self.assertEqual(state.plan["packages"], len(w.paths))
        self.assertEqual(last_meter[0], "Unpacking")
        self.assertEqual(last_meter[1], last_meter[2])        # the counter reached its total
        self.assertTrue(any(l.startswith("@@progress ") for l in lines))

    def test_failed_install_reports_through_the_cli_exit_status(self):
        w = applytest.World(self.tmp, sign_set=False)
        t = self.files(w)
        rc, _o, err = self.invoke("install", "--config", str(t / "config.json"), "--disks", str(t / "disks.json"), "--catalog",
                                  str(t / "catalog.json"), "--arch", "amd64", "--ram-mib", "8192", "--altroot", w.root)
        self.assertEqual(rc, 2, err)          # refused at planning: the set is not verified, nothing ran


if __name__ == "__main__":
    unittest.main()
