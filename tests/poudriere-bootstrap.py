#!/usr/bin/env python3
"""Filesystem refusal controls; only actual FreeBSD execution proves native use."""
import hashlib
import importlib.util
import os
from pathlib import Path
import stat
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('bootstrap', ROOT/'scripts/poudriere-bootstrap.py')
bootstrap = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bootstrap)


class BootstrapCustody(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.base = Path(temporary.name)
        self.allowed = self.base/'data/.m'
        self.jail = self.allowed/'selected/ref'
        self.jail.mkdir(parents=True)
        self.source = self.base/'source'
        self.source.write_bytes(b'explicit fixture build tool; not a native executable')
        self.source.chmod(0o444)
        self.sha = hashlib.sha256(self.source.read_bytes()).hexdigest()

    def seed(self, root=None):
        return bootstrap.place_tool(root or self.jail, self.allowed, self.source, self.sha)

    def test_private_umask_does_not_make_the_jail_tool_unexecutable(self):
        previous = os.umask(0o077)
        try:
            self.assertEqual(self.seed(), 'seeded')
        finally:
            os.umask(previous)
        tool = self.jail/'.daemonarchy-bootstrap/pkg-static'
        self.assertEqual(tool.read_bytes(), self.source.read_bytes())
        self.assertEqual(stat.S_IMODE(tool.stat().st_mode), 0o555)
        self.assertEqual(stat.S_IMODE(tool.parent.stat().st_mode), 0o755)
        self.assertEqual(self.seed(), 'already-current')
        self.assertFalse((self.jail/'var/db/pkg').exists())

    def test_conflict_is_preserved(self):
        self.seed()
        tool = self.jail/'.daemonarchy-bootstrap/pkg-static'
        tool.chmod(0o644)
        tool.write_bytes(b'previous preserved tool')
        tool.chmod(0o555)
        with self.assertRaises(ValueError):
            self.seed()
        self.assertEqual(tool.read_bytes(), b'previous preserved tool')

    def test_namespace_symlink_does_not_write_outside_jail(self):
        outside = self.base/'outside'
        outside.mkdir()
        (self.jail/'.daemonarchy-bootstrap').symlink_to(outside, target_is_directory=True)
        with self.assertRaises(OSError):
            self.seed()
        self.assertEqual(list(outside.iterdir()), [])

    def test_foreign_root_and_alias_refused_before_writes(self):
        foreign = self.base/'other/ref'
        foreign.mkdir(parents=True)
        alias = self.allowed/'alias/ref'
        alias.parent.mkdir()
        alias.symlink_to(foreign, target_is_directory=True)
        for root in [foreign, alias]:
            with self.subTest(root=root), self.assertRaises(ValueError):
                self.seed(root)
        self.assertEqual(list(foreign.iterdir()), [])

    def test_changed_capture_refused_before_namespace_creation(self):
        self.source.chmod(0o644)
        self.source.write_bytes(b'different tool')
        with self.assertRaises(ValueError):
            self.seed()
        self.assertEqual(list(self.jail.iterdir()), [])

    def test_shared_writable_root_or_input_refused(self):
        self.jail.chmod(0o777)
        with self.assertRaises(ValueError):
            self.seed()
        self.jail.chmod(0o755)
        self.source.chmod(0o666)
        with self.assertRaises(ValueError):
            self.seed()
        self.assertEqual(list(self.jail.iterdir()), [])


if __name__ == '__main__':
    unittest.main()
