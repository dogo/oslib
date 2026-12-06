#!/bin/sh
# Regenerates this test's SFont images: row 0 alternates the separator colour (pixel 0,0)
# and a glyph column, so every other column is one letter. Needs python3.
set -e
cd "$(dirname "$0")"
python3 -I - <<'PY'
import struct, zlib
def png(name, width, colortype=6):
    def chunk(t, b): return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
    if colortype == 6:
        sep, glyph = b"\xff\x00\xff\xff", b"\xff\xff\xff\xff"
    elif colortype == 2:
        sep, glyph = b"\xff\x00\xff", b"\xff\xff\xff"
    elif colortype == 0:
        sep, glyph = b"\x00", b"\xff"
    top = b"".join(glyph if x % 2 else sep for x in range(width))
    raw = b"\0" + top + b"\0" + glyph * width
    open(name, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, 2, 8, colortype, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
png("font10.png", 21)          # 10 letters (RGBA)
png("font10_rgb.png", 21, 2)   # 10 letters (RGB, no alpha)
png("font10_gray.png", 21, 0)  # 10 letters (8-bit grayscale)
png("font300.png", 601)        # 300 letters: more than OSL_SFONT holds (256)
# 0-letter SFont: row 0 is all separator colour
def chunk(t, b): return struct.pack(">I", len(b)) + t + b + struct.pack(">I", zlib.crc32(t + b))
sep = b"\xff\x00\xff\xff"
raw0 = b"\0" + sep * 8 + b"\0" + sep * 8
open("font0.png", "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 8, 2, 8, 6, 0, 0, 0))
    + chunk(b"IDAT", zlib.compress(raw0)) + chunk(b"IEND", b""))
PY
