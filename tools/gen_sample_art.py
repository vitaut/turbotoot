#!/usr/bin/env python3
"""Generates the sample avatars and custom emojis used by the offline demo.

Each picture is drawn as ASCII art in the 16 VGA colours and written as a
32x32 RGBA PNG (upscaled with nearest neighbour), so the files look like
regular downloaded images while staying crisp when turbotoot shrinks them
back to 8x8 half-block cells.

Usage:
    tools/gen_sample_art.py [--preview contact-sheet.png]

Only the Python standard library is needed; --preview also needs Pillow.
"""

import argparse
import pathlib
import struct
import zlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
SIZE = 32

# ASCII art colour codes: '.' is transparent, the rest are VGA colours.
VGA = {
    "K": (0x00, 0x00, 0x00), "b": (0x00, 0x00, 0xAA), "g": (0x00, 0xAA, 0x00),
    "c": (0x00, 0xAA, 0xAA), "r": (0xAA, 0x00, 0x00), "m": (0xAA, 0x00, 0xAA),
    "n": (0xAA, 0x55, 0x00), "w": (0xAA, 0xAA, 0xAA), "D": (0x55, 0x55, 0x55),
    "B": (0x55, 0x55, 0xFF), "G": (0x55, 0xFF, 0x55), "C": (0x55, 0xFF, 0xFF),
    "R": (0xFF, 0x55, 0x55), "M": (0xFF, 0x55, 0xFF), "Y": (0xFF, 0xFF, 0x55),
    "W": (0xFF, 0xFF, 0xFF),
}

AVATARS = {
    "sysop": [
        "..YYYY..",
        ".YYYYYY.",
        "YYKYYKYY",
        "YYYYYYYY",
        "YKYYYYKY",
        "YYKKKKYY",
        ".YYYYYY.",
        "..YYYY..",
    ],
    "retro": [
        "........",
        "..WWWW..",
        ".WWWWWWW",
        "WWKWWWWW",
        "WWWWWWWW",
        "WW.WWWWW",
        "W..WW.WW",
        "W..WW.WW",
    ],
    "pascal": [
        "wwwwwwww",
        "w......w",
        "w.WWWW.w",
        "w.WW.WWw",
        "w.WWWW.w",
        "w.WW...w",
        "w.WW...w",
        "wwwwwwww",
    ],
    "kernel": [
        "..KKKK..",
        ".KKKKKK.",
        ".KWKKWK.",
        ".KKYYKK.",
        "KKWWWWKK",
        "KWWWWWWK",
        ".KWWWWK.",
        ".YY..YY.",
    ],
    "dos": [
        "wwwwwwww",
        "wKKKKKKw",
        "wKGGKKKw",
        "wKKKKKKw",
        "wwwwwwww",
        "...ww...",
        "wwwwwwww",
        "wDwDwDww",
    ],
    "ada": [
        "...MM...",
        ".M.MM.M.",
        "..MMMM..",
        "MMM..MMM",
        "MMM..MMM",
        "..MMMM..",
        ".M.MM.M.",
        "...MM...",
    ],
    "baud": [
        "........",
        ".DDDDDD.",
        "DwwwwwwD",
        "DwGwRwwD",
        "DwwwwwwD",
        "DDDDDDDD",
        ".D....D.",
        "........",
    ],
    "neko": [
        "n......n",
        "nn....nn",
        "nnnnnnnn",
        "nGnnnnGn",
        "nnnnnnnn",
        "nnnRRnnn",
        ".nnnnnn.",
        "..nnnn..",
    ],
    "floppy": [
        "KKwwwwKK",
        "KKwwKwKK",
        "KKwwwwKK",
        "KKKKKKKK",
        "KWWWWWWK",
        "KWDDDDWK",
        "KWWWWWWK",
        "KKKKKKKK",
    ],
    "ghost": [
        "..RRRR..",
        ".RRRRRR.",
        "RWWRRWWR",
        "RWBRRWBR",
        "RRRRRRRR",
        "RRRRRRRR",
        "RRRRRRRR",
        "RR.RR.RR",
    ],
    "turbotoot": [
        "....YYY.",
        "...YYY..",
        "..YYY...",
        ".YYYYYY.",
        "...YYY..",
        "..YYY...",
        ".YYY....",
        ".Y......",
    ],
    "vga": [
        "KKbbggcc",
        "KKbbggcc",
        "rrmmnnww",
        "rrmmnnww",
        "DDBBGGCC",
        "DDBBGGCC",
        "RRMMYYWW",
        "RRMMYYWW",
    ],
    "alien": [
        "...GG...",
        "..GGGG..",
        ".GGGGGG.",
        "GG.GG.GG",
        "GGGGGGGG",
        "..G..G..",
        ".G.GG.G.",
        "G.G..G.G",
    ],
}

EMOJIS = {
    "blob_smile": ("Blobs", [
        "..YYYY..",
        ".YYYYYY.",
        "YYKYYKYY",
        "YYKYYKYY",
        "YYYYYYYY",
        "YKYYYYKY",
        ".YKKKKY.",
        "..YYYY..",
    ]),
    "blob_wink": ("Blobs", [
        "..YYYY..",
        ".YYYYYY.",
        "YYKYYYYY",
        "YYKYKKYY",
        "YYYYYYYY",
        "YKYYYYKY",
        ".YKKKKY.",
        "..YYYY..",
    ]),
    "blob_sad": ("Blobs", [
        "..YYYY..",
        ".YYYYYY.",
        "YKYYYYKY",
        "YYKYYKYY",
        "YCYYYYYY",
        "YCYKKYYY",
        ".YKYYKY.",
        "..YYYY..",
    ]),
    "blob_heart": ("Blobs", [
        "..YYYY..",
        ".YYYYYY.",
        "YRRYYRRY",
        "YRRYYRRY",
        "YYYYYYYY",
        "YKYYYYKY",
        ".YKKKKY.",
        "..YYYY..",
    ]),
    "blob_cool": ("Blobs", [
        "..YYYY..",
        ".YYYYYY.",
        "KKKKKKKK",
        "YKKYYKKY",
        "YYYYYYYY",
        "YYYYYKYY",
        ".YKKKYY.",
        "..YYYY..",
    ]),
    "blob_angry": ("Blobs", [
        "..RRRR..",
        ".RRRRRR.",
        "RKRRRRKR",
        "RRKRRKRR",
        "RRRRRRRR",
        "RRKKKKRR",
        ".RKRRKR.",
        "..RRRR..",
    ]),
    "blob_sleep": ("Blobs", [
        "..YYYY.W",
        ".YYYYYWW",
        "YYYYYYYW",
        "YKKYKKYY",
        "YYYYYYYY",
        "YYYKKYYY",
        ".YYYYYY.",
        "..YYYY..",
    ]),
    "blob_wow": ("Blobs", [
        "..YYYY..",
        ".YYYYYY.",
        "YKKYYKKY",
        "YKKYYKKY",
        "YYYYYYYY",
        "YYYKKYYY",
        ".YYKKYY.",
        "..YYYY..",
    ]),
    "blobcat": ("Blobs", [
        "Y......Y",
        "YY....YY",
        "YYYYYYYY",
        "YKYYYYKY",
        "YYYYYYYY",
        "YYYKKYYY",
        ".YYYYYY.",
        "..YYYY..",
    ]),
    "floppy": ("Retro", [
        "KKwwwwKK",
        "KKwwKwKK",
        "KKwwwwKK",
        "KKKKKKKK",
        "KWWWWWWK",
        "KWDDDDWK",
        "KWWWWWWK",
        "KKKKKKKK",
    ]),
    "crt": ("Retro", [
        "wwwwwwww",
        "wbbbbbbw",
        "wbWWbbbw",
        "wbbbbbbw",
        "wwwwwwww",
        "...ww...",
        ".wwwwww.",
        "........",
    ]),
    "joystick": ("Retro", [
        "..RR....",
        ".RRRR...",
        "..RR....",
        "...D....",
        "...D....",
        ".KKKKKK.",
        "KKRKKKKK",
        "KKKKKKKK",
    ]),
    "cassette": ("Retro", [
        "DDDDDDDD",
        "DWWWWWWD",
        "DWKWWKWD",
        "DWWWWWWD",
        "DDDDDDDD",
        "DDwwwwDD",
        "DDDDDDDD",
        "........",
    ]),
    "hourglass": ("Retro", [
        "nnnnnnnn",
        ".W....W.",
        "..WYYW..",
        "...YY...",
        "...WW...",
        "..WYYW..",
        ".WYYYYW.",
        "nnnnnnnn",
    ]),
    "cursor": ("Retro", [
        "........",
        "........",
        "........",
        "........",
        "........",
        "WWWWWWWW",
        "WWWWWWWW",
        "........",
    ]),
    "bsod": ("Retro", [
        "wwwwwwww",
        "wBBBBBBw",
        "wBWBBBBw",
        "wBBBWWBw",
        "wBWBBBBw",
        "wBBBBBBw",
        "wBWWWWBw",
        "wwwwwwww",
    ]),
    "turbo": ("Retro", [
        "DDDDDDDD",
        "DwwwwwwD",
        "DwGGwwwD",
        "DwGGwwwD",
        "DwwwwwwD",
        "DwYYYYwD",
        "DwwwwwwD",
        "DDDDDDDD",
    ]),
    "dos_prompt": ("Retro", [
        "KKKKKKKK",
        "KwwwKKKK",
        "KwKKKwKK",
        "KwKKKKwK",
        "KwKKKwKK",
        "KwwwKKKK",
        "KKKKKGGK",
        "KKKKKKKK",
    ]),
    "mastodon": ("Fediverse", [
        ".wwwww..",
        "wwwwwwww",
        "wKwwwwww",
        "wwwwwwww",
        "Ww.wwwww",
        "W..ww.ww",
        "W..ww.ww",
        ".W......",
    ]),
    "fediverse": ("Fediverse", [
        "...YY...",
        "..Y..Y..",
        "RR....GG",
        "R.R..G.G",
        ".R.MM.G.",
        "..MMMM..",
        ".CC..BB.",
        ".CC..BB.",
    ]),
    "boost": ("Fediverse", [
        ".G......",
        "GGGGGG..",
        ".G...G..",
        ".....G..",
        "..G.....",
        "..G...G.",
        "..GGGGGG",
        "......G.",
    ]),
    "star": ("Fediverse", [
        "...YY...",
        "...YY...",
        "YYYYYYYY",
        ".YYYYYY.",
        "..YYYY..",
        ".YYYYYY.",
        ".YY..YY.",
        "Y......Y",
    ]),
    "heart": ("Fediverse", [
        ".RR..RR.",
        "RRRRRRRR",
        "RWRRRRRR",
        "RRRRRRRR",
        ".RRRRRR.",
        "..RRRR..",
        "...RR...",
        "........",
    ]),
    "toot": ("Fediverse", [
        "WWWWWWWW",
        "WWWWWWWW",
        "WKWKWKWW",
        "WWWWWWWW",
        "WWWWWWWW",
        ".WW.....",
        ".W......",
        "........",
    ]),
    "bookmark": ("Fediverse", [
        ".MMMMMM.",
        ".MMMMMM.",
        ".MMWWMM.",
        ".MMMMMM.",
        ".MMMMMM.",
        ".MMMMMM.",
        ".MM..MM.",
        ".M....M.",
    ]),
    "coffee": ("Food", [
        "..W.W...",
        ".W.W....",
        "........",
        "WWWWWW..",
        "WnnnnWWW",
        "WnnnnW.W",
        "WnnnnWWW",
        ".WWWW...",
    ]),
    "pizza": ("Food", [
        "nnnnnnnn",
        "YYYYYYYY",
        ".YRYYRY.",
        ".YYYYYY.",
        "..YYRY..",
        "..YYYY..",
        "...YY...",
        "...Y....",
    ]),
    "cookie": ("Food", [
        "..nnnn..",
        ".nnKnnn.",
        "nnnnnKnn",
        "nKnnnnnn",
        "nnnnKnnn",
        "nnKnnnKn",
        ".nnnnnn.",
        "..nnnn..",
    ]),
    "fire": ("Misc", [
        "...R....",
        "...RR...",
        "..RRR.R.",
        ".RRYRRR.",
        ".RYYYRR.",
        "RRYYYYRR",
        "RYYWWYYR",
        ".RYYYYR.",
    ]),
    "rocket": ("Misc", [
        "...WW...",
        "..WWWW..",
        "..WCCW..",
        "..WWWW..",
        "..WWWW..",
        ".RWWWWR.",
        "RR.YY.RR",
        "...RR...",
    ]),
    "check": ("Misc", [
        "........",
        ".......G",
        "......GG",
        ".....GG.",
        "G...GG..",
        "GG.GG...",
        ".GGG....",
        "..G.....",
    ]),
    "cross": ("Misc", [
        "RR....RR",
        "RRR..RRR",
        ".RRRRRR.",
        "..RRRR..",
        "..RRRR..",
        ".RRRRRR.",
        "RRR..RRR",
        "RR....RR",
    ]),
}


def pixels(art):
    """Returns SIZE x SIZE RGBA rows for an ASCII art picture."""
    scale = SIZE // len(art)
    assert all(len(row) == len(art) for row in art), "art must be square"
    rows = []
    for line in art:
        row = []
        for code in line:
            rgba = (0, 0, 0, 0) if code == "." else VGA[code] + (255,)
            row.extend([rgba] * scale)
        rows.extend([row] * scale)
    return rows


def write_png(path, rows):
    def chunk(kind, data):
        return (struct.pack(">I", len(data)) + kind + data +
                struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF))

    raw = b"".join(b"\x00" + bytes(channel for pixel in row for channel in pixel)
                   for row in rows)
    header = struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, 6, 0, 0, 0)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) +
                     chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def preview(path, pictures):
    from PIL import Image, ImageDraw

    zoom, columns = 4, 8
    cell = SIZE * zoom // 2 + 24
    lines = (len(pictures) + columns - 1) // columns
    sheet = Image.new("RGB", (columns * cell, lines * cell), VGA["b"])
    draw = ImageDraw.Draw(sheet)
    for i, (name, rows) in enumerate(pictures):
        image = Image.new("RGBA", (SIZE, SIZE))
        image.putdata([pixel for row in rows for pixel in row])
        image = image.resize((SIZE * zoom // 2, SIZE * zoom // 2), Image.NEAREST)
        x, y = (i % columns) * cell + 12, (i // columns) * cell + 4
        sheet.paste(image, (x, y), image)
        draw.text((x, y + SIZE * zoom // 2 + 4), name, fill=VGA["W"])
    sheet.save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--preview", help="also write a contact sheet of all pictures")
    args = parser.parse_args()

    pictures = []
    for name, art in AVATARS.items():
        rows = pixels(art)
        write_png(ROOT / "assets" / "avatars" / f"{name}.png", rows)
        pictures.append((f"@{name}", rows))
    for name, (_, art) in EMOJIS.items():
        rows = pixels(art)
        write_png(ROOT / "assets" / "emoji" / f"{name}.png", rows)
        pictures.append((f":{name}:", rows))
    if args.preview:
        preview(args.preview, pictures)
    print(f"wrote {len(AVATARS)} avatars and {len(EMOJIS)} emojis")


if __name__ == "__main__":
    main()
