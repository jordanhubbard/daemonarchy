"""Run the original harness's wait paths with real processes, without a VM."""

import argparse
import os
from pathlib import Path
import signal
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(add_help=False)
parser.add_argument("--source", type=Path, default=ROOT / "test-qemu.sh")
arguments, remaining = parser.parse_known_args()
source = arguments.source.read_text()
VM = source[source.index("vm() {\n"):source.index('\necho "==> Installing')]
FINISH = source[source.index('guest "echo $PASSWORD | sudo -S'):]


class QemuExitTests(unittest.TestCase):
    def run_phase(self, phase, mode="exit", code=0, finish=False, timeout=3600):
        temporary = tempfile.TemporaryDirectory(prefix="qemu-exit-")
        self.addCleanup(temporary.cleanup)
        root = Path(temporary.name)
        binary = root / "qemu-fixture"
        binary.write_text(
            "#!/usr/bin/env python3\n"
            "import os,pathlib,signal,sys,time\n"
            "args=sys.argv[1:]\n"
            "log=pathlib.Path(args[args.index('-serial')+1].removeprefix('file:'))\n"
            "log.write_text('FAILED fixture\\n' if os.environ['MODE']=='failed' else '')\n"
            "if os.environ['MODE'] in ('hold','failed'):time.sleep(60)\n"
            "if os.environ['MODE']=='signal':os.kill(os.getpid(),signal.SIGTERM)\n"
            "sys.exit(int(os.environ['CODE']))\n"
        )
        binary.chmod(0o700)
        # Poll faster only in this controller fixture. The production function
        # and its deadline/failure assertions are used verbatim.
        sleeper = root / "sleep"
        sleeper.write_text("#!/bin/sh\nexec python3 -c 'import time; time.sleep(.01)'\n")
        sleeper.chmod(0o700)
        prelude = """set -eu
WORK=$PWD
BOOT_MODE=bios
ARCH=x86_64
VIRGL_RENDER_NODE=
SOUND_TEST=no
machine=q35
accel=
MEM=8G
PASSWORD=fixture
guest() { return 0; }
"""
        invocation = (
            "vm boot.log &\nbooter=$!\nstatus=0\n" + FINISH
            if finish else "vm " + phase + "\n"
        )
        result = subprocess.run(
            ["sh", "-c", prelude + VM + "\n" + invocation],
            cwd=root,
            env=dict(os.environ, PATH=str(root) + os.pathsep + os.environ["PATH"],
                     qemu=str(binary), VM_TIMEOUT=str(timeout), MODE=mode, CODE=str(code)),
            capture_output=True, text=True, timeout=10,
        )
        receipt = root / (phase + ".qemu.exit")
        value = int(receipt.read_text()) if receipt.exists() else None
        return result, value

    def test_install_success_records_zero(self):
        result, status = self.run_phase("install.log")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(status, 0)

    def test_install_failure_records_real_status(self):
        result, status = self.run_phase("install.log", code=23)
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(status, 23)

    def test_installed_boot_success_keeps_all_checks_passed(self):
        result, status = self.run_phase("boot.log", finish=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn("All checks passed", result.stdout)
        self.assertEqual(status, 0)

    def test_installed_boot_failure_cannot_report_all_checks_passed(self):
        result, status = self.run_phase("boot.log", code=29, finish=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn("All checks passed", result.stdout)
        self.assertEqual(status, 29)

    def test_installed_boot_signal_cannot_report_all_checks_passed(self):
        result, status = self.run_phase("boot.log", mode="signal", finish=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertNotIn("All checks passed", result.stdout)
        self.assertEqual(status, 128 + signal.SIGTERM)

    def test_timeout_preserves_failure_and_terminated_process_status(self):
        result, status = self.run_phase("install.log", mode="hold", timeout=1)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("VM timed out", result.stderr)
        self.assertEqual(status, 128 + signal.SIGTERM)

    def test_install_failure_marker_preserves_terminated_process_status(self):
        result, status = self.run_phase("install.log", mode="failed")
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("the install failed", result.stderr)
        self.assertEqual(status, 128 + signal.SIGTERM)


if __name__ == "__main__":
    unittest.main(argv=[sys.argv[0], *remaining])
