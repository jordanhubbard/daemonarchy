#!/usr/bin/env python3
"""The login-to-desktop recorder wiring. The recorder is C++ (pkgs/sysutils/login-trace, with its own cc_test)."""

from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
LIBEXEC = ROOT / "overlay/usr/local/libexec/daemonarchy-installer"
RC = ROOT / "overlay/usr/local/share/daemonarchy-installer/login-trace/daemonarchy_login_trace"


class WiringTests(unittest.TestCase):
    def test_rc_script_parses_and_installer_installs_both_files(self):
        self.assertEqual(subprocess.run(["sh", "-n", str(RC)]).returncode, 0)
        text = RC.read_text()
        self.assertIn("# BEFORE: sddm", text)
        self.assertRegex(text, r"(?m)^# REQUIRE: .*\bldconfig\b")
        self.assertIn('daemonarchy_login_trace_enable:="YES"', text)
        installer = (LIBEXEC / "install").read_text()
        self.assertIn('"$TARGET/usr/local/libexec/daemonarchy-login-trace"', installer)
        self.assertIn('"$TARGET/usr/local/etc/rc.d/daemonarchy_login_trace"', installer)


if __name__ == "__main__":
    unittest.main()
