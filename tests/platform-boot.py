#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Pi 4 firmware staging, installer handoff and producer refusals.

Regular-file fixtures with a nonbootable loader; these do not qualify Pi
booting. Set DAEMONARCHY_PI4_FIRMWARE_ZIP (and _SHA256) to the pinned pftf
release ZIP to stage the real firmware as well.
"""
import copy
import importlib.util
import io
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile

REPO = Path(__file__).resolve().parents[1]
LIBEXEC = REPO / 'overlay/usr/local/libexec/daemonarchy-installer'
HELPER = LIBEXEC / 'platform-boot.py'
spec = importlib.util.spec_from_file_location('platform_boot', HELPER)
boot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(boot)
# pftf RPi4 UEFI v1.53, the firmware the physical Pi 4 booted in 2026-11/12;
# the publisher's GitHub release digest.
PFTF_V153_SHA256 = 'ca9973e2a7a546b3df871cfb7382e656829114b6dfa424f40dc67cc90a217d88'


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def snapshot(root):
    return {p.relative_to(root).as_posix(): ('link', os.readlink(p)) if p.is_symlink()
            else ('file', p.read_bytes()) if p.is_file() else ('dir', None)
            for p in root.rglob('*')}


def make_zip(path, members, directories=('overlays/', 'firmware/')):
    with zipfile.ZipFile(path, 'w') as archive:
        for name in directories:
            archive.writestr(name, b'')
        for name, data in members.items():
            archive.writestr(name, data)
    return boot.digest(path.read_bytes())


def fixture_loader():
    """Minimal AArch64 PE header for architecture checks, not bootable."""
    loader = bytearray(128)
    loader[:2] = b'MZ'
    loader[60:64] = (64).to_bytes(4, 'little')
    loader[64:70] = b'PE\0\0\x64\xaa'
    return bytes(loader)


def make_world(root, loader):
    put(root / 'usr/local/share/daemonarchy-installer/ABI', boot.ABI.encode())
    put(root / 'boot/loader.efi', loader)
    put(root / 'boot/kernel/kernel', b'fixture kernel')
    for name in ('platform-boot.py', 'install'):
        put(root / boot.LIBEXEC / name, (LIBEXEC / name).read_bytes())


class PlatformBoot(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.base = tempfile.TemporaryDirectory(prefix='pi4-boot-fixture-')
        cls.basepath = Path(cls.base.name)
        cls.loader = fixture_loader()
        cls.payload = {name: (name + '\n').encode() for name in boot.REQUIRED}
        cls.payload['config.txt'] = (b'arm_64bit=1\r\nenable_gic=1\r\n'
                                     b'armstub=RPI_EFI.fd\r\ndtoverlay=upstream-pi4\r\n')
        cls.payload['overlays/upstream-pi4.dtbo'] = b'fixture overlay'
        cls.payload['firmware/LICENCE.txt'] = b'fixture licence'
        cls.zip = cls.basepath / 'RPi4_UEFI_Firmware_fixture.zip'
        cls.zip_hash = make_zip(cls.zip, cls.payload)
        cls.world = cls.basepath / 'world'
        make_world(cls.world, cls.loader)
        cls.manifest = boot.stage(cls.world, cls.zip, cls.zip_hash)

    @classmethod
    def tearDownClass(cls):
        for path in Path(cls.base.name).rglob('*'):
            if not path.is_symlink():
                path.chmod(0o755 if path.is_dir() else 0o644)
        cls.base.cleanup()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='pi4-boot-case-')
        self.path = Path(self.temp.name)
        self.addCleanup(self.cleanup)
        self.root = self.path / 'world'
        shutil.copytree(self.world, self.root)
        self.bundle = self.root / boot.RELATIVE
        for path in [self.bundle, *self.bundle.rglob('*')]:
            path.chmod(0o755 if path.is_dir() else 0o644)
        self.target = self.path / 'target'
        put(self.target / 'boot/loader.efi', self.loader)
        put(self.target / 'boot/efi/EFI/BOOT/BOOTAA64.EFI', self.loader)
        put(self.target / 'boot/efi/EFI/FreeBSD/loader.efi', self.loader)

    def cleanup(self):
        for path in self.path.rglob('*'):
            if not path.is_symlink():
                path.chmod(0o755 if path.is_dir() else 0o644)
        self.temp.cleanup()

    def rewrite(self, mutate):
        manifest = copy.deepcopy(self.manifest)
        mutate(manifest)
        (self.bundle / 'manifest.json').write_text(json.dumps(manifest))

    def refuse(self, operation=None, root=None):
        root = root or self.target
        before = snapshot(root)
        with self.assertRaises((ValueError, OSError)):
            (operation or (lambda: boot.install(self.bundle, self.target, boot.ABI)))()
        self.assertEqual(snapshot(root), before, 'refusal modified its destination')

    # Staging -------------------------------------------------------------

    def test_stage_binds_source_files_and_live_installer(self):
        m = self.manifest
        self.assertEqual(m['source'], dict(name=self.zip.name, bytes=self.zip.stat().st_size,
                                           SHA256=self.zip_hash))
        self.assertEqual(set(m['files']), set(self.payload))
        for name, data in self.payload.items():
            self.assertEqual((self.bundle / 'files' / name).read_bytes(), data)
            self.assertEqual(m['files'][name]['SHA256'], boot.digest(data))
        self.assertEqual(m['helper_SHA256'], boot.digest(HELPER.read_bytes()))
        self.assertEqual(m['installer_SHA256'], boot.digest((LIBEXEC / 'install').read_bytes()))
        self.assertNotIn('EFI', {n.split('/')[0] for n in m['files']})
        self.assertEqual(boot.load(self.bundle, boot.ABI)[0], m)

    def stage_refuses(self, firmware, pin, mutate_root=None):
        shutil.rmtree(self.bundle)
        if mutate_root:
            mutate_root(self.root)
        self.refuse(lambda: boot.stage(self.root, firmware, pin), root=self.root)

    def test_stage_wrong_pin_preserves_world(self):
        self.stage_refuses(self.zip, '0' * 64)

    def test_stage_requires_a_pin(self):
        self.stage_refuses(self.zip, '')

    def test_stage_refuses_amd64_root(self):
        self.stage_refuses(self.zip, self.zip_hash, lambda r: (
            r / 'usr/local/share/daemonarchy-installer/ABI').write_bytes(b'FreeBSD:16:amd64'))

    def test_stage_refuses_x64_loader(self):
        loader = bytearray(self.loader)
        loader[68:70] = (0x8664).to_bytes(2, 'little')
        self.stage_refuses(self.zip, self.zip_hash,
                           lambda r: (r / 'boot/loader.efi').write_bytes(bytes(loader)))

    def test_stage_requires_live_root_helper(self):
        self.stage_refuses(self.zip, self.zip_hash,
                           lambda r: (r / boot.LIBEXEC / 'platform-boot.py').unlink())

    def test_stage_refuses_existing_bundle(self):
        self.refuse(lambda: boot.stage(self.root, self.zip, self.zip_hash), root=self.root)

    def zip_refused(self, members, directories=()):
        bad = self.path / 'bad.zip'
        pin = make_zip(bad, members, directories)
        self.stage_refuses(bad, pin)

    def test_zip_missing_required_file(self):
        members = dict(self.payload)
        members.pop('start4.elf')
        self.zip_refused(members)

    def test_zip_traversal(self):
        self.zip_refused({**self.payload, '../outside': b'x'})

    def test_zip_path_outside_payload(self):
        self.zip_refused({**self.payload, 'EFI/BOOT/BOOTAA64.EFI': self.loader})

    def test_zip_case_alias(self):
        self.zip_refused({**self.payload, 'overlays/UPSTREAM-pi4.dtbo': b'alias'})

    def test_zip_config_selecting_other_firmware(self):
        self.zip_refused({**self.payload, 'config.txt': self.payload['config.txt'] + b'armstub=other.fd\n'})

    def test_zip_symlink_member(self):
        bad = self.path / 'link.zip'
        with zipfile.ZipFile(bad, 'w') as archive:
            for name, data in self.payload.items():
                archive.writestr(name, data)
            info = zipfile.ZipInfo('overlays/link.dtbo')
            info.external_attr = (0o120777 << 16)
            archive.writestr(info, b'/etc/passwd')
        self.stage_refuses(bad, boot.digest(bad.read_bytes()))

    def test_not_a_zip(self):
        bad = self.path / 'bad.zip'
        bad.write_bytes(b'not a zip')
        self.stage_refuses(bad, boot.digest(b'not a zip'))

    # Installation --------------------------------------------------------

    def test_copy_preserves_efi_and_source(self):
        original = snapshot(self.bundle)
        efi = snapshot(self.target / 'boot/efi/EFI')
        report = boot.install(self.bundle, self.target, boot.ABI)
        self.assertFalse(report['physical_boot_qualified'])
        self.assertEqual(set(report['files']), set(self.payload))
        self.assertEqual(report['source']['SHA256'], self.zip_hash)
        for name, data in self.payload.items():
            self.assertEqual((self.target / 'boot/efi' / name).read_bytes(), data)
        self.assertEqual(snapshot(self.target / 'boot/efi/EFI'), efi)
        self.assertEqual(snapshot(self.bundle), original)

    def test_installed_loader_may_differ_from_live_loader(self):
        # The target's loader comes from base.txz; only its own consistency matters.
        other = self.loader + b'base.txz build'
        (self.target / 'boot/loader.efi').write_bytes(other)
        (self.target / 'boot/efi/EFI/BOOT/BOOTAA64.EFI').write_bytes(other)
        self.assertEqual(boot.install(self.bundle, self.target, boot.ABI)['loader_SHA256'],
                         boot.digest(other))

    def test_fallback_mismatch(self):
        (self.target / 'boot/efi/EFI/BOOT/BOOTAA64.EFI').write_bytes(self.loader + b'x')
        self.refuse()

    def test_target_loader_not_arm(self):
        loader = bytearray(self.loader)
        loader[68:70] = (0x8664).to_bytes(2, 'little')
        (self.target / 'boot/loader.efi').write_bytes(bytes(loader))
        (self.target / 'boot/efi/EFI/BOOT/BOOTAA64.EFI').write_bytes(bytes(loader))
        self.refuse()

    def test_corruption_checked_before_any_copy(self):
        (self.bundle / 'files/start4.elf').write_bytes(b'corrupt')
        self.refuse()

    def test_wrong_abi(self):
        self.refuse(lambda: boot.install(self.bundle, self.target, 'FreeBSD:16:amd64'))

    def test_shared_refused_before_writes(self):
        self.refuse(lambda: boot.install(self.bundle, self.target, boot.ABI, True))

    def test_preexisting_platform_file(self):
        put(self.target / 'boot/efi/config.txt', b'preserve')
        self.refuse()

    def test_source_symlink(self):
        original = self.bundle / 'files/start4.elf'
        original.unlink()
        original.symlink_to(self.target / 'boot/loader.efi')
        self.refuse()

    def test_target_parent_symlink(self):
        esp = self.target / 'boot/efi'
        esp.rename(self.path / 'external')
        esp.symlink_to(self.path / 'external', target_is_directory=True)
        external = snapshot(self.path / 'external')
        self.refuse()
        self.assertEqual(snapshot(self.path / 'external'), external)

    def test_unmanifested_file(self):
        put(self.bundle / 'files/overlays/extra.dtbo', b'extra')
        self.refuse()

    @unittest.skipUnless(hasattr(os, 'mkfifo'), 'POSIX FIFO required')
    def test_manifested_fifo_refused_without_waiting_for_writer(self):
        path = self.bundle / 'files/start4.elf'
        path.unlink()
        os.mkfifo(path)
        result = subprocess.run([sys.executable, '-I', str(HELPER), 'check',
                  '--bundle', str(self.bundle), '--abi', boot.ABI, '--shared', 'false'],
                  capture_output=True, text=True, timeout=3)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('bounded regular platform firmware file required', result.stderr)

    def test_implementation_digest(self):
        self.rewrite(lambda m: m.update(helper_SHA256='0' * 64))
        self.refuse()

    def test_installer_digest(self):
        self.rewrite(lambda m: m.update(installer_SHA256='0' * 64))
        self.refuse()

    def test_duplicate_manifest_key(self):
        path = self.bundle / 'manifest.json'
        path.write_text('{"schema":"duplicate",' + path.read_text()[1:])
        self.refuse()

    def test_old_schema_refused(self):
        self.rewrite(lambda m: m.update(schema='daemonarchy/platform-boot-payload@1'))
        self.refuse()

    def test_traversal(self):
        self.rewrite(lambda m: m['files'].update({'../outside': m['files']['start4.elf']}))
        self.refuse()

    def test_missing_referenced_overlay(self):
        (self.bundle / 'files/overlays/upstream-pi4.dtbo').unlink()
        self.rewrite(lambda m: m['files'].pop('overlays/upstream-pi4.dtbo'))
        self.refuse()

    def test_linux_cli_cannot_write_target(self):
        if sys.platform.startswith('freebsd'):
            self.skipTest('non-FreeBSD refusal case')
        before = snapshot(self.target)
        result = subprocess.run([sys.executable, '-I', str(HELPER), 'install',
                  '--bundle', str(self.bundle), '--abi', boot.ABI, '--shared', 'false',
                  '--target', str(self.target)], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('native privileged installer required', result.stderr)
        self.assertEqual(snapshot(self.target), before)

    # Installer wiring ----------------------------------------------------

    def test_installer_admits_payload_before_layout_and_copies_after_loader(self):
        text = (LIBEXEC / 'install').read_text()
        check = text.index('"$platform_boot_helper" check')
        self.assertLess(check, text.index('\napply_install_layout\n'))
        self.assertLess(check, text.index('\nvalidate_install_layout\n'))
        copy_at = text.index('"$platform_boot_helper" install')
        self.assertLess(text.index('write_efi_loader "$TARGET"'), copy_at)
        self.assertLess(copy_at, text.index('efibootmgr -a -c'))
        self.assertIn("'Raspberry Pi 4 Model B'", text)

    # Producer ------------------------------------------------------------

    def producer(self, additions, bootfile='BOOTAA64.EFI', keep_bundle=False):
        if not keep_bundle and self.bundle.exists():
            shutil.rmtree(self.bundle)
        archive = self.path / 'root.tar'
        archive.unlink(missing_ok=True)
        with tarfile.open(archive, 'w') as stream:
            stream.add(self.root, arcname='.')
        output, work = self.path / 'output.iso', self.path / 'work'
        env = {k: v for k, v in os.environ.items()
               if k not in ('PLATFORM_BOOT_FIRMWARE', 'PLATFORM_BOOT_FIRMWARE_SHA256', 'ESP_SIZE_KB')}
        env.update(additions)
        result = subprocess.run(['sh', str(REPO / 'scripts/make-efi-iso.sh'),
                   str(archive), 'FIXTURE', str(output), str(work), bootfile],
                   env=env, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0, result)
        self.assertFalse(output.exists())
        self.assertFalse((work / 'efiboot.img').exists())
        return result, work

    def test_producer_requires_pin_pair(self):
        result, work = self.producer({'PLATFORM_BOOT_FIRMWARE': str(self.zip)})
        self.assertIn('must be supplied together', result.stderr)
        self.assertFalse(work.exists())

    def test_producer_requires_source_pair(self):
        result, work = self.producer({'PLATFORM_BOOT_FIRMWARE_SHA256': self.zip_hash})
        self.assertIn('must be supplied together', result.stderr)
        self.assertFalse(work.exists())

    def test_producer_refuses_x64(self):
        result, work = self.producer({'PLATFORM_BOOT_FIRMWARE': str(self.zip),
                                      'PLATFORM_BOOT_FIRMWARE_SHA256': self.zip_hash}, 'BOOTX64.EFI')
        self.assertIn('requires BOOTAA64.EFI', result.stderr)
        self.assertFalse(work.exists())

    def test_producer_refuses_esp_too_small_or_too_large(self):
        for size in ('2048', '32768'):
            result, work = self.producer({'PLATFORM_BOOT_FIRMWARE': str(self.zip),
                                          'PLATFORM_BOOT_FIRMWARE_SHA256': self.zip_hash,
                                          'ESP_SIZE_KB': size})
            self.assertIn('at least 16 MiB', result.stderr)
            self.assertFalse(work.exists())

    def test_producer_refuses_mismatched_pin_before_image(self):
        result, _ = self.producer({'PLATFORM_BOOT_FIRMWARE': str(self.zip),
                                   'PLATFORM_BOOT_FIRMWARE_SHA256': '0' * 64})
        self.assertIn('differs from its pin', result.stderr)

    def test_producer_refuses_payload_without_selection(self):
        result, _ = self.producer({}, keep_bundle=True)
        self.assertIn('no pinned PLATFORM_BOOT_FIRMWARE', result.stderr)


@unittest.skipUnless(os.environ.get('DAEMONARCHY_PI4_FIRMWARE_ZIP'), 'set DAEMONARCHY_PI4_FIRMWARE_ZIP')
class PinnedFirmware(unittest.TestCase):
    """The real pftf ZIP stages the 16 files the working Pi 4 ESP carried."""
    # verification/pi4-target-ESP-native-FAT-development-20261129.json (main)
    EXPECTED = {
        'RPI_EFI.fd': '8334d9d3c3fe5341fb9876f2ddf653eca7b260ee2cda669c5446a0dd7f0104c5',
        'start4.elf': '6d540ddf77623976ba60de630e9300a5a099f7710e11ee85a7bf076f5931f4bc',
        'fixup4.dat': '5818b069814c7f051d4c9246307dced983bcbdcc6a90d9e5491fc5c68159d077',
        'config.txt': '2d9ed5d808cb385d8be8d52c80c67af8b8c0a61830da5f09f721f3e251705e17',
        'bcm2711-rpi-4-b.dtb': '74d0fae95850c9d80cce98f529e724427adccf3b9ae6106940ac66eddc0ad4c5',
    }

    def test_real_firmware_stages(self):
        firmware = Path(os.environ['DAEMONARCHY_PI4_FIRMWARE_ZIP'])
        pin = os.environ.get('DAEMONARCHY_PI4_FIRMWARE_SHA256', PFTF_V153_SHA256)
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp) / 'world'
            make_world(world, fixture_loader())
            manifest = boot.stage(world, firmware, pin)
            self.assertEqual(len(manifest['files']), 16)
            self.assertEqual(sum(e['bytes'] for e in manifest['files'].values()), 7126842)
            for name, sha in self.EXPECTED.items():
                self.assertEqual(manifest['files'][name]['SHA256'], sha, name)
            for path in Path(tmp).rglob('*'):
                path.chmod(0o755 if path.is_dir() else 0o644)


if __name__ == '__main__':
    unittest.main()
