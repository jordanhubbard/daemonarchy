#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""farmd-deploy.py against a fake ssh (the remote commands run here, in a temporary home) and the unit text of farmd-fleet-service-install.py."""
import importlib.machinery
import importlib.util
import io
import json
import os
import sys
import tarfile
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)


def load(name, file):
    spec = importlib.util.spec_from_loader(name, importlib.machinery.SourceFileLoader(name, os.path.join(HERE, file)))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


deploy = load("farmd_deploy", "farmd-deploy.py")
service = load("farmd_service", "farmd-fleet-service-install.py")


class Deploy(unittest.TestCase):
    def test_install_only_lays_down_binaries_version_launcher_and_config(self):
        with tempfile.TemporaryDirectory() as bindir, tempfile.TemporaryDirectory() as home:
            for n, body in (("farmd", "#!/bin/sh\necho farmd\n"), ("farmctl", "#!/bin/sh\necho farmctl\n"), ("VERSION", "9.9.9\n")):
                with open(os.path.join(bindir, n), "w") as f:
                    f.write(body)
            fake = ["sh", "-c", 'HOME=%s; export HOME; exec sh -c "$1"' % home, "fakessh"]
            rc = deploy.main(["--install-only", "w-test", "6", bindir, "--"] + fake)
            self.assertEqual(rc, 0)
            b = os.path.join(home, "farmd", "bin")
            for n in ("farmd", "farmctl", "farmd-run", "VERSION"):
                self.assertTrue(os.path.exists(os.path.join(b, n)), n)
            self.assertTrue(os.access(os.path.join(b, "farmd"), os.X_OK))      # chmod 755 on everything laid down
            self.assertEqual(open(os.path.join(b, "VERSION")).read(), "9.9.9\n")
            cfg = json.load(open(os.path.join(home, "farmd", "etc", "farmd.json")))
            self.assertEqual(cfg["node"], "w-test")
            self.assertEqual(cfg["max_running"], 6)
            self.assertTrue(cfg["state_dir"].startswith(home))                 # @HOME@ became the worker's home
            self.assertTrue(os.path.isdir(os.path.join(home, "farmd", "state")))

    def test_no_version_file_means_none_is_shipped(self):
        with tempfile.TemporaryDirectory() as bindir, tempfile.TemporaryDirectory() as home:
            for n in ("farmd", "farmctl"):
                open(os.path.join(bindir, n), "w").write("x")
            t = tarfile.open(fileobj=io.BytesIO(deploy.make_tar(bindir)))
            self.assertEqual(sorted(t.getnames()), ["farmctl", "farmd", "farmd-run"])

    def test_a_missing_binary_is_refused(self):
        with tempfile.TemporaryDirectory() as bindir:
            with self.assertRaises(SystemExit):
                deploy.main(["--install-only", "n", "1", bindir, "--", "true"])


class Service(unittest.TestCase):
    def test_quote_escapes_what_systemd_would_expand(self):
        self.assertEqual(service.quote('a"b\\c%d'), '"a\\"b\\\\c%%d"')

    def test_unit_runs_the_supervised_read_only_monitor(self):
        line = service.exec_line_for("/h/bin/farmctl", "/h/farm.json", "10.0.0.5:8099", "28391", "sparky", ["--note", "a=b c"])
        u = service.render_unit(line, "/h")
        self.assertIn("ExecStart=/h/bin/farmctl fleet monitor --farm-config \"/h/farm.json\" --listen 10.0.0.5:8099 --supervise --tunnel-base 28391 --mdns", u)
        self.assertIn('--name "sparky" "--note" "a=b c"', u)
        self.assertIn("Restart=always", u)
        self.assertNotIn("--controls", u)                                      # the page is read-only


if __name__ == "__main__":
    unittest.main()
