import json
import struct
import tempfile
import unittest
from pathlib import Path

from scripts.extend_zh_tw_font import extend_font


ROOT = Path(__file__).resolve().parents[2]
FONTS = ROOT / "managed_components/78__xiaozhi-fonts"
FONT = FONTS / "cbin/font_noto_sans_common_20_4.bin"
SUPPLEMENT = ROOT / "main/zh_tw/supplement_20_4.dat"


def glyph(data, index):
    dsc = struct.unpack_from("<I", data, 24)[0]
    pixels, glyphs, _, kern = [dsc + n for n in struct.unpack_from("<4I", data, dsc)]
    _, left, right = struct.unpack_from("<3I", data, kern)
    offset, advance, w, h, x, y = struct.unpack_from("<IIHHhh", data, glyphs + index * 16)
    start = pixels + offset
    return (advance, w, h, x, y, data[kern + left + index], data[kern + right + index],
            data[start:start + (w*h + 1)//2])


class TraditionalFontTest(unittest.TestCase):
    @unittest.skipUnless(FONT.is_file(), "requires installed xiaozhi-fonts component")
    def test_xiao_assets(self):
        with tempfile.TemporaryDirectory() as directory:
            data = Path(extend_font(FONT, SUPPLEMENT, directory)).read_bytes()
        dsc = struct.unpack_from("<I", data, 24)[0]
        cmap = dsc + struct.unpack_from("<I", data, dsc + 8)[0]
        start, length, first, offsets, _, count, kind = struct.unpack_from("<IHHIIHBx", data, cmap)
        self.assertEqual((first, kind), (1, 3))
        codes = [start + n for n in struct.unpack_from(f"<{count}H", data, cmap + offsets)]
        self.assertEqual(codes, sorted(set(codes)))
        self.assertEqual(codes[-1], start + length - 1)
        ids = dict(zip(codes, range(1, count + 1)))
        original = FONT.read_bytes()
        points = json.loads((FONTS / "charsets/common.json").read_text())["codepoints"]
        for i, cp in enumerate(points, 1):
            self.assertEqual(glyph(original, i), glyph(data, ids[cp]))
        self.assertNotIn(ord("颱"), points)
        for char in "臺灣這裡有颱風頭髮鬧鐘":
            self.assertTrue(any(glyph(data, ids[ord(char)])[-1]))
