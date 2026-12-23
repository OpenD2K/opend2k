// Co-op campaign modes (not original; game/coop.hpp, docs/multiplayer.md "Co-op modes"): the per-mission
// analysis (which of Shared base / Play the ally / Own base a mission offers, why not, and where player 2's
// base goes) and the own-base setup every peer runs from the MpStart.

#include "game/coop.hpp"
#include "formats/colour_ramp.hpp"

#include "game/world.hpp"

#include <algorithm>
#include <cstdio>
#include <cctype>
#include <cstdlib>
#include <vector>

namespace d2k::game {

using namespace cell_flags;

namespace {

// Manual corrections where the automatic result is wrong (reviewed with the overview images,
// docs/multiplayer.md "Co-op modes"). spawnX < 0: keep the automatic spawn (a manual one must be a free
// buildable cell of the search, or it is ignored); disableOwnBase: own base off.
struct CoopOverride {
    const char* stem;
    int spawnX, spawnY;
    bool disableOwnBase;
};
constexpr CoopOverride kOverrides[] = {
    {"", -1, -1, false},  // (placeholder: keeps the array non-empty)
};

bool sameStem(std::string_view a, const char* b) {
    std::size_t n = 0;
    for (; b[n]; ++n)
        if (n >= a.size() || std::toupper(static_cast<unsigned char>(a[n])) != std::toupper(static_cast<unsigned char>(b[n]))) return false;
    return n == a.size() && n > 0;
}

// Raw event / condition fields (the same offsets in the vanilla and the extended .MIS tables).
constexpr int kEvNumConditions = 12, kEvType = 13, kEvSide = 15, kEvCondIndex = 19, kEvCondNot = 33;
constexpr int kCdSide = 24, kCdType = 25;
constexpr int kEventWin = 10, kEventSetFlag = 19;

// Is the mission won by a spice / credits quota? A Mission Win event that needs a Credits (Spice
// Harvested) condition - directly, or through a flag set by an event that needs one.
bool harvestGoal(const formats::MisFile& mis) {
    const bool ext = mis.extended;
    const auto& events = ext ? mis.extEvents : mis.events;
    const auto& conds = ext ? mis.extConditions : mis.conditions;
    std::vector<bool> quota(conds.size(), false);
    for (std::size_t i = 0; i < conds.size(); ++i) {
        const int t = conds[i][kCdType];
        quota[i] = t == 8 || (ext && t == 30);  // Credits / Spice Harvested (extended CT_SPICE_HARVESTED)
    }
    auto needsQuota = [&](const std::array<std::uint8_t, formats::kMisEventSize>& e) {
        const int n = std::min<int>(e[kEvNumConditions], 12);
        for (int k = 0; k < n; ++k) {
            const std::size_t ci = e[static_cast<std::size_t>(kEvCondIndex + k)];
            if (ci < quota.size() && quota[ci] && e[static_cast<std::size_t>(kEvCondNot + k)] == 0) return true;
        }
        return false;
    };
    // Flags set by quota events count as quota conditions (twice: a flag set from a flag).
    for (int pass = 0; pass < 2; ++pass)
        for (const auto& e : events)
            if (e[kEvType] == kEventSetFlag && needsQuota(e) && e[kEvSide] < quota.size()) quota[e[kEvSide]] = true;
    for (const auto& e : events)
        if (e[kEvType] == kEventWin && needsQuota(e)) return true;
    return false;
}

// Sides the mission refers to: objects on the map, or named by an event / condition (reinforcements of a
// side that is empty at the start). Sandworm sides included: no own base on them either.
std::uint8_t sidesUsed(const World& w, const formats::MisFile& mis) {
    std::uint8_t used = 0;
    for (int s = 0; s < kMaxSides; ++s) {
        const Side& S = w.sides()[static_cast<std::size_t>(s)];
        if (S.firstUnit != -1 || S.firstBuilding != -1) used |= static_cast<std::uint8_t>(1u << s);
    }
    const bool ext = mis.extended;
    for (const auto& e : ext ? mis.extEvents : mis.events)
        if (e[kEvType] != kEventSetFlag && e[kEvSide] < kMaxSides) used |= static_cast<std::uint8_t>(1u << e[kEvSide]);
    for (const auto& c : ext ? mis.extConditions : mis.conditions) {
        const int t = c[kCdType];
        if ((t == 0 || t == 1 || t == 4 || t == 5 || t == 6) && c[kCdSide] < kMaxSides) used |= static_cast<std::uint8_t>(1u << c[kCdSide]);
    }
    used |= static_cast<std::uint8_t>(1u << (w.mySide() & 7));
    return used;
}

struct Grid {
    int w = 0, h = 0;
    std::vector<int> v;
    Grid(int width, int height, int fill) : w(width), h(height), v(static_cast<std::size_t>(width) * height, fill) {}
    int& at(int x, int y) { return v[static_cast<std::size_t>(y) * w + x]; }
    int at(int x, int y) const { return v[static_cast<std::size_t>(y) * w + x]; }
    bool in(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
};

// Chebyshev distance to the nearest marked cell (multi-source BFS, 8 neighbours); unmarked map = big.
Grid distanceTo(int width, int height, const std::vector<std::pair<int, int>>& sources) {
    Grid d(width, height, 1 << 20);
    std::vector<std::pair<int, int>> q;
    for (auto [x, y] : sources)
        if (d.in(x, y) && d.at(x, y) != 0) {
            d.at(x, y) = 0;
            q.push_back({x, y});
        }
    for (std::size_t i = 0; i < q.size(); ++i) {
        const auto [x, y] = q[i];
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = x + dx, ny = y + dy;
                if (!d.in(nx, ny) || d.at(nx, ny) <= d.at(x, y) + 1) continue;
                d.at(nx, ny) = d.at(x, y) + 1;
                q.push_back({nx, ny});
            }
    }
    return d;
}

void buildingCells(const World& w, const Building& b, std::vector<std::pair<int, int>>& out) {
    const std::uint32_t mask = w.buildingTemplate(b).tilesOccupiedAll;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            if (mask & (1u << (r * 4 + c))) out.push_back({b.tileX + c, b.tileY + r});
}

bool isWorm(const World& w, const Unit& u) { return w.unitTemplate(u).specialBehavior == behaviour::kSandworm; }

}  // namespace

const char* coopSpotName(CoopSpot s) {
    switch (s) {
    case CoopSpot::None: return "None";
    case CoopSpot::Separate: return "Separate";
    case CoopSpot::SharedBig: return "SharedBig";
    case CoopSpot::Shared: return "Shared";
    case CoopSpot::SmallSeparate: return "SmallSeparate";
    }
    return "None";
}

CoopPlan analyseCoopMission(const World& w, const formats::MisFile& mis, std::string_view stem, std::vector<std::uint8_t>* areaMask) {
    namespace R = coop_rules;
    CoopPlan p;
    const int me = w.mySide() & 7;
    const auto& sides = w.sides();
    p.missionSide = me;
    p.missionHouse = mis.houseId[static_cast<std::size_t>(me)];
    p.techLevel = std::clamp(sides[static_cast<std::size_t>(me)].techLevel, 0, 9);
    p.credits = mis.startingMoney[static_cast<std::size_t>(me)];
    // Objects per side (sandworms not counted).
    std::array<int, kMaxSides> objects{};
    for (int s = 0; s < kMaxSides; ++s) {
        const Side& S = sides[static_cast<std::size_t>(s)];
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
            if (!isWorm(w, S.units[static_cast<std::size_t>(i)])) ++objects[static_cast<std::size_t>(s)];
        for (int i = S.firstBuilding; i != -1; i = S.nextObject(i)) ++objects[static_cast<std::size_t>(s)];
    }
    // Play the ally: the first side allied both ways with at least two objects, not the sandworms.
    for (int s = 0; s < kMaxSides && p.allySide < 0; ++s) {
        const auto ss = static_cast<std::size_t>(s);
        if (s == me || mis.houseId[ss] == 7 || objects[ss] < 2) continue;
        if (mis.allegiance[ss][static_cast<std::size_t>(me)] != 0 || mis.allegiance[static_cast<std::size_t>(me)][ss] != 0) continue;
        p.allySide = s;
        p.allyHouse = mis.houseId[ss];
    }
    if (p.allySide >= 0) p.available[1] = true;
    else p.reason[1] = CoopReason::NoAlly;

    // Own base.
    auto noOwnBase = [&](CoopReason r, int arg = 0) {
        p.available[2] = false;
        p.reason[2] = r;
        p.reasonArg = arg;
    };
    const Side& mine = sides[static_cast<std::size_t>(me)];
    bool base = false;
    for (int i = mine.firstBuilding; i != -1 && !base; i = mine.nextObject(i))
        base = w.buildingTemplate(mine.buildings[static_cast<std::size_t>(i)]).specialBehavior == building_behaviour::kConstructionYard;
    for (int i = mine.firstUnit; i != -1 && !base; i = mine.nextObject(i))
        base = w.unitTemplate(mine.units[static_cast<std::size_t>(i)]).specialBehavior == behaviour::kMcv;
    const std::uint8_t used = sidesUsed(w, mis);
    for (int s = 0; s < kMaxSides && p.freeSide < 0; ++s)
        if (!((used >> s) & 1)) p.freeSide = s;
    // The colours the mission's sides show (a side's own colour, else its house's): player 2 never shares one.
    for (int s = 0; s < kMaxSides; ++s) {
        if (!(((used >> s) & 1) || s == me || objects[static_cast<std::size_t>(s)] > 0) || mis.houseId[static_cast<std::size_t>(s)] == 7) continue;
        const int c = w.playerColor(s) >= 0 ? w.playerColor(s) : mis.houseId[static_cast<std::size_t>(s)];
        if (c >= 0 && c < 8) p.usedColours |= static_cast<std::uint8_t>(1u << c);
    }

    // The free-space search (always run: the table records the area found).
    const int W = w.width(), H = w.height();
    std::vector<std::pair<int, int>> ownCells, enemyBuildingCells, enemyUnitCells, seeds, otherBuildingCells, mcvCells;
    for (int s = 0; s < kMaxSides; ++s) {
        const Side& S = sides[static_cast<std::size_t>(s)];
        const bool hostile = s != me && (mis.allegiance[static_cast<std::size_t>(me)][static_cast<std::size_t>(s)] == 1 ||
                                         mis.allegiance[static_cast<std::size_t>(s)][static_cast<std::size_t>(me)] == 1);
        for (int i = S.firstBuilding; i != -1; i = S.nextObject(i)) {
            const Building& b = S.buildings[static_cast<std::size_t>(i)];
            if (s == me) buildingCells(w, b, ownCells);
            else if (hostile) buildingCells(w, b, enemyBuildingCells);
            else buildingCells(w, b, otherBuildingCells);  // allies and neutrals: not built into either
        }
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i)) {
            const Unit& u = S.units[static_cast<std::size_t>(i)];
            if (isWorm(w, u)) continue;
            if (s == me) {
                seeds.push_back({u.blockFromX, u.blockFromY});
                if (w.unitTemplate(u).specialBehavior == behaviour::kMcv) mcvCells.push_back({u.blockFromX, u.blockFromY});
            }
            else if (hostile) enemyUnitCells.push_back({u.blockFromX, u.blockFromY});
        }
    }
    // Ground reachability from the player's base and units (drive-on terrain; buildings block). `pathAny` = the
    // 4-neighbour ground distance from the player's base; `pathSafe` = the same keeping >= kEnemyPathClear cells
    // from enemy buildings (a route that does not cross an enemy base). -1 = unreached.
    const Grid dEnemyB = distanceTo(W, H, enemyBuildingCells), dEnemyU = distanceTo(W, H, enemyUnitCells);
    auto groundField = [&](bool avoidEnemy) {
        Grid d(W, H, -1);
        std::vector<std::pair<int, int>> q;
        auto push = [&](int x, int y, int v) {
            if (!d.in(x, y) || d.at(x, y) >= 0) return;
            const std::uint32_t f = w.cell(x, y).flags;
            if (!(f & kDriveOn) || (f & (kBuilding | kWall))) return;
            if (avoidEnemy && dEnemyB.at(x, y) < R::kEnemyPathClear) return;
            d.at(x, y) = v;
            q.push_back({x, y});
        };
        for (auto [x, y] : ownCells)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) push(x + dx, y + dy, 0);
        for (auto [x, y] : seeds) push(x, y, 0);
        for (std::size_t i = 0; i < q.size(); ++i) {
            const auto [x, y] = q[i];
            const int v = d.at(x, y) + 1;
            push(x + 1, y, v);
            push(x - 1, y, v);
            push(x, y + 1, v);
            push(x, y - 1, v);
        }
        return d;
    };
    const Grid pathAny = groundField(false), pathSafe = groundField(true);
    std::vector<std::pair<int, int>> ownAll = ownCells;
    if (ownAll.empty()) ownAll = mcvCells.empty() ? seeds : mcvCells;  // (no buildings: from the MCV, where the base goes)
    const Grid dOwn = distanceTo(W, H, ownAll), dOther = distanceTo(W, H, otherBuildingCells);
    // A free buildable cell: build-on terrain, nothing on it, no concrete / wall, reachable, safe.
    Grid ok(W, H, 0);
    for (int y = 1; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            const std::uint32_t f = w.cell(x, y).flags;
            ok.at(x, y) = (f & kBuildOn) && !(f & (kOccupied | kConcrete | kWall | kCrate)) && pathAny.at(x, y) >= 0 &&
                          dEnemyB.at(x, y) >= R::kEnemyBuildingDist && dEnemyU.at(x, y) >= R::kEnemyUnitDist &&
                          dOwn.at(x, y) >= R::kOwnBaseMinDist && dOther.at(x, y) >= R::kOwnBaseMinDist;
        }
    // Room around a cell: the Chebyshev distance to the nearest cell that is not free buildable (or off the map).
    Grid inset(W, H, 0);
    {
        std::vector<std::pair<int, int>> edge;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x)
                if (!ok.at(x, y)) edge.push_back({x, y});
        const Grid d = distanceTo(W, H, edge);
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) inset.at(x, y) = std::min({d.at(x, y), x + 1, y, W - x, H - y});
    }
    // Rock plateaus: 4-connected build-on terrain (whatever stands on it). The player's plateaus: those under or
    // next to (2 cells) the player's buildings (or units, MCV-only starts).
    auto label = [&](auto&& member) {
        Grid lab(W, H, -1);
        std::vector<int> size;
        std::vector<std::pair<int, int>> st;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                if (lab.at(x, y) >= 0 || !member(x, y)) continue;
                const int id = static_cast<int>(size.size());
                int n = 0;
                lab.at(x, y) = id;
                st.assign(1, {x, y});
                while (!st.empty()) {
                    const auto [cx, cy] = st.back();
                    st.pop_back();
                    ++n;
                    const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                    for (const auto& d : nb) {
                        const int nx = cx + d[0], ny = cy + d[1];
                        if (!lab.in(nx, ny) || lab.at(nx, ny) >= 0 || !member(nx, ny)) continue;
                        lab.at(nx, ny) = id;
                        st.push_back({nx, ny});
                    }
                }
                size.push_back(n);
            }
        return std::make_pair(std::move(lab), std::move(size));
    };
    const auto [rock, rockSize] = label([&](int x, int y) { return (w.cell(x, y).flags & kBuildOn) != 0; });
    const auto [area, areaSize] = label([&](int x, int y) { return ok.at(x, y) != 0; });
    std::vector<bool> minePlateau(rockSize.size(), false);
    for (auto [x, y] : ownAll)
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                if (rock.in(x + dx, y + dy) && rock.at(x + dx, y + dy) >= 0) minePlateau[static_cast<std::size_t>(rock.at(x + dx, y + dy))] = true;
    // The nearest distance to the player's base of every free area.
    std::vector<int> areaNear(areaSize.size(), 1 << 20);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (area.at(x, y) >= 0) {
                int& n = areaNear[static_cast<std::size_t>(area.at(x, y))];
                n = std::min(n, dOwn.at(x, y));
            }
    // Plateaus that hold (or touch) an enemy base.
    std::vector<bool> enemyPlateau(rockSize.size(), false);
    for (auto [x, y] : enemyBuildingCells)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
                if (rock.in(x + dx, y + dy) && rock.at(x + dx, y + dy) >= 0) enemyPlateau[static_cast<std::size_t>(rock.at(x + dx, y + dy))] = true;
    // Spice within kSpiceRadius (a summed-area table).
    std::vector<int> spiceSum(static_cast<std::size_t>(W + 1) * (H + 1), 0);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            spiceSum[static_cast<std::size_t>(y + 1) * (W + 1) + x + 1] = ((w.cell(x, y).flags & kSpiceMask) ? 1 : 0) +
                                                                          spiceSum[static_cast<std::size_t>(y) * (W + 1) + x + 1] +
                                                                          spiceSum[static_cast<std::size_t>(y + 1) * (W + 1) + x] -
                                                                          spiceSum[static_cast<std::size_t>(y) * (W + 1) + x];
    auto spiceAround = [&](int x, int y) {
        const int x0 = std::max(0, x - R::kSpiceRadius), y0 = std::max(0, y - R::kSpiceRadius);
        const int x1 = std::min(W, x + R::kSpiceRadius + 1), y1 = std::min(H, y + R::kSpiceRadius + 1);
        auto at = [&](int xx, int yy) { return spiceSum[static_cast<std::size_t>(yy) * (W + 1) + xx]; };
        return at(x1, y1) - at(x0, y1) - at(x1, y0) + at(x0, y0);
    };
    // The enemies' likely attack paths: from each hostile side's base, down the ground distance field to the
    // player's base (cells within 3 of such a path are penalised).
    Grid attack(W, H, 0);
    for (int s = 0; s < kMaxSides; ++s) {
        if (s == me || !(mis.allegiance[static_cast<std::size_t>(me)][static_cast<std::size_t>(s)] == 1 ||
                         mis.allegiance[static_cast<std::size_t>(s)][static_cast<std::size_t>(me)] == 1))
            continue;
        std::vector<std::pair<int, int>> cells;
        const Side& S = sides[static_cast<std::size_t>(s)];
        for (int i = S.firstBuilding; i != -1; i = S.nextObject(i)) buildingCells(w, S.buildings[static_cast<std::size_t>(i)], cells);
        int cx = -1, cy = -1, cv = 1 << 30;
        for (auto [bx, by] : cells)
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int x = bx + dx, y = by + dy;
                    if (pathAny.in(x, y) && pathAny.at(x, y) >= 0 && pathAny.at(x, y) < cv) cv = pathAny.at(x, y), cx = x, cy = y;
                }
        for (int guard = 0; cx >= 0 && guard < W * H; ++guard) {
            for (int dy = -3; dy <= 3; ++dy)
                for (int dx = -3; dx <= 3; ++dx)
                    if (attack.in(cx + dx, cy + dy)) attack.at(cx + dx, cy + dy) = 1;
            if (pathAny.at(cx, cy) == 0) break;
            const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
            int nx = -1, ny = -1;
            for (const auto& d : nb) {
                const int x = cx + d[0], y = cy + d[1];
                if (pathAny.in(x, y) && pathAny.at(x, y) == pathAny.at(cx, cy) - 1) {
                    nx = x, ny = y;
                    break;
                }
            }
            cx = nx, cy = ny;
        }
    }
    // Candidate spawns: the centre of a free 3x3 (the MCV deploys there) with >= kMinCells free cells connected to
    // it inside the 9x9 window around it, <= kOwnBaseMaxDist from the player's base. Tier first (a big separate
    // plateau or a player's plateau big enough for two bases; then the player's plateau; then a small separate
    // patch), then the score (docs/multiplayer.md "Choosing the spot"), then row-major (deterministic).
    bool unsafeRoom = false;
    int best = -1, bestTier = 99, bestScore = 0, bestCells = 0, largest3 = 0, largestAny = 0, nearestFar = 1 << 20;
    CoopSpot bestSpot = CoopSpot::None;
    const int half = R::kWindow / 2;
    std::vector<int> mark(static_cast<std::size_t>(R::kWindow * R::kWindow));
    std::vector<std::pair<int, int>> stack;
    for (int y = 2; y < H - 1; ++y)
        for (int x = 1; x < W - 1; ++x) {
            if (!ok.at(x, y)) continue;
            bool free3 = true;
            for (int dy = -1; dy <= 1 && free3; ++dy)
                for (int dx = -1; dx <= 1 && free3; ++dx) free3 = ok.at(x + dx, y + dy) != 0;
            std::fill(mark.begin(), mark.end(), 0);
            int cells = 0;
            stack.assign(1, {x, y});
            mark[static_cast<std::size_t>(half * R::kWindow + half)] = 1;
            while (!stack.empty()) {
                const auto [cx, cy] = stack.back();
                stack.pop_back();
                ++cells;
                const int nb[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (const auto& d : nb) {
                    const int nx = cx + d[0], ny = cy + d[1];
                    const int wx = nx - x + half, wy = ny - y + half;
                    if (wx < 0 || wy < 0 || wx >= R::kWindow || wy >= R::kWindow || !ok.in(nx, ny) || !ok.at(nx, ny)) continue;
                    int& m = mark[static_cast<std::size_t>(wy * R::kWindow + wx)];
                    if (m) continue;
                    m = 1;
                    stack.push_back({nx, ny});
                }
            }
            largestAny = std::max(largestAny, cells);
            if (free3) largest3 = std::max(largest3, cells);
            if (!free3 || cells < R::kMinCells) continue;
            const int d = dOwn.at(x, y);
            const int plateau = areaSize[static_cast<std::size_t>(area.at(x, y))];
            const bool shared = minePlateau[static_cast<std::size_t>(rock.at(x, y))];
            // How far the partner is: the player's plateau - this cell (the far side is better); a plateau of its
            // own - its nearest free cell (the spawn then sits where the plateau has room, slightly to the near side).
            const int far = shared ? d : areaNear[static_cast<std::size_t>(area.at(x, y))];
            if (far > R::kOwnBaseMaxDist) {  // room, but too far to help each other
                nearestFar = std::min(nearestFar, far);
                continue;
            }
            if (d > R::kOwnBaseMaxDist + R::kWindow) continue;  // (the far end of a plateau within reach)
            CoopSpot spot = shared ? (plateau >= R::kSharedBigCells ? CoopSpot::SharedBig : CoopSpot::Shared)
                                   : (plateau >= R::kPlateauCells ? CoopSpot::Separate : CoopSpot::SmallSeparate);
            // A spot away from the player's plateau must also be safe on its own: well clear of enemy buildings
            // (farther still on a plateau that holds an enemy base), off the enemies' attack paths, and joined to
            // the player by a route that does not cross an enemy base.
            const bool safe = dEnemyB.at(x, y) >= R::kSafeEnemyDist && pathSafe.at(x, y) >= 0 && !attack.at(x, y) &&
                              !(enemyPlateau[static_cast<std::size_t>(rock.at(x, y))] && dEnemyB.at(x, y) < R::kEnemyPlateauDist);
            if (!shared && (!safe || (spot == CoopSpot::SmallSeparate && dEnemyB.at(x, y) < R::kSmallEnemyDist))) {
                unsafeRoom = true;  // (a small patch: farther still from the enemy)
                continue;
            }
            const int tier = (spot == CoopSpot::Separate || spot == CoopSpot::SharedBig) && safe ? 0 : 1;
            // The score (higher is better).
            int score = std::min(plateau, 250) / 5;                                     // room for a base: 0..50
            score += (cells - R::kMinCells) / 3;                                         // a compact start: 0..15
            if (far < R::kSweetMin) score -= 3 * (R::kSweetMin - far);                   // too close to the player
            if (far > R::kSweetMax) score -= far - R::kSweetMax;                         // too far to help
            if (!shared) score -= (d - far) / 3;                                         // (the plateau's near side)
            else score += std::clamp(d - R::kSweetMin, 0, 10);                           // (the shared plateau's far side)
            score += 2 * std::min(inset.at(x, y), 6);                                    // inside the plateau: 0..12
            score += std::min(dEnemyB.at(x, y), 32) - R::kEnemyBuildingDist;              // away from the enemy: 0..20
            score += std::min(spiceAround(x, y), 60) / 3;                                // spice to harvest: 0..20
            if (pathSafe.at(x, y) < 0) score -= 40;                                      // only a route through an enemy base
            else score -= std::max(0, pathSafe.at(x, y) - 2 * d) / 2;                    // a long detour
            if (attack.at(x, y)) score -= 15;                                            // on an enemy's attack path
            if (tier < bestTier || (tier == bestTier && score > bestScore)) {
                bestTier = tier;
                bestScore = score;
                best = y * W + x;
                bestCells = cells;
                bestSpot = spot;
            }
        }
    // A manual spawn (the override table) replaces the automatic one; its spot is classified the same way.
    for (const CoopOverride& o : kOverrides)
        if (sameStem(stem, o.stem) && o.spawnX >= 0 && ok.in(o.spawnX, o.spawnY) && ok.at(o.spawnX, o.spawnY)) {
            best = o.spawnY * W + o.spawnX;
            bestCells = 0;
            for (int dy = -half; dy <= half; ++dy)
                for (int dx = -half; dx <= half; ++dx)
                    if (ok.in(o.spawnX + dx, o.spawnY + dy) && area.at(o.spawnX + dx, o.spawnY + dy) == area.at(o.spawnX, o.spawnY)) ++bestCells;
            const int plateau = areaSize[static_cast<std::size_t>(area.at(o.spawnX, o.spawnY))];
            bestSpot = minePlateau[static_cast<std::size_t>(rock.at(o.spawnX, o.spawnY))]
                           ? (plateau >= R::kSharedBigCells ? CoopSpot::SharedBig : CoopSpot::Shared)
                           : (plateau >= R::kPlateauCells ? CoopSpot::Separate : CoopSpot::SmallSeparate);
            bestScore = 0;
        }
    if (best >= 0) {
        p.spawnX = best % W;
        p.spawnY = best / W;
        p.regionCells = bestCells;
        p.spawnDistance = dOwn.at(p.spawnX, p.spawnY);
        p.spot = bestSpot;
        p.plateauCells = areaSize[static_cast<std::size_t>(area.at(p.spawnX, p.spawnY))];
        p.enemyDistance = std::min(dEnemyB.at(p.spawnX, p.spawnY), 99);
        p.spiceNear = spiceAround(p.spawnX, p.spawnY);
        p.score = bestScore;
        if (areaMask) {
            areaMask->assign(static_cast<std::size_t>(W) * H, 0);
            const int r0 = rock.at(p.spawnX, p.spawnY), a0 = area.at(p.spawnX, p.spawnY);
            for (int y = 0; y < H; ++y)
                for (int x = 0; x < W; ++x)
                    (*areaMask)[static_cast<std::size_t>(y) * W + x] = area.at(x, y) == a0 ? 2 : rock.at(x, y) == r0 ? 1 : 0;
        }
    }
    p.available[2] = true;
    if (harvestGoal(mis)) noOwnBase(CoopReason::HarvestGoal);
    else if (!base) noOwnBase(CoopReason::NoBase);
    else if (p.freeSide < 0) noOwnBase(CoopReason::NoFreeSide);
    // (the area reported: around a 3x3 the yard fits on; else the largest irregular patch, which cannot hold it)
    else if (best < 0 && unsafeRoom) noOwnBase(CoopReason::Unsafe);
    else if (best < 0 && nearestFar < (1 << 20)) noOwnBase(CoopReason::TooFar, nearestFar);
    else if (best < 0) noOwnBase(CoopReason::NoSpace, largest3 > 0 ? largest3 : std::min(largestAny, R::kMinCells - 1));

    // Manual overrides.
    for (const CoopOverride& o : kOverrides) {
        if (!sameStem(stem, o.stem)) continue;
        p.overridden = true;
        if (o.disableOwnBase) noOwnBase(CoopReason::Disabled);
    }
    return p;
}

CoopMode bestCoopMode(const CoopPlan& p) {
    if (p.available[2]) return CoopMode::OwnBase;
    if (p.available[1]) return CoopMode::Ally;
    return CoopMode::Shared;
}

std::string coopReasonText(CoopReason r, int arg) {
    switch (r) {
    case CoopReason::None: return {};
    case CoopReason::NoAlly: return "No allied side in this mission";
    case CoopReason::HarvestGoal: return "This mission's goal is to harvest spice; a second base would make it trivial";
    case CoopReason::NoBase: return "The player starts without a base";
    case CoopReason::NoFreeSide: return "All eight sides are used by this mission";
    case CoopReason::NoSpace:
        return "Not enough free buildable space on this map for a second base (largest safe area " + std::to_string(arg) + " cells, needs " +
               std::to_string(coop_rules::kMinCells) + ")";
    case CoopReason::TooFar:
        return "The only free buildable space is too far from the player's base (" + std::to_string(arg) + " cells away, at most " +
               std::to_string(coop_rules::kOwnBaseMaxDist) + ")";
    case CoopReason::Disabled: return "Not offered for this mission";
    case CoopReason::Unsafe: return "The free buildable space within reach is too close to the enemy";
    }
    return {};
}

std::string coopPlanIni(std::string_view stem, const CoopPlan& p) {
    static const char* const kNames[kCoopModes] = {"Shared", "Ally", "OwnBase"};
    std::string s = "[" + std::string(stem) + "]\n";
    s += "MissionSide=" + std::to_string(p.missionSide) + "\n";
    s += "MissionHouse=" + std::to_string(p.missionHouse) + "\n";
    std::string modes;
    for (int m = 0; m < kCoopModes; ++m)
        if (p.available[static_cast<std::size_t>(m)]) modes += (modes.empty() ? "" : ",") + std::string(kNames[m]);
    s += "Modes=" + modes + "\n";
    s += "Default=" + std::string(kNames[static_cast<int>(bestCoopMode(p))]) + "\n";
    if (p.allySide >= 0) s += "AllySide=" + std::to_string(p.allySide) + "\n";
    else s += "AllyReason=" + coopReasonText(p.reason[1], 0) + "\n";
    if (p.available[2]) {
        s += "PartnerSide=" + std::to_string(p.freeSide) + "\n";
        s += "UsedColours=" + std::to_string(p.usedColours) + "\n";
        s += "Spawn=" + std::to_string(p.spawnX) + "," + std::to_string(p.spawnY) + "\n";
        s += "SpawnArea=" + std::to_string(p.regionCells) + "\n";
        s += "SpawnDistance=" + std::to_string(p.spawnDistance) + "\n";
        s += "SpawnType=" + std::string(coopSpotName(p.spot)) + "\n";
        s += "PlateauArea=" + std::to_string(p.plateauCells) + "\n";
        s += "EnemyDistance=" + std::to_string(p.enemyDistance) + "\n";
        s += "SpiceNear=" + std::to_string(p.spiceNear) + "\n";
        s += "Score=" + std::to_string(p.score) + "\n";
    } else {
        s += "OwnBaseReason=" + coopReasonText(p.reason[2], p.reasonArg) + "\n";
    }
    if (p.overridden) s += "Override=yes\n";
    return s;
}

// --- own base on every peer ------------------------------------------------------------------

bool World::buildingsExistFor(int side) const {
    const int s = side & 7;
    if (buildingsExist_[s]) return true;
    const int partner = coopPartner();
    return partner >= 0 && s == (scriptSide() & 7) && buildingsExist_[partner & 7] != 0;
}

bool World::unitsExistFor(int side) const {
    const int s = side & 7;
    if (unitsExist_[s]) return true;
    const int partner = coopPartner();
    return partner >= 0 && s == (scriptSide() & 7) && unitsExist_[partner & 7] != 0;
}

bool World::buildingTypeExistsFor(int side, int type) const {
    auto has = [&](int sd) {
        const Side& s = sides_[static_cast<std::size_t>(sd & 7)];
        for (int i = s.firstBuilding; i != -1; i = s.nextObject(i))
            if (s.buildings[i].type == type && !isSite(s.buildings[i])) return true;
        return false;
    };
    if (has(side)) return true;
    const int partner = coopPartner();
    return partner >= 0 && (side & 7) == (scriptSide() & 7) && (partner & 7) != (side & 7) && has(partner);
}

bool World::unitTypeExistsFor(int side, int type) const {
    auto has = [&](int sd) {
        const Side& s = sides_[static_cast<std::size_t>(sd & 7)];
        for (int i = s.firstUnit; i != -1; i = s.nextObject(i))
            if (s.units[i].type == type) return true;
        return false;
    };
    if (has(side)) return true;
    const int partner = coopPartner();
    return partner >= 0 && (side & 7) == (scriptSide() & 7) && (partner & 7) != (side & 7) && has(partner);
}

void World::coopAddPartner(const CoopPartnerSetup& p) {
    const int side = p.side & 7, me = p.missionSide & 7;
    if (side == me) return;
    const auto& T = *rules_.templates;
    Side& S = sides_[side];
    const Side& M = sides_[me];
    S.house = coopFreeHouse(p.house);
    S.techLevel = M.techLevel;
    S.startingCredits = M.startingCredits;
    S.cash = static_cast<std::int32_t>(M.startingCredits);
    S.participates = true;
    // Allied with the player and everyone the player is allied with; enemy of the player's enemies.
    for (int o = 0; o < kMaxSides; ++o) {
        if (o == side) continue;
        diplomacy_[side][o] = diplomacy_[me][o];
        diplomacy_[o][side] = diplomacy_[o][me];
    }
    diplomacy_[side][me] = diplomacy_[me][side] = 0;
    diplomacy_[side][side] = 0;
    // Colour: the one asked for unless a side with objects already shows it.
    {
        auto shown = [&](int c) {
            for (int s = 0; s < kMaxSides; ++s) {
                if (s == side) continue;
                const Side& o = sides_[s];
                if (o.firstUnit == -1 && o.firstBuilding == -1 && s != me) continue;
                const int sc = playerColor(s) >= 0 ? playerColor(s) : o.house;
                if (sc == c) return true;
            }
            return false;
        };
        int c = p.colour;
        if (c < 0 || c > 7 || shown(c)) {
            static constexpr int kColours[6] = {0, 1, 2, 3, 5, 6};
            c = -1;
            for (int k : kColours)
                if (!shown(k)) {
                    c = k;
                    break;
                }
        }
        if (c >= 0) playerColors_[side] = c;
        // A free colour instead, when no side with objects shows one close to it (customColour of the sides' ramps).
        if (p.customRgb) {
            std::vector<std::uint32_t> others;
            for (int s = 0; s < kMaxSides; ++s) {
                if (s == side) continue;
                const Side& o = sides_[s];
                if (o.firstUnit == -1 && o.firstBuilding == -1 && s != me) continue;
                others.push_back(customColour(s) >= 0 ? std::uint32_t(customColour(s))
                                                      : formats::presetRgb(playerColor(s) >= 0 ? playerColor(s) : o.house));
            }
            if (formats::checkCustomColour(p.customRgb, others).ok())
                playerColors_[side] = packPlayerColour(formats::nearestPreset(p.customRgb), p.customRgb);
        }
    }
    ai_[side].raw[1] = 0;  // a human side
    // The MCV and the escort (as the skirmish spawn: TECHPOS of the side's tech level, nearest free tiles).
    auto versionOf = [&](int group, int house) {  // MyVersionOfUnit (spawn.cpp)
        return group < 0 || group >= formats::kMaxUnitTypes || house < 0 || house >= 8 ? -1 : T.unitHouseVersion[group][house];
    };
    int mcv = -1;
    for (int i = 0; i < T.bin.unitCount && i < formats::kMaxUnitTypes && mcv < 0; ++i)
        if (T.bin.units[i].specialBehavior == behaviour::kMcv) mcv = i;
    const int sx = std::clamp(p.spawnX, 0, width_ - 1), sy = std::clamp(p.spawnY, 1, height_ - 1);
    if (mcv >= 0) {
        int x = sx, y = sy;  // (nearestFreeTile never returns the start cell: the spawn itself when it is free)
        if ((cell(x, y).flags & (kOccupied | kDriveOn | kWalkOn)) != (kDriveOn | kWalkOn)) nearestFreeTile(x, y, 6);
        const int type = versionOf(T.bin.units[mcv].unitGroup, S.house);
        if (type >= 0) addUnit(side, type, x, y, x, y, 0, 0);
    }
    if (p.techPos) {
        const int tl = std::clamp(S.techLevel, 0, 9);
        int given = 0;
        for (int k = 0; k < 10 && given < coop_rules::kEscortUnits; ++k) {
            const auto& e = p.techPos->entries[static_cast<std::size_t>(tl)][static_cast<std::size_t>(k)];
            if (e.unitGroup[0] == -1) continue;
            const int type = versionOf(static_cast<std::uint8_t>(e.unitGroup[static_cast<std::size_t>(coopTechposColumn(S.house))]), S.house);
            if (type < 0) continue;
            // Keep the MCV's 3x3 free (it deploys at once): an offset inside it is pushed out by 2.
            auto inYard = [&](int x, int y) { return std::abs(x - sx) <= 1 && std::abs(y - sy) <= 1; };
            int dx = e.dx, dy = e.dy;
            if (inYard(sx + dx, sy + dy)) {
                dx += dx > 0 ? 2 : dx < 0 ? -2 : 0;
                dy += dy >= 0 ? 2 : -2;
            }
            int ux = std::clamp(sx + dx, 0, width_ - 1), uy = std::clamp(sy + dy, 1, height_ - 1);
            if ((cell(ux, uy).flags & (kOccupied | kDriveOn | kWalkOn)) != (kDriveOn | kWalkOn) && !nearestFreeTile(ux, uy, 6)) continue;
            if (inYard(ux, uy)) continue;
            addUnit(side, type, ux, uy, ux, uy, 0, 0);
            ++given;
        }
    }
    updateIcons(side);
    S.prevUnitIcons = S.unitIcons.size();
    S.prevBuildingIcons = S.buildingIcons.size();
    initStarport(S);
    evaluateAllExists();
    mp_.coopPartner = static_cast<std::uint8_t>(side);
}

void World::coopScaleEnemies(int level, bool ownBase, unsigned fixedCreditSides) {
    namespace r = mp_rules;
    if (level == r::kEnemyNormal && !ownBase) return;  // Normal without Own base: nothing (as before the rule)
    // Credits + cash * num / 4, build rate intervals - v / rateDiv, attack strength + a * pct / 100 (Own base: + a / 4,
    // its formula from before the rule).
    int creditsQuarters = 2, rateDiv = 3, attackPct = 0;  // Own base (Normal or Co-op): x1.5, x2/3, +25 %
    if (level == r::kEnemyHardCoop) {
        creditsQuarters = 3, rateDiv = 2, attackPct = 30;
    } else if (!ownBase) {
        creditsQuarters = 1, rateDiv = 4, attackPct = 15;
    }
    for (int s = 0; s < kMaxSides; ++s) {
        if (!ai_[s].enabled() || isHuman(s) || !hostileToHuman(s)) continue;
        Side& S = sides_[s];
        if (!(fixedCreditSides & (1u << s))) S.cash += creditsQuarters == 2 ? S.cash / 2 : S.cash * creditsQuarters / 4;
        AiState& a = ai_[s];
        const auto faster = [&](std::size_t off) {
            const std::uint32_t v = a.get<std::uint32_t>(off);
            a.set<std::uint32_t>(off, std::max<std::uint32_t>(1, v - v / static_cast<std::uint32_t>(rateDiv)));
        };
        faster(0x1d2c);  // UnitBuildRate
        faster(0xf28);   // EmergencyBuildRate
        const int str = a.b(0xf3d);
        const int more = attackPct == 0 ? str / 4 : str * attackPct / 100;
        a.b(0xf3d) = static_cast<std::uint8_t>(std::min(100, str + more));  // AttackBuildingStrength %
    }
    if (level != r::kEnemyNormal) coopCopyStartingUnits(level);
}

namespace {
// Units "Enemy strength" never copies (aircraft, worms, MCVs, harvesters: their own rules / economy).
bool coopCopyable(int behaviourId) {
    switch (behaviourId) {
    case behaviour::kHarvester:
    case behaviour::kCarryall:
    case behaviour::kSandworm:
    case behaviour::kMcv:
    case behaviour::kFrigate:
    case behaviour::kOrnithopter:
    case behaviour::kDeathHand:
    case behaviour::kBird: return false;
    default: return true;
    }
}
}  // namespace

int World::coopCopyStartingUnits(int level) {
    if (level != mp_rules::kEnemyCoop && level != mp_rules::kEnemyHardCoop) return 0;
    int added = 0;
    for (int s = 0; s < kMaxSides; ++s) {
        if (isHuman(s) || !hostileToHuman(s) || !sides_[s].participates) continue;
        Side& S = sides_[s];
        // The originals first (the copies join the same list), in update order.
        std::vector<int> originals;
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i)) {
            const Unit& u = S.units[static_cast<std::size_t>(i)];
            if (!u.alive || u.state == UnitState::Dead || (u.flags & (unit_flags::kCarried | unit_flags::kGone))) continue;
            if (!coopCopyable(unitTemplate(u).specialBehavior) || (u.flags & unit_flags::kFlying)) continue;
            originals.push_back(i);
        }
        std::array<int, formats::kMaxUnitTypes> seen{};
        for (int i : originals) {
            const Unit& u = S.units[static_cast<std::size_t>(i)];
            const int type = u.type;
            const int k = seen[static_cast<std::size_t>(type)]++;
            if (level == mp_rules::kEnemyCoop && (k & 1)) continue;  // every second unit of a type: ceil(N / 2) copies
            int x = u.blockFromX, y = u.blockFromY;
            if (!nearestFreeTile(x, y, 4)) continue;
            const UnitState st = u.state;
            const int facing = u.facing, turret = u.facingTurret;
            const int ci = addUnit(s, type, x, y, x, y, 0, 0);
            Unit* c = unit(s, ci);
            if (!c) continue;
            c->facing = facing;
            c->facingTurret = c->facingTurretTarget = turret;
            if (st == UnitState::Guarding && c->state != UnitState::Guarding) unitAdjustState(*c, UnitState::Guarding);
            ++added;
        }
    }
    return added;
}

std::vector<std::uint8_t> World::coopScaledWave(int side, const std::uint8_t* units, int count) const {
    std::vector<std::uint8_t> out(units, units + std::max(0, count));
    const int level = coopWaveLevel();
    if (level == mp_rules::kEnemyNormal || isHuman(side) || !hostileToHuman(side)) return out;
    std::array<int, 256> seen{};
    for (int n = 0; n < count; ++n) {
        const int k = seen[units[n]]++;
        if (level == mp_rules::kEnemyCoop && (k & 1)) continue;  // 1.5x, rounded up per type
        out.push_back(units[n]);
    }
    return out;
}

// The mission script's harvester replacement rule for `side` (see coopHarvesterReplacement): an event
// `Reinforcement(harvesters only) side=<side>` with a [not Unit Exists(harvester, side)] condition; its Timer
// period (500 when it has none). 0 = the script has no such event.
std::uint32_t World::scriptedHarvesterPeriod(int side) const {
    const int script = side & 7;
    const auto& T = rules_.templates->bin;
    auto isHarvType = [&](int type) {
        return type >= 0 && type < formats::kMaxUnitTypes && T.units[type].specialBehavior == behaviour::kHarvester;
    };
    // The rule found in the mission script: the Timer period of the replacement event (0 = none).
    struct Raw {
        int type, amount, side, numCond;
        const std::uint8_t* condIdx;
        const std::uint8_t* condNeg;
        const std::uint8_t* data;
    };
    struct RawCond { int side, type, arg2; std::uint32_t val2; };
    std::uint32_t period = 0;
    auto consider = [&](const Raw& e, auto&& condOf) {
        if (e.type != 0 || (e.side & 7) != script || e.amount < 1 || e.amount > 25) return;
        for (int n = 0; n < e.amount; ++n)
            if (!isHarvType(e.data[n])) return;
        bool noHarv = false;
        std::uint32_t per = 0;
        for (int k = 0; k < e.numCond && k < 12; ++k) {
            const RawCond c = condOf(e.condIdx[k]);
            if (c.type == 1 && (c.side & 7) == script && e.condNeg[k] && isHarvType(c.arg2)) noHarv = true;
            if (c.type == 3 && c.arg2 == 3 && c.val2 != 0 && per == 0) per = c.val2;
        }
        if (noHarv && period == 0) period = per != 0 ? per : 500;
    };
    if (ext_.active) {
        for (const auto& r : ext_.events) {
            const Raw e{r[13], r[14], r[15], r[12], &r[19], &r[33], &r[47]};
            consider(e, [&](int ci) {
                if (ci >= static_cast<int>(ext_.conditions.size())) return RawCond{-1, -1, 0, 0};
                const auto& c = ext_.conditions[static_cast<std::size_t>(ci)];
                return RawCond{c[24], c[25], c[27], static_cast<std::uint32_t>(c[0] | c[1] << 8 | c[2] << 16 | static_cast<std::uint32_t>(c[3]) << 24)};
            });
            if (period) break;
        }
    } else {
        for (const MisEvent& v : events_) {
            const Raw e{v.type, v.amount, v.side, v.numConditions, v.conditionIndex.data(), v.conditionNot.data(), v.data.data()};
            consider(e, [&](int ci) {
                if (ci >= static_cast<int>(conditions_.size())) return RawCond{-1, -1, 0, 0};
                const MisCondition& c = conditions_[static_cast<std::size_t>(ci)];
                return RawCond{c.side, c.type, c.arg2, c.val2};
            });
            if (period) break;
        }
    }
    return period;
}

// Co-op / multiplayer campaign: the free replacement harvester of every human side except the
// mission's own (docs/multiplayer.md "Harvester replacement"). In the original this is a
// mission-script rule, not an engine one (the only engine path is the refinery's free harvester,
// ModelAddBuilding 0x4563b0): an event `Reinforcement(harvester) side=<player>` with the conditions
// [not Base Destroyed(player)] [not Unit Exists(harvester, player)] [Timer % N] [Flag], e.g.
// _H5V1.MIS e3..e5, E4V1 "every500 had_harv" (extended: also needs a refinery). Its side is the
// player's, so the partner (own base) and the played ally never matched it. Here the same event
// found in the mission's script is mirrored for each such human side: every N ticks (the event's
// Timer), when the side owns a refinery and has no harvester and none on its way, a carryall
// brings one to the (first) refinery's dock, as for a new refinery.
void World::coopHarvesterReplacement() {
    if (!mp_.active || skirmish) return;
    const int script = scriptSide() & 7;
    const auto& T = rules_.templates->bin;
    const int harvGroup = static_cast<std::uint8_t>(T.groupIds[group_ids::kHarvester]);
    auto isHarvType = [&](int type) {
        return type >= 0 && type < formats::kMaxUnitTypes && T.units[type].specialBehavior == behaviour::kHarvester;
    };
    const std::uint32_t period = scriptedHarvesterPeriod(script);
    if (period == 0 || gameTicks_ == 0 || gameTicks_ % period != 0) return;
    for (int h = 0; h < kMaxSides; ++h) {
        if (h == script || !isHuman(h)) continue;
        Side& S = sides_[h];
        int refinery = -1;
        for (int i = S.firstBuilding; i != -1 && refinery < 0; i = S.nextObject(i))
            if (!isSite(S.buildings[i]) && buildingTemplate(S.buildings[i]).specialBehavior == building_behaviour::kRefinery) refinery = i;
        if (refinery < 0) continue;
        bool have = false;
        for (int i = S.firstUnit; i != -1 && !have; i = S.nextObject(i))
            have = unitTemplate(S.units[i]).specialBehavior == behaviour::kHarvester && S.units[i].state != UnitState::Dead;
        for (const Delivery& d : S.deliveries)
            if (d.active && d.type == 1)
                for (int k = 0; k < 40 && d.units[k] != 0xff; ++k)
                    if (d.units[k] != 0xfe && isHarvType(d.units[k])) have = true;
        if (have) continue;
        const Building& b = S.buildings[static_cast<std::size_t>(refinery)];
        // The dock in tiles, as ModelAddBuilding's (x + 2, y + 1); PosY includes the art height (it used to give a
        // tile 3 rows below the dock, where a building put up later could sit).
        queueDelivery(S, b.tileX + 2, b.tileY + 1, harvGroup, 1, 0);
    }
}

bool World::harvesterOnItsWay(const Side& S) const {
    const auto& T = rules_.templates->bin;
    auto isHarvType = [&](int type) {
        return type >= 0 && type < formats::kMaxUnitTypes && T.units[type].specialBehavior == behaviour::kHarvester;
    };
    for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
        if (unitTemplate(S.units[i]).specialBehavior == behaviour::kHarvester && S.units[i].state != UnitState::Dead) return true;
    for (const Delivery& d : S.deliveries)  // a carryall (a new refinery's, a scripted replacement) or a frigate
        if (d.active)
            for (int k = 0; k < 40 && d.units[k] != 0xff; ++k)
                if (d.units[k] != 0xfe && isHarvType(d.units[k])) return true;
    return false;
}

// "Free harvester when none left" (not original; Module and TAK02, Discord #suggestions 2026-12-09). Side s is
// looked at on the ticks where (gameTicks & 7) == s: it needs one while it owns a standing refinery and has no
// harvester alive and none in an active delivery. The first such look starts its wait (freeHarvesterSince_); a look
// kFreeHarvesterDelay ticks later that still finds it in need sends the carryall with one harvester to the first
// refinery's dock, as ModelAddBuilding does for a new refinery (that delivery is then "on its way", so there is no
// second one). A side whose mission script replaces its harvester itself (scriptedHarvesterPeriod) is left to the
// script. Fixed order, no RNG.
void World::freeHarvesterCheck() {
    if (!freeHarvester_) return;
    const int s = static_cast<int>(gameTicks_ & 7);
    Side& S = sides_[s];
    std::uint32_t& since = freeHarvesterSince_[static_cast<std::size_t>(s)];
    int refinery = -1;
    if (S.participates)
        for (int i = S.firstBuilding; i != -1 && refinery < 0; i = S.nextObject(i)) {
            const Building& b = S.buildings[static_cast<std::size_t>(i)];
            if (b.state != 17 && !isSite(b) && buildingTemplate(b).specialBehavior == building_behaviour::kRefinery) refinery = i;
        }
    if (refinery < 0 || harvesterOnItsWay(S) || (!skirmish && scriptedHarvesterPeriod(s) != 0)) {
        since = 0;
        return;
    }
    if (since == 0) {
        since = gameTicks_;
        return;
    }
    if (gameTicks_ - since < kFreeHarvesterDelay) return;
    since = 0;
    const Building& b = S.buildings[static_cast<std::size_t>(refinery)];
    queueDelivery(S, b.tileX + 2, b.tileY + 1, static_cast<std::uint8_t>(rules_.templates->bin.groupIds[group_ids::kHarvester]), 1, 0);
}

}  // namespace d2k::game
