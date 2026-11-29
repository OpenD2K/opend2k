#include "render/storm_clear.hpp"

#include "formats/templates.hpp"
#include "game/world.hpp"
#include "render/haze_look.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace d2k::render {

namespace {

constexpr int kNearCells = 8;

// A shrouded cell (or, with `beyond`, the map's edge) within kNearCells cells of cell (cx, cy)?
bool nearStorm(const game::World& w, int cx, int cy, bool beyond) {
    if (beyond && (cx < kNearCells || cy < kNearCells || cx >= w.width() - kNearCells || cy >= w.height() - kNearCells)) return true;
    for (int j = std::max(0, cy - kNearCells); j <= std::min(w.height() - 1, cy + kNearCells); ++j)
        for (int i = std::max(0, cx - kNearCells); i <= std::min(w.width() - 1, cx + kNearCells); ++i)
            if (w.shrouded(i, j)) return true;
    return false;
}

}  // namespace

int stormClearDiscs(const game::World& w, const formats::Templates& t, int side, const float quad[4][2], bool beyond, HazeLook& look) {
    for (auto& d : look.disc) d[0] = d[1] = d[2] = d[3] = 0.0f;
    if (std::getenv("D2K_STORM_CLEAR_OFF")) return 0;  // (A/B)
    if (side < 0 || side >= int(w.sides().size())) return 0;
    float x0 = quad[0][0], x1 = x0, y0 = quad[0][1], y1 = y0;
    for (int k = 1; k < 4; ++k) {
        x0 = std::min(x0, quad[k][0]);
        x1 = std::max(x1, quad[k][0]);
        y0 = std::min(y0, quad[k][1]);
        y1 = std::max(y1, quad[k][1]);
    }
    constexpr float kMargin = 96.0f;
    int n = 0;
    const auto add = [&](float x, float y, float size) {
        if (n >= kStormClearDiscs || x < x0 - kMargin || x > x1 + kMargin || y < y0 - kMargin || y > y1 + kMargin) return;
        const int cx = int(std::floor(x / 32.0f)), cy = int(std::floor(y / 32.0f));
        if (cx < 0 || cy < 0 || cx >= w.width() || cy >= w.height() || w.shrouded(cx, cy)) return;  // (revealed ground only)
        if (!nearStorm(w, cx, cy, beyond)) return;
        look.disc[n][0] = x;
        look.disc[n][1] = y;
        look.disc[n][2] = size;
        look.disc[n][3] = size + kStormClearReach;
        ++n;
    };
    const auto& s = w.sides()[std::size_t(side)];
    for (int i = s.firstUnit; i >= 0; i = s.nextObject(i)) {
        const auto& u = s.units[i];
        if (!u.alive || (u.flags & 0x140)) continue;  // (aircraft fly into the storm: no clearing around them)
        add(float(game::fixToPixel(u.posX)), float(game::fixToPixel(u.posY)), 14.0f);
    }
    for (int i = s.firstBuilding; i >= 0; i = s.nextObject(i)) {
        const auto& b = s.buildings[i];
        if (!b.alive || b.state == 17 || b.type < 0 || b.type >= formats::kMaxBuildingTypes) continue;
        const auto& bt = t.bin.buildings[b.type];
        if (bt.specialBehavior == game::building_behaviour::kConcrete) continue;
        const std::uint32_t m = bt.tilesOccupiedAll ? bt.tilesOccupiedAll : bt.tilesOccupiedSolid;
        int c0 = 4, c1 = -1, r0 = 4, r1 = -1;
        for (int k = 0; k < 16; ++k)
            if ((m >> k) & 1) {
                c0 = std::min(c0, k % 4);
                c1 = std::max(c1, k % 4);
                r0 = std::min(r0, k / 4);
                r1 = std::max(r1, k / 4);
            }
        if (c1 < 0) continue;
        const float cx = float(b.tileX + c0 + b.tileX + c1 + 1) * 16.0f, cy = float(b.tileY + r0 + b.tileY + r1 + 1) * 16.0f;
        add(cx, cy, 16.0f * float(std::max(c1 - c0, r1 - r0) + 1));
    }
    return n;
}

}  // namespace d2k::render
