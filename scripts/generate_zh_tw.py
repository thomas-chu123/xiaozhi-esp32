"""Regenerate the firmware lookup tables with OpenCC 1.4.2 and its data directory."""

import subprocess
import sys
import tempfile
from pathlib import Path

data = Path(sys.argv[1])
output = Path(__file__).resolve().parents[1] / "main/zh_tw/chat_data.inc"


def convert(words):
    result = subprocess.run(["opencc", "-c", str(data / "s2tw.json")],
                            input="\n".join(words) + "\n", text=True,
                            capture_output=True, check=True)
    return dict(zip(words, result.stdout.splitlines(), strict=True))


def supported(word):
    return all(0x3400 <= ord(c) <= 0x9fff for c in word)


chars = convert([chr(i) for i in range(0x3400, 0xa000)])
chars = {a: b for a, b in chars.items() if a != b and len(b) == 1 and supported(b)}
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / "phrases.txt"
    subprocess.run(["opencc_dict", "-i", str(data / "STPhrases.ocd2"), "-o", str(path),
                    "-f", "ocd2", "-t", "text"], check=True)
    keys = {line.split()[0] for line in path.read_text(encoding="utf-8").splitlines()}
pairs = convert(sorted(w for w in keys if len(w) == 2 and supported(w)))
pairs = {a: b for a, b in pairs.items() if len(b) == 2 and supported(b)
         and b != "".join(chars.get(c, c) for c in a)}

with output.open("w", encoding="utf-8") as out:
    out.write("// Derived from OpenCC 1.4.2 by Carbo Kuo and contributors (Apache-2.0, see LICENSE).\n"
              "// Filtered and packed by scripts/generate_zh_tw.py. Each entry is source + target.\n")
    for name, table in [("kCharacters", chars), ("kPairs", pairs)]:
        out.write(f"static constexpr char {name}[] =\n")
        rows = [a + b for a, b in sorted(table.items())]
        for i in range(0, len(rows), 12):
            out.write('    "' + "".join(rows[i:i + 12]) + '"\n')
        out.write(";\n")
