// "Wall placement: Line" (not original; World::wallLines): a wall placed in line with an own wall marks the straight
// gap to it, and the segments go up one after another. Asked for by TheVekToR and CTLN7 (Discord #general); the walls
// built on site, piece by piece, after X3M and TAK02 (Discord "Wall repair") and the owner (2026-12-22).
//
// The planned cells are plain simulation state in the order they were placed: they occupy nothing, block nobody and
// cost nothing until their turn comes. A side builds one segment at a time, whatever the number of its lines.
#include "game/world.hpp"

#include <algorithm>

namespace d2k::game {

using namespace cell_flags;

namespace {
constexpr int kDirs[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};
}

bool World::ownWallAt(int side, int x, int y) const {
    int bs = -1, bi = -1;
    const Building* b = buildingAt(x, y, bs, bi);
    return b && bs == side && buildingTemplate(*b).specialBehavior == building_behaviour::kWall && b->state != 17 &&
           !(b->flags & (building_flags::kSelling | building_flags::kSold));
}

World::WallCell World::wallCell(int x, int y) const {
    if (!inBounds(x, y) || (y < 1 && !buildTopRow_)) return WallCell::Blocked;
    const std::uint32_t f = cell(x, y).flags;
    if (!(f & kBuildOn) || (f & (kBuilding | kCrate))) return WallCell::Blocked;
    return (f & kOccupied) ? WallCell::Unit : WallCell::Free;
}

bool World::wallLineType(int side, int type) const {
    if (!wallLines_ || !isHuman(side) || type < 0 || type >= formats::kMaxBuildingTypes) return false;
    const auto& t = rules_.templates->bin.buildings[type];
    return t.specialBehavior == building_behaviour::kWall && (t.tilesOccupiedAll & 0xFFFF) == 1;
}

std::vector<World::WallLine> World::wallLinePlan(int side, int type, int x, int y) const {
    std::vector<WallLine> out;
    if (!wallLineType(side, type)) return out;
    for (const auto& d : kDirs) {
        int wall = 1;
        while (wall <= kWallLineReach + 1 && !ownWallAt(side, x + d[0] * wall, y + d[1] * wall)) ++wall;
        if (wall > kWallLineReach + 1) continue;  // no own wall in reach this way
        // Up to the first cell where no wall can stand. A unit is no obstacle: it can drive on before the turn comes.
        int n = 0;
        while (n + 1 < wall && wallCell(x + d[0] * (n + 1), y + d[1] * (n + 1)) != WallCell::Blocked) ++n;
        if (n > 0) out.push_back({side, type, x + d[0], y + d[1], d[0], d[1], n, 0, 0});
    }
    return out;
}

void World::startWallLines(int side, int type, int x, int y) {
    for (const WallLine& l : wallLinePlan(side, type, x, y)) wallPlans_.push_back(l);
}

int World::wallPlanAt(int side, int x, int y) const {
    for (std::size_t i = 0; i < wallPlans_.size(); ++i) {
        const WallLine& l = wallPlans_[i];
        if (l.side != side) continue;
        for (int k = 0; k < l.left; ++k)
            if (l.x + l.dx * k == x && l.y + l.dy * k == y) return static_cast<int>(i);
    }
    return -1;
}

bool World::orderCancelWallLine(int side, int x, int y) {
    if (side < 0 || side >= kMaxSides || wallPlanAt(side, x, y) < 0) return false;
    orders_.push_back({Order::CancelWallLine, side, kNoIndex, x, y});
    return true;
}

void World::cancelWallLine(int side, int x, int y) {
    bool any = false;
    for (int i = wallPlanAt(side, x, y); i >= 0; i = wallPlanAt(side, x, y)) {
        wallPlans_.erase(wallPlans_.begin() + i);
        any = true;
    }
    if (any) mentat(side, "CANCELLED", false);
}

std::uint32_t World::wallLineCost(int side, int type) const { return buildingCost(type, 0, side); }

// Once per tick after the production. The first line of each side works; the others wait for it.
void World::updateWallLines() {
    std::array<bool, kMaxSides> busy{};
    for (std::size_t i = 0; i < wallPlans_.size();) {
        WallLine& l = wallPlans_[i];
        const Side& s = sides_[static_cast<std::size_t>(l.side)];
        // The wall is on the sidebar only while the side has a construction yard.
        const bool listed = std::find(s.buildingIcons.begin(), s.buildingIcons.end(), l.type) != s.buildingIcons.end();
        if (!listed || !isHuman(l.side)) l.left = 0;
        else if (!busy[static_cast<std::size_t>(l.side)]) {
            busy[static_cast<std::size_t>(l.side)] = true;
            if (l.progress < std::uint32_t(kBuildDone))
                l.progress = std::min<std::uint32_t>(kBuildDone, l.progress + buildIncrement(l.side, l.type, true) * 100u / kWallLineTimePercent);
            while (l.left > 0 && l.progress >= std::uint32_t(kBuildDone)) {
                const WallCell c = wallCell(l.x, l.y);
                if (c == WallCell::Unit) {
                    if (++l.waited < kWallLineWaitTicks) break;  // it may still drive on
                } else if (c == WallCell::Free && canPlaceBuilding(l.side, l.type, l.x, l.y)) {
                    const auto cost = static_cast<std::int32_t>(wallLineCost(l.side, l.type));
                    if (!spend(l.side, cost)) break;  // goes on when there is money
                    if (addBuilding(l.side, l.type, l.x, l.y, false, false, false) < 0) {  // (the object limit)
                        returnCredits(l.side, cost);
                        l.left = 0;
                        break;
                    }
                    battleEvents_[static_cast<std::size_t>(l.side)].placed(true);
                    playNamedFor(l.side, "S_BUILDUP", 0, l.x, l.y);
                    l.progress = 0;
                }
                // Built, or skipped: the next cell. A skipped cell costs neither money nor another wait.
                l.x += l.dx;
                l.y += l.dy;
                l.waited = 0;
                --l.left;
            }
        }
        if (l.left <= 0) wallPlans_.erase(wallPlans_.begin() + static_cast<std::ptrdiff_t>(i));
        else ++i;
    }
}

}  // namespace d2k::game
