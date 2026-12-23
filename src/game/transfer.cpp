// Transfers to allies (NOT ORIGINAL; strategyfun and MrChaser, YouTube co-op stream; the owner; docs/multiplayer.md
// "Transfers to allies"). A player gives selected ground units or credits to an allied human player: co-op "Own base"
// and "Play the ally", and team games with allied human sides. Lobby rule mp_rules::transfersOf (Off / Units /
// Units + credits). Everything goes through queued orders (GiveUnits / SendCredits) that every peer runs in the same
// tick, so the result is deterministic, saved with the order queue and hashed like any other model state.
//
// A unit changes owner the way ChangeUnitOwner 0x46d2e0 (deviator, engineer capture) does it: a new unit of the same
// type is allocated in the receiver's pool, the old record is copied over (health, spice load, position, cells), the
// copy forgets selection, attacker, enemy and group, and the old record dies without releasing its cells (flags
// 0x600000). Unlike ChangeUnitOwner, soldiers change sides too (the original kills them): every soldier of the
// sender in the soldier's cells must be in the same order, since a cell holds one side's infantry (the owner bits of
// the cell are relabelled). The cells are never released and re-marked through ModelAddUnit, so nothing can fail
// half way: a full pool refuses before anything changed.

#include "game/world.hpp"

#include <algorithm>

namespace d2k::game {

using namespace cell_flags;
using namespace unit_flags;

namespace {

bool flyingOrSpecial(int beh) {
    return beh == behaviour::kCarryall || beh == behaviour::kFrigate || beh == behaviour::kOrnithopter ||
           beh == behaviour::kDeathHand || beh == behaviour::kSandworm || beh == behaviour::kBird;
}

// A transfer cannot eliminate its sender in a team game. Use the same
// ground-unit and non-wall rules as evaluateExists, excluding dead records
// still linked until the end of the tick (including earlier gifts).
bool canSpare(const World& world, int side, const std::vector<int>& giving) {
    if (!world.skirmish) return true;
    const auto& s = world.sides()[side];
    for (int i = s.firstBuilding; i >= 0; i = s.nextObject(i)) {
        const auto& b = s.buildings[static_cast<std::size_t>(i)];
        if (b.alive && b.health > 0 && b.state != 17 &&
            !(b.flags & (building_flags::kSelling | building_flags::kSold | building_flags::kSite)) &&
            world.buildingTemplate(b).specialBehavior != building_behaviour::kWall) return true;
    }
    for (int i = s.firstUnit; i >= 0; i = s.nextObject(i)) {
        const auto& u = s.units[static_cast<std::size_t>(i)];
        if (!u.alive || u.health <= 0 || u.state == UnitState::Dead || (u.flags & kGone)) continue;
        if (world.countsAsLastUnit(side, u, true) &&
            std::find(giving.begin(), giving.end(), i) == giving.end()) return true;
    }
    return false;
}

}  // namespace

bool World::transferTargetOk(int side, int toSide) const {
    if (!mp_.active || side < 0 || side >= kMaxSides || toSide < 0 || toSide >= kMaxSides || side == toSide) return false;
    if (!isHuman(side) || !isHuman(toSide)) return false;  // never to a computer side
    if (!sides_[toSide].participates || !sides_[side].participates) return false;
    if (diplomacy(side, toSide) != 0 || diplomacy(toSide, side) != 0) return false;  // allies both ways only
    return mp_.outcome[toSide] == 0 && mp_.outcome[side] == 0;  // both still in the game
}

bool World::unitTransferable(int side, int index) const {
    if (side < 0 || side >= kMaxSides) return false;
    const Unit* u = const_cast<World*>(this)->unit(side, index);
    if (!u || !u->alive || u->state == UnitState::Dead) return false;
    if (u->flags & (kExcluded | kDeviated | kNotDrawn)) return false;  // carried, flying, gone; a deviated enemy unit
    const auto beh = unitTemplate(*u).specialBehavior;
    // Some co-op missions deliberately give a side no way to build a base.
    if (flyingOrSpecial(beh) || (beh == behaviour::kMcv && !skirmish)) return false;
    switch (u->state) {
    case UnitState::EnteringRefinery:
    case UnitState::UnloadingSpice:
    case UnitState::LeavingRefinery:
    case UnitState::AwaitingAirlift:
    case UnitState::Airlifted:
    case UnitState::FlyingDown:
    case UnitState::FlyingUp:
    case UnitState::Infiltrating:
    case UnitState::Repairing:
    case UnitState::LeavingRepairPad:
    case UnitState::Deploying:
    case UnitState::Selfdestruct:
    case UnitState::Thumpering:
    case UnitState::LeavingBuilding: return false;
    default: break;
    }
    if (!inBounds(u->blockFromX, u->blockFromY)) return false;
    return !unitTileOccupiedByBuilding(*u);
}

int World::transferableCredits(int side) const {
    if (side < 0 || side >= kMaxSides) return 0;
    const Side& F = sides_[side];
    const std::int64_t v = std::max<std::int64_t>(0, static_cast<std::int64_t>(F.cash) + F.cashDrip) +
                           std::max<std::int64_t>(0, static_cast<std::int64_t>(F.spice) + F.spiceDrip);
    return static_cast<int>(std::min<std::int64_t>(v, 0x7fffffff));
}

int World::orderGiveUnits(int side, int toSide, const std::vector<int>& units) {
    if (!canGiveUnits(side, toSide)) return 0;
    Order o{Order::GiveUnits, side, kNoIndex, 0, 0};
    o.targetSide = toSide;
    std::vector<int> giving;
    for (int i : units) {
        if (giving.size() == 255) break;
        if (!unitTransferable(side, i) || std::find(giving.begin(), giving.end(), i) != giving.end()) continue;
        giving.push_back(i);
        o.payload.push_back(static_cast<std::uint8_t>(i & 0xff));
        o.payload.push_back(static_cast<std::uint8_t>((i >> 8) & 0xff));
    }
    if (giving.empty() || !canSpare(*this, side, giving)) return 0;
    orders_.push_back(std::move(o));
    return static_cast<int>(giving.size());
}

bool World::orderSendCredits(int side, int toSide, int amount) {
    if (amount <= 0 || !canSendCredits(side, toSide)) return false;
    Order o{Order::SendCredits, side, kNoIndex, amount, 0};
    o.targetSide = toSide;
    orders_.push_back(std::move(o));
    return true;
}

// The ownership change of one unit (eligibility checked by the caller). Returns the new record, or null when the
// receiver's pool is full (then nothing changed).
Unit* World::transferUnit(int fromSide, int toSide, int index) {
    Side& F = sides_[fromSide & 7];
    Unit& u = F.units[static_cast<std::size_t>(index)];
    const int fx = coords().t8(u.blockFromX), fy = coords().t8(u.blockFromY);
    const std::uint32_t saved = cell(fx, fy).flags;
    // A unit of that type for the receiver (its occupancy marking is undone below: the cells keep the old marks).
    const int ni = addUnit(toSide & 7, u.type, fx, fy, fx, fy);
    cell(fx, fy).flags = saved;
    if (ni < 0) return nullptr;
    Side& T = sides_[toSide & 7];
    --T.unitsBuilt;  // (a gift is not "built": ModelAddUnit counted it)
    --T.unitsBuiltPerType[u.type];
    if (!attackMoves_.empty()) cancelAttackMove(fromSide, index);
    if (!orderQueue_.empty()) cancelQueuedOrders(fromSide, index);  // (order_queue.cpp: the list stays with the giver)
    std::erase_if(formationBatch_, [&](const FormationEntry& e) { return e.side == fromSide && e.index == index; });
    Unit& n = T.units[static_cast<std::size_t>(ni)];
    const bool alive = n.alive;
    const int nidx = n.index, nside = n.side;
    const std::uint32_t nborn = n.bornTick;
    n = u;
    n.alive = alive;
    n.index = nidx;
    n.side = nside;
    n.bornTick = nborn;
    n.selected = false;
    n.attackerSide = 0xff;
    n.attackerIndex = kNoIndex;
    n.lastAttacked = 0xff;
    n.enemySide = 0xff;
    n.enemyIndex = kNoIndex;
    n.groupId = 0xff;
    n.repairPadIndex = kNoIndex;
    if (unitTemplate(n).specialBehavior == behaviour::kHarvester) n.refineryIndex = getRefineryIndex(toSide & 7);
    n.oldState = UnitState::Idle;
    n.targetX = n.blockToX;
    n.targetY = n.blockToY;
    unitAdjustState(n, UnitState::Moving);  // (as ChangeUnitOwner without keepState: finish the step, then idle)
    // The cells now belong to the receiver.
    const bool inf = unitTemplate(n).isInfantry;
    auto relabel = [&](int x, int y) {
        if (!inBounds(x, y)) return;
        std::uint32_t& c = cell(x, y).flags;
        const std::uint32_t s = static_cast<std::uint32_t>(toSide & 7);
        if (inf) {
            c = (c & ~kInfantryOwnerMask) | (s << kInfantryOwnerShift);
            if (!(c & kVehicle)) c = (c & ~kOwnerMask) | s;
        } else {
            c = (c & ~kOwnerMask) | s;
        }
    };
    relabel(n.blockFromX, n.blockFromY);
    if (n.flags & kBlockToMarked) relabel(n.blockToX, n.blockToY);
    n.flags |= kChangedOwner;
    u.flags |= 0x600000;  // not drawn, gone: its death releases no cell
    unitAdjustState(u, UnitState::Dead);
    return &n;
}

void World::processGiveUnits(const Order& o) {
    if (!canGiveUnits(o.side, o.targetSide)) return;
    giveUnits(o);
}

// Both human gifts and an AI's own limited response use the same occupancy,
// last-unit and unit pool checks. The caller has already checked permission.
void World::giveUnits(const Order& o) {
    const Side& F = sides_[o.side];
    std::vector<int> set;
    for (std::size_t k = 0; k + 1 < o.payload.size(); k += 2) {
        const int i = o.payload[k] | (o.payload[k + 1] << 8);
        if (unitTransferable(o.side, i) && std::find(set.begin(), set.end(), i) == set.end()) set.push_back(i);
    }
    // Soldiers: every other soldier of the sender with a mark in one of its cells must change sides with it; drop
    // the ones that would share a cell with a soldier who stays, until nothing changes.
    auto cellsOf = [](const Unit& u, int out[4]) {
        out[0] = u.blockFromX, out[1] = u.blockFromY;
        if (u.flags & kBlockToMarked) out[2] = u.blockToX, out[3] = u.blockToY;
        else out[2] = out[0], out[3] = out[1];
    };
    for (bool changed = true; changed;) {
        changed = false;
        for (std::size_t k = 0; k < set.size(); ++k) {
            const Unit& u = F.units[static_cast<std::size_t>(set[k])];
            if (!unitTemplate(u).isInfantry) continue;
            int mine[4];
            cellsOf(u, mine);
            bool blocked = false;
            for (int i = F.firstUnit; i != -1 && !blocked; i = F.nextObject(i)) {
                const Unit& v = F.units[static_cast<std::size_t>(i)];
                if (i == set[k] || !unitTemplate(v).isInfantry || (v.flags & 0x400040)) continue;
                if (std::find(set.begin(), set.end(), i) != set.end()) continue;
                int theirs[4];
                cellsOf(v, theirs);
                for (int a = 0; a < 4 && !blocked; a += 2)
                    for (int b = 0; b < 4 && !blocked; b += 2)
                        blocked = mine[a] == theirs[b] && mine[a + 1] == theirs[b + 1];
            }
            if (blocked) {
                set.erase(set.begin() + static_cast<std::ptrdiff_t>(k));
                changed = true;
                break;
            }
        }
    }
    // The sender may have lost the yard since ordering, or sent a second gift.
    // Recheck the surviving group on every peer, including received orders.
    if (set.empty() || !canSpare(*this, o.side, set)) return;
    int moved = 0;
    for (int i : set)
        if (transferUnit(o.side, o.targetSide, i)) ++moved;
    if (moved == 0) return;
    if (modernMovement_) modernIndexVehicles();  // (this tick's vehicle index named the old records)
    transfers_.push_back({o.side, o.targetSide, moved, 0});
    mentat(o.targetSide, "REINFORCE", true);  // "Reinforcements have arrived" for the receiver
}

void World::processSendCredits(const Order& o) {
    if (!canSendCredits(o.side, o.targetSide) || o.x <= 0) return;
    sendCredits(o);
}

void World::sendCredits(const Order& o) {
    Side& F = sides_[o.side];
    const std::int64_t amount = o.x;
    const std::int64_t cash = std::max<std::int64_t>(0, static_cast<std::int64_t>(F.cash) + F.cashDrip);
    if (transferableCredits(o.side) < amount) return;  // not enough money (the UI says so before it asks)
    const std::int64_t fromCash = std::min(cash, amount);
    F.cashDrip -= static_cast<std::int32_t>(fromCash);
    F.spiceDrip -= static_cast<std::int32_t>(amount - fromCash);
    Side& T = sides_[o.targetSide];
    T.cashDrip += static_cast<std::int32_t>(amount);  // CSide__AddCash (paid out gradually like any income)
    transfers_.push_back({o.side, o.targetSide, 0, static_cast<int>(amount)});
}

}  // namespace d2k::game
