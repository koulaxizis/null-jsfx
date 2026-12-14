#!/usr/bin/env python3
"""Writes the Noto Sans that every native interface embeds: native/common/fonts/embedded/.

The full fonts in native/common/fonts/ (about 620 KB each) stay what the JSFX package, the Hub
and the Android remotes ship. Every VST3, CLAP, LV2 and AU binary embeds both weights, so this
writes a copy of each with only the characters the interfaces can draw (Latin, Greek and the
common punctuation and symbols) and without the TrueType hinting, which NanoVG's stb_truetype
never reads. The outlines, advances, vertical metrics and kerning of every kept character stay
byte for byte the same, so the text looks the same (tests/font_subset_test.c checks it with the
stb_truetype that DPF builds in). Bible B33, II.9.

  tools/subset_fonts.py           write the embedded fonts
  tools/subset_fonts.py --check   fail if they are not what this script writes

Needs fontTools (pip install "fonttools==4.69.1"; CI pins the same version, since another version
may write other bytes).
"""
import argparse
import io
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "native/common/fonts"
OUT = SRC / "embedded"
WEIGHTS = ("Regular", "Bold")

# What an interface can draw: its own texts (ASCII, a few symbols such as · × ± – − “ ”), preset
# names, and file and preset names that a user gives, which on Christos's systems are Latin or
# Greek, macOS writing accented letters as a base letter plus a combining mark (NFD).
RANGES = (
    (0x0020, 0x007E),  # Basic Latin
    (0x00A0, 0x024F),  # Latin-1 Supplement, Latin Extended-A and -B
    (0x0250, 0x02FF),  # IPA Extensions, Spacing Modifier Letters
    (0x0300, 0x036F),  # Combining Diacritical Marks (NFD file names)
    (0x0370, 0x03FF),  # Greek and Coptic
    (0x1E00, 0x1EFF),  # Latin Extended Additional
    (0x1F00, 0x1FFF),  # Greek Extended (polytonic)
    (0x2000, 0x206F),  # General Punctuation
    (0x2070, 0x209F),  # Superscripts and Subscripts
    (0x20A0, 0x20CF),  # Currency Symbols
    (0x2100, 0x218F),  # Letterlike Symbols, Number Forms
    (0x2190, 0x21FF),  # Arrows
    (0x2200, 0x22FF),  # Mathematical Operators
    (0x25A0, 0x25FF),  # Geometric Shapes
    (0xFB00, 0xFB06),  # Latin ligatures
    (0xFFFD, 0xFFFD),  # replacement character
)


def unicodes():
    return [c for a, b in RANGES for c in range(a, b + 1)]


def build(weight):
    opts = subset.Options()
    opts.hinting = False          # stb_truetype ignores hinting; dropping it is a third of the size
    opts.notdef_outline = True    # a missing character still draws the same box
    opts.recalc_timestamp = False
    opts.layout_features = ["kern"]  # stb_truetype reads only GPOS pair kerning
    font = subset.load_font(str(SRC / f"NotoSans-{weight}.ttf"), opts)
    sub = subset.Subsetter(opts)
    sub.populate(unicodes=unicodes())
    sub.subset(font)
    buf = io.BytesIO()
    subset.save_font(font, buf, opts)
    return buf.getvalue()


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true", help="fail if the embedded fonts are stale")
    args = ap.parse_args()
    stale = []
    for w in WEIGHTS:
        data = build(w)
        path = OUT / f"NotoSans-{w}.ttf"
        if args.check:
            if not path.is_file() or path.read_bytes() != data:
                stale.append(str(path.relative_to(ROOT)))
        else:
            OUT.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            full = (SRC / f"NotoSans-{w}.ttf").stat().st_size
            print(f"subset_fonts: {path.relative_to(ROOT)}: {len(data)} bytes (full {full}), "
                  f"{len(TTFont(io.BytesIO(data)).getBestCmap())} characters")
    if stale:
        sys.exit("subset_fonts: stale, run tools/subset_fonts.py: " + ", ".join(stale))


if __name__ == "__main__":
    main()
