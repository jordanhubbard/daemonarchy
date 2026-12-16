#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Raspberry Pi 4 and Pi 5 firmware staging, installer handoff and producer refusals.

Regular-file fixtures with a nonbootable loader; these do not qualify Pi
booting. Set DAEMONARCHY_PI4_FIRMWARE_ZIP (and _SHA256) to the pinned pftf
release ZIP, and DAEMONARCHY_PI5_FIRMWARE_ZIP (and _SHA256) to the pinned
rpi5-uefi release ZIP, to stage the real firmware as well.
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
# worproject rpi5-uefi v0.3, RPi5_UEFI_Release_v0.3.zip (1252807 bytes).
RPI5_V03_SHA256 = '2337df318845448ebcc8a6a587d15dccec44b54c665ece21250d2f6170732724'
PI4_PRODUCT = 'Raspberry Pi 4 Model B'
PI5_PRODUCT = 'Raspberry Pi 5 Model B'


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
        result = subprocess.run([sys.executable, '-I', str(HELPER), 'check', '--product', PI4_PRODUCT,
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
        result = subprocess.run([sys.executable, '-I', str(HELPER), 'install', '--product', PI4_PRODUCT,
                  '--bundle', str(self.bundle), '--abi', boot.ABI, '--shared', 'false',
                  '--target', str(self.target)], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('native privileged installer required', result.stderr)
        self.assertEqual(snapshot(self.target), before)

    def test_cli_check_requires_the_machine_product(self):
        base = [sys.executable, '-I', str(HELPER), 'check', '--bundle', str(self.bundle),
                '--abi', boot.ABI, '--shared', 'false']
        result = subprocess.run(base, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('--product', result.stderr)
        ok = subprocess.run(base + ['--product', PI4_PRODUCT], capture_output=True, text=True)
        self.assertEqual(ok.returncode, 0, ok.stderr)
        self.assertEqual(json.loads(ok.stdout)['platform'], 'pi4-uefi')
        for product in ('Raspberry Pi 400', 'Raspberry Pi Compute Module 4'):
            self.assertEqual(boot.load(self.bundle, boot.ABI, product=product)[0]['platform'], 'pi4-uefi')

    def test_pi4_payload_refused_on_a_pi5(self):
        self.refuse(lambda: boot.install(self.bundle, self.target, boot.ABI, product=PI5_PRODUCT))
        result = subprocess.run([sys.executable, '-I', str(HELPER), 'check', '--product', PI5_PRODUCT,
                  '--bundle', str(self.bundle), '--abi', boot.ABI, '--shared', 'false'],
                  capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('carries Pi 4 firmware', result.stderr)

    def test_unknown_product_refused(self):
        self.refuse(lambda: boot.install(self.bundle, self.target, boot.ABI, product='Unknown Raspberry Pi Model'))

    def test_stage_cli_requires_a_board(self):
        shutil.rmtree(self.bundle)
        result = subprocess.run([sys.executable, '-I', str(HELPER), 'stage', '--root', str(self.root),
                  '--firmware-zip', str(self.zip), '--sha256', self.zip_hash], capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('--board', result.stderr)
        self.assertFalse(self.bundle.exists())

    def test_pi4_zip_refused_as_pi5_firmware(self):
        self.refuse(lambda: (shutil.rmtree(self.bundle), boot.stage(self.root, self.zip, self.zip_hash, 'pi5')),
                    root=self.target)
        self.assertFalse(self.bundle.exists())

    # Installer wiring ----------------------------------------------------

    def test_installer_admits_payload_before_layout_and_copies_after_loader(self):
        text = (LIBEXEC / 'install').read_text()
        check = text.index('"$platform_boot_helper" check')
        self.assertLess(check, text.index('\napply_install_layout\n'))
        self.assertLess(check, text.index('\nvalidate_install_layout\n'))
        copy_at = text.index('"$platform_boot_helper" install')
        self.assertLess(text.index('write_efi_loader "$TARGET"'), copy_at)
        self.assertLess(copy_at, text.index('efibootmgr -a -c'))
        for product in boot.BOARDS['pi4']['products'] + boot.BOARDS['pi5']['products']:
            self.assertIn(f"'{product}'", text)
        # The helper is told which board this machine is, at admission and at copy.
        self.assertEqual(text.count('--product "$platform_boot_product"'), 2)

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
               if k not in ('PLATFORM_BOARD', 'PLATFORM_BOOT_FIRMWARE', 'PLATFORM_BOOT_FIRMWARE_SHA256',
                            'ESP_SIZE_KB')}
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

    def test_producer_refuses_board_without_firmware(self):
        result, work = self.producer({'PLATFORM_BOARD': 'pi5'})
        self.assertIn('PLATFORM_BOARD needs PLATFORM_BOOT_FIRMWARE', result.stderr)
        self.assertFalse(work.exists())

    def test_producer_refuses_unknown_board(self):
        result, work = self.producer({'PLATFORM_BOARD': 'pi3', 'PLATFORM_BOOT_FIRMWARE': str(self.zip),
                                      'PLATFORM_BOOT_FIRMWARE_SHA256': self.zip_hash})
        self.assertIn('Unsupported PLATFORM_BOARD', result.stderr)
        self.assertFalse(work.exists())

    def test_producer_refuses_other_boards_zip(self):
        # The Pi 4 ZIP named as the Pi 5 image's firmware stops before any ESP.
        result, _ = self.producer({'PLATFORM_BOARD': 'pi5', 'PLATFORM_BOOT_FIRMWARE': str(self.zip),
                                   'PLATFORM_BOOT_FIRMWARE_SHA256': self.zip_hash})
        self.assertIn('outside Pi 5 first-stage payload', result.stderr)

    def test_producer_refuses_files_larger_than_the_esp(self):
        big = self.path / 'big.zip'
        pin = make_zip(big, {**self.payload, 'firmware/large.bin': b'\0' * (16 * 1024 * 1024)})
        put(self.root / 'etc/fstab', b'')   # the live root's fstab, which the producer extends
        result, _ = self.producer({'PLATFORM_BOOT_FIRMWARE': str(big), 'PLATFORM_BOOT_FIRMWARE_SHA256': pin})
        self.assertIn('more than the 16384 KiB ESP', result.stderr)


class PlatformBootPi5(unittest.TestCase):
    """The separate Pi 5 image: rpi5-uefi's three files under their upstream names."""

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='pi5-boot-case-')
        self.path = Path(self.temp.name)
        self.addCleanup(self.cleanup)
        self.loader = fixture_loader()
        self.payload = {'RPI_EFI.fd': b'pi5 uefi', 'bcm2712-rpi-5-b.dtb': b'pi5 dtb',
                        'config.txt': (b'armstub=RPI_EFI.fd\ndevice_tree_address=0x1f0000\n'
                                       b'device_tree_end=0x210000\n\n# Force 32 bpp.\nframebuffer_depth=32\n'
                                       b'disable_overscan=1\nusb_max_current_enable=1\nforce_turbo=1\n')}
        self.zip = self.path / 'RPi5_UEFI_Release_fixture.zip'
        self.zip_hash = make_zip(self.zip, self.payload, directories=())
        self.root = self.path / 'world'
        make_world(self.root, self.loader)
        self.bundle = self.root / boot.RELATIVE
        self.target = self.path / 'target'
        put(self.target / 'boot/loader.efi', self.loader)
        put(self.target / 'boot/efi/EFI/BOOT/BOOTAA64.EFI', self.loader)
        put(self.target / 'boot/efi/EFI/FreeBSD/loader.efi', self.loader)

    def cleanup(self):
        for path in self.path.rglob('*'):
            if not path.is_symlink():
                path.chmod(0o755 if path.is_dir() else 0o644)
        self.temp.cleanup()

    def stage(self, zip_path=None, pin=None):
        return boot.stage(self.root, zip_path or self.zip, pin or self.zip_hash, 'pi5')

    def refused_stage(self, members, directories=()):
        bad = self.path / 'bad.zip'
        bad.unlink(missing_ok=True)
        pin = make_zip(bad, members, directories)
        before = snapshot(self.root)
        with self.assertRaises(ValueError):
            self.stage(bad, pin)
        self.assertEqual(snapshot(self.root), before)

    def staged_payload(self):
        # Everything is upstream's except force_turbo, which is turned off.
        config = self.payload['config.txt'].replace(b'force_turbo=1\n', b'force_turbo=0\n')
        self.assertNotEqual(config, self.payload['config.txt'])
        return {**self.payload, 'config.txt': config}

    def test_stage_keeps_upstream_names(self):
        manifest = self.stage()
        self.assertEqual(manifest['platform'], 'pi5-uefi')
        self.assertEqual(set(manifest['files']), {'RPI_EFI.fd', 'bcm2712-rpi-5-b.dtb', 'config.txt'})
        for name, data in self.staged_payload().items():
            self.assertEqual((self.bundle / 'files' / name).read_bytes(), data)
        self.assertEqual(boot.load(self.bundle, boot.ABI, product=PI5_PRODUCT)[0], manifest)

    def test_install_copies_pi5_files_on_a_pi5(self):
        self.stage()
        efi = snapshot(self.target / 'boot/efi/EFI')
        report = boot.install(self.bundle, self.target, boot.ABI, product=PI5_PRODUCT)
        self.assertEqual(report['platform'], 'pi5-uefi')
        self.assertFalse(report['physical_boot_qualified'])
        for name, data in self.staged_payload().items():
            self.assertEqual((self.target / 'boot/efi' / name).read_bytes(), data)
        self.assertEqual(snapshot(self.target / 'boot/efi/EFI'), efi)

    def test_pi5_payload_refused_on_a_pi4_and_when_shared(self):
        self.stage()
        for product in boot.BOARDS['pi4']['products']:
            before = snapshot(self.target)
            with self.assertRaisesRegex(ValueError, 'carries Pi 5 firmware'):
                boot.install(self.bundle, self.target, boot.ABI, product=product)
            self.assertEqual(snapshot(self.target), before)
        before = snapshot(self.target)
        with self.assertRaises(ValueError):
            boot.install(self.bundle, self.target, boot.ABI, True, PI5_PRODUCT)
        self.assertEqual(snapshot(self.target), before)

    def test_pi5_zip_refused_as_pi4_firmware(self):
        before = snapshot(self.root)
        with self.assertRaisesRegex(ValueError, 'outside Pi 4 first-stage payload'):
            boot.stage(self.root, self.zip, self.zip_hash, 'pi4')
        self.assertEqual(snapshot(self.root), before)

    def test_renamed_or_extra_files_refused(self):
        renamed = dict(self.payload)
        renamed['RPI5_EFI.fd'] = renamed.pop('RPI_EFI.fd')
        self.refused_stage(renamed)
        self.refused_stage({**self.payload, 'start4.elf': b'pi4'})
        self.refused_stage({**self.payload, 'overlays/x.dtbo': b'x'}, ('overlays/',))

    def test_force_turbo_must_appear_once(self):
        config = self.payload['config.txt']
        for bad in (config.replace(b'force_turbo=1\n', b''),
                    config + b'force_turbo=1\n'):
            with self.subTest(config=bad):
                self.refused_stage({**self.payload, 'config.txt': bad})

    def test_config_must_select_rpi_efi_fd(self):
        for config in (b'armstub=RPI5_EFI.fd\n', b'armstub=RPI_EFI.fd\narmstub=RPI_EFI.fd\n',
                       b'armstub=RPI_EFI.fd\nkernel=kernel8.img\n', b'framebuffer_depth=32\n'):
            with self.subTest(config=config):
                self.refused_stage({**self.payload, 'config.txt': config})

    def test_wrong_pin(self):
        before = snapshot(self.root)
        with self.assertRaises(ValueError):
            self.stage(pin='0' * 64)
        self.assertEqual(snapshot(self.root), before)


@unittest.skipUnless(os.environ.get('DAEMONARCHY_PI5_FIRMWARE_ZIP'), 'set DAEMONARCHY_PI5_FIRMWARE_ZIP')
class PinnedPi5Firmware(unittest.TestCase):
    """The real rpi5-uefi v0.3 ZIP stages its three files, with force_turbo turned off."""
    EXPECTED = {
        'RPI_EFI.fd': 'fda5ef5afbfefb519143a06a9f0299517033c8723b75f38c5746bbef2afb6419',
        'config.txt': 'ece3612bb21f580f76a7d3461f44562bd6bcb23bc27d76075025d5d223111817',
        'bcm2712-rpi-5-b.dtb': 'c5432acc8373fa6311e147221b8ba5c8685b957730afac7592c5deac2b27e732',
    }

    def test_real_firmware_stages(self):
        firmware = Path(os.environ['DAEMONARCHY_PI5_FIRMWARE_ZIP'])
        pin = os.environ.get('DAEMONARCHY_PI5_FIRMWARE_SHA256', RPI5_V03_SHA256)
        with tempfile.TemporaryDirectory() as tmp:
            world = Path(tmp) / 'world'
            make_world(world, fixture_loader())
            manifest = boot.stage(world, firmware, pin, 'pi5')
            self.assertEqual(manifest['source']['bytes'], 1252807)
            self.assertEqual({n: e['SHA256'] for n, e in manifest['files'].items()}, self.EXPECTED)
            self.assertEqual(sum(e['bytes'] for e in manifest['files'].values()), 2107985)
            for path in Path(tmp).rglob('*'):
                path.chmod(0o755 if path.is_dir() else 0o644)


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
