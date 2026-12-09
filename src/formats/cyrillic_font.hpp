#pragma once
// OpenD2K's own Cyrillic bitmap glyphs (Russian + Ukrainian) for the game's bitmap fonts (docs/languages.md "Fonts").
//
// The player's FONT.FNT / FONTCOL.FNT have no Cyrillic letters (only the Fargus translation's fonts do). For CP1251
// text the game adds our glyphs at their CP1251 codes (А..я 0xC0..0xFF, Ё ё, Є є, І і, Ї ї, Ґ ґ, №, and « » when the
// font lacks them), on glyph codes no other character uses. The shapes are drawn by OpenD2K
// (assets/fonts/cyrillic/glyphs.txt -> cyrillic_glyphs.inc, tools/make_cyrillic_font.py) on the text font's grid:
// capitals rows 2-10, lower case 4-10, descenders to row 13. The coloured font (FONTCOL) gets the same shapes with
// its colour scheme: palette index row + 1 for the ink, index 1 for a one-pixel shadow right, below and diagonally.

#include "formats/font.hpp"

namespace d2k::formats {

// Adds our glyphs to `f` (`coloured` = the FONTCOL style) for CP1251 text: each CP1251 code is mapped to a glyph code
// that no other character uses any more (its own code when free). Fonts shorter than the 14-row grid are left alone.
// For the game's Latin fonts only: the Fargus fonts already have Cyrillic letters.
void addOwnCyrillic(Font& f, bool coloured);

// The number of glyphs we draw (tests).
int ownCyrillicGlyphCount();

}  // namespace d2k::formats
