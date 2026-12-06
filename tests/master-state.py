#!/usr/bin/env python3
"""Mastering checkpoint and dispatch controls; fixture files are not native packages."""
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class MasterState(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix='master checkpoint ')
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.product = self.root / ('product-' + 'a' * 12)
        (self.product / 'scripts').mkdir(parents=True)
        for name in ['origins.sh', 'scripts/build-release-packages.sh', 'scripts/image-build-origins.sh',
                     'scripts/poudriere-bootstrap.py']:
            shutil.copy2(ROOT / name, self.product / name)
        self.configuration = self.root / 'poudriere-etc'
        self.make_configuration = self.configuration / 'poudriere.d'
        self.make_configuration.mkdir(parents=True)
        (self.make_configuration / 'make.conf').write_text('MAKE_JOBS_NUMBER=4\n')
        self.packages = self.root / 'data/packages/jail-ports'
        (self.packages / 'All').mkdir(parents=True)
        self.package = self.packages / 'All/unit-1.pkg'
        self.package.write_bytes(b'fixture package body')
        (self.packages / 'meta.conf').write_text('fixture catalogue metadata')
        (self.packages / 'packagesite.pkg').write_bytes(b'fixture catalogue body')
        self.built = self.root / 'built.txt'
        self.built.write_text('test/unit unit-1\n')
        self.state = self.root / 'state.tsv'
        self.env = dict(os.environ, WORK=str(self.root), MASTER_PRODUCT=str(self.product),
                        MAIN_COMMIT='a' * 40, ARCH='aarch64', RELEASE='1.6.0',
                        JAIL='jail', PTREE='ports', SOURCE_REVISION='b' * 40,
                        PORTS_REVISION='c' * 40, POUDRIERE_ETC=str(self.configuration),
                        POUDRIERE_DATA=str(self.root / 'data'), FROM_SET='prior',
                        PREVIOUS_BUILT='', BUILT_PACKAGES_FILE=str(self.built),
                        ORIGINS_FILE=str(self.root / 'origins'), OVERLAY='',
                        SET_CACHE_DIR=str(self.root / 'sets'),
                        SECUREBOOT_BUNDLE=str(self.root / 'boot.txz'),
                        SECUREBOOT_CERTIFICATE=str(self.root / 'public.pem'),
                        SB_DIR=str(self.root / 'boot'), CHECKOUT_CATALOG=str(self.root / 'checkouts.json'),
                        PACKAGE_REPOSITORY_TAG='fixture-feed', PACKAGE_MIRROR_URLS='',
                        REQUIRE_PACKAGE_MIRROR='yes', FEED_OUT=str(self.root / 'feed'))

    def call(self, operation, env=None):
        return subprocess.run([sys.executable, str(ROOT / 'scripts/master-state.py'), operation,
                               'packages', str(self.state)], env=env or self.env,
                              capture_output=True, text=True)

    def record(self):
        r = self.call('record')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(self.call('check').returncode, 0)

    def test_legacy_stamp_is_not_a_checkpoint(self):
        self.state.write_text('packages\tok\t2026-10-30T00:00:00Z\n')
        self.assertNotEqual(self.call('check').returncode, 0)

    def test_bootstrap_implementation_change_or_loss_refuses_resume(self):
        self.record()
        helper = self.product / 'scripts/poudriere-bootstrap.py'
        original = helper.read_bytes()
        helper.write_bytes(original + b'\n# changed bootstrap selection\n')
        self.assertNotEqual(self.call('check').returncode, 0)
        helper.write_bytes(original)
        self.assertEqual(self.call('check').returncode, 0)
        helper.unlink()
        self.assertNotEqual(self.call('check').returncode, 0)

    def test_unchanged_content_resumes_and_checkpoints_never_claim_qualification(self):
        self.record()
        checkpoint = next(Path(str(self.state) + '.checkpoints').glob('packages.*.json'))
        d = json.loads(checkpoint.read_text())
        self.assertIs(d['qualified'], False)
        self.assertGreater(d['observation']['output_read_bytes'], 0)
        self.assertEqual(len(list(checkpoint.parent.glob('packages.*.json'))), 1)
        self.record()
        self.assertEqual(len(list(checkpoint.parent.glob('packages.*.json'))), 1)

    def test_changed_native_selection_and_options_refuse_resume(self):
        self.record()
        for name, value in [('ARCH', 'amd64'), ('SOURCE_REVISION', 'd' * 40),
                            ('PORTS_REVISION', 'e' * 40), ('JAIL', 'other'),
                            ('PTREE', 'other'), ('MAKE_JOBS_NUMBER', '8')]:
            with self.subTest(name=name):
                self.assertNotEqual(self.call('check', dict(self.env, **{name: value})).returncode, 0)
        (self.make_configuration / 'make.conf').write_text('MAKE_JOBS_NUMBER=8\n')
        self.assertNotEqual(self.call('check').returncode, 0)

    def test_effective_poudriere_configuration_addition_change_and_removal(self):
        self.record()
        for name in ['jail-make.conf', 'ports-make.conf', 'jail-ports-make.conf']:
            with self.subTest(configuration=name):
                path = self.make_configuration / name
                path.write_text('MAKE_JOBS_NUMBER=2\n')
                self.assertNotEqual(self.call('check').returncode, 0)
                path.unlink()
                self.assertEqual(self.call('check').returncode, 0)
        plugins = self.make_configuration / 'hooks/plugins/fixture'
        plugins.mkdir(parents=True)
        makeconf = plugins / 'make.conf'
        makeconf.write_text('MAKE_JOBS_NUMBER=3\n')
        self.assertNotEqual(self.call('check').returncode, 0)
        self.record()
        makeconf.write_text('MAKE_JOBS_NUMBER=2\n')
        self.assertNotEqual(self.call('check').returncode, 0)
        makeconf.unlink()
        self.assertNotEqual(self.call('check').returncode, 0)

    def test_package_and_catalogue_corruption_or_loss_refuse_resume(self):
        self.record()
        original = self.package.read_bytes()
        self.package.write_bytes(b'x' * len(original))
        self.assertNotEqual(self.call('check').returncode, 0)
        self.package.write_bytes(original)
        self.assertEqual(self.call('check').returncode, 0)
        self.package.unlink()
        self.assertNotEqual(self.call('check').returncode, 0)
        self.package.write_bytes(original)
        (self.packages / 'packagesite.pkg').write_bytes(b'changed catalogue')
        self.assertNotEqual(self.call('check').returncode, 0)

    def test_documentation_only_product_revision_reuses_package_work(self):
        self.record()
        other = self.root / ('product-' + 'f' * 12)
        shutil.copytree(self.product, other, copy_function=shutil.copy2)
        (other / 'README.md').write_text('New documentation, unchanged build controls\n')
        e = dict(self.env, MAIN_COMMIT='f' * 40, MASTER_PRODUCT=str(other))
        self.assertEqual(self.call('check', e).returncode, 0)
        (other / 'origins.sh').write_text('changed build selection\n')
        self.assertNotEqual(self.call('check', e).returncode, 0)

    def test_unsafe_checkpoint_redirection_is_refused(self):
        redirected = self.root / 'elsewhere'
        redirected.mkdir()
        Path(str(self.state) + '.checkpoints').symlink_to(redirected)
        self.assertNotEqual(self.call('record').returncode, 0)
        self.assertEqual(list(redirected.iterdir()), [])

    def test_iso_output_and_extra_overlay_are_revalidated(self):
        for path in ['overlay', 'keys', 'secureboot']:
            (self.product / path).mkdir()
        (self.product / 'VERSION').write_text('1.6.0\n')
        (self.product / 'build-iso.sh').write_text('# fixture producer\n')
        extra = self.root / 'extra'
        extra.mkdir()
        (extra / 'setting').write_text('first')
        env = dict(self.env, LIVE_EXTRA_OVERLAY=str(extra), PACKAGE_REPOSITORY_PUBLIC_KEY=str(self.root / 'public.pem'))
        out = self.root / ('out-' + 'a' * 12)
        out.mkdir()
        raw = out / 'fixture.iso'
        for name in ['fixture.iso', 'fixture.iso.sha256', 'fixture.iso.xz', 'fixture.iso.xz.sha256']:
            (out / name).write_bytes(b'fixture image bytes')
        def call(operation):
            return subprocess.run([sys.executable, str(ROOT / 'scripts/master-state.py'), operation,
                                   'iso', str(self.state)], env=env, capture_output=True, text=True)
        r = call('record')
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(call('check').returncode, 0)
        (self.make_configuration / 'make.conf').write_text('MAKE_JOBS_NUMBER=8\n')
        self.assertNotEqual(call('check').returncode, 0)
        (self.make_configuration / 'make.conf').write_text('MAKE_JOBS_NUMBER=4\n')
        self.assertEqual(call('check').returncode, 0)
        raw.write_bytes(b'changed raw image')
        self.assertNotEqual(call('check').returncode, 0)
        raw.write_bytes(b'fixture image bytes')
        self.assertEqual(call('check').returncode, 0)
        (extra / 'setting').write_text('changed')
        self.assertNotEqual(call('check').returncode, 0)

    def test_every_bulk_root_consumer_uses_complete_architecture_selection(self):
        for architecture in ['aarch64', 'amd64']:
            e = dict(self.env, ARCH=architecture)
            r = subprocess.run(['bash', str(ROOT / 'scripts/build-release-packages.sh'), 'origins'],
                               capture_output=True, text=True, env=e)
            self.assertEqual(r.returncode, 0, r.stderr)
            expected = subprocess.check_output(
                ['sh', str(ROOT / 'scripts/image-build-origins.sh'), architecture], text=True)
            self.assertEqual(Path(e['ORIGINS_FILE']).read_text(), expected)
        original = Path(self.env['ORIGINS_FILE']).read_bytes()
        r = subprocess.run(['bash', str(ROOT / 'scripts/build-release-packages.sh'), 'origins'],
                           env=dict(self.env, ARCH='arm64'), capture_output=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertEqual(Path(self.env['ORIGINS_FILE']).read_bytes(), original)

    def test_new_current_bulk_keeps_normal_dependency_checks(self):
        for release, expected in [('1.5.1', ['-S']), ('1.6.0', ['-t', '-w'])]:
            r = subprocess.run(['bash', '-c', 'source "$1"; retention_args', 'bulk-arguments',
                                str(ROOT / 'scripts/build-release-packages.sh')],
                               env=dict(self.env, RELEASE=release), capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertEqual(r.stdout.split(), expected)

    def test_legacy_signing_is_refused_before_any_planned_16_step(self):
        for steps in [['all'], ['feed'], ['secureboot'], ['preflight', 'secureboot']]:
            with self.subTest(steps=steps):
                missing = self.root / 'must-not-be-created'
                r = subprocess.run(['bash', str(ROOT / 'scripts/master-release.sh'), *steps],
                                   env=dict(self.env, WORK=str(missing)), capture_output=True, text=True)
                self.assertNotEqual(r.returncode, 0)
                self.assertIn('operator signing workflow after QA', r.stderr)
                self.assertFalse(missing.exists())

    def test_configured_work_and_architecture_derive_consistent_defaults(self):
        selected = self.root / 'configured-work'
        configuration = self.root / 'master.conf'
        # Paths with spaces are shell-quoted in a real operator configuration.
        import shlex
        configuration.write_text('WORK=' + shlex.quote(str(selected)) + '\nARCH=aarch64\nRELEASE=1.5.1\n')
        env = dict(os.environ)
        for key in ['WORK', 'ARCH', 'RELEASE', 'STATE', 'MASTER_CONFIG', 'POUDRIERE_ETC',
                    'POUDRIERE_DATA', 'PACKAGE_REPOSITORY_TAG', 'CLOSURE_SHARD_TAG',
                    'PACKAGE_MIRROR_URLS', 'BUILT_PACKAGES_FILE', 'ORIGINS_FILE',
                    'SET_CACHE_DIR', 'CHECKOUT_CATALOG', 'ASSETS_DIR', 'FEED_OUT',
                    'SECUREBOOT_BUNDLE']:
            env.pop(key, None)
        env['MAIN_COMMIT'] = 'a' * 40
        r = subprocess.run(['bash', str(ROOT / 'scripts/master-release.sh'), '--config',
                            str(configuration), '--dry-run', 'packages', 'feed', 'iso', 'qa'],
                           env=env, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        for value in ['POUDRIERE_ETC=' + str(selected / 'poudriere-etc'),
                      'POUDRIERE_DATA=' + str(selected / 'poudriere-data'),
                      'ARCH=aarch64', 'TAG=packages-16-aarch64-1.5.1',
                      'EXPECTED_PACKAGE_REPOSITORY_TAG=packages-16-aarch64-1.5.1',
                      'packages-16-aarch64-1.4.1-upstream']:
            self.assertIn(value, r.stdout)

    def test_current_construction_refuses_implicit_historical_pins(self):
        e = dict(self.env, SOURCE_REVISION='', PORTS_REVISION='')
        r = subprocess.run(['bash', str(ROOT / 'scripts/master-release.sh'), 'packages'],
                           env=e, capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn('explicit full product/source/ports revisions', r.stderr)

    def test_unselected_arm_boot_inputs_do_not_inventory_the_working_directory(self):
        for directory in ['overlay', 'keys', 'secureboot']:
            (self.product / directory).mkdir()
        (self.product / 'VERSION').write_text('1.6.0\n')
        (self.product / 'build-iso.sh').write_text('# fixture producer\n')
        unrelated = self.product / 'unselected-local-note'
        unrelated.write_text('first')
        out = self.root / ('out-' + 'a' * 12)
        out.mkdir()
        for suffix in ['.iso', '.iso.sha256', '.iso.xz', '.iso.xz.sha256']:
            (out / ('fixture' + suffix)).write_bytes(b'fixture image bytes')
        env = dict(self.env, SECUREBOOT_BUNDLE='', SECUREBOOT_SIGNATURE='',
                   SECUREBOOT_CERTIFICATE='', PACKAGE_REPOSITORY_PUBLIC_KEY='')

        def call(operation):
            return subprocess.run([sys.executable, str(ROOT / 'scripts/master-state.py'),
                                   operation, 'iso', str(self.state)], cwd=self.product,
                                  env=env, capture_output=True, text=True)

        self.assertEqual(call('record').returncode, 0)
        self.assertEqual(call('check').returncode, 0)
        unrelated.write_text('changed outside selected ISO inputs')
        self.assertEqual(call('check').returncode, 0)

    def test_iso_checkpoint_binds_the_explicit_signature_path_and_body(self):
        for directory in ['overlay', 'keys', 'secureboot']:
            (self.product / directory).mkdir()
        (self.product / 'VERSION').write_text('1.6.0\n')
        (self.product / 'build-iso.sh').write_text('# fixture producer\n')
        out = self.root / ('out-' + 'a' * 12)
        out.mkdir()
        for suffix in ['.iso', '.iso.sha256', '.iso.xz', '.iso.xz.sha256']:
            (out / ('fixture' + suffix)).write_bytes(b'fixture image bytes')
        signature = self.root / 'selected-detached-signature'
        signature.write_bytes(b'fixture signature body')
        env = dict(self.env, ARCH='amd64', SECUREBOOT_SIGNATURE=str(signature),
                   PACKAGE_REPOSITORY_PUBLIC_KEY=str(self.root / 'public.pem'))

        def call(operation):
            return subprocess.run([sys.executable, str(ROOT / 'scripts/master-state.py'),
                                   operation, 'iso', str(self.state)], env=env,
                                  capture_output=True, text=True)

        self.assertEqual(call('record').returncode, 0)
        self.assertEqual(call('check').returncode, 0)
        signature.write_bytes(b'changed signature body')
        self.assertNotEqual(call('check').returncode, 0)
        signature.write_bytes(b'fixture signature body')
        self.assertEqual(call('check').returncode, 0)
        other = self.root / 'other-detached-signature'
        other.write_bytes(signature.read_bytes())
        env['SECUREBOOT_SIGNATURE'] = str(other)
        self.assertNotEqual(call('check').returncode, 0)


class MasterImageTrust(unittest.TestCase):
    """Exercise real controller dispatch with a fixture environment recorder."""

    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix='master image trust ')
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.product = self.root / ('product-' + 'a' * 12)
        self.product.mkdir()
        (self.root / 'evidence').mkdir()
        (self.product / 'build-iso.sh').write_text(
            '#!/bin/sh\nset -eu\n'
            'printf "%s\\n" "${SECUREBOOT_BUNDLE-}" "${SECUREBOOT_SIGNATURE-}" '
            '"${SECUREBOOT_CERTIFICATE-}" >"$OUTDIR/trust-environment"\n')
        self.config = self.root / 'master.conf'
        # Only construction/readback are replaced; main() still derives the
        # defaults and step_iso() forwards the actual assembler environment.
        self.config.write_text(
            'require_image_reader_tools() { :; }\nfetch_product() { :; }\n'
            'step_enabled() { return 0; }\nstate_mark() { :; }\n')
        self.env = dict(os.environ, WORK=str(self.root), MAIN_COMMIT='a' * 40,
                        SOURCE_REVISION='b' * 40, PORTS_REVISION='c' * 40,
                        RELEASE='1.6.0', SB_DIR=str(self.root / 'public-boot'))
        for name in ['SECUREBOOT_BUNDLE', 'SECUREBOOT_SIGNATURE', 'SECUREBOOT_CERTIFICATE',
                     'MASTER_CONFIG', 'STATE']:
            self.env.pop(name, None)
        self.receipt = self.root / ('out-' + 'a' * 12) / 'trust-environment'

    def call(self, architecture, **selection):
        return subprocess.run(['bash', str(ROOT / 'scripts/master-release.sh'),
                               '--config', str(self.config), 'iso'],
                              env=dict(self.env, ARCH=architecture, **selection),
                              capture_output=True, text=True)

    def test_arm_defaults_do_not_inject_amd64_boot_artifacts(self):
        result = self.call('aarch64')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.receipt.read_text().splitlines(), ['', '', ''])

    def test_arm_refuses_each_explicit_unsupported_boot_artifact(self):
        for field in ['SECUREBOOT_BUNDLE', 'SECUREBOOT_SIGNATURE', 'SECUREBOOT_CERTIFICATE']:
            with self.subTest(field=field):
                result = self.call('aarch64', **{field: str(self.root / field)})
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('amd64 only', result.stderr)
                self.assertFalse(self.receipt.exists())

    def test_amd64_preserves_existing_bundle_signature_and_certificate_defaults(self):
        result = self.call('amd64')
        self.assertEqual(result.returncode, 0, result.stderr)
        bundle = self.root / 'public-boot/daemonarchy-1.6.0-boot.txz'
        self.assertEqual(self.receipt.read_text().splitlines(), [str(bundle), str(bundle) + '.sig',
            '/usr/daemonarchy/boot-replacement-candidate-public-20261024/daemonarchy-1.3.1.pem'])

    def test_amd64_forwards_all_three_explicit_public_artifact_paths(self):
        selected = {name: str(self.root / filename) for name, filename in [
            ('SECUREBOOT_BUNDLE', 'selected-boot.txz'),
            ('SECUREBOOT_SIGNATURE', 'detached-signature'),
            ('SECUREBOOT_CERTIFICATE', 'selected-public.pem')]}
        with self.config.open('a') as config:
            config.write(''.join(name + '=' + shlex.quote(value) + '\n'
                                 for name, value in selected.items()))
        result = self.call('amd64')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(self.receipt.read_text().splitlines(), list(selected.values()))


if __name__ == '__main__':
    unittest.main()
