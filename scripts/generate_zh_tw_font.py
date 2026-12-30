"""Generate the XIAO 20 px supplement from Google Fonts ofl/notosanstc/NotoSansTC[wght].ttf.

Run manually with the font path, Pillow and fontTools. The generated bitmap subset
is distributed under the SIL Open Font License (main/zh_tw/OFL.txt).
"""
import hashlib
import json
import re
import struct
import sys
from pathlib import Path

from fontTools.ttLib import TTFont
from PIL import ImageFont

root = Path(__file__).resolve().parents[1]
dest = root / "main/zh_tw"
source = Path(sys.argv[1])
if hashlib.sha256(source.read_bytes()).hexdigest() != "864727d210d54f2537bbe23b3a839436c3992af72de9322af5270897246bd44f":
    raise ValueError("Unexpected Noto Sans TC version")
common = root / "managed_components/78__xiaozhi-fonts/charsets/common.json"
existing = set(json.loads(common.read_text())["codepoints"])
# Include the first Big5 level (frequent Traditional characters) and every conversion output.
wanted = {ord(c) for hi in range(0xa4, 0xc7) for lo in range(0x40, 0xff)
          for c in bytes((hi, lo)).decode("big5", errors="ignore") if 0x4e00 <= ord(c) <= 0x9fff}
tables = (dest / "chat_data.inc").read_text(encoding="utf-8").split("static constexpr")[1:]
for width, table in enumerate(tables, 1):
    text = "".join(re.findall(r'"([^"]+)"', table))
    for i in range(width, len(text), 2 * width):
        wanted.update(map(ord, text[i:i + width]))

font = ImageFont.truetype(str(source), 20)
font.set_variation_by_axes([400])
available = set(TTFont(source).getBestCmap())
with (dest / "supplement_20_4.dat").open("wb") as out:
    for cp in sorted((wanted - existing) & available):
        mask, (x, y) = font.getmask2(chr(cp), mode="L", anchor="ls")
        w, h = mask.size
        pixels = bytes(mask) + b"\0"
        out.write(struct.pack("<HBBbb", cp, w, h, x, -y - h))
        out.write(bytes((pixels[i] & 0xf0) | (pixels[i+1] >> 4) for i in range(0, w*h, 2)))
print("Added", len((wanted - existing) & available), "unavailable", len(wanted - existing - available))
