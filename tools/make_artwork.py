# SPDX-License-Identifier: BSD-3-Clause
# Generates three small placeholder cover images (grey, with one, two or three lighter
# bars) as 8-bit greyscale PNG, for the gallery's Media page. Standard library only.
# Usage: python3 tools/make_artwork.py artwork
import struct, sys, zlib
from pathlib import Path

out = Path(sys.argv[1] if len(sys.argv) > 1 else "artwork")
out.mkdir(parents=True, exist_ok=True)
size, margin, background, bar = 256, 48, 96, 208


def chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


for i in range(3):
    bars = i + 1
    width = (size - 2 * margin) // (2 * bars - 1)      # bars and gaps of equal width
    rows = bytearray()
    for y in range(size):
        rows.append(0)                                 # filter type of the row: none
        for x in range(size):
            inside = margin <= y < size - margin and margin <= x < margin + width * (2 * bars - 1)
            rows.append(bar if inside and (x - margin) // width % 2 == 0 else background)
    header = struct.pack(">IIBBBBB", size, size, 8, 0, 0, 0, 0)    # 8 bit, greyscale
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
           + chunk(b"IDAT", zlib.compress(bytes(rows), 9)) + chunk(b"IEND", b""))
    (out / f"artwork{i}.png").write_bytes(png)
    print(out / f"artwork{i}.png")
