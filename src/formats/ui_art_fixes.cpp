#include "formats/ui_art_fixes.hpp"

#include "formats/rules106.hpp"  // fnv1a

namespace d2k::formats {
namespace {

// ui_SPA.r16 (Gruntmods 1.6.7, = the 1.06 file) frame 49, 86x38 8bpp.
constexpr int kEsWonFrame = 49, kEsWonW = 86, kEsWonH = 38;
constexpr std::uint64_t kEsWonHash = 0x81e3fa7d2e5576aaull;

// Turns the O of "COMPLIDA" (columns 12..23, rows 24..37) into a U: two straight strokes up to the
// cap height, each with the frame's own stroke colours (outline 2, light 42/14/6, shade 79/5/4, as the
// L next to it), the bottom curve of the O kept as the U's bowl.
void esCumplida(R16Frame& f) {
    auto at = [&](int x, int y) -> std::uint8_t& { return f.pixels[std::size_t(y) * std::size_t(f.width) + std::size_t(x)]; };
    constexpr int kTop = 24, kLeft = 12, kRight = 20;  // stroke = 4 columns: outline, light, shade, outline
    for (int y = kTop; y <= 27; ++y) {
        for (int x = kLeft + 4; x < kRight; ++x) at(x, y) = 0;  // open the top of the O
        std::uint8_t light = 14, shadeL = 5, shadeR = 4, lightR = 6;
        if (y == kTop) light = shadeL = shadeR = lightR = 2;          // top outline
        else if (y == kTop + 1) light = lightR = 42, shadeL = shadeR = 79;  // top highlight
        at(kLeft, y) = 2, at(kLeft + 1, y) = light, at(kLeft + 2, y) = shadeL, at(kLeft + 3, y) = 2;
        at(kRight, y) = 2, at(kRight + 1, y) = lightR, at(kRight + 2, y) = shadeR, at(kRight + 3, y) = 2;
    }
}

}  // namespace

int fixUiArt(R16File& ui) {
    int fixed = 0;
    if (int(ui.frames.size()) > kEsWonFrame) {
        R16Frame& f = ui.frames[kEsWonFrame];
        if (f.bpp == 8 && f.width == kEsWonW && f.height == kEsWonH && f.pixels.size() == std::size_t(kEsWonW * kEsWonH) &&
            rules106::fnv1a(f.pixels) == kEsWonHash) {
            esCumplida(f);
            ++fixed;
        }
    }
    return fixed;
}

}  // namespace d2k::formats
