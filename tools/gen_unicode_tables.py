#!/usr/bin/env python3
"""Generates src/core/unicode_tables.inc from the Unicode Character Database.

The tables drive display-width computation (wcwidth semantics) and extended
grapheme cluster segmentation (UAX #29) in src/core/unicode.cpp.

Usage:
    tools/gen_unicode_tables.py [--version 17.0.0] [--ucd-dir DIR]

Without --ucd-dir the required files are downloaded from unicode.org.
"""

import argparse
import pathlib
import urllib.request

UCD_FILES = {
    "EastAsianWidth.txt": "EastAsianWidth.txt",
    "DerivedGeneralCategory.txt": "extracted/DerivedGeneralCategory.txt",
    "GraphemeBreakProperty.txt": "auxiliary/GraphemeBreakProperty.txt",
    "emoji-data.txt": "emoji/emoji-data.txt",
    "DerivedCoreProperties.txt": "DerivedCoreProperties.txt",
}

# Format characters that are rendered visibly (Prepended_Concatenation_Mark)
# plus the soft hyphen, which terminals display as a hyphen.
VISIBLE_FORMAT_CHARS = {0x00AD, 0x0600, 0x0601, 0x0602, 0x0603, 0x0604, 0x0605,
                        0x06DD, 0x070F, 0x0890, 0x0891, 0x08E2, 0x110BD, 0x110CD}

# Hangul Jamo medial vowels and final consonants combine with the preceding
# leading consonant and occupy no columns of their own.
HANGUL_COMBINING_JAMO = [(0x1160, 0x11FF), (0xD7B0, 0xD7FF)]

GRAPHEME_BREAK_NAMES = {
    "CR": "CR", "LF": "LF", "Control": "Control", "Extend": "Extend",
    "ZWJ": "ZWJ", "Regional_Indicator": "RegionalIndicator",
    "Prepend": "Prepend", "SpacingMark": "SpacingMark",
    "L": "L", "V": "V", "T": "T",
}


def load(ucd_dir, version, name):
    if ucd_dir:
        return (pathlib.Path(ucd_dir) / name).read_text(encoding="utf-8")
    url = f"https://www.unicode.org/Public/{version}/ucd/{UCD_FILES[name]}"
    with urllib.request.urlopen(url) as response:
        return response.read().decode("utf-8")


def entries(text):
    """Yields (first, last, fields) for each data line of a UCD file."""
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        fields = [field.strip() for field in line.split(";")]
        first, _, last = fields[0].partition("..")
        yield int(first, 16), int(last or first, 16), fields[1:]


def to_ranges(codepoints):
    ranges = []
    for cp in sorted(codepoints):
        if ranges and ranges[-1][1] == cp - 1:
            ranges[-1][1] = cp
        else:
            ranges.append([cp, cp])
    return ranges


def merge_valued(items):
    """Merges adjacent (first, last, value) ranges that share a value."""
    merged = []
    for first, last, value in sorted(items):
        if merged and merged[-1][2] == value and merged[-1][1] == first - 1:
            merged[-1][1] = last
        else:
            merged.append([first, last, value])
    return merged


def format_ranges(name, ranges):
    lines = [f"constexpr CodepointRange {name}[] = {{"]
    lines += [f"    {{0x{first:04X}, 0x{last:04X}}}," for first, last in ranges]
    lines.append("};")
    return "\n".join(lines)


def format_valued(name, value_type, items):
    lines = [f"constexpr PropertyRange<{value_type}> {name}[] = {{"]
    lines += [f"    {{0x{first:04X}, 0x{last:04X}, {value_type}::{value}}},"
              for first, last, value in items]
    lines.append("};")
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--version", default="17.0.0")
    parser.add_argument("--ucd-dir", help="directory with already downloaded UCD files")
    parser.add_argument("--output", default=str(pathlib.Path(__file__).resolve().parent.parent
                                                / "src" / "core" / "unicode_tables.inc"))
    args = parser.parse_args()

    def ucd(name):
        return load(args.ucd_dir, args.version, name)

    zero_width = set()
    for first, last, (category, *_) in entries(ucd("DerivedGeneralCategory.txt")):
        if category in ("Mn", "Me", "Cf"):
            zero_width.update(range(first, last + 1))
    zero_width -= VISIBLE_FORMAT_CHARS
    for first, last in HANGUL_COMBINING_JAMO:
        zero_width.update(range(first, last + 1))

    wide = set()
    for first, last, (width, *_) in entries(ucd("EastAsianWidth.txt")):
        if width in ("W", "F"):
            wide.update(range(first, last + 1))
    wide -= zero_width

    pictographic = set()
    for first, last, (prop, *_) in entries(ucd("emoji-data.txt")):
        if prop == "Extended_Pictographic":
            pictographic.update(range(first, last + 1))

    grapheme_break = []
    for first, last, (prop, *_) in entries(ucd("GraphemeBreakProperty.txt")):
        if prop in GRAPHEME_BREAK_NAMES:  # LV/LVT are computed for Hangul syllables.
            grapheme_break.append((first, last, GRAPHEME_BREAK_NAMES[prop]))

    indic_conjunct_break = []
    for first, last, fields in entries(ucd("DerivedCoreProperties.txt")):
        if fields[0] == "InCB":
            indic_conjunct_break.append((first, last, fields[1]))

    sections = [
        f"// Generated by tools/gen_unicode_tables.py from Unicode {args.version}. Do not edit.",
        "// clang-format off",
        f'constexpr std::string_view unicodeVersion = "{args.version}";',
        format_ranges("zeroWidthRanges", to_ranges(zero_width)),
        format_ranges("wideRanges", to_ranges(wide)),
        format_ranges("extendedPictographicRanges", to_ranges(pictographic)),
        format_valued("graphemeBreakRanges", "GraphemeBreak", merge_valued(grapheme_break)),
        format_valued("indicConjunctBreakRanges", "IndicConjunctBreak",
                      merge_valued(indic_conjunct_break)),
        "// clang-format on",
    ]
    pathlib.Path(args.output).write_text("\n\n".join(sections) + "\n", encoding="utf-8")
    print(f"wrote {args.output}")


if __name__ == "__main__":
    main()
