#!/usr/bin/env python3
"""Build the Noto Sans KR Regular fallback (SIL OFL 1.1) with fonttools==4.69.1.

Download https://raw.githubusercontent.com/google/fonts/main/ofl/notosanskr/NotoSansKR%5Bwght%5D.ttf
then run: python3 tools/make_ko_font_subset.py SOURCE.ttf assets/lang/ko-KR/NotoSansKR-Regular.ttf
Pin the printed size and SHA-256 in src/render/ttf_font.cpp when updating the font.
"""
import hashlib
from pathlib import Path
import sys

from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

SOURCE_SHA256 = "194018e6b2b293a7964f037b25c0249ce1418bc9ab3c971060a03aa57861e252"


def main():
    source, dest = map(Path, sys.argv[1:])
    if hashlib.sha256(source.read_bytes()).hexdigest() != SOURCE_SHA256:
        sys.exit("Expected Noto Sans KR 2.004 variable font. Check the upstream version.")
    font = TTFont(source, recalcTimestamp=False)
    instantiateVariableFont(font, {"wght": 400}, inplace=True)
    # Same Hangul ranges as hangul() in ttf_font.cpp, including compatibility and halfwidth jamo.
    ranges = [(0x1100, 0x11FF), (0x3130, 0x318F), (0xA960, 0xA97F),
              (0xAC00, 0xD7A3), (0xD7B0, 0xD7FF), (0xFFA0, 0xFFDC)]
    sub = subset.Subsetter()
    sub.populate(unicodes=[cp for lo, hi in ranges for cp in range(lo, hi + 1)])
    sub.subset(font)
    if not set(range(0xAC00, 0xD7A4)).issubset(font.getBestCmap()):
        sys.exit("Missing modern Hangul syllables")
    font.save(dest)
    data = dest.read_bytes()
    print(f"{dest}: {len(data)} bytes, sha256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
