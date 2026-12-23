#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Branch coverage for safe-reboot.py with a fake home, a fake farmd probe and a fake reboot command. Touches nothing real."""
import os
import subprocess
import sys
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "safe-reboot.py")


class SafeReboot(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.T = self.tmp.name
        self.proj = os.path.join(self.T, "home", "u", ".claude", "projects", "p")
        os.makedirs(self.proj)
        os.makedirs(os.path.join(self.T, "state"))
        self.transcript = os.path.join(self.proj, "s.jsonl")

    def tearDown(self):
        self.tmp.cleanup()

    def fresh(self):
        open(self.transcript, "w").close()
        os.utime(self.transcript, None)

    def stale(self):
        open(self.transcript, "w").close()
        old = time.time() - 2 * 3600
        os.utime(self.transcript, (old, old))

    def run_guard(self, *args, probe="true", maxd="360", minup="0", reboot=None):
        marker = reboot or os.path.join(self.T, "rebooted")
        if os.path.exists(marker):
            os.remove(marker)
        env = dict(os.environ, USERS="u", HOMES_ROOT=os.path.join(self.T, "home"), STATE_DIR=os.path.join(self.T, "state"),
                   SAFE_REBOOT_CONF="/nonexistent", LOCAL_SOCK=os.path.join(self.T, "none.sock"), REBOOT_CMD="touch " + marker,
                   MIN_UPTIME_MINUTES=minup, MAX_DEFER_MINUTES=maxd, FARMD_PROBE_CMD=probe)
        p = subprocess.run([sys.executable, SCRIPT] + list(args), env=env, capture_output=True, text=True)
        self.out = p.stdout + p.stderr
        return p.returncode

    def rebooted(self, name="rebooted"):
        return os.path.exists(os.path.join(self.T, name))

    def state(self, name):
        return os.path.join(self.T, "state", name)

    def test_check_reports_idle_and_busy(self):
        self.stale()
        self.assertEqual(self.run_guard("--check"), 0)                          # idle host is free
        self.fresh()
        self.assertEqual(self.run_guard("--check"), 1)                          # a transcript written now is busy
        self.assertIn("agent transcript", self.out)                             # ...and says why
        self.stale()
        self.assertEqual(self.run_guard("--check", probe="echo w1 1 0"), 1)     # a running farmd job is busy
        self.assertIn("farmd w1: 1 running", self.out)                          # ...and names the worker
        self.assertEqual(self.run_guard("--check", probe="echo w2 0 3"), 1)     # a queued job is busy
        self.assertEqual(self.run_guard("--check", probe="echo w3 0 0"), 0)     # idle workers are free

    def test_free_host_reboots_and_leaves_a_note(self):
        self.stale()
        self.run_guard()
        self.assertTrue(self.rebooted())
        self.assertGreater(os.path.getsize(self.state("last-reboot.json")), 0)

    def test_busy_host_defers_and_remembers_when_it_began(self):
        self.fresh()
        self.assertEqual(self.run_guard(), 75)
        self.assertFalse(self.rebooted())
        self.assertGreater(os.path.getsize(self.state("first-deferred")), 0)

    def test_deferred_past_the_cap_reboots_anyway_and_says_so(self):
        self.fresh()
        with open(self.state("first-deferred"), "w") as f:
            f.write("%d\n" % (int(time.time()) - 7 * 3600))
        self.run_guard()
        self.assertTrue(self.rebooted())
        note = open(self.state("last-reboot.json")).read()
        self.assertIn('"forced":1', note)
        self.assertIn("agent transcript", note)
        self.assertFalse(os.path.exists(self.state("first-deferred")))          # the deferral clock is cleared

    def test_a_host_that_just_booted_is_left_alone(self):
        self.stale()
        self.run_guard(minup="99999999", reboot=os.path.join(self.T, "rebooted2"))
        self.assertFalse(self.rebooted("rebooted2"))

    def test_dry_run_never_reboots(self):
        self.stale()
        self.assertEqual(self.run_guard("--dry-run"), 0)
        self.assertFalse(self.rebooted())
        self.assertIn("would run", self.out)

    def test_a_conf_file_overrides_the_environment_as_a_sourced_file_did(self):
        self.stale()
        conf = os.path.join(self.T, "conf")
        with open(conf, "w") as f:
            f.write("# comment\nACTIVE_MINUTES=1\nexport MAX_DEFER_MINUTES='5'\n")
        sys.path.insert(0, HERE)
        import importlib.machinery, importlib.util
        spec = importlib.util.spec_from_loader("sr", importlib.machinery.SourceFileLoader("sr", SCRIPT))
        m = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(m)
        cfg = m.load_config({"SAFE_REBOOT_CONF": conf, "ACTIVE_MINUTES": "99", "STATE_DIR": "/x"})
        self.assertEqual(cfg["ACTIVE_MINUTES"], "1")                            # the file wins
        self.assertEqual(cfg["MAX_DEFER_MINUTES"], "5")
        self.assertEqual(cfg["STATE_DIR"], "/x")                                # unset in the file: the environment
        self.assertEqual(cfg["USERS"], "jkh")                                   # unset anywhere: the default


if __name__ == "__main__":
    unittest.main()
