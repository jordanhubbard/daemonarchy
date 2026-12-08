#!/usr/bin/env python3
"""Capture diagnostic fault controls; no SSH, QEMU, or native product run."""
import ast
import contextlib
import io
from pathlib import Path
import shlex
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ast.parse((ROOT / "tests/qemu-desktop.py").read_text())
CAPTURE = compile(ast.Module(body=[
    node for node in SOURCE.body
    if isinstance(node, ast.FunctionDef) and node.name == "screenshot"
], type_ignores=[]), "<actual-desktop-screenshot-helper>", "exec")
PNG = b"\x89PNG\r\n\x1a\nfixture payload"


class CaptureFailures(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory(prefix="desktop-capture-control-")
        self.addCleanup(self.directory.cleanup)
        self.work = Path(self.directory.name)

    def capture(self, *, output, error_output, exit_code, owner="sddm"):
        calls = []

        def command(argv, **kwargs):
            # Replace only the SSH transport with a real child that writes both
            # streams and exits. Retention and failure handling run verbatim.
            calls.append(argv)
            code = ("import sys\n"
                    f"sys.stdout.buffer.write({output!r})\n"
                    f"sys.stderr.buffer.write({error_output!r})\n"
                    f"sys.exit({exit_code})\n")
            return subprocess.check_output([sys.executable, "-c", code], **kwargs)

        namespace = dict(work=self.work, port="12345", environment=None,
                         guest=lambda cmd: "42" if owner == "tester" else "",
                         Path=Path, shlex=shlex, tempfile=tempfile, sys=sys,
                         subprocess=SimpleNamespace(check_output=command,
                             CalledProcessError=subprocess.CalledProcessError))
        exec(CAPTURE, namespace)
        with contextlib.redirect_stderr(io.StringIO()):
            namespace["screenshot"]("desktop-greeter.png")
        return calls

    def test_nonzero_keeps_both_streams_and_original_exit(self):
        for text in [b"failed to connect to Wayland\n", b"second distinct error\n"]:
            with self.assertRaises(subprocess.CalledProcessError) as caught:
                self.capture(output=b"partial\x00output", error_output=text, exit_code=23)
            self.assertEqual(caught.exception.returncode, 23)
        logs = list(self.work.glob("*.stderr"))
        self.assertEqual(len(logs), 2)
        self.assertEqual({p.read_bytes() for p in logs},
                         {b"failed to connect to Wayland\n", b"second distinct error\n"})
        for path in logs:
            self.assertEqual(path.with_suffix(".stdout").read_bytes(), b"partial\x00output")
            self.assertEqual(path.stat().st_mode & 0o077, 0)
        self.assertFalse((self.work / "desktop-greeter.png").exists())

    def test_zero_exit_non_png_remains_failed_with_payload(self):
        with self.assertRaisesRegex(AssertionError, "compositor did not return a PNG"):
            self.capture(output=b"not a screenshot", error_output=b"compositor warning\n", exit_code=0)
        log, = self.work.glob("*.stderr")
        self.assertEqual(log.read_bytes(), b"compositor warning\n")
        self.assertEqual(log.with_suffix(".stdout").read_bytes(), b"not a screenshot")
        self.assertFalse((self.work / "desktop-greeter.png").exists())

    def test_png_success_with_warning_preserves_image_and_stderr(self):
        calls = self.capture(output=PNG, error_output=b"capture warning\n", exit_code=0)
        self.assertEqual((self.work / "desktop-greeter.png").read_bytes(), PNG)
        log, = self.work.glob("*.stderr")
        self.assertEqual(log.read_bytes(), b"capture warning\n")
        self.assertEqual(len(calls), 1)
        self.assertIn("sudo -S -u sddm", calls[0][-1])
        self.assertFalse(list(self.work.glob("*.stdout")))

    def test_user_capture_needs_no_greeter_sudo(self):
        calls = self.capture(output=PNG, error_output=b"", exit_code=0, owner="tester")
        self.assertNotIn("sudo", calls[0][-1])
        self.assertIn("/var/run/xdg/tester", calls[0][-1])
        self.assertEqual((self.work / "desktop-greeter.png").read_bytes(), PNG)


if __name__ == "__main__":
    unittest.main()
