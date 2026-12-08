#!/usr/bin/env python3
"""Only explicitly requested image diagnostics require inspection readers."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BASH = shutil.which('bash')
READERS = ('bsdtar', 'mtype', 'ifind', 'icat', 'istat')


class MasterImageTools(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix='master image tools ')
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.bin = self.root / 'bin'
        self.bin.mkdir()
        self.work = self.root / 'work'
        self.work.mkdir()
        self.trace = self.root / 'commands'
        for name in ('dirname', 'date', 'mkdir'):
            (self.bin / name).symlink_to(shutil.which(name))
        # Readers are command spies: their existence must be checked, not their
        # execution or the content of any real image, during tool preflight.
        for name in (*READERS, 'git', 'xz', 'jq', 'python3', 'sha256sum'):
            self.tool(name)
        (self.bin / 'df').write_text('#!/bin/sh\nprintf "Filesystem 1K-blocks Used Available Capacity Mounted\\nfixture 999999999 0 999999999 0%% /\\n"\n')
        (self.bin / 'df').chmod(0o755)
        (self.bin / 'awk').symlink_to(shutil.which('awk'))

    def tool(self, name):
        target = self.bin / name
        target.write_text('#!/bin/sh\nprintf "%s\\n" ' + name + ' >> "$TOOL_TRACE"\n')
        target.chmod(0o755)

    def run_master(self, step, arch='aarch64', release='1.6.0', dry=False):
        env = dict(os.environ, PATH=str(self.bin), WORK=str(self.work),
                   MAIN_COMMIT='1' * 40, SOURCE_REVISION='2' * 40,
                   PORTS_REVISION='3' * 40, ARCH=arch, RELEASE=release,
                   STATE=str(self.root / 'state.tsv'), TOOL_TRACE=str(self.trace))
        env.pop('MASTER_CONFIG', None)
        args = [BASH, str(ROOT / 'scripts/master-release.sh')]
        if dry:
            args.append('--dry-run')
        return subprocess.run([*args, step], env=env, capture_output=True, text=True, timeout=20)

    def test_optional_diagnostics_refuse_missing_readers_before_commands_or_state(self):
        for name in READERS:
            (self.bin / name).unlink()
        for step in ('inspect', 'verify'):
            with self.subTest(step=step):
                result = self.run_master(step)
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('missing image inspection tools: ' + ' '.join(READERS), result.stderr)
                self.assertFalse(self.trace.exists(), result.stdout + result.stderr)
                self.assertFalse((self.root / 'state.tsv').exists())
                self.assertEqual(list(self.work.iterdir()), [])

    def test_each_missing_arm_reader_is_reported(self):
        for name in READERS:
            with self.subTest(tool=name):
                (self.bin / name).unlink()
                result = self.run_master('inspect')
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('missing image inspection tools: ' + name + '\n', result.stderr)
                self.assertFalse(self.trace.exists())
                self.tool(name)

    def test_available_readers_allow_preflight_without_executing_readers(self):
        result = self.run_master('preflight')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.trace.read_text().splitlines(), ['git'])
        self.assertIn('preflight\tok\t', (self.root / 'state.tsv').read_text())

    def test_operational_preflight_does_not_require_removed_inspection_gates(self):
        for name in READERS:
            (self.bin / name).unlink()
        result = self.run_master('preflight')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(self.trace.read_text().splitlines(), ['git'])

    def test_amd64_does_not_require_arm_readers(self):
        for name in READERS[1:]:
            (self.bin / name).unlink()
        result = self.run_master('preflight', arch='amd64')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        (self.bin / 'bsdtar').unlink()
        result = self.run_master('inspect', arch='amd64')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('missing image inspection tools: bsdtar', result.stderr)

    def test_legacy_preflight_retains_its_tool_requirements(self):
        for name in READERS:
            (self.bin / name).unlink()
        result = self.run_master('preflight', release='1.5.1')
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_dry_run_can_plan_without_local_image_readers(self):
        for name in READERS:
            (self.bin / name).unlink()
        result = self.run_master('preflight', dry=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertFalse(self.trace.exists())
        self.assertFalse((self.root / 'state.tsv').exists())


if __name__ == '__main__':
    unittest.main()
