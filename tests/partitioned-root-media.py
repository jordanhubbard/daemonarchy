#!/usr/bin/env python3
"""Preflight refusal controls; positive filesystem assembly runs on FreeBSD."""
import importlib.util
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import uuid

ROOT = Path(__file__).resolve().parents[1]


def load(name,path):
    spec = importlib.util.spec_from_file_location(name,ROOT/path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


producer = load('usb_producer','scripts/make-partitioned-root.py')
gpt = load('gpt_fixture','tests/boot-medium-gpt.py')
iso = load('iso_fixture','tests/boot-medium-iso.py')


def fixture(path,kind=None):
    table = bytearray(16384)
    for index,type_guid,guid,start,end,name in (
            (0,kind or producer.media.EFI,uuid.UUID('abcdef01-2345-6789-abcd-ef0123456789').bytes_le,80,111,'EFI'),
            (1,uuid.UUID(producer.policy.BASIC_DATA).bytes_le,uuid.UUID(gpt.GUID).bytes_le,6144,7167,'DATRACE')):
        off = index*128
        table[off:off+16] = type_guid
        table[off+16:off+32] = guid
        struct.pack_into('<QQQ',table,off+32,start,end,0)
        table[off+56:off+128] = name.ljust(36,'\0').encode('utf-16-le')
    data = gpt.disk(table)
    descriptors,_ = iso.fixture()
    for index,descriptor in enumerate(descriptors):
        data[(16+index)*2048:(17+index)*2048] = descriptor
    path.write_bytes(data)


class Preflight(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.base = Path(self.temp.name)
        self.image = self.base/'source.iso'
        fixture(self.image)
        self.output,self.work = self.base/'output.img',self.base/'work'

    def refuse(self,match):
        before = self.image.read_bytes()
        with patch.object(producer.subprocess,'run') as native:
            with self.assertRaisesRegex(ValueError,match):
                producer.prepare(self.image,self.output,self.work)
            native.assert_not_called()
        self.assertEqual(self.image.read_bytes(),before)
        self.assertFalse(self.work.exists())
        self.assertFalse(self.output.exists())

    def test_bios_unknown_layout_and_bad_raw_gpt_refuse_before_native_commands(self):
        for kind in (producer.media.FREEBSD_BOOT,bytes([1])*16):
            fixture(self.image,kind)
            self.refuse('only EFI plus DATRACE')
        fixture(self.image)
        data = bytearray(self.image.read_bytes());data[512+16]^=1;self.image.write_bytes(data)
        self.refuse('checksum')

    def test_invalid_fat_allocation_is_not_moved(self):
        self.refuse('FAT|boot|filesystem|BPB|MSDOS|sector')

    def test_iso_overclaim_and_outside_esp_refuse_before_native_commands(self):
        for sectors in (128,4096):
            fixture(self.image)
            data = bytearray(self.image.read_bytes())
            primary = bytearray(data[32768:34816]);iso.both(primary,80,4,sectors)
            data[32768:34816] = primary
            if sectors == 128:
                # Keep PVD extents internally bounded, but move ESP past it.
                table = bytearray(data[1024:1024+16384])
                struct.pack_into('<QQ',table,32,1024,1055)
                data = gpt.disk(table)
                data[32768:34816] = primary
                descriptors,_ = iso.fixture()
                data[34816:38912] = b''.join(descriptors[1:])
            self.image.write_bytes(data)
            # Isolate ISO preflight from the separate real FAT refusal control.
            with patch.object(producer.fat,'validate_fat',return_value={}):
                self.refuse('ESP must|ISO volume overlaps')

    def test_existing_output_work_and_input_symlinks_are_preserved(self):
        for target in (self.output,self.work):
            target.write_bytes(b'preserve')
            with self.assertRaisesRegex(ValueError,'fresh'):
                producer.prepare(self.image,self.output,self.work)
            self.assertEqual(target.read_bytes(),b'preserve')
            target.unlink()
        link = self.base/'link.iso';link.symlink_to(self.image)
        with self.assertRaisesRegex(ValueError,'nonsymlink'):
            producer.prepare(link,self.output,self.work)
        self.assertFalse(self.output.exists());self.assertFalse(self.work.exists())

    def test_builder_rejects_unknown_layout_or_bios_partitioning_before_work(self):
        for layout,mode in (('unknown','efi'),('partitioned','bios')):
            import os
            result = subprocess.run(['sh',str(ROOT/'scripts/make-efi-iso.sh'),str(self.image),
                'CONTROL',str(self.output),str(self.work),'BOOTX64.EFI',mode],
                env=dict(os.environ,LIVE_ROOT_LAYOUT=layout),capture_output=True,text=True)
            self.assertEqual(result.returncode,2,result.stderr)
            self.assertIn('LIVE_ROOT_LAYOUT',result.stderr)
            self.assertFalse(self.output.exists());self.assertFalse(self.work.exists())


if __name__ == '__main__':
    unittest.main()
