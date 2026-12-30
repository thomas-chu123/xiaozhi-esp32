import struct
import unittest
import zlib

from scripts.xiao_versions import current_version, version


def record(seq, state=2):
    crc = zlib.crc32(struct.pack("<I", seq), 0xFFFFFFFF)
    return struct.pack("<I20xII", seq, state, crc)


class VersionTests(unittest.TestCase):
    def setUp(self):
        self.flash = bytearray(b"\xff" * 0x40000)
        for i, (kind, subtype, address) in enumerate(
            [(1, 0, 0xd000), (0, 16, 0x20000), (0, 17, 0x30000)]
        ):
            struct.pack_into("<HBBI", self.flash, 0x8000 + i * 32, 0x50aa, kind, subtype, address)
        for offset, name in [(0x20000, b"old"), (0x30000, b"new")]:
            struct.pack_into("<B31xI12x32s", self.flash, offset, 0xe9, 0xabcd5432, name)

    def read(self, offset, size):
        return bytes(self.flash[offset:offset + size])

    def test_erased_and_updated(self):
        self.assertEqual(current_version(self.read), "old")
        self.flash[0xd000:0xd020] = record(1)
        self.flash[0xe000:0xe020] = record(2)
        self.assertEqual(current_version(self.read), "new")
        self.flash[0xd000:0xd020] = record(3, 4)
        self.assertEqual(current_version(self.read), "new")
        self.flash[0xe01f] ^= 1
        self.assertEqual(current_version(self.read), "old")

    def test_unknown_header(self):
        with self.assertRaises(ValueError):
            version(bytes(80))
