#!/usr/bin/env python3
"""Runs turbotoot in a virtual terminal and saves what it draws as a PNG.

The program is started in a pseudo-terminal, fed a script of keystrokes and
its output is interpreted by the pyte terminal emulator; the final screen is
then drawn with a bitmap-style TrueType font such as "PxPlus IBM VGA 9x16"
from the Ultimate Oldschool PC Font Pack (https://int10h.org/oldschool-pc-fonts/).

Usage:
    tools/screenshot.py --font PxPlus_IBM_VGA_9x16.ttf --output doc/screenshot.png \\
        [--binary build/src/turbotoot] [--size 100x37] [--script "wait 2; key F6"] \\
        [-- turbotoot arguments]

Script commands, separated by ';':
    wait SECONDS      let the program run
    key NAME          press a key: F1-F10, Up, Down, Left, Right, PgUp, PgDn,
                      Home, End, Enter, Esc, Tab, Space, Backspace, Alt+<c>, Ctrl+<c>
    type TEXT         type literal text

Requires pyte and Pillow (pip install pyte pillow); fontTools is used if
present to fall back to other fonts for characters the main font lacks.
"""

import argparse
import fcntl
import os
import pathlib
import select
import signal
import struct
import subprocess
import termios
import time

import pyte
from PIL import Image, ImageDraw, ImageFont

KEYS = {
    "F1": "\x1bOP", "F2": "\x1bOQ", "F3": "\x1bOR", "F4": "\x1bOS",
    "F5": "\x1b[15~", "F6": "\x1b[17~", "F7": "\x1b[18~", "F8": "\x1b[19~",
    "F9": "\x1b[20~", "F10": "\x1b[21~",
    "Up": "\x1b[A", "Down": "\x1b[B", "Right": "\x1b[C", "Left": "\x1b[D",
    "PgUp": "\x1b[5~", "PgDn": "\x1b[6~", "Home": "\x1b[H", "End": "\x1b[F",
    "Enter": "\r", "Esc": "\x1b", "Tab": "\t", "Space": " ", "Backspace": "\x7f",
}

# xterm's default 16 colours, used for programs that do not send RGB colours.
ANSI = ["000000", "aa0000", "00aa00", "aa5500", "0000aa", "aa00aa", "00aaaa", "aaaaaa",
        "555555", "ff5555", "55ff55", "ffff55", "5555ff", "ff55ff", "55ffff", "ffffff"]
NAMES = ["black", "red", "green", "brown", "blue", "magenta", "cyan", "white"]
FALLBACK_FONTS = [
    "/System/Library/Fonts/Hiragino Sans GB.ttc",
    "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
    "/Library/Fonts/Arial Unicode.ttf",
    "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
]


# Block elements as 2x4 pixel patterns, bit y * 2 + x for pixel (x, y), which
# terminals draw themselves rather than taking from the font.
CLASSIC_BLOCKS = {0x2588: 0xFF, 0x2580: 0x0F, 0x2584: 0xF0, 0x258C: 0x55, 0x2590: 0xAA,
                  0x2598: 0x05, 0x259D: 0x0A, 0x2596: 0x50, 0x2597: 0xA0, 0x259A: 0xA5,
                  0x259E: 0x5A, 0x259B: 0x5F, 0x259C: 0xAF, 0x2599: 0xF5, 0x259F: 0xFA,
                  0x2582: 0xC0, 0x2586: 0xFC}
OCTANT_PATTERNS = [p for p in range(256) if p not in set(CLASSIC_BLOCKS.values()) | {
    0x00, 0x03, 0x3F, 0x01, 0x02, 0x40, 0x80, 0x14, 0x28}]
SEXTANT_PATTERNS = [p for p in range(1, 63) if p not in (21, 42)]


def block_pattern(char):
    """Returns (columns, rows, pattern) for a block element, or None."""
    code = ord(char[0])
    if code in CLASSIC_BLOCKS:
        return 2, 4, CLASSIC_BLOCKS[code]
    if 0x1CD00 <= code < 0x1CD00 + len(OCTANT_PATTERNS):
        return 2, 4, OCTANT_PATTERNS[code - 0x1CD00]
    if 0x1FB00 <= code < 0x1FB00 + len(SEXTANT_PATTERNS):
        return 2, 3, SEXTANT_PATTERNS[code - 0x1FB00]
    return None


def draw_block(draw, left, top, width, height, block, fill):
    columns, rows, pattern = block
    xs = [left + round(i * width / columns) for i in range(columns + 1)]
    ys = [top + round(i * height / rows) for i in range(rows + 1)]
    for i in range(columns * rows):
        if pattern >> i & 1:
            x, y = i % columns, i // columns
            draw.rectangle([xs[x], ys[y], xs[x + 1] - 1, ys[y + 1] - 1], fill=fill)


MODIFIERS = {"Shift": 1, "Alt": 2, "Ctrl": 4}


def key_bytes(name):
    if name in KEYS:
        return KEYS[name].encode()
    *modifiers, base = name.split("+")
    if not all(m in MODIFIERS for m in modifiers) or not modifiers:
        raise SystemExit(f"unknown key {name!r}")
    if len(base) == 1:
        if modifiers == ["Alt"]:
            return b"\x1b" + base.lower().encode()
        if modifiers == ["Ctrl"]:
            return bytes([ord(base.upper()) - 64])
    if base not in KEYS or not KEYS[base].startswith("\x1b"):
        raise SystemExit(f"unknown key {name!r}")
    # xterm encodes modifiers as an extra parameter: 1 + Shift(1) + Alt(2) + Ctrl(4).
    code = 1 + sum(MODIFIERS[m] for m in modifiers)
    sequence = KEYS[base]
    if sequence.startswith("\x1bO"):
        return f"\x1b[1;{code}{sequence[2]}".encode()
    if sequence.endswith("~"):
        return f"{sequence[:-1]};{code}~".encode()
    return f"\x1b[1;{code}{sequence[-1]}".encode()


def colour(value, default, bold=False):
    if value == "default":
        return default
    if value in NAMES:
        return ANSI[NAMES.index(value) + (8 if bold else 0)]
    if value.startswith("bright"):
        return ANSI[NAMES.index(value[6:]) + 8]
    return value


class Fonts:
    def __init__(self, path, size):
        self.main = ImageFont.truetype(path, size)
        self.size = size
        self.charmaps = []
        try:
            from fontTools.ttLib import TTFont
            self.charmaps.append((self.main, set(TTFont(path, fontNumber=0).getBestCmap())))
            for fallback in FALLBACK_FONTS:
                if os.path.exists(fallback):
                    cmap = set(TTFont(fallback, fontNumber=0).getBestCmap())
                    self.charmaps.append((ImageFont.truetype(fallback, size - 2), cmap))
        except ImportError:
            pass

    def has(self, char):
        return not self.charmaps or ord(char[0]) in self.charmaps[0][1]

    def font_for(self, char):
        for font, cmap in self.charmaps:
            if ord(char[0]) in cmap:
                return font
        return self.main


class TerminalScreen(pyte.Screen):
    def set_margins(self, *args, **kwargs):
        # "CSI ? Pm r" restores DEC private modes on exit; it is not a margin change.
        if not kwargs.get("private"):
            super().set_margins(*args)


def run(binary, arguments, columns, rows, script):
    master, slave = os.openpty()
    fcntl.ioctl(slave, termios.TIOCSWINSZ, struct.pack("HHHH", rows, columns, 0, 0))
    env = dict(os.environ, TERM="xterm-256color", COLORTERM="truecolor", TZ="UTC",
               LANG="en_US.UTF-8", LC_ALL="en_US.UTF-8", TVISION_USE_STDIO="1")
    process = subprocess.Popen([binary, *arguments], stdin=slave, stdout=slave, stderr=slave,
                               env=env, start_new_session=True)
    os.close(slave)
    screen = TerminalScreen(columns, rows)
    stream = pyte.ByteStream(screen)

    def pump(seconds):
        deadline = time.time() + seconds
        while True:
            remaining = deadline - time.time()
            if remaining <= 0:
                return
            ready, _, _ = select.select([master], [], [], remaining)
            if ready:
                try:
                    stream.feed(os.read(master, 65536))
                except OSError:
                    return

    pump(0.5)
    for command in filter(None, (part.strip() for part in script.split(";"))):
        verb, _, argument = command.partition(" ")
        if verb == "wait":
            pump(float(argument))
        elif verb == "key":
            os.write(master, key_bytes(argument))
            pump(0.15)
        elif verb == "type":
            os.write(master, argument.encode())
            pump(0.15)
        else:
            raise SystemExit(f"unknown script command {verb!r}")
    pump(0.5)
    process.send_signal(signal.SIGTERM)
    try:
        process.wait(timeout=5)
    except subprocess.TimeoutExpired:
        process.kill()
    os.close(master)
    return screen


def render(screen, fonts, path, scale):
    probe = fonts.main.getbbox("\u2588")
    cell_width, cell_height = probe[2] - probe[0], fonts.size
    image = Image.new("RGB", (screen.columns * cell_width, screen.lines * cell_height))
    draw = ImageDraw.Draw(image)
    for y in range(screen.lines):
        row = screen.buffer[y]
        for x in range(screen.columns):
            cell = row[x]
            if cell.data == "":
                continue  # Right half of a wide character.
            fg = colour(cell.fg, "aaaaaa", cell.bold)
            bg = colour(cell.bg, "000000")
            if cell.reverse:
                fg, bg = bg, fg
            width = 2 if x + 1 < screen.columns and row[x + 1].data == "" else 1
            left, top = x * cell_width, y * cell_height
            draw.rectangle([left, top, left + width * cell_width - 1, top + cell_height - 1],
                           fill="#" + bg)
            block = block_pattern(cell.data) if cell.data.strip() else None
            if block and not fonts.has(cell.data):
                draw_block(draw, left, top, cell_width, cell_height, block, "#" + fg)
            elif cell.data.strip():
                font = fonts.font_for(cell.data)
                draw.text((left, top), cell.data, font=font, fill="#" + fg)
    cursor = screen.cursor
    if not cursor.hidden and cursor.y < screen.lines and cursor.x < screen.columns:
        # The two-scanline underline cursor of VGA text mode.
        cell = screen.buffer[cursor.y][cursor.x]
        left, bottom = cursor.x * cell_width, (cursor.y + 1) * cell_height
        draw.rectangle([left, bottom - 3, left + cell_width - 1, bottom - 2],
                       fill="#" + colour(cell.fg, "aaaaaa", cell.bold))
    if scale != 1:
        image = image.resize((image.width * scale, image.height * scale), Image.NEAREST)
    image.save(path, optimize=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--binary", default="build/src/turbotoot")
    parser.add_argument("--font", required=True, help="TrueType font for the terminal cells")
    parser.add_argument("--font-size", type=int, default=16)
    parser.add_argument("--size", default="100x37", help="terminal size as COLUMNSxROWS")
    parser.add_argument("--script", default="wait 2", help="keystrokes to send, see above")
    parser.add_argument("--scale", type=int, default=1)
    parser.add_argument("--output", required=True)
    parser.add_argument("arguments", nargs="*", help="arguments for turbotoot")
    args = parser.parse_args()

    columns, rows = map(int, args.size.split("x"))
    screen = run(args.binary, args.arguments, columns, rows, args.script)
    pathlib.Path(args.output).parent.mkdir(parents=True, exist_ok=True)
    render(screen, Fonts(args.font, args.font_size), args.output, args.scale)
    print(f"wrote {args.output}")


if __name__ == "__main__":
    main()
