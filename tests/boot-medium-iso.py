#!/usr/bin/env python3
"""Declared ISO bounds controls; no native descriptor or write admission."""
import importlib.util
from pathlib import Path
import unittest
from unittest.mock import Mock

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('medium', ROOT/'tools/boottrace/boot-medium.py')
medium = importlib.util.module_from_spec(spec)
spec.loader.exec_module(medium)


def both(data, offset, width, value):
    data[offset:offset+2*width] = value.to_bytes(width, 'little') + value.to_bytes(width, 'big')


def fixture(boot=True):
    """Small single-volume ISO metadata, with trace storage starting at 1 MiB."""
    primary = bytearray(2048)
    primary[:7] = b'\x01CD001\x01'
    primary[40:72] = b'LIVE'.ljust(32, b' ')
    both(primary, 80, 4, 128)
    for offset, value in ((120, 1), (124, 1), (128, 2048)):
        both(primary, offset, 2, value)
    both(primary, 132, 4, 10)
    primary[140:144] = (20).to_bytes(4, 'little')
    primary[148:152] = (21).to_bytes(4, 'big')
    root = bytearray(34)
    root[0] = 34
    both(root, 2, 4, 22)
    both(root, 10, 4, 2048)
    root[25] = 2
    both(root, 28, 2, 1)
    root[32] = 1
    primary[156:190] = root
    primary[881] = 1
    terminator = bytearray(2048)
    terminator[:7] = b'\xffCD001\x01'
    descriptors = [primary]
    if boot:
        descriptor = bytearray(2048)
        descriptor[:7] = b'\x00CD001\x01'
        descriptor[7:39] = b'EL TORITO SPECIFICATION'.ljust(32, b'\0')
        descriptor[71:75] = (19).to_bytes(4, 'little')
        descriptors.append(descriptor)
    descriptors.append(terminator)
    selected = dict(start_lba=2048, sectors=524288, sector_bytes=512,
                    disk_bytes=300*1024*1024)
    return descriptors, selected


def observe(descriptors, selected):
    calls = []
    def read(offset, length):
        calls.append((offset, length))
        return bytes(descriptors[offset//2048-16])
    result = medium.validate_iso_bounds(read, selected, 'LIVE')
    return result, calls


class IsoBounds(unittest.TestCase):
    def test_disjoint_volume_is_only_a_read_only_observation(self):
        for boot, reads in ((True, 3), (False, 2)):
            with self.subTest(boot=boot):
                d, s = fixture(boot)
                r, calls = observe(d, s)
                self.assertEqual(r['volume_bytes'], 262144)
                self.assertEqual(r['trace_start_bytes'], 1048576)
                self.assertEqual(r['gap_bytes'], 786432)
                self.assertTrue(r['read_only'])
                self.assertFalse(r['writes_admitted'])
                self.assertTrue(r['filesystem_allocation_validation_required'])
                self.assertTrue(r['native_consumer_and_writer_admission_required'])
                self.assertEqual(calls, [(n*2048, 2048) for n in range(16, 16+reads)])

    def test_adjacent_extents_allowed_but_one_block_overlap_refused(self):
        d, s = fixture()
        both(d[0], 80, 4, 512)
        self.assertEqual(observe(d, s)[0]['gap_bytes'], 0)
        both(d[0], 80, 4, 513)
        with self.assertRaisesRegex(ValueError, 'overlaps'):
            observe(d, s)

    def test_all_both_endian_fields_must_agree(self):
        for offset, width in ((80, 4), (120, 2), (124, 2), (128, 2), (132, 4),
                              (158, 4), (166, 4), (184, 2)):
            d, s = fixture()
            d[0][offset+width] ^= 1
            with self.subTest(offset=offset), self.assertRaisesRegex(ValueError, 'byte-order'):
                observe(d, s)

    def test_root_and_path_tables_and_boot_catalog_must_be_in_volume(self):
        for kind in ('root_start', 'root_length', 'path_length', 'little_path',
                     'big_path', 'optional_little', 'optional_big', 'catalog'):
            d, s = fixture()
            if kind == 'root_start': both(d[0], 158, 4, 128)
            elif kind == 'root_length': both(d[0], 166, 4, 128*2048)
            elif kind == 'path_length': both(d[0], 132, 4, 128*2048)
            elif kind == 'little_path': d[0][140:144] = bytes(4)
            elif kind == 'big_path': d[0][148:152] = (128).to_bytes(4, 'big')
            elif kind == 'optional_little': d[0][144:148] = (128).to_bytes(4, 'little')
            elif kind == 'optional_big': d[0][152:156] = (128).to_bytes(4, 'big')
            elif kind == 'catalog': d[1][71:75] = bytes(4)
            with self.subTest(kind=kind), self.assertRaisesRegex(ValueError, 'extent'):
                observe(d, s)

    def test_metadata_cannot_point_into_descriptor_blocks(self):
        for offset, endian in ((140, 'little'), (148, 'big')):
            d, s = fixture()
            d[0][offset:offset+4] = (18).to_bytes(4, endian)
            with self.subTest(offset=offset), self.assertRaisesRegex(ValueError, 'extent'):
                observe(d, s)

    def test_extended_root_directory_profiles_refused(self):
        for offset, value in ((156, 33), (157, 1), (181, 0), (182, 1),
                              (183, 1), (188, 2), (189, 1)):
            d, s = fixture()
            d[0][offset] = value
            with self.subTest(offset=offset), self.assertRaisesRegex(ValueError, 'root directory'):
                observe(d, s)

    def test_label_block_size_version_and_multivolume_mismatch_refused(self):
        for fault in ('label', 'NUL_label', 'version', 'set', 'sequence', 'block'):
            d, s = fixture()
            if fault == 'label': d[0][40] = ord('X')
            elif fault == 'NUL_label': d[0][44] = 0
            elif fault == 'version': d[0][881] = 2
            elif fault == 'set': both(d[0], 120, 2, 2)
            elif fault == 'sequence': both(d[0], 124, 2, 2)
            elif fault == 'block': both(d[0], 128, 2, 512)
            with self.subTest(fault=fault), self.assertRaisesRegex(ValueError, 'profile mismatch'):
                observe(d, s)

    def test_unrecognized_ambiguous_or_incomplete_descriptor_profiles_refused(self):
        for fault in ('signature', 'version', 'supplementary', 'duplicate_primary',
                      'duplicate_boot', 'missing_primary', 'boot_system', 'unterminated'):
            d, s = fixture()
            if fault == 'signature': d[1][1] = 0
            elif fault == 'version': d[2][6] = 2
            elif fault == 'supplementary': d[1][0] = 2
            elif fault == 'duplicate_primary': d[1] = d[0]
            elif fault == 'duplicate_boot': d[2] = d[1]
            elif fault == 'missing_primary': d[0] = d[2]
            elif fault == 'boot_system': d[1][7] = 0
            elif fault == 'unterminated': d[2][0] = 3
            with self.subTest(fault=fault), self.assertRaises(ValueError):
                observe(d, s)

    def test_short_descriptor_is_not_retried(self):
        _, s = fixture()
        read = Mock(return_value=b'\x01CD001\x01')
        with self.assertRaisesRegex(OSError, 'short ISO'):
            medium.validate_iso_bounds(read, s, 'LIVE')
        read.assert_called_once_with(32768, 2048)

    def test_invalid_label_or_geometry_refuses_before_any_read(self):
        _, s = fixture()
        read = Mock()
        for label in ('', 'live', 'LIVE/OTHER', 'L'*33, None):
            with self.subTest(label=label), self.assertRaises(ValueError):
                medium.validate_iso_bounds(read, s, label)
        for key in s:
            for value in (None, True, 0, -1, 2**64):
                with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                    medium.validate_iso_bounds(read, dict(s, **{key: value}), 'LIVE')
        for changed in (dict(sector_bytes=4096), dict(disk_bytes=1025),
                        dict(disk_bytes=1048576), dict(start_lba=64)):
            with self.subTest(changed=changed), self.assertRaises(ValueError):
                medium.validate_iso_bounds(read, dict(s, **changed), 'LIVE')
        read.assert_not_called()


if __name__ == '__main__':
    unittest.main()
