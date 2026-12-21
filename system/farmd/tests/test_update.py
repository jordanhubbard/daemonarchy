# SPDX-License-Identifier: BSD-2-Clause
"""Update verification, atomic install and rollback. Keys are throwaway keys generated in a temp dir; no real key is used."""
import os, shutil, subprocess, sys, tarfile, tempfile, unittest
import testutil
from farmd import UPDATE_NAMESPACE, update

PKG = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "farmd")


def keygen(d, name):
    path = os.path.join(d, name)
    subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "test", "-f", path], check=True)
    pub = open(path + ".pub").read().split()
    return path, "farmd-release namespaces=\"%s\" %s %s\n" % (UPDATE_NAMESPACE, pub[0], pub[1])


def sign(key, bundle, namespace=UPDATE_NAMESPACE):
    subprocess.run(["ssh-keygen", "-q", "-Y", "sign", "-f", key, "-n", namespace, bundle], check=True)
    return bundle + ".sig"


def make_bundle(d, version, selftest_fails=False, mismatch=None, evil=None):
    src = os.path.join(d, "src-" + version)
    shutil.copytree(PKG, os.path.join(src, "farmd"), ignore=shutil.ignore_patterns("__pycache__"))
    open(os.path.join(src, "farmd", "VERSION"), "w").write((mismatch or version) + "\n")
    if selftest_fails:
        p = os.path.join(src, "farmd", "__main__.py")
        s = open(p).read().replace("def self_test(state_dir):\n", "def self_test(state_dir):\n    raise RuntimeError('boom')\n")
        open(p, "w").write(s)
    out = os.path.join(d, "farmd-%s.tar" % version)
    with tarfile.open(out, "w") as tf:
        tf.add(os.path.join(src, "farmd"), arcname="farmd")
        if evil:
            ti = tarfile.TarInfo(evil)
            ti.type = tarfile.SYMTYPE; ti.linkname = "/etc"
            tf.addfile(ti)
    return out


class FakeSched:
    def __init__(self):
        self.running, self.draining = {}, False


class FakeFarm:
    def __init__(self):
        self.sched = FakeSched()


class Base(unittest.TestCase):
    def setUp(self):
        self.td = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.td, True)
        self.key, self.signers = keygen(self.td, "k1")
        self.other, _ = keygen(self.td, "k2")
        self.sf = os.path.join(self.td, "allowed_signers")
        open(self.sf, "w").write(self.signers)
        self.feed = os.path.join(self.td, "feed"); os.makedirs(self.feed)
        self.root = os.path.join(self.td, "root"); os.makedirs(self.root)

    def publish(self, version, key=None, **kw):
        b = make_bundle(self.td, version, **kw)
        sig = sign(key or self.key, b)
        shutil.copy(b, self.feed); shutil.copy(sig, self.feed)
        open(os.path.join(self.feed, "latest.json"), "w").write('{"version": "%s"}' % version)
        return b

    def updater(self, version="1.7.0", signers=True, pins=None, drain=False, farm=None):
        cfg = {"url": self.feed, "allowed_signers": self.sf if signers else None, "signer_identity": "farmd-release",
               "pinned_digests": pins, "drain": drain, "max_attempts": 2, "keep": 3, "interval": 0, "install_root": self.root}
        return update.Updater(cfg, farm or FakeFarm(), version=version)

    def current(self):
        return os.path.basename(os.readlink(os.path.join(self.root, "current"))) if os.path.islink(os.path.join(self.root, "current")) else None


class VerifyTests(Base):
    def test_good_signature_installs_atomically(self):
        self.publish("1.7.1")
        u = self.updater()
        r = u.check_now()
        self.assertEqual(r["result"], "installed; restarting", r)
        self.assertTrue(u.restart.is_set())
        self.assertEqual(self.current(), "1.7.1")
        self.assertTrue(os.path.isfile(os.path.join(self.root, "releases", "1.7.1", "farmd", "__main__.py")))
        st = update.read_state(self.root)
        self.assertEqual((st["pending"], st["previous"]), ("1.7.1", None))

    def test_bad_signature_wrong_key_rejected(self):
        self.publish("1.7.1", key=self.other)
        r = self.updater().check_now()
        self.assertEqual((r["result"], r["error"]), ("error", "signature verification failed"))
        self.assertIsNone(self.current())

    def test_tampered_bundle_rejected(self):
        b = self.publish("1.7.1")
        with open(os.path.join(self.feed, os.path.basename(b)), "ab") as f:
            f.write(b"x")
        self.assertIn("signature", self.updater().check_now()["error"])
        self.assertIsNone(self.current())

    def test_wrong_namespace_rejected(self):
        b = make_bundle(self.td, "1.7.1")
        sig = sign(self.key, b, namespace="other@example")
        shutil.copy(b, self.feed); shutil.copy(sig, self.feed)
        open(os.path.join(self.feed, "latest.json"), "w").write('{"version": "1.7.1"}')
        self.assertIn("signature", self.updater().check_now()["error"])

    def test_missing_signature_rejected(self):
        b = self.publish("1.7.1")
        os.unlink(os.path.join(self.feed, os.path.basename(b) + ".sig"))
        self.assertEqual(self.updater().check_now()["result"], "error")
        self.assertIsNone(self.current())

    def test_no_url_means_no_pull_and_no_material_means_plain_version_check(self):
        self.publish("1.7.1")
        u = self.updater(signers=False)
        self.assertEqual(u.state()["verification"], "none")
        u.cfg["url"] = None
        self.assertIn("update.url not set", u.check_now()["error"])
        u.tick()
        self.assertIsNone(self.current())
        u.cfg["url"] = self.feed                                   # LAN trust: unverified, but version-checked and self-tested
        r = u.check_now()
        self.assertEqual(r["result"], "installed; restarting", r)
        self.assertEqual(self.current(), "1.7.1")
        self.assertEqual(update.verify_bundle(os.path.join(self.feed, "farmd-1.7.1.tar"), "1.7.1"), "unverified")

    def test_admin_push_verified_when_configured(self):
        b = make_bundle(self.td, "1.7.1")
        data = open(b, "rb").read()
        import base64
        def signed(key):
            if os.path.exists(b + ".sig"):
                os.unlink(b + ".sig")                  # ssh-keygen would prompt before overwriting
            with open(sign(key, b), "rb") as f:
                return base64.b64encode(f.read()).decode()
        sig = signed(self.key)
        u = self.updater()
        self.assertEqual(u.push(data, "1.7.1", None)["error"], "signature missing")
        bad = signed(self.other)
        self.assertEqual(u.push(data, "1.7.1", bad)["error"], "signature verification failed")
        self.assertIsNone(self.current())
        self.assertEqual(u.push(data, "1.7.0", sig)["error"], "not newer than 1.7.0")
        self.assertEqual(u.push(data, "1.7.1", sig)["result"], "installed; restarting")
        self.assertEqual(self.current(), "1.7.1")

    def test_admin_push_without_verification_on_lan(self):
        b = make_bundle(self.td, "1.7.1")
        u = self.updater(signers=False)
        self.assertEqual(u.push(open(b, "rb").read(), "1.7.1")["result"], "installed; restarting")

    def test_pinned_digest_list(self):
        b = self.publish("1.7.1")
        pins = os.path.join(self.td, "pins")
        open(pins, "w").write("%s 1.7.1  # operator pinned\n" % update.sha256_file(b))
        r = self.updater(signers=False, pins=pins).check_now()
        self.assertEqual(r["result"], "installed; restarting", r)
        shutil.rmtree(self.root); os.makedirs(self.root)
        open(pins, "w").write("%s 1.7.1\n" % ("0" * 64))
        r = self.updater(signers=False, pins=pins).check_now()
        self.assertEqual((r["result"], r["error"]), ("error", "digest is not pinned for version 1.7.1"))

    def test_no_downgrade_and_equal_is_noop(self):
        self.publish("1.6.9")
        self.assertEqual(self.updater().check_now()["result"], "up to date")
        self.publish("1.7.0")
        self.assertEqual(self.updater().check_now()["result"], "up to date")

    def test_replayed_old_bundle_with_forged_version_rejected(self):
        b = make_bundle(self.td, "1.6.0")                      # genuinely signed, genuinely old
        os.rename(b, os.path.join(self.td, "farmd-9.9.9.tar"))
        b = os.path.join(self.td, "farmd-9.9.9.tar")
        shutil.copy(b, self.feed); shutil.copy(sign(self.key, b), self.feed)
        open(os.path.join(self.feed, "latest.json"), "w").write('{"version": "9.9.9"}')
        r = self.updater().check_now()
        self.assertEqual(r["result"], "install failed")
        self.assertIn("does not match", r["error"])
        self.assertIsNone(self.current())

    def test_unsafe_archive_members_rejected(self):
        self.publish("1.7.1", evil="farmd/link")
        r = self.updater().check_now()
        self.assertEqual(r["result"], "install failed")
        self.assertIsNone(self.current())


class InstallRollbackTests(Base):
    def test_failed_selftest_leaves_running_version_untouched(self):
        self.publish("1.7.1")
        self.updater().check_now()                                  # 1.7.1 is current
        self.publish("1.7.2", selftest_fails=True)
        u = self.updater(version="1.7.1")
        r = u.check_now()
        self.assertEqual((r["result"], "self-test failed" in r["error"]), ("install failed", True))
        self.assertEqual(self.current(), "1.7.1")
        self.assertFalse(os.path.exists(os.path.join(self.root, "releases", "1.7.2")))
        self.assertFalse(os.path.exists(os.path.join(self.root, "releases", "1.7.2.new")))
        self.assertIn("1.7.2", update.read_state(self.root)["failed"])
        self.assertEqual(self.updater(version="1.7.1").check_now()["result"], "version previously failed")

    def test_launcher_rolls_back_a_version_that_never_became_healthy(self):
        self.publish("1.7.1"); self.updater(version="1.7.0").check_now()
        update.mark_healthy(self.root)
        self.publish("1.7.2"); self.updater(version="1.7.1").check_now()
        self.assertEqual(self.current(), "1.7.2")
        self.assertEqual(update.launcher_prepare(self.root, 2), "1.7.2")      # attempt 1 (crashes)
        self.assertEqual(update.launcher_prepare(self.root, 2), "1.7.2")      # attempt 2 (crashes)
        self.assertEqual(update.launcher_prepare(self.root, 2), "1.7.1")      # rolled back
        st = update.read_state(self.root)
        self.assertEqual((st["rolled_back"], st["failed"], st["pending"]), ("1.7.2", ["1.7.2"], None))
        self.assertEqual(update.launcher_prepare(self.root, 2), "1.7.1")      # stays put

    def test_healthy_clears_pending_so_no_rollback(self):
        self.publish("1.7.1"); self.updater().check_now()
        update.launcher_prepare(self.root, 2)
        update.mark_healthy(self.root)
        for _ in range(5):
            self.assertEqual(update.launcher_prepare(self.root, 2), "1.7.1")

    def test_installed_release_boots_selftest_in_clean_interpreter(self):
        self.publish("1.7.1"); self.updater().check_now()
        main = os.path.join(self.root, "current", "farmd", "__main__.py")
        r = subprocess.run([sys.executable, "-I", main, "selftest", "--state-dir", tempfile.mkdtemp(dir=self.td)],
                           capture_output=True, text=True)
        self.assertEqual((r.returncode, r.stdout.strip()), (0, "selftest ok 1.7.1"))

    def test_old_releases_pruned_but_previous_kept(self):
        for v in ("1.7.1", "1.7.2", "1.7.3", "1.7.4"):
            self.publish(v); self.updater(version=str(update.parse_version(v)[2] - 1 and "1.7.%d" % (update.parse_version(v)[2] - 1))).check_now()
        rel = sorted(os.listdir(os.path.join(self.root, "releases")))
        self.assertEqual(rel, ["1.7.2", "1.7.3", "1.7.4"])


class GateTests(Base):
    def test_never_updates_while_tasks_run_unless_draining(self):
        self.publish("1.7.1")
        farm = FakeFarm(); farm.sched.running = {"t": {}}
        u = self.updater(farm=farm)
        self.assertEqual(u.check_now()["result"], "waiting for idle")
        self.assertFalse(farm.sched.draining)
        self.assertIsNone(self.current())
        farm.sched.running = {}
        u.nudge()                                                   # last task finished
        self.assertEqual(self.current(), "1.7.1")

    def test_drain_mode_stops_new_work_then_installs_when_idle(self):
        self.publish("1.7.1")
        farm = FakeFarm(); farm.sched.running = {"t": {}}
        u = self.updater(farm=farm, drain=True)
        self.assertEqual(u.check_now()["result"], "draining")
        self.assertTrue(farm.sched.draining)
        self.assertIsNone(self.current())
        farm.sched.running = {}
        u.nudge()
        self.assertEqual(self.current(), "1.7.1")


if __name__ == "__main__":
    unittest.main()
