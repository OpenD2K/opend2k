#!/usr/bin/env python3
"""Subset the bundled Chinese font (assets/lang/zh-CN/NotoSansSC-Regular.ttf, SIL OFL 1.1) to what OpenD2K needs.

Keeps: every GB2312 character (the 6,763 standard Simplified Chinese hanzi + symbols), every character used by our
Chinese texts (assets/lang/zh-CN, render/ui_text*_zh_cn.inc, campaigns/**/*.zh-CN.ini), CJK / fullwidth punctuation,
and printable ASCII / Latin-1. A rare character typed into a player name or chat outside this set draws as "?".
Then pin the new size and SHA-256 in src/render/ttf_font.cpp (kChineseFontSize / kChineseFontSha256).

    .venv/bin/python -I tools/make_zh_font_subset.py SOURCE_FULL.ttf assets/lang/zh-CN/NotoSansSC-Regular.ttf
SOURCE_FULL.ttf = the full Noto Sans SC Regular (github.com/notofonts/noto-cjk, or the file from GitHub PR #72).
"""
import hashlib
import pathlib
import sys

from fontTools import subset

ROOT = pathlib.Path(__file__).resolve().parent.parent


def wanted():
    cps = set(range(0x20, 0x7F)) | set(range(0xA0, 0x100))
    cps |= set(range(0x3000, 0x3040)) | set(range(0xFF00, 0xFFF0)) | {0x2014, 0x2026, 0x2018, 0x2019, 0x201C, 0x201D, 0x00B7}
    for hi in range(0xA1, 0xF8):
        for lo in range(0xA1, 0xFF):
            try:
                cps.add(ord(bytes([hi, lo]).decode("gb2312")))
            except UnicodeDecodeError:
                pass
    files = list((ROOT / "assets/lang/zh-CN").glob("*.tsv")) + list((ROOT / "src/render").glob("ui_text*zh_cn.inc")) \
        + list((ROOT / "campaigns").glob("**/*.zh-CN.ini"))
    for f in files:
        cps |= {ord(c) for c in f.read_text(encoding="utf-8", errors="ignore") if ord(c) >= 0x80}
    return sorted(cps)


def main():
    src, dst = sys.argv[1], sys.argv[2]
    opts = subset.Options()
    opts.layout_features = ["*"]
    opts.name_IDs = ["*"]
    opts.name_languages = ["*"]
    opts.notdef_outline = True
    opts.hinting = False
    font = subset.load_font(src, opts)
    s = subset.Subsetter(opts)
    s.populate(unicodes=wanted())
    s.subset(font)
    subset.save_font(font, dst, opts)
    data = pathlib.Path(dst).read_bytes()
    print(f"{dst}: {len(data)} bytes, sha256 {hashlib.sha256(data).hexdigest()}")


if __name__ == "__main__":
    main()
