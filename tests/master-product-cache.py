#!/usr/bin/env python3
"""Exercise the mastering source cache with real local Git/archive operations."""
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import unittest

HERE = Path(os.environ.get('DAEMONARCHY_TEST_SOURCE', Path(__file__).resolve().parents[1]))


class ProductCache(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.repo = self.root / 'upstream'
        self.repo.mkdir()
        self.git = shutil.which('git')
        self.run_git('init', '-q', str(self.repo))
        self.run_git('-C', str(self.repo), 'config', 'user.name', 'Cache control')
        self.run_git('-C', str(self.repo), 'config', 'user.email', 'cache@example.invalid')
        (self.repo / 'payload').write_text('selected source\n')
        (self.repo / 'run-source').write_text('#!/bin/sh\nexit 0\n')
        (self.repo / 'run-source').chmod(0o755)
        self.run_git('-C', str(self.repo), 'add', 'payload', 'run-source')
        self.run_git('-C', str(self.repo), 'commit', '-qm', 'selected')
        self.commit = self.run_git('-C', str(self.repo), 'rev-parse', 'HEAD').strip()
        self.work = self.root / 'work'
        self.work.mkdir()
        self.product = self.work / ('product-' + self.commit[:12])
        self.clone = Path(str(self.product) + '.git')

    def run_git(self, *args):
        return subprocess.check_output([self.git, *args], text=True, stderr=subprocess.PIPE)

    def fetch(self, env=None, dry=False, mask=-1):
        command = 'source "$1"; WORK="$2"; MAIN_COMMIT="$3"; REPO_URL="$4"; DRY_RUN="$5"; fetch_product'
        return subprocess.run(['bash', '-c', command, 'bash', str(HERE / 'scripts/master-release.sh'),
                               str(self.work), self.commit, str(self.repo), str(dry).lower()],
                              env=env, capture_output=True, text=True, timeout=30, umask=mask)

    def marker(self, value=None):
        self.product.mkdir()
        (self.product / '.selected-commit').write_text((value or self.commit) + '\n')

    def test_empty_cached_directory_is_refused(self):
        self.product.mkdir()
        r = self.fetch()
        self.assertNotEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(list(self.product.iterdir()), [])

    def test_foreign_full_revision_is_refused(self):
        self.marker('f' * 40)
        r = self.fetch()
        self.assertNotEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual((self.product / '.selected-commit').read_text(), 'f' * 40 + '\n')

    def test_symlinked_product_is_refused(self):
        target = self.root / 'foreign'
        target.mkdir()
        (target / '.selected-commit').write_text(self.commit + '\n')
        self.product.symlink_to(target, target_is_directory=True)
        self.assertNotEqual(self.fetch().returncode, 0)
        self.assertTrue(self.product.is_symlink())

    def test_symlinked_marker_is_refused(self):
        self.product.mkdir()
        target = self.root / 'foreign-marker'
        target.write_text(self.commit + '\n')
        (self.product / '.selected-commit').symlink_to(target)
        self.assertNotEqual(self.fetch().returncode, 0)
        self.assertTrue((self.product / '.selected-commit').is_symlink())

    def test_existing_non_directory_is_refused_without_replacement(self):
        self.product.write_text('preserve\n')
        self.assertNotEqual(self.fetch().returncode, 0)
        self.assertEqual(self.product.read_text(), 'preserve\n')

    def test_failed_archive_is_not_published_and_retry_reuses_clone(self):
        bin_dir = self.root / 'bin'
        bin_dir.mkdir()
        spy = bin_dir / 'git'
        spy.write_text('#!' + sys.executable + '\n' + 'import subprocess,sys\n'
                       + 'r=subprocess.run([' + repr(self.git) + ']+sys.argv[1:])\n'
                       + "sys.exit(23 if 'archive' in sys.argv[1:] else r.returncode)\n")
        spy.chmod(0o755)
        env = dict(os.environ, PATH=str(bin_dir) + os.pathsep + os.environ['PATH'])
        r = self.fetch(env=env)
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse(self.product.exists(), 'failed archive must not become a published product')
        self.assertTrue((self.clone / '.git').is_dir(), 'retain the successful clone')
        self.assertTrue(list(self.work.glob('.product-*')), 'retain failed staging evidence')
        r = self.fetch()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual((self.product / 'payload').read_text(), 'selected source\n')
        self.assertEqual((self.product / '.selected-commit').read_text(), self.commit + '\n')

    def test_existing_clone_exports_selected_commit_without_checkout(self):
        self.run_git('clone', '-q', str(self.repo), str(self.clone))
        (self.clone / 'payload').write_text('local uncommitted work\n')
        r = self.fetch()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual((self.product / 'payload').read_text(), 'selected source\n')
        self.assertEqual((self.clone / 'payload').read_text(), 'local uncommitted work\n')

    def test_completed_product_can_be_reused(self):
        r = self.fetch()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(stat.S_IMODE(self.product.stat().st_mode), 0o755)
        before = (self.product / 'payload').stat()
        r = self.fetch()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual((self.product / 'payload').stat().st_mtime_ns, before.st_mtime_ns)

    def test_restrictive_umask_preserves_git_modes(self):
        r = self.fetch(mask=0o077)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(stat.S_IMODE((self.product / 'payload').stat().st_mode), 0o644)
        self.assertEqual(stat.S_IMODE((self.product / 'run-source').stat().st_mode), 0o755)

    def test_dry_run_creates_no_files(self):
        r = self.fetch(dry=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(list(self.work.iterdir()), [])


if __name__ == '__main__':
    unittest.main()
