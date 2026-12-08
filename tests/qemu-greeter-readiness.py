#!/usr/bin/env python3
"""Reproduce the PID-before-Wayland readiness failure without a VM."""
import ast
import json
from pathlib import Path
import shlex
import subprocess
import unittest

SOURCE = ast.parse((Path(__file__).parent / "qemu-desktop.py").read_text())
ROUTINE = compile(ast.Module(body=[node for node in SOURCE.body
    if isinstance(node, ast.FunctionDef) and node.name == "greeter_ready"],
    type_ignores=[]), "<actual-greeter-readiness>", "exec")


class GreeterReadiness(unittest.TestCase):
    def ready(self, result):
        calls = []

        def guest(command):
            calls.append(command)
            if command == "pgrep -u sddm Hyprland":
                return "2224"
            if isinstance(result, Exception):
                raise result
            return json.dumps(result)

        namespace = dict(guest=guest, json=json, shlex=shlex)
        exec(ROUTINE, namespace)
        return namespace["greeter_ready"](), calls

    def test_PID_without_Wayland_is_not_ready(self):
        # The old PID-only predicate succeeds in this exact state. The real
        # failed capture reported an empty socket selection and no display.
        with self.assertRaises(subprocess.CalledProcessError):
            self.ready(subprocess.CalledProcessError(1, "fixture: no Wayland socket"))

    def test_socket_with_no_monitor_is_not_ready(self):
        self.assertFalse(self.ready([])[0])

    def test_zero_sized_monitor_is_not_ready(self):
        self.assertFalse(self.ready([dict(width=0, height=800)])[0])

    def test_ready_compositor_uses_same_greeter_and_runtime(self):
        ready, calls = self.ready([dict(width=1280, height=800)])
        self.assertTrue(ready)
        self.assertIn("-u sddm", calls[1])
        self.assertIn("/var/run/xdg/sddm", calls[1])
        self.assertIn("test -S", calls[1])


if __name__ == "__main__":
    unittest.main()
