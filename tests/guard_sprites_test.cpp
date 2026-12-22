// Standalone. Uses the new artwork and invented palettes only.
#include "formats/r16.hpp"
#include "formats/templates.hpp"
#include "render/art_pack.hpp"
#include "render/guard_sprites.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>

using namespace d2k;
static int errors = 0;
#define CHECK(q)                                                                                                                   \
    do {                                                                                                                           \
        if (!(q)) {                                                                                                                \
            std::fprintf(stderr, "guard_sprites:%d: %s\n", __LINE__, #q);                                                          \
            ++errors;                                                                                                              \
        }                                                                                                                          \
    } while (false)

void run(int start, int count, bool direct = false) {
    auto t = std::make_unique<formats::Templates>();
    t->unitArtFirstFrame.assign(formats::kMaxUnitArt, -1);
    auto& b = t->bin;
    b.unitArtCount = 4;
    t->unitArtFirstFrame[0] = 100;
    t->unitArtFirstFrame[1] = 132;
    const int guard = count + 1, icon = 200 + guard;
    b.unitCount = static_cast<std::uint8_t>(guard + 1);
    t->firstUnitIconFrame = 200;
    t->firstBuildingIconFrame = 200 + count + formats::kNumEmptyUnitSidebarIcons;
    auto& tank = b.units[2];
    tank.unitArt = 0;
    tank.barrelArt = 1;
    tank.ownerHouse = 10;
    std::snprintf(b.unitNames[2], sizeof b.unitNames[2], "HARKONNEN COMBAT TANK");
    auto& heavy = b.units[guard];
    heavy.unitArt = 2;
    heavy.barrelArt = 3;
    std::snprintf(b.unitNames[guard], sizeof b.unitNames[guard], "IMPERIAL GUARD TANK");
    formats::R16File art;
    art.frames.resize(start);
    for (int i = 0; i < 3; ++i) {
        auto& f = art.frames[i == 0 ? 100 : i == 1 ? 132 : 202];
        f.type = 1;
        f.width = f.height = 1;
        f.pixels = {12};
        if (direct) {
            f.bpp = 16;
            f.pixels.push_back(18);
            continue;
        }
        f.bpp = 8;
        f.palette = i;
        formats::Palette p{};
        for (int j = 2; j < 240; ++j) {
            unsigned k = (unsigned(j) * 47 + unsigned(i) * 33) % 238 + 8;
            p[j] = 0xff000000u | (0x10101u * k);
        }
        art.palettes.push_back(p);
    }
    CHECK(!render::installGuardSprites(*t, -1, art).valid());
    CHECK(!render::installGuardSprites(*t, 2, art).valid());
    CHECK(int(art.frames.size()) == start);
    {   // Data that ends before the unused icon slots: no strips, the Guard borrows the Combat Tank's.
        auto shortT = std::make_unique<formats::Templates>(*t);
        formats::R16File shortArt;
        shortArt.frames.resize(210);
        CHECK(!render::installGuardSprites(*shortT, guard, shortArt).valid() && shortArt.frames.size() == 210);
        auto& g = shortT->bin.units[guard];
        g.ownerHouse = 8;
        CHECK(!render::borrowGuardArt(*shortT, 2) && render::borrowGuardArt(*shortT, guard));
        CHECK(g.unitArt == 0 && g.barrelArt == 1);
    }
    auto ext = render::installGuardSprites(*t, guard, art);
    CHECK(ext.valid());
    CHECK(ext.first == start && ext.icon == icon);
    CHECK(ext.packFrame(start) == 2000000 && ext.packFrame(start + 63) == 2000063 && ext.packFrame(icon) == 2000064);
    CHECK(ext.packFrame(start - 1) < 0 && ext.packFrame(start + 64) < 0 && ext.packFrame(200) < 0);
    CHECK(t->unitArtFirstFrame[0] == 100 && t->unitArtFirstFrame[1] == 132);
    CHECK(t->unitArtFirstFrame[2] == start && t->unitArtFirstFrame[3] == start + 32);
    CHECK(int(art.frames.size()) == start + 64);
    if (!ext.valid() || int(art.frames.size()) < start + 64) return;
    CHECK(art.frames[icon - 1].empty() && art.frames[icon + 1].empty());
    CHECK(art.frames[100].pixels[0] == 12 && art.frames[202].pixels[0] == 12);
    CHECK(art.palettes.size() == (direct ? 1u : 3u));
    if (direct) {
        CHECK(art.frames[100].palette == -1 && art.frames[100].bpp == 16);
        CHECK(art.frames[100].pixels.size() == 2 && art.frames[100].pixels[1] == 18);
    }
    int seen = 0;
    for (int i = 0; i <= 64; ++i) {
        const auto& f = art.frames[i == 64 ? icon : start + i];
        CHECK(!f.empty() && f.bpp == 8 && f.palette == (direct ? 0 : i / 32));
        CHECK(f.width * f.height == int(f.pixels.size()));
        CHECK(f.x >= 0 && f.x < f.width && f.y >= 0 && f.y < f.height);
        if (i == 64)
            CHECK(f.width == 60 && f.height == 47 && f.x == 0 && f.y == 0);
        else
            CHECK(f.frameWidth == 48 && f.frameHeight == 48);
        std::array<int, 256> histogram{};
        for (auto q : f.pixels) ++histogram[q];
        int team = 0;
        for (int j = 240; j < 256; ++j) team += histogram[j];
        CHECK(team > 0);
        CHECK(std::count_if(histogram.begin() + 2, histogram.begin() + 240, [](int n) { return n > 0; }) >= 12);
        if (i < 32) CHECK(histogram[1] > 0);
        if (i >= 32) CHECK(histogram[1] == 0);
        ++seen;
    }
    CHECK(seen == 65);
    CHECK(!render::installGuardSprites(*t, guard, art).valid());
    CHECK(int(art.frames.size()) == start + 64);
}
int main() {
    run(6555, 30);
    run(6401, 27);
    run(6555, 30, true);  // all-RGB555 conversion, no indexed palette in the user's data
    std::printf("Imperial Guard sprites: %d failures\n", errors);
    return errors ? 1 : 0;
}
