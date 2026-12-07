#include "formats/cyrillic_font.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

namespace d2k::formats {

namespace {

struct OwnGlyph {
    unsigned char code;  // CP1251
    int top;             // first row in the 14-row cell
    const char* rows[14];
};

constexpr OwnGlyph kGlyphs[] = {
#include "formats/cyrillic_glyphs.inc"
};

constexpr int kCellRows = 14;

bool inked(const Glyph* g) {
    if (!g || g->width <= 0) return false;
    for (std::uint8_t p : g->pixels)
        if (p) return true;
    return false;
}

}  // namespace

int ownCyrillicGlyphCount() { return static_cast<int>(sizeof(kGlyphs) / sizeof(kGlyphs[0])); }

void addOwnCyrillic(Font& f, bool coloured) {
    if (f.height < kCellRows) return;
    // Which glyph codes the remaining characters still draw (ASCII, CP1251 punctuation). Our glyphs go to the others:
    // their own code when free (the English FONT.BIN sends the Latin-1 letters 0xC0..0xFF to the accented glyphs
    // 0x80..0xBB and leaves the codes 0xC0..0xFF unused), else any unused code (the accented Latin glyphs).
    bool ours[256] = {};
    for (const OwnGlyph& o : kGlyphs)
        if (!((o.code == 0xAB || o.code == 0xBB) && inked(f.glyphFor(o.code)))) ours[o.code] = true;
    bool used[256] = {};
    used[0x20] = true;  // (a mapped 0x20 is a space)
    for (int c = 0; c < 256; ++c)
        if (!ours[c]) used[f.charMap[static_cast<std::size_t>(c)]] = true;
    int nextFree = std::max(f.firstChar, 0x21);
    auto freeCode = [&](int want) -> int {
        if (!used[want] && want >= f.firstChar) return want;
        while (nextFree < 256 && (used[nextFree] || ours[nextFree])) ++nextFree;
        return nextFree < 256 ? nextFree++ : -1;
    };
    for (const OwnGlyph& o : kGlyphs) {
        if (!ours[o.code]) continue;  // « »: the font's own
        const int code = freeCode(o.code);
        if (code < 0) return;
        used[code] = true;
        const int idx = code - f.firstChar;
        int rows = 0;
        while (rows < kCellRows && o.rows[rows]) ++rows;
        const int face = static_cast<int>(std::strlen(o.rows[0]));
        Glyph g;
        g.width = face + (coloured ? 1 : 0);
        g.height = f.height;
        g.pixels.assign(static_cast<std::size_t>(g.width) * g.height, 0);
        auto at = [&](int x, int y) -> std::uint8_t& { return g.pixels[static_cast<std::size_t>(y) * g.width + x]; };
        for (int r = 0; r < rows; ++r) {
            const int y = o.top + r;
            for (int x = 0; x < face; ++x) {
                if (o.rows[r][x] != '#') continue;
                if (!coloured) { at(x, y) = 1; continue; }
                // The coloured font's one-pixel shadow (index 1) right, below and diagonally.
                for (const auto& [dx, dy] : {std::pair{1, 0}, std::pair{0, 1}, std::pair{1, 1}})
                    if (y + dy < g.height) at(x + dx, y + dy) = 1;
            }
        }
        if (coloured)  // the ink over the shadow: a vertical ramp through the FONTCOL palette (index = row + 1)
            for (int r = 0; r < rows; ++r)
                for (int x = 0; x < face; ++x)
                    if (o.rows[r][x] == '#') at(x, o.top + r) = static_cast<std::uint8_t>(std::min(o.top + r + 1, 15));
        if (static_cast<int>(f.glyphs.size()) <= idx) f.glyphs.resize(static_cast<std::size_t>(idx) + 1);
        f.glyphs[static_cast<std::size_t>(idx)] = std::move(g);
        f.charMap[o.code] = static_cast<std::uint8_t>(code);
    }
}

}  // namespace d2k::formats
