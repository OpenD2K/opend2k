// Independent unit production. Selection is local UI state. Only the producer
// carried by an order, the shared primary, or an AI's idle choice affects play.
#include "game/world.hpp"

#include <algorithm>

namespace d2k::game {
namespace {
bool productionGroup(const formats::TemplatesBin& t, int group) {
    if (group < 0 || group == 255) return false;
    for (int i = group_ids::kBarracksQueue; i <= group_ids::kAtHiTechQueue; ++i)
        if (group == t.groupIds[i]) return true;
    return false;
}

auto linePosition(auto& lines, int factory) {
    return std::lower_bound(lines.begin(), lines.end(), factory,
                            [](const FactoryQueue& q, int index) { return q.factory < index; });
}
}  // namespace

void World::setFactoryQueues(bool on) {
    if (mp_.active) on = (mp_.rules & mp_rules::kFactoryQueues) != 0;
    if (on == factoryQueues_) return;
    // Chosen at game creation. A loaded game has its own saved rule.
    factoryQueues_ = on;
    for (auto& lines : factoryLines_) lines.clear();
}

bool World::productionBuilding(int side, int index) const {
    if (side < 0 || side >= kMaxSides || index < 0 || index >= sides_[side].poolSize()) return false;
    const auto& s = sides_[side];
    if (s.links[index].kind != SlotKind::Building) return false;
    const auto& b = s.buildings[index];
    if (!b.alive || b.state == 17 || (b.flags & (building_flags::kSelling | building_flags::kSold | building_flags::kBuildup | building_flags::kSite)))
        return false;
    return productionGroup(rules_.templates->bin, buildingTemplate(b).buildingGroup);
}

bool World::canProduceAt(int side, int type, int factory) const {
    const auto& t = rules_.templates->bin;
    if (type < 0 || type >= t.unitCount || !productionBuilding(side, factory)) return false;
    const auto& u = t.units[type];
    const auto& b = buildingTemplate(sides_[side].buildings[factory]);
    if (isPalacePower(u.specialBehavior) || !(b.ownerHouse & u.prereq1OwnerHouse)) return false;
    const auto hiTech = [&](int id) {
        return id >= 0 && id != 255 && (id == t.groupIds[group_ids::kHiTechQueue] || id == t.groupIds[group_ids::kAtHiTechQueue]);
    };
    return u.prereq1BuildingGroup == b.buildingGroup || (hiTech(u.prereq1BuildingGroup) && hiTech(b.buildingGroup));
}

bool World::separateUnit(int type) const {
    if (!factoryQueues_) return false;
    const auto& t = rules_.templates->bin;
    return type >= 0 && type < t.unitCount && !isPalacePower(t.units[type].specialBehavior) &&
           productionGroup(t, t.units[type].prereq1BuildingGroup);
}

const FactoryQueue* World::lineFor(int side, int factory) const {
    const auto& lines = factoryLines_[side & 7];
    const auto it = linePosition(lines, factory);
    return it != lines.end() && it->factory == factory ? &*it : nullptr;
}

int World::primaryProducer(int side, int type) const {
    if (side < 0 || side >= kMaxSides || type < 0 || type >= rules_.templates->bin.unitCount) return kNoIndex;
    int x, y, tx, ty;
    const auto* primary = findUnitExitBuilding(type, side, x, y, tx, ty, false);
    if (primary && canProduceAt(side, type, primary->index)) return primary->index;
    // A dying or selling primary can remain in the object list until its
    // animation ends. Do not lose new orders in that interval.
    const auto& s = sides_[side];
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i))
        if (canProduceAt(side, type, i)) return i;
    return kNoIndex;
}

int World::selectedProducer(int side, int type) const {
    if (!separateUnit(type) || side < 0 || side >= kMaxSides) return kNoIndex;
    const auto& s = sides_[side];
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i))
        if (s.buildings[i].selected && canProduceAt(side, type, i)) return i;
    return primaryProducer(side, type);
}

int World::idleProducer(int side, int type) const {
    auto free = [&](int i) {
        if (i == kNoIndex || !canProduceAt(side, type, i)) return false;
        const auto* q = lineFor(side, i);
        if (q && (q->head.type >= 0 || !q->runs.empty())) return false;
        int x, y, tx, ty;
        return findUnitExitBuilding(type, side, x, y, tx, ty, true, i) != nullptr;
    };
    const int primary = primaryProducer(side, type);
    if (free(primary)) return primary;
    const auto& s = sides_[side];
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i))
        if (i != primary && free(i)) return i;
    return kNoIndex;
}

// -1 rejects a stale or incompatible explicit target. Never fall through
// from a lost producer to another queue, including on a delayed cancel.
int World::producerForOrder(int side, int type, int factory) const {
    if (!separateUnit(type)) return factory == kNoIndex ? kNoIndex : -1;
    if (factory != kNoIndex) return canProduceAt(side, type, factory) ? factory : -1;
    const int id = primaryProducer(side, type);
    if (id == kNoIndex && unitOverride(side, type) != BuildOverride::Allowed) return -1;
    return id;
}

void World::processProductionOrder(const Order& o) {
    if (o.x < 0 || o.x >= formats::kMaxUnitTypes) return;
    if ((o.kind == Order::AutoInfinite || o.kind == Order::AutoRemove) && o.y != 0 && o.y != 1) return;
    FactoryQueue* line = nullptr;
    if (factoryQueues_) {
        const int id = producerForOrder(o.side, o.x, o.unitIndex);
        if (id < 0) return;
        if (id != kNoIndex) {
            const auto& icons = sides_[o.side].unitIcons;
            if (std::find(icons.begin(), icons.end(), o.x) == icons.end()) return;
            auto& lines = factoryLines_[o.side];
            auto it = linePosition(lines, id);
            if (it == lines.end() || it->factory != id) {
                if (o.kind == Order::UnitCancel || o.kind == Order::AutoRemove) return;
                it = lines.insert(it, FactoryQueue{id, {}, {}});
            }
            line = &*it;
        }
    }
    switch (o.kind) {
    case Order::UnitPick: unitPick(o.side, o.x, line); break;
    case Order::UnitCancel: unitCancel(o.side, o.x, line); break;
    case Order::AutoAdd: autoAdd(o.side, o.x, o.y, line); break;
    case Order::AutoInfinite: autoInfinite(o.side, o.x, line, o.y == 1); break;
    case Order::AutoRemove: autoRemove(o.side, o.x, line, o.y == 1); break;
    default: break;
    }
}

void World::dropFactory(int side, int factory) {
    if (!factoryQueues_) return;
    auto& lines = factoryLines_[side];
    const auto it = linePosition(lines, factory);
    if (it == lines.end() || it->factory != factory) return;
    // Pending runs have cost nothing. Return only credits actually paid.
    if (it->head.type >= 0) returnCredits(side, it->head.paid);
    lines.erase(it);
}

}  // namespace d2k::game
