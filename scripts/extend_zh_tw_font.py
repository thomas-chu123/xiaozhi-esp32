"""Extend the XIAO common CBIN in the build directory, leaving vendor fonts untouched."""
import hashlib
import json
import struct
from pathlib import Path


def extend_font(source, supplement, output_dir):
    source = Path(source)
    data = source.read_bytes()
    # Only the pinned 20px, plain 4bpp CBIN layout with class kerning is supported.
    if hashlib.sha256(data).hexdigest() != "82f0d5e97e8423bd6d6ecd4d53e0aed742704565b1dcc21124f90658d7d4c40e":
        raise ValueError("Review the XIAO font supplement for this new common font version")
    charset = source.parents[1] / "charsets/common.json"
    points = json.loads(charset.read_text())["codepoints"]
    dsc = struct.unpack_from("<I", data, 24)[0]
    bitmap, glyphs, _, kern = [dsc + n for n in struct.unpack_from("<4I", data, dsc)]
    _, left, right = struct.unpack_from("<3I", data, kern)
    pixels = bytearray(data[bitmap:glyphs])
    # Preserve glyph metrics and both kerning classes when reordering by codepoint.
    entries = {cp: (data[glyphs+16*i:glyphs+16*i+16], data[kern+left+i], data[kern+right+i])
               for i, cp in enumerate(points, 1)}
    with Path(supplement).open("rb") as stream:
        while header := stream.read(6):
            cp, w, h, x, y = struct.unpack("<HBBbb", header)
            size = (w*h + 1) // 2
            image = stream.read(size)
            if not size or len(image) != size or cp in entries:
                raise ValueError(f"Invalid supplemental glyph U+{cp:04X}")
            entries[cp] = (struct.pack("<IIHHhh", len(pixels), 20*16, w, h, x, y), 0, 0)
            pixels.extend(image)
    codes = sorted(entries)
    out = bytearray(data[:kern+left])

    def append_aligned(block):
        out.extend(bytes(-len(out) % 4))
        offset = len(out)
        out.extend(block)
        return offset

    for index in (1, 2):
        offset = append_aligned(b"\0" + bytes(entries[c][index] for c in codes))
        struct.pack_into("<I", out, kern + 4*index, offset - kern)
    bitmap = append_aligned(pixels)
    glyphs = append_aligned(bytes(16) + b"".join(entries[c][0] for c in codes))
    # LV_FONT_FMT_TXT_CMAP_SPARSE_TINY, one sorted BMP range, glyph ID zero reserved.
    cmap = append_aligned(struct.pack("<IHHIIHBx", codes[0], codes[-1]-codes[0]+1,
                                     1, 20, 0, len(codes), 3))
    out.extend(struct.pack(f"<{len(codes)}H", *(c-codes[0] for c in codes)))
    struct.pack_into("<III", out, dsc, bitmap-dsc, glyphs-dsc, cmap-dsc)
    flags = struct.unpack_from("<H", out, dsc+18)[0]
    struct.pack_into("<H", out, dsc+18, (flags & ~0x1ff) | 1)
    target = Path(output_dir) / "zh_tw" / source.name
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_bytes(out)
    print(f"XIAO zh-TW: {len(codes)} glyphs")
    return str(target)
