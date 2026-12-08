#!/usr/bin/env python3
"""Exercise RAM image authoring refusals without replacing existing evidence."""
import os
import hashlib
import importlib.util
import json
from pathlib import Path
import platform
import subprocess
import struct
import tarfile
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BUILDER = ROOT / 'scripts/make-ram-iso.sh'

spec = importlib.util.spec_from_file_location('ram_efi_loader', ROOT / 'scripts/ram-efi-loader.py')
loader_selection = importlib.util.module_from_spec(spec)
spec.loader.exec_module(loader_selection)


class OuterLoaderSelection(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.bundle = self.root / 'bundle'; self.bundle.mkdir()
        self.world = self.root / 'world'; (self.world / 'boot').mkdir(parents=True)
        self.outer = self.root / 'outer'; (self.outer / 'boot').mkdir(parents=True)
        self.original = self.world / 'boot/loader.efi'; self.original.write_bytes(b'original loader')
        self.target = self.outer / 'boot/loader.efi'; os.link(self.original, self.target)
        self.alias = self.outer / 'boot/loader_lua.efi'; os.link(self.target, self.alias)
        (self.outer / 'boot/mfsroot.uzip').write_bytes(b'complete unchanged packed root')
        binary = bytearray(256); binary[:2] = b'MZ'
        struct.pack_into('<I', binary, 60, 64)
        binary[64:68] = b'PE\0\0'
        struct.pack_into('<H', binary, 68, 0x8664)
        struct.pack_into('<H', binary, 88, 0x20b)
        (self.bundle / 'loader.efi').write_bytes(binary)
        self.selection = dict(schema='daemonarchy/ram-efi-loader@1',
            scope='amd64-outer-live-media-only', source_revision='a' * 40,
            staging_mib=1792, loader=dict(bytes=len(binary), sha256=hashlib.sha256(binary).hexdigest()))
        self.save()

    def save(self):
        (self.bundle / 'selection.json').write_text(json.dumps(self.selection))

    def select(self, boot='BOOTX64.EFI'):
        return loader_selection.select(self.bundle, self.world, self.outer, boot)

    def test_exact_loader_replaces_only_outer_inode_and_linked_alias(self):
        record = self.select()
        self.assertEqual(self.target.read_bytes(), (self.bundle / 'loader.efi').read_bytes())
        self.assertTrue(self.alias.samefile(self.target))
        self.assertEqual(self.original.read_bytes(), b'original loader')
        self.assertEqual((self.outer / 'boot/mfsroot.uzip').read_bytes(), b'complete unchanged packed root')
        self.assertFalse(record['native_boot_accepted'])

    def test_tampering_or_wrong_machine_refuses_before_replacement(self):
        for fault in ('tamper', 'machine', 'truncated'):
            with self.subTest(fault=fault):
                binary = bytearray((self.bundle / 'loader.efi').read_bytes())
                if fault == 'tamper':
                    binary[-1] ^= 1
                elif fault == 'machine':
                    struct.pack_into('<H', binary, 68, 0xaa64)
                else:
                    binary = binary[:65]
                (self.bundle / 'loader.efi').write_bytes(binary)
                if fault != 'tamper':
                    self.selection['loader'] = dict(bytes=len(binary), sha256=hashlib.sha256(binary).hexdigest())
                    self.save()
                with self.assertRaises(ValueError): self.select()
                self.assertEqual(self.target.read_bytes(), b'original loader')

    def test_arm_and_secure_boot_cannot_select_unsigned_amd64_override(self):
        with self.assertRaisesRegex(ValueError, 'amd64'): self.select('BOOTAA64.EFI')
        secure = self.world / 'usr/local/share/daemonarchy-installer/secureboot'
        secure.mkdir(parents=True)
        with self.assertRaisesRegex(ValueError, 'Secure Boot'): self.select()
        self.assertEqual(self.target.read_bytes(), b'original loader')

    def test_reservation_must_exceed_packed_root_and_unsafe_destination_is_preserved(self):
        packed = self.outer / 'boot/mfsroot.uzip'
        with packed.open('wb') as stream: stream.truncate(1792 * 1024**2)
        with self.assertRaisesRegex(ValueError, 'exhausts'): self.select()
        packed.write_bytes(b'packed root')
        self.target.unlink(); self.target.symlink_to(self.original)
        with self.assertRaisesRegex(ValueError, 'regular outer'): self.select()
        self.assertTrue(self.target.is_symlink())
        self.assertEqual(self.original.read_bytes(), b'original loader')

class Preflight(unittest.TestCase):
    def invoke(self, source, output, work, *extra):
        return subprocess.run(['sh', str(BUILDER), str(source), 'RAMTEST',
                               str(output), str(work), *extra], capture_output=True, text=True)

    def test_existing_artifacts_and_dangling_links_are_preserved(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / 'world.tar'
            source.write_bytes(b'retained input bytes')
            for kind in ('output', 'work', 'manifest', 'dangling'):
                with self.subTest(kind=kind):
                    output, work = root / (kind + '.iso'), root / (kind + '-stage')
                    sentinel = (Path(str(output) + '.ram.json') if kind == 'manifest'
                                else work if kind == 'work' else output)
                    if kind == 'dangling':
                        sentinel.symlink_to(root / 'missing')
                    elif kind == 'work':
                        sentinel.mkdir()
                        (sentinel / 'previous-failure').write_text('preserve')
                    else:
                        sentinel.write_bytes(b'previous evidence')
                    before = sorted(x.name for x in root.iterdir())
                    result = self.invoke(source, output, work)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn('Preserve existing image evidence', result.stderr)
                    self.assertEqual(sorted(x.name for x in root.iterdir()), before)
                    self.assertEqual(source.read_bytes(), b'retained input bytes')
                    if kind == 'dangling':
                        self.assertTrue(sentinel.is_symlink())
                    elif kind != 'work':
                        self.assertEqual(sentinel.read_bytes(), b'previous evidence')

    def test_missing_and_symlink_sources_do_not_allocate_outputs(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / 'world.tar'
            source.write_bytes(b'input')
            alias = root / 'alias'; alias.symlink_to(source)
            for target in (root / 'absent', alias):
                result = self.invoke(target, root / 'image.iso', root / 'stage')
                self.assertNotEqual(result.returncode, 0)
                self.assertIn('regular nonsymlink', result.stderr)
                self.assertFalse((root / 'stage').exists())
                self.assertFalse((root / 'image.iso').exists())
            self.assertEqual(source.read_bytes(), b'input')

    def test_wrong_architecture_mode_refuses_before_output_allocation(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory); source = root / 'world.tar'; source.write_bytes(b'input')
            for args in (('BOOTAA64.EFI', 'bios'), ('BOOTX64.EFI', 'unknown'), ('foreign', 'efi')):
                result = self.invoke(source, root / 'image.iso', root / 'stage', *args)
                self.assertEqual(result.returncode, 2)
                self.assertEqual(sorted(x.name for x in root.iterdir()), ['world.tar'])

@unittest.skipUnless(platform.system() == 'FreeBSD' and os.geteuid() == 0,
                     'native archive admission requires allocated FreeBSD root')
class NativeAdmission(unittest.TestCase):
    def test_bad_inputs_and_root_inode_cannot_author_a_filesystem(self):
        for fault in ('abi', 'elf', 'hook', 'root-mode', 'root-owner', 'root-missing', 'root-last'):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as directory:
                root = Path(directory); world = root / 'input'; world.mkdir()
                world.chmod(0o755)
                if fault == 'root-mode':
                    world.chmod(0o700)
                if fault == 'root-owner':
                    os.chown(world, 1001, 1001)
                for name in ('etc/fstab', 'etc/rc.conf', 'boot/loader.efi', 'boot/kernel/kernel',
                             'boot/kernel/geom_uzip.ko', 'boot/lua/local.lua',
                             'boot/lua/brand-daemonarchy.lua', 'bin/sh', 'usr/freebsd-dist/base.txz',
                             'usr/freebsd-dist/kernel.txz', 'usr/freebsd-dist/MANIFEST',
                             'usr/local/libexec/daemonarchy-installer/install', 'var/db/pkg/local.sqlite'):
                    if fault == 'hook' and name == 'boot/lua/local.lua':
                        continue
                    p = world / name; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes(b'incomplete fixture')
                share = world / 'usr/local/share/daemonarchy-installer'
                (share / 'repo/All').mkdir(parents=True)
                (share / 'ABI').write_text('FreeBSD:16:aarch64' if fault == 'abi' else 'FreeBSD:16:amd64')
                archive = root / 'world.tar'
                with tarfile.open(archive, 'w') as out:
                    if fault == 'root-last':
                        old_root = out.gettarinfo(world, arcname='.')
                        old_root.mode = 0o700
                        out.addfile(old_root)
                    if fault == 'root-missing':
                        for child in world.iterdir():
                            out.add(child, arcname=child.name)
                    else:
                        out.add(world, arcname='.')
                result = subprocess.run(['sh', str(BUILDER), str(archive), 'RAMREFUSE',
                                         str(root / 'out.iso'), str(root / 'stage'), 'BOOTX64.EFI', 'bios'],
                                        capture_output=True, text=True)
                self.assertNotEqual(result.returncode, 0)
                expected = {'abi': 'ABI does not match', 'elf': 'Wrong native ELF',
                            'hook': 'Regular installer payload required: boot/lua/local.lua',
                            'root-mode': 'Live-root inode must be root-owned',
                            'root-owner': 'Live-root inode must be root-owned',
                            'root-missing': 'Explicit live-root archive directory entry is required',
                            'root-last': 'Wrong native ELF'}[fault]
                self.assertIn(expected, result.stderr)
                self.assertFalse((root / 'out.iso').exists())
                self.assertFalse((root / 'stage/mfsroot').exists())
                if fault in ('abi', 'elf', 'hook', 'root-last'):
                    self.assertEqual((root / 'stage/world').stat().st_mode & 0o7777, 0o755)
                    self.assertEqual((root / 'stage/world').stat().st_uid, 0)

if __name__ == '__main__':
    unittest.main()
