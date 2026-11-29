#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-2-Clause
"""Regular-file and real mtools FAT fixtures; these do not qualify Pi booting."""
import copy
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile
import unittest

REPO = Path(__file__).resolve().parents[1]
HELPER = REPO / 'overlay/usr/local/libexec/daemonarchy-installer/platform-boot.py'
spec = importlib.util.spec_from_file_location('platform_boot', HELPER)
boot = importlib.util.module_from_spec(spec)
spec.loader.exec_module(boot)


def put(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def snapshot(root):
    return {p.relative_to(root).as_posix(): ('link', os.readlink(p)) if p.is_symlink()
            else ('file', p.read_bytes()) if p.is_file() else ('dir', None)
            for p in root.rglob('*')}


class PlatformBoot(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        for tool in ('mformat', 'mcopy', 'mmd', 'mdir'):
            if shutil.which(tool) is None:
                raise RuntimeError('mtools required: ' + tool)
        cls.base = tempfile.TemporaryDirectory(prefix='pi4-boot-fixture-')
        cls.basepath = Path(cls.base.name)
        cls.raw = cls.basepath / 'source.fat'
        with cls.raw.open('xb') as stream:
            stream.truncate(16 * 1024 * 1024)
        subprocess.run(['mformat', '-i', str(cls.raw), '::'], check=True)
        source = cls.basepath / 'source'
        # Minimal machine header for architecture refusal fixtures, not bootable.
        cls.loader = bytearray(128)
        cls.loader[:2] = b'MZ'
        cls.loader[60:64] = (64).to_bytes(4, 'little')
        cls.loader[64:70] = b'PE\0\0\x64\xaa'
        cls.loader = bytes(cls.loader)
        cls.payload = {name: (name + '\n').encode() for name in boot.REQUIRED}
        cls.payload['config.txt'] = (b'arm_64bit=1\r\nenable_gic=1\r\n'
                                     b'armstub=RPI_EFI.fd\r\ndtoverlay=upstream-pi4\r\n')
        cls.payload['overlays/upstream-pi4.dtbo'] = b'fixture overlay'
        cls.payload['firmware/LICENCE.txt'] = b'fixture licence'
        for name, data in cls.payload.items():
            put(source / name, data)
        put(source / 'EFI/BOOT/BOOTAA64.EFI', cls.loader)
        subprocess.run(['mcopy', '-s', '-i', str(cls.raw),
                        *map(str, source.iterdir()), '::/'], check=True)
        cls.raw_hash = boot.digest(cls.raw.read_bytes())
        cls.world = cls.basepath / 'world'
        put(cls.world / 'usr/local/share/daemonarchy-installer/ABI', boot.ABI.encode())
        put(cls.world / 'boot/loader.efi', cls.loader)
        cls.manifest = boot.stage(cls.world, cls.raw, cls.raw_hash)
        assert boot.digest(cls.raw.read_bytes()) == cls.raw_hash

    @classmethod
    def tearDownClass(cls):
        cls.base.cleanup()

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix='pi4-boot-case-')
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name)
        self.root = self.path / 'world'
        shutil.copytree(self.world, self.root)
        self.bundle = self.root / boot.RELATIVE
        self.target = self.path / 'target'
        put(self.target / 'boot/loader.efi', self.loader)
        put(self.target / 'boot/efi/EFI/BOOT/BOOTAA64.EFI', self.loader)
        put(self.target / 'boot/efi/EFI/FreeBSD/loader.env', b'rootdev=zfs:fixture:')
        put(self.target / 'boot/efi/EFI/OtherOS/preserve.efi', b'preserved')

    def rewrite(self, mutate):
        manifest = copy.deepcopy(self.manifest)
        mutate(manifest)
        (self.bundle / 'manifest.json').write_text(json.dumps(manifest))

    def refuse(self, operation=None):
        before = snapshot(self.target)
        with self.assertRaises((ValueError, OSError)):
            (operation or (lambda: boot.install(self.bundle, self.target, boot.ABI)))()
        self.assertEqual(snapshot(self.target), before, 'refusal modified target')

    def test_copy_preserves_efi_and_source(self):
        original = snapshot(self.bundle)
        efi = snapshot(self.target / 'boot/efi/EFI')
        report = boot.install(self.bundle, self.target, boot.ABI)
        self.assertFalse(report['physical_boot_qualified'])
        self.assertEqual(set(report['files']), set(self.payload))
        for name, data in self.payload.items():
            self.assertEqual((self.target / 'boot/efi' / name).read_bytes(), data)
        self.assertEqual(snapshot(self.target / 'boot/efi/EFI'), efi)
        self.assertEqual(snapshot(self.bundle), original)

    def test_mtool_preserves_command_and_dash_arguments(self):
        data = boot.mtool([sys.executable, '-c',
                           'import json,sys;print(json.dumps(sys.argv[1:]))',
                           '-b', 'space path', '--'], self.path, 128)
        self.assertEqual(json.loads(data), ['-b', 'space path', '--'])

    def test_corruption_checked_before_any_copy(self):
        (self.bundle / 'files/start4.elf').write_bytes(b'corrupt')
        self.refuse()

    def test_loader_mismatch(self):
        (self.target / 'boot/loader.efi').write_bytes(b'other loader')
        self.refuse()

    def test_fallback_mismatch(self):
        (self.target / 'boot/efi/EFI/BOOT/BOOTAA64.EFI').write_bytes(b'other loader')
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

    def test_source_parent_symlink(self):
        parent = self.bundle / 'files/overlays'
        parent.rename(self.path / 'external')
        parent.symlink_to(self.path / 'external', target_is_directory=True)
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
    def test_special_node_refused(self):
        os.mkfifo(self.bundle / 'files/overlays/extra')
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

    def test_invalid_manifest_type(self):
        (self.bundle / 'manifest.json').write_text('[]')
        self.refuse()

    def test_traversal(self):
        self.rewrite(lambda m: m['files'].update({'../outside': m['files']['start4.elf']}))
        self.refuse()

    def test_case_alias(self):
        path = self.bundle / 'files/overlays/UPSTREAM-pi4.dtbo'
        put(path, self.payload['overlays/upstream-pi4.dtbo'])
        self.rewrite(lambda m: m['files'].update({'overlays/UPSTREAM-pi4.dtbo':
                       m['files']['overlays/upstream-pi4.dtbo']}))
        self.refuse()

    def test_missing_referenced_overlay(self):
        (self.bundle / 'files/overlays/upstream-pi4.dtbo').unlink()
        self.rewrite(lambda m: m['files'].pop('overlays/upstream-pi4.dtbo'))
        self.refuse()

    def test_config_cannot_select_other_firmware(self):
        data = self.payload['config.txt'] + b'armstub=other.fd\n'
        (self.bundle / 'files/config.txt').write_bytes(data)
        self.rewrite(lambda m: m['files'].update({'config.txt':
                       dict(bytes=len(data), SHA256=boot.digest(data))}))
        self.refuse()

    def test_prepare_esp_byte_exact(self):
        before = snapshot(self.root)
        output = self.path / 'output.fat'
        boot.prepare_esp(self.root, self.raw, self.raw_hash, output)
        self.assertEqual(output.read_bytes(), self.raw.read_bytes())
        self.assertEqual(snapshot(self.root), before)

    def test_prepare_esp_wrong_pin(self):
        output = self.path / 'output.fat'
        self.refuse(lambda: boot.prepare_esp(self.root, self.raw, '0' * 64, output))
        self.assertFalse(output.exists())

    def test_prepare_esp_corruption(self):
        raw = self.path / 'corrupt.fat'
        raw.write_bytes(b'x' * 512)
        output = self.path / 'output.fat'
        self.refuse(lambda: boot.prepare_esp(self.root, raw, self.raw_hash, output))
        self.assertFalse(output.exists())

    def test_prepare_esp_changed_installer(self):
        installer = self.root / 'usr/local/libexec/daemonarchy-installer/install'
        installer.chmod(0o755)
        installer.write_bytes(b'changed')
        output = self.path / 'output.fat'
        self.refuse(lambda: boot.prepare_esp(self.root, self.raw, self.raw_hash, output))
        self.assertFalse(output.exists())

    def test_prepare_esp_preserves_existing_output(self):
        output = self.path / 'output.fat'
        output.write_bytes(b'preserve')
        self.refuse(lambda: boot.prepare_esp(self.root, self.raw, self.raw_hash, output))
        self.assertEqual(output.read_bytes(), b'preserve')

    def test_stage_wrong_pin_preserves_world(self):
        shutil.rmtree(self.bundle)
        before = snapshot(self.root)
        self.refuse(lambda: boot.stage(self.root, self.raw, '0' * 64))
        self.assertEqual(snapshot(self.root), before)

    def test_stage_wrong_loader_machine_preserves_world(self):
        shutil.rmtree(self.bundle)
        loader = bytearray(self.loader)
        loader[68:70] = (0x8664).to_bytes(2, 'little')
        (self.root / 'boot/loader.efi').write_bytes(loader)
        before = snapshot(self.root)
        self.refuse(lambda: boot.stage(self.root, self.raw, self.raw_hash))
        self.assertEqual(snapshot(self.root), before)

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

    def producer_refuses(self, additions, message, early=True, bootfile='BOOTAA64.EFI'):
        archive = self.path / 'root.tar'
        put(self.root / 'boot/kernel/kernel', b'fixture kernel')
        with tarfile.open(archive, 'w') as stream:
            stream.add(self.root, arcname='.')
        output, work = self.path / 'output.img', self.path / 'work'
        env = dict(os.environ)
        for key in ('PLATFORM_BOOT_ESP', 'PLATFORM_BOOT_ESP_SHA256', 'LIVE_ROOT_LAYOUT'):
            env.pop(key, None)
        env.update(additions)
        before = snapshot(self.root)
        result = subprocess.run(['sh', str(REPO / 'scripts/make-efi-iso.sh'),
                   str(archive), 'FIXTURE', str(output), str(work), bootfile, 'efi'],
                   env=env, capture_output=True, text=True)
        self.assertNotEqual(result.returncode, 0, result)
        self.assertIn(message, result.stderr)
        self.assertFalse(output.exists())
        self.assertFalse((work / 'efiboot.img').exists())
        if early:
            self.assertFalse(work.exists())
        self.assertEqual(snapshot(self.root), before)

    def test_producer_requires_pin_pair(self):
        self.producer_refuses({'PLATFORM_BOOT_ESP': str(self.raw)}, 'must be supplied together')

    def test_producer_requires_source_pair(self):
        self.producer_refuses({'PLATFORM_BOOT_ESP_SHA256': self.raw_hash}, 'must be supplied together')

    def test_producer_refuses_x64_platform_selection(self):
        self.producer_refuses({'PLATFORM_BOOT_ESP': str(self.raw),
                 'PLATFORM_BOOT_ESP_SHA256': self.raw_hash}, 'requires EFI mode', bootfile='BOOTX64.EFI')

    def test_producer_requires_explicit_esp_for_payload(self):
        self.producer_refuses({}, 'requires its explicit pinned', early=False)

    def test_producer_refuses_pinned_esp_without_payload(self):
        shutil.rmtree(self.bundle)
        self.producer_refuses({'PLATFORM_BOOT_ESP': str(self.raw),
                   'PLATFORM_BOOT_ESP_SHA256': self.raw_hash}, 'regular directory required', early=False)

    def test_producer_refuses_mismatched_pin_before_image(self):
        self.producer_refuses({'PLATFORM_BOOT_ESP': str(self.raw),
                   'PLATFORM_BOOT_ESP_SHA256': '0' * 64}, 'differs from staged', early=False)


if __name__ == '__main__':
    unittest.main()
