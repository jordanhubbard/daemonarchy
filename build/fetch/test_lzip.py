"""Round-trip test of source_ref.lzip_decompress: members built with liblzma's raw LZMA1 encoder, two of them concatenated."""
import lzma
import os
import struct
import sys
import unittest
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import source_ref  # noqa: E402


def member(data, dict_byte=0x17):
    ds = 1 << (dict_byte & 0x1F)
    ds -= (ds // 16) * (dict_byte >> 5)
    c = lzma.LZMACompressor(lzma.FORMAT_RAW, filters=[{"id": lzma.FILTER_LZMA1, "dict_size": ds, "lc": 3, "lp": 0, "pb": 2}])
    body = c.compress(data) + c.flush()
    head = b"LZIP" + bytes([1, dict_byte])
    trailer = struct.pack("<IQQ", zlib.crc32(data), len(data), len(head) + len(body) + 20)
    return head + body + trailer


class LzipTest(unittest.TestCase):
    def test_one_member(self):
        d = b"hello lzip\n" * 1000
        self.assertEqual(source_ref.lzip_decompress(member(d)), d)

    def test_two_members(self):
        self.assertEqual(source_ref.lzip_decompress(member(b"abc" * 50) + member(b"xyz" * 70)), b"abc" * 50 + b"xyz" * 70)

    def test_bad_crc(self):
        m = bytearray(member(b"data" * 20))
        m[-12] ^= 1
        with self.assertRaises(SystemExit):
            source_ref.lzip_decompress(bytes(m))


if __name__ == "__main__":
    unittest.main()
