// Optional requests to Modern skirmish allies. Only the request crosses
// the network. The computer chooses the gift, squad and production line
// on the simulation tick, with the same checks as a local match.
#include "game/world.hpp"

#include <algorithm>
#include <cstdlib>

namespace d2k::game {
namespace {
constexpr int kGift = 500, kCreditReserve = 2000, kUnitReserve = 4;
bool supportUnit(const World& world, const Unit& u) {
    if (!u.alive || u.health <= 0 || u.state == UnitState::Dead ||
        (u.flags & (unit_flags::kExcluded | unit_flags::kDeviated | unit_flags::kFlying)))
        return false;
    const auto& t = world.unitTemplate(u);
    return t.primaryWeapon >= 0 && t.specialBehavior != behaviour::kMcv && t.specialBehavior != behaviour::kHarvester &&
           t.specialBehavior != behaviour::kSandworm && t.specialBehavior != behaviour::kEngineer &&
           t.specialBehavior != behaviour::kSaboteur && t.specialBehavior != behaviour::kThumper &&
           t.specialBehavior != behaviour::kFremen;
}
} // namespace

bool World::canAskAlly(int side, int ally) const {
    if (!skirmish || !modernAi_ || side < 0 || side >= kMaxSides || ally < 0 || ally >= kMaxSides || side == ally) return false;
    if (!isHuman(side) || isHuman(ally) || !ai_[ally].enabled() || ai_[ally].b(0x1e) || !sides_[ally].participates ||
        !sides_[side].participates)
        return false;
    if (diplomacy(side, ally) != 0 || diplomacy(ally, side) != 0) return false;
    if (mp_.active && (mp_.outcome[side] || mp_.outcome[ally])) return false;
    return sides_[ally].firstBuilding >= 0 || sides_[ally].firstUnit >= 0;
}

// Follow a particular unit, even if another moves closer. If it dies,
// pick a replacement from the local group. No dependency on selection,
// camera position or bornTick (not persisted in single-player saves).
int World::allyLeader(int side, AllyCommand task, int x, int y, int current) const {
    if (side < 0 || side >= kMaxSides) return kNoIndex;
    const Side& me = sides_[side];
    int nearest = kNoIndex, distance = current == kNoIndex ? 0x7fffffff : 9;
    for (int i = me.firstUnit; i >= 0; i = me.nextObject(i)) {
        const Unit& u = me.units[i];
        if (!u.alive || u.health <= 0 || u.state == UnitState::Dead || !inBounds(u.blockFromX, u.blockFromY)) continue;
        if (task == AllyCommand::Escort) {
            if (unitTemplate(u).specialBehavior != behaviour::kHarvester || (u.flags & unit_flags::kDeviated)) continue;
        } else if (!supportUnit(*this, u))
            continue;
        if (i == current) return i;
        const int d = std::max(std::abs(x - int(u.blockFromX)), std::abs(y - int(u.blockFromY)));
        if (d < distance) {
            nearest = i;
            distance = d;
        }
    }
    return nearest;
}

// Do not drain a base, send repair patients or break a defence formation.
// Prefer a vehicle over a single soldier sharing a tile with other infantry.
std::vector<int> World::spareAllyUnits(int ally) const {
    const auto& bot = sides_[ally];
    const auto& army = modernArmies_[ally];
    std::vector<int> vehicles, infantry;
    int count = 0;
    for (int i = bot.firstUnit; i >= 0; i = bot.nextObject(i)) {
        const auto& u = bot.units[i];
        if (!supportUnit(*this, u) || !unitTransferable(ally, i)) continue;
        ++count;
        if (u.state != UnitState::Guarding && u.state != UnitState::Idle) continue;
        if (int(u.groupId) == allyPlans_[ally].group || int(u.groupId) == army.raidGroup) continue;
        if (int(u.groupId) != army.group && u.groupId != ai_[ally].b(AiState::kNewUnitsGroup)) continue;
        (unitTemplate(u).isInfantry ? infantry : vehicles).push_back(i);
    }
    const int spare = std::clamp(count - kUnitReserve, 0, 2);
    for (int i : infantry)
        if (int(vehicles.size()) < spare) vehicles.push_back(i);
    if (int(vehicles.size()) > spare) vehicles.resize(spare);
    return vehicles;
}

AllyReply World::allyReply(int side, int ally, AllyCommand task) const {
    using C = AllyCommand;
    using R = AllyReply;
    if (!canAskAlly(side, ally) || task <= C::None || task > C::Cancel) return R::Unavailable;
    const AllyPlan& p = allyPlans_[ally];
    if (task == C::Units || task == C::Credits) {
        const int allowed = task == C::Units ? mp_rules::kTransfersUnits : mp_rules::kTransfersAll;
        if (!mp_.active || mp_rules::transfersOf(mp_.rules) < allowed) return R::TransfersOff;
        if (p.aidSent && gameTicks_ - p.lastAid < AllyPlan::kAid) return R::CoolingDown;
        if (task == C::Credits && transferableCredits(ally) < kGift + kCreditReserve) return R::LowFunds;
        if (task == C::Units && spareAllyUnits(ally).empty()) return R::LowForces;
    } else if (task == C::Tanks || task == C::AntiAir) {
        if (p.trainFor != side && canAskAlly(p.trainFor, ally) && gameTicks_ - p.trainSince < AllyPlan::kTraining) return R::Busy;
    } else if (task != C::Cancel) {
        if (p.task != C::None && p.by != side && canAskAlly(p.by, ally) && gameTicks_ - p.since < AllyPlan::kDuty) return R::Busy;
        if ((task == C::Escort || task == C::Follow) && allyLeader(side, task, 0, 0, kNoIndex) == kNoIndex)
            return task == C::Escort ? R::NoHarvester : R::NoEscort;
    }
    return R::Ok;
}

bool World::orderAlly(int side, int ally, AllyCommand task, int x, int y) {
    if (!inBounds(x, y) || allyReply(side, ally, task) != AllyReply::Ok) return false;
    orders_.push_back({Order::AskAlly, side, kNoIndex, x, y, ally, int(task)});
    return true;
}

void World::processAllyOrder(const Order& o) {
    const int side = o.side, ally = o.targetSide;
    using C = AllyCommand;
    const auto task = C(o.targetIndex);
    if (!o.payload.empty() || o.unitIndex != kNoIndex || !inBounds(o.x, o.y) || allyReply(side, ally, task) != AllyReply::Ok)
        return;
    auto& p = allyPlans_[ally];
    switch (task) {
    case C::Cancel:
        if (p.trainFor == side) p.stopTraining();
        if (p.by == side) {
            // Free the slot now, even when the controller's next refresh
            // is several ticks away. A new task can reuse the squad.
            p.task = C::None;
            p.recalled = false;
        }
        break;
    case C::Credits:
    case C::Units: {
        const auto before = transfers_.size();
        if (task == C::Credits) {
            sendCredits({Order::SendCredits, ally, kNoIndex, kGift, 0, side});
        } else {
            Order gift{Order::GiveUnits, ally, kNoIndex, 0, 0, side};
            for (int i : spareAllyUnits(ally)) {
                gift.payload.push_back(std::uint8_t(i));
                gift.payload.push_back(std::uint8_t(i >> 8));
            }
            giveUnits(gift);
        }
        if (before != transfers_.size()) {
            p.aidSent = true;
            p.lastAid = gameTicks_;
        }
        break;
    }
    case C::Tanks:
    case C::AntiAir:
        p.training = task;
        p.trainFor = side;
        p.remaining = 3;
        p.trainSince = gameTicks_;
        break;
    default:
        p.task = task;
        p.recalled = false;
        p.by = side;
        p.x = o.x;
        p.y = o.y;
        p.leader = task == C::Escort || task == C::Follow ? allyLeader(side, task, o.x, o.y, kNoIndex) : kNoIndex;
        p.since = gameTicks_;
        break;
    }
}
} // namespace d2k::game
