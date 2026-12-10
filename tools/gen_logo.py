#!/usr/bin/env python3
"""Draws doc/logo.png, the logo shown in the README, from src/core/logo.cpp.

Every pixel of the logo becomes a square of SCALE x SCALE pixels so that it
stays crisp in web browsers, which smooth images they enlarge.

Usage:
    tools/gen_logo.py

Only the Python standard library is needed.
"""

import pathlib
import re
import struct
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
SCALE = 10

# The VGA colours that src/core/logo.cpp gives each character.
COLORS = {
    ".": (0x00, 0x00, 0xAA),
    "W": (0xFF, 0xFF, 0xFF),
    "Y": (0xFF, 0xFF, 0x55),
    "C": (0x55, 0xFF, 0xFF),
}


def read_rows():
    source = (ROOT / "src/core/logo.cpp").read_text()
    rows = re.findall(r'^\s*"([.WYC]+)",$', source, re.MULTILINE)
    if not rows or len({len(row) for row in rows}) != 1:
        raise SystemExit("cannot find the logo in src/core/logo.cpp")
    return rows


def png(width, height, rgb_rows):
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    raw = b"".join(b"\x00" + row for row in rgb_rows)
    return (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b""))


def main():
    rows = read_rows()
    rgb_rows = []
    for row in rows:
        line = b"".join(bytes(COLORS[pixel]) * SCALE for pixel in row)
        rgb_rows.extend([line] * SCALE)
    (ROOT / "doc/logo.png").write_bytes(png(len(rows[0]) * SCALE, len(rows) * SCALE, rgb_rows))


if __name__ == "__main__":
    main()
