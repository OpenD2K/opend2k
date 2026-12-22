#include "render/guard_sprites.hpp"

#include "formats/r16.hpp"
#include "formats/templates.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>

namespace d2k::render {
namespace {

// Rendered from our model by tools/render_sprites/guard.py. The two strips share one
// 48 x 48 anchor. The last row holds the 60 x 47 portrait. Alpha encodes the semantic
// mask so no palette data or sprite pixels from a game installation get distributed.
constexpr unsigned char kAtlas[] = {
#include "guard_atlas.inc"
};
constexpr int kTile = 48, kSide = 8 * kTile, kPortraitWidth = 60, kPortraitHeight = 47;

int paletteOf(const formats::R16File& file, int frame) {
    if (frame < 0 || frame >= int(file.frames.size())) return -1;
    const auto& f = file.frames[frame];
    return f.bpp == 8 && f.palette >= 0 && f.palette < int(file.palettes.size()) ? f.palette : -1;
}

std::uint8_t indexed(const formats::Palette& pal, const std::uint8_t* p, int x, int y) {
    if (p[3] < 2) return p[3];                          // transparent or shadow
    if (p[3] < 18) return std::uint8_t(240 + p[3] - 2); // house ramp
    // Light ordered dithering in local space keeps stationary armour still when the map pans.
    constexpr int offset[4][4] = {{-6, 0, -4, 2}, {3, -3, 5, -1}, {-4, 2, -5, 1}, {5, -1, 4, -2}};
    const int d = offset[y & 3][x & 3];
    int best = 2, err = std::numeric_limits<int>::max();
    for (int i = 2; i < 240; ++i) {
        const auto c = pal[i];
        const int r = int(p[0]) + d - int(c & 255);
        const int g = int(p[1]) + d - int((c >> 8) & 255);
        const int b = int(p[2]) + d - int((c >> 16) & 255);
        const int e = 3 * r * r + 5 * g * g + 2 * b * b;
        if (e < err) {
            err = e;
            best = i;
        }
    }
    return std::uint8_t(best);
}

formats::R16Frame readFrame(const SDL_Surface& atlas, const formats::Palette& colours, int i, int palette) {
    const bool icon = (i == GuardFrames::kLength);
    const int ox = (i % 8) * kTile, oy = (i / 8) * kTile;
    const auto pixel = [&](int x, int y) {
        return static_cast<const std::uint8_t*>(atlas.pixels) + (oy + y) * atlas.pitch + 4 * (ox + x);
    };
    int x0 = 0, y0 = 0, x1 = kPortraitWidth, y1 = kPortraitHeight;
    if (!icon) {
        // Keep a tight opaque box for shadow projection, culling and selection.
        x0 = y0 = kTile;
        x1 = y1 = 0;
        for (int y = 0; y < kTile; ++y)
            for (int x = 0; x < kTile; ++x)
                if (pixel(x, y)[3]) {
                    x0 = std::min(x0, x);
                    x1 = std::max(x1, x + 1);
                    y0 = std::min(y0, y);
                    y1 = std::max(y1, y + 1);
                }
        if (x1 <= x0 || y1 <= y0) return {};
    }
    formats::R16Frame f;
    f.type = 1;
    f.bpp = 8;
    f.palette = palette;
    f.x = icon ? 0 : kTile / 2 - x0;
    f.y = icon ? 0 : kTile / 2 - y0;
    f.width = x1 - x0;
    f.height = y1 - y0;
    f.frameWidth = icon ? kPortraitWidth : kTile;
    f.frameHeight = icon ? kPortraitHeight : kTile;
    f.pixels.reserve(std::size_t(f.width * f.height));
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) f.pixels.push_back(indexed(colours, pixel(x, y), x, y));
    return f;
}
} // namespace

GuardFrames installGuardSprites(formats::Templates& t, int guard, formats::R16File& art) {
    auto& b = t.bin;
    if (guard < 0 || guard >= b.unitCount || guard >= formats::kMaxUnitTypes ||
        std::strncmp(b.unitNames[guard], "IMPERIAL GUARD TANK", sizeof b.unitNames[guard]) != 0)
        return {};
    const auto& u = b.units[guard];
    const int h = u.unitArt, g = u.barrelArt, icon = t.firstUnitIconFrame + guard;
    const auto validArt = [&](int id) { return id >= 0 && id < b.unitArtCount && id < int(t.unitArtFirstFrame.size()); };
    if (!validArt(h) || !validArt(g) || g == h || t.unitArtFirstFrame[h] != -1 || t.unitArtFirstFrame[g] != -1 || icon < 0 ||
        icon >= int(art.frames.size()) || icon >= t.firstBuildingIconFrame)
        return {};
    int source = -1;
    for (int i = 0; i < guard; ++i)
        if (std::strncmp(b.unitNames[i], "HARKONNEN COMBAT TANK", sizeof b.unitNames[i]) == 0) source = i;
    int hullPal = -1, topPal = -1, cardPal = -1;
    if (source >= 0) {
        const auto& standard = b.units[source];
        if (validArt(standard.unitArt)) hullPal = paletteOf(art, t.unitArtFirstFrame[standard.unitArt]);
        if (validArt(standard.barrelArt)) topPal = paletteOf(art, t.unitArtFirstFrame[standard.barrelArt]);
        cardPal = paletteOf(art, t.firstUnitIconFrame + source);
    }

    using Surface = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>;
    auto* io = SDL_IOFromConstMem(kAtlas, sizeof kAtlas);
    if (!io) return {};
    Surface png(SDL_LoadPNG_IO(io, true), SDL_DestroySurface);
    if (!png || png->w != kSide || png->h != kSide + kPortraitHeight) return {};
    Surface rgba(SDL_ConvertSurface(png.get(), SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    if (!rgba) return {};
    // RGB555-only data has no tank palette. Keep its existing RGB frames intact
    // and append an indexed palette from our own renders to retain team colours.
    formats::Palette own{};
    const int extra = int(art.palettes.size());
    if (hullPal < 0) hullPal = topPal;
    if (hullPal < 0) hullPal = cardPal;
    if (hullPal < 0) {
        const auto* row = static_cast<const std::uint8_t*>(rgba->pixels) + kSide * rgba->pitch + 4 * kPortraitWidth;
        static_assert(kPortraitWidth + 238 <= kSide);
        for (int i = 2; i < 240; ++i, row += 4)
            own[i] = 0xff000000u | unsigned(row[0]) | (unsigned(row[1]) << 8) | (unsigned(row[2]) << 16);
        hullPal = extra;
    }
    if (topPal < 0) topPal = hullPal;
    if (cardPal < 0) cardPal = hullPal;
    const auto frame = [&](int i, int pal) {
        return readFrame(*rgba, pal == extra ? own : art.palettes[pal], i, pal);
    };
    std::array<formats::R16Frame, GuardFrames::kLength> frames;
    for (int i = 0; i < GuardFrames::kLength; ++i) {
        frames[i] = frame(i, i < GuardFrames::kDirections ? hullPal : topPal);
        if (frames[i].empty()) return {};
    }
    auto portrait = frame(GuardFrames::kLength, cardPal);
    if (portrait.empty()) return {};
    const int first = int(art.frames.size());
    art.frames.reserve(art.frames.size() + frames.size());
    if (hullPal == extra) art.palettes.push_back(own);
    for (auto& f : frames) art.frames.push_back(std::move(f));
    art.frames[icon] = std::move(portrait); // one of the unused unit slots before the buildings
    t.unitArtFirstFrame[h] = first;
    t.unitArtFirstFrame[g] = first + GuardFrames::kDirections;
    return {first, icon};
}

bool borrowGuardArt(formats::Templates& t, int guard) {
    auto& b = t.bin;
    if (guard < 0 || guard >= b.unitCount || guard >= formats::kMaxUnitTypes) return false;
    auto& heavy = b.units[guard];
    for (int i = guard - 1; i >= 0; --i) {
        const auto& u = b.units[i];
        if (std::strncmp(b.unitNames[i], "HARKONNEN COMBAT TANK", sizeof b.unitNames[i]) != 0 || !(u.ownerHouse & heavy.ownerHouse))
            continue;
        heavy.unitArt = u.unitArt;
        heavy.barrelArt = u.barrelArt;
        std::copy(std::begin(u.directionFrames), std::end(u.directionFrames), std::begin(heavy.directionFrames));
        return true;
    }
    return false;
}
} // namespace d2k::render
