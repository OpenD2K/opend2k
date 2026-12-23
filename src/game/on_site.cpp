// "Construction: On site" (not original; docs/on-site-construction.md; World::onSite): a building is placed first and then
// built on its place, over the whole building time. The owner (2026-12-22), after X3M ("place walls first, then see them
// being built"), TAK02 ("piece by piece"), TheVekToR and CTLN7 (wall lines), Nanakio and Module (no concrete), Discord.
//
// Each side has a list of sites in the order they were placed. The construction yard works on one at a time. That one is a
// Building in the pool with building_flags::kSite: it stands on its cells and can be shot at, but gives nothing. The others
// are only entries of the list: they occupy nothing and cost nothing until their turn comes.
#include "game/world.hpp"

#include <algorithm>
#include <cstdlib>

namespace d2k::game {

using namespace cell_flags;

namespace {
bool covers(const formats::BuildingTemplate& t, const World::Site& s, int x, int y) {
    const int c = x - s.x, r = y - s.y;
    return c >= 0 && c < 4 && r >= 0 && r < 4 && ((t.tilesOccupiedAll >> (r * 4 + c)) & 1);
}
}  // namespace

bool World::setOnSiteRule(bool on) {
    if (on == onSite_) return false;
    onSite_ = on;
    if (!on)
        for (auto& list : sites_) list.clear();
    return true;
}

void World::setOnSite(bool on) {
    if (mp_.active || !setOnSiteRule(on)) return;  // (multiplayer: the lobby's rule, setMpRules)
    for (int s = 0; s < kMaxSides; ++s) updateIcons(s);  // concrete leaves / returns to the build lists
}

bool World::isWallType(int type) const {
    if (type < 0 || type >= formats::kMaxBuildingTypes) return false;
    const auto& t = rules_.templates->bin.buildings[type];
    return t.specialBehavior == building_behaviour::kWall && (t.tilesOccupiedAll & 0xFFFF) == 1;
}

bool World::siteListed(int side, int type) const {
    const auto& icons = sides_[static_cast<std::size_t>(side & 7)].buildingIcons;
    return type >= 0 && type < formats::kMaxBuildingTypes && std::find(icons.begin(), icons.end(), type) != icons.end() &&
           rules_.templates->bin.buildings[type].specialBehavior != building_behaviour::kConcrete;
}

int World::siteAt(int side, int x, int y) const {
    const auto& list = sites(side);
    for (std::size_t i = 0; i < list.size(); ++i)
        if (covers(rules_.templates->bin.buildings[list[i].type], list[i], x, y)) return static_cast<int>(i);
    return -1;
}

int World::siteCount(int side, int type) const {
    const auto& list = sites(side);
    return static_cast<int>(std::count_if(list.begin(), list.end(), [type](const Site& s) { return s.type == type; }));
}

const World::Site* World::siteOf(const Building& b) const {
    if (!isSite(b)) return nullptr;
    for (const Site& s : sites(b.side))
        if (s.building == b.index) return &s;
    return nullptr;
}

World::SiteState World::siteState(int side, int index) const {
    const auto& list = sites(side);
    if (index < 0 || index >= static_cast<int>(list.size())) return SiteState::Waiting;
    const Site& l = list[static_cast<std::size_t>(index)];
    const Side& s = sides_[static_cast<std::size_t>(side & 7)];
    if (s.buildingIcons.empty() || !buildIncrement(side, l.type, true)) return SiteState::NoYard;
    if (l.building == kNoIndex) return l.waited && s.canAllocate(unlimitedObjects_) ? SiteState::Blocked : SiteState::Waiting;
    // The step is 0 in a tick without the money. (Before the first step nothing is known yet.)
    if (l.slot.progress && !siteStep(s.buildings[static_cast<std::size_t>(l.building)])) return SiteState::NoMoney;
    return SiteState::Building;
}

// A wall may also stand next to an own wall that is still to be built, so that a line reaches further than two cells and a
// second line can start at the end of the first. `before`: only the sites that come earlier in the list.
bool World::wallSiteNear(int side, int x, int y, int before) const {
    const auto& list = sites(side);
    const int n = before < 0 ? static_cast<int>(list.size()) : before;
    for (int i = 0; i < n; ++i) {
        const Site& s = list[static_cast<std::size_t>(i)];
        if (isWallType(s.type) && std::abs(s.x - x) <= 2 && std::abs(s.y - y) <= 2) return true;
    }
    return false;
}

std::vector<std::pair<int, int>> World::wallCells(int side, int type, int x0, int y0, int x1, int y1) const {
    std::vector<std::pair<int, int>> out;
    if (!onSite_ || side < 0 || side >= kMaxSides || !isWallType(type) || !inBounds(x0, y0)) return out;
    x1 = std::clamp(x1, 0, width_ - 1);
    y1 = std::clamp(y1, 0, height_ - 1);
    // The longer axis wins: always a straight line.
    if (std::abs(x1 - x0) >= std::abs(y1 - y0)) y1 = y0;
    else x1 = x0;
    const int dx = (x1 > x0) - (x1 < x0), dy = (y1 > y0) - (y1 < y0);
    const std::size_t room = kMaxSites - std::min(sites(side).size(), kMaxSites);
    for (int x = x0, y = y0;; x += dx, y += dy) {
        if (out.size() >= room) break;
        // (near the base, near a wall to be built, or near the last marked cell of this line)
        if (y < 1 && !buildTopRow_) {  // (the check below moves a cursor in row 0 to row 1)
            if (x == x1 && y == y1) break;
            continue;
        }
        const bool chained = !out.empty() && std::abs(out.back().first - x) <= 2 && std::abs(out.back().second - y) <= 2;
        if (placementCheck(side, type, x, y, nullptr, Placement::Mark, chained)) out.emplace_back(x, y);
        if (x == x1 && y == y1) break;
    }
    return out;
}

// ---------------------------------------------------------------------------------------
// Orders

bool World::orderPlaceWalls(int side, int type, int x0, int y0, int x1, int y1) {
    if (side < 0 || side >= kMaxSides || !siteListed(side, type) || wallCells(side, type, x0, y0, x1, y1).empty()) return false;
    x1 = std::clamp(x1, 0, width_ - 1);
    y1 = std::clamp(y1, 0, height_ - 1);
    Order o{Order::PlaceWalls, side, kNoIndex, x0, y0, 0, type};
    o.payload = {std::uint8_t(x1), std::uint8_t(x1 >> 8), std::uint8_t(y1), std::uint8_t(y1 >> 8)};
    orders_.push_back(std::move(o));
    return true;
}

bool World::orderCancelSite(int side, int x, int y) {
    if (side < 0 || side >= kMaxSides || siteAt(side, x, y) < 0) return false;
    orders_.push_back({Order::CancelSite, side, kNoIndex, x, y});
    return true;
}

bool World::orderCancelSiteType(int side, int type) {
    if (side < 0 || side >= kMaxSides || siteCount(side, type) == 0) return false;
    orders_.push_back({Order::CancelSite, side, kNoIndex, -1, type});
    return true;
}

// The order runs on every peer some ticks after the click: everything is looked at again here.
void World::placeSite(int side, int type, int x, int y) {
    auto& list = sites_[static_cast<std::size_t>(side & 7)];
    if (!siteListed(side, type) || !inBounds(x, y) || list.size() >= kMaxSites) return;
    if (y < 1 && !buildTopRow_) y = 1;  // (as the placement cursor)
    // (The computer players have their own rule for the place, canAIPlaceBuilding.)
    if (isHuman(side) ? !canPlaceBuilding(side, type, x, y) : !footprintFree(type, x, y)) return;
    list.push_back({type, x, y});
    siteSpeech(side);
}

void World::placeWalls(const Order& o) {
    if (o.payload.size() != 4 || !isWallType(o.targetIndex) || !siteListed(o.side, o.targetIndex)) return;
    const auto& p = o.payload;
    const auto cells = wallCells(o.side, o.targetIndex, o.x, o.y, p[0] | (p[1] << 8), p[2] | (p[3] << 8));
    if (cells.empty()) return;
    auto& list = sites_[static_cast<std::size_t>(o.side & 7)];
    std::int32_t line = 1;
    for (const Site& s : list) line = std::max(line, s.line + 1);
    for (const auto& [x, y] : cells) {
        list.push_back({o.targetIndex, x, y});
        list.back().line = line;
    }
    siteSpeech(o.side);
}

void World::siteSpeech(int side) {
    if (credits(side) == 0) mentat(side, "LOWMONEY", true);
    else mentat(side, "BUILDING", false);
}

// x, y: a cell of the site; x < 0: the last one placed of building type y. The rest of a dragged wall goes with it.
void World::cancelSite(int side, int x, int y) {
    const auto& list = sites(side);
    int i = -1;
    if (x >= 0) i = siteAt(side, x, y);
    else
        for (int k = 0; k < static_cast<int>(list.size()); ++k)
            if (list[static_cast<std::size_t>(k)].type == y) i = k;
    if (i >= 0) cancelSiteIndex(side, i);
}

void World::cancelSiteIndex(int side, int i) {
    auto& list = sites_[static_cast<std::size_t>(side & 7)];
    const std::int32_t line = list[static_cast<std::size_t>(i)].line;
    for (int k = static_cast<int>(list.size()) - 1; k >= 0; --k) {
        const Site s = list[static_cast<std::size_t>(k)];
        if (k != i && (line == 0 || s.line != line)) continue;
        list.erase(list.begin() + k);
        dropSite(side, s);
    }
    mentat(side, "CANCELLED", false);
}

// What was paid comes back and the foundation goes without an explosion (as the old record of a captured building).
void World::dropSite(int side, const Site& s) {
    returnCredits(side, s.slot.paid);
    if (s.building == kNoIndex) return;
    Building& b = sides_[static_cast<std::size_t>(side & 7)].buildings[static_cast<std::size_t>(s.building)];
    removeBuildingFromMap(b);
    b.selected = false;
    b.state = 17;
    b.deadTimer = 1;
    b.flags |= building_flags::kDontRemoveTiles | building_flags::kNoSurvivors | 0x100000;
}

// ---------------------------------------------------------------------------------------
// Tick

World::SiteGround World::siteGround(int side, int index) const {
    const Site& s = sites(side)[static_cast<std::size_t>(index)];
    const auto& t = rules_.templates->bin.buildings[s.type];
    for (int i = 0; i < 16; ++i) {
        if (!((t.tilesOccupiedAll >> i) & 1)) continue;
        const int cx = s.x + i % 4, cy = s.y + i / 4;
        if (!inBounds(cx, cy) || (cy < 1 && !buildTopRow_) || !(cell(cx, cy).flags & kBuildOn) || (cell(cx, cy).flags & kBuilding)) return SiteGround::Never;
    }
    const bool human = isHuman(side);
    if (human && !placementCheck(side, s.type, s.x, s.y, nullptr, Placement::Reach, false))
        return isWallType(s.type) && wallSiteNear(side, s.x, s.y, index) ? SiteGround::Later : SiteGround::Never;
    const bool ok = human ? placementCheck(side, s.type, s.x, s.y, nullptr, Placement::Build, false) : footprintFree(s.type, s.x, s.y);
    return ok ? SiteGround::Free : SiteGround::Busy;
}

// A yard that can lay a foundation. A destroyed or sold one stays in the building list, and its icons with it, for the
// length of its animation: nothing new is started by it, or the foundation would outlive the base.
bool World::yardStands(int side) const {
    const Side& s = sides_[static_cast<std::size_t>(side & 7)];
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i)) {
        const Building& b = s.buildings[static_cast<std::size_t>(i)];
        if (buildingTemplate(b).specialBehavior == building_behaviour::kConstructionYard && b.state != 17 &&
            !(b.flags & (building_flags::kSelling | building_flags::kSold | building_flags::kSite)))
            return true;
    }
    return false;
}

void World::dropWaitingSites(int side) {
    std::erase_if(sites_[static_cast<std::size_t>(side & 7)], [](const Site& l) { return l.building == kNoIndex; });  // (unpaid)
}

// Once per tick with the production. Sets the foundation of the next site when the yard is free, then works on it.
void World::updateSites(int side) {
    Side& s = sides_[static_cast<std::size_t>(side)];
    auto& list = sites_[static_cast<std::size_t>(side)];
    auto active = std::find_if(list.begin(), list.end(), [](const Site& l) { return l.building != kNoIndex; });
    if (active != list.end()) {
        const Building& b = s.buildings[static_cast<std::size_t>(active->building)];
        if (s.links[static_cast<std::size_t>(active->building)].kind != SlotKind::Building || !isSite(b) || b.state == 17) {
            list.erase(active);  // destroyed: what was paid is lost
            return;
        }
    } else {
        if (s.buildingIcons.empty()) return;  // no yard
        const bool yard = yardStands(side);
        if (!yard && std::none_of(list.begin(), list.end(), [&](const Site& l) { return buildingOverride(side, l.type) == BuildOverride::Allowed; }))
            return;
        std::size_t i = 0;
        while (i < list.size()) {
            Site& l = list[i];
            const SiteGround ground = siteGround(side, static_cast<int>(i));
            if (ground == SiteGround::Never) {
                list.erase(list.begin() + static_cast<std::ptrdiff_t>(i));
                mentat(side, "CANTBUILD", true);
                continue;
            }
            if (ground == SiteGround::Free && siteListed(side, l.type)) break;
            if (ground == SiteGround::Busy && siteListed(side, l.type)) {
                // "Building placement: Push infantry": own soldiers walk off when the turn comes.
                std::vector<PushMove> moves;
                if (l.waited % kPushRecheckTicks == 0 && pushPlan(side, l.type, l.x, l.y, &moves))
                    for (const PushMove& m : moves) {
                        const UnitState st = s.units[static_cast<std::size_t>(m.unit)].state;
                        if (st == UnitState::Idle || st == UnitState::Guarding) processOrder({Order::Move, side, m.unit, m.x, m.y});
                    }
                if (++l.waited < kSiteWaitTicks) return;  // it gets a moment, then the next one is built first
            }
            ++i;
        }
        if (i >= list.size()) return;
        Site& l = list[i];
        if (!yard && buildingOverride(side, l.type) != BuildOverride::Allowed) return;
        if (!s.canAllocate(unlimitedObjects_)) {  // the object limit: said once, tried again every tick
            if (l.waited == 0 && isHuman(side)) messages_.push_back({kTextReachedUnitLimit, gameTicks_});
            l.waited = std::max<std::uint32_t>(l.waited, 1);
            return;
        }
        const int idx = addBuilding(side, l.type, l.x, l.y, false, true, false, true);
        if (idx < 0) return;
        l.building = idx;
        l.waited = 0;
        playNamedFor(side, "S_BUILDUP", 0, l.x, l.y);
        active = list.begin() + static_cast<std::ptrdiff_t>(i);
    }

    Building& b = s.buildings[static_cast<std::size_t>(active->building)];
    ProductionSlot& q = active->slot;
    const std::uint32_t before = q.progress;
    const std::uint32_t step = std::min<std::uint32_t>(buildIncrement(side, active->type, true), kBuildDone);
    const bool worked = step && productionStep(side, q, step, static_cast<std::int32_t>(buildingCost(active->type, 0, side)), false);
    if (worked) {
        const auto hp = static_cast<std::int32_t>(buildingTemplate(b).hitPoints);
        const std::uint32_t now = std::min<std::uint32_t>(q.progress, kBuildDone);
        b.health = std::min(b.health + wholeHealth(hp, now) - wholeHealth(hp, before), wholeHealth(hp, now));
        if (now >= static_cast<std::uint32_t>(kBuildDone)) {
            const Site done = *active;
            list.erase(active);
            finishSite(side, b);
            // A dragged wall reports once, with its last segment.
            if (done.line == 0 || std::none_of(list.begin(), list.end(), [&](const Site& l) { return l.line == done.line; }))
                mentat(side, "BUILDREADY", true);
            return;
        }
    }
    b.buildupTick = std::min<std::uint32_t>(q.progress, kBuildDone) | (worked ? step << 16 : 0);
}

// The part of ModelAddBuilding 0x4563b0 that a site leaves out: the building counts and works from now on.
void World::finishSite(int side, Building& b) {
    Side& s = sides_[static_cast<std::size_t>(side)];
    const auto& t = buildingTemplate(b);
    b.flags = (b.flags & ~building_flags::kSite) | (t.flags & building_flags::kCapturable);
    b.buildupTick = gameTicks_;
    ++s.buildingsBuilt;
    ++s.buildingsBuiltPerType[static_cast<std::size_t>(b.type)];
    ++s.buildingsExistPerGroup[t.buildingGroup];
    updateIcons(side);
    assignPrimary(s, b);
    if (t.specialBehavior == building_behaviour::kRefinery)
        queueDelivery(s, b.tileX + 2, b.tileY + 1, static_cast<std::uint8_t>(rules_.templates->bin.groupIds[group_ids::kHarvester]), 1, 4);
    battleEvents_[side].placed(t.specialBehavior == building_behaviour::kWall);
}

// The first look of a new site: ModelAddBuilding calls this instead of the counting part.
void World::beginSite(Building& b) {
    b.flags = (b.flags & ~(building_flags::kCapturable | building_flags::kBuildup)) | building_flags::kSite;
    b.health = wholeHealth(static_cast<std::int32_t>(buildingTemplate(b).hitPoints), 0);
    b.buildupCounter = 0;
    b.buildupTick = 0;
}

}  // namespace d2k::game
