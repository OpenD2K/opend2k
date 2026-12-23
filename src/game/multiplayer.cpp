// Several human sides in one World (not original in this form; docs/multiplayer.md). The
// single-player model names one human, MySideID (World::mySide); a multiplayer world keeps a set
// of human sides (MpState) and every rule that meant "the human player" asks isHuman(side).
// Single player never enters this code: isHuman(side) == (side == mySide()) and MpState stays
// inactive, so its saves and hashes are those of the original model.

#include "game/world.hpp"

#include <algorithm>
#include <bit>

namespace d2k::game {

void World::setHumanSides(std::uint8_t mask, bool revealNow) {
    if (mask == 0) mask = static_cast<std::uint8_t>(1u << (mySide_ & 7));
    mp_.active = true;
    mp_.humans = mask;
    // The primary side keeps its role (a campaign's player, whose shroud is Cell::shroud and
    // whom scriptSide() / the mission's win and lose follow); else the lowest human side.
    if (!((mask >> (mySide_ & 7)) & 1)) mySide_ = std::countr_zero(static_cast<unsigned>(mask));
    for (int s = 0; s < kMaxSides; ++s) {
        auto& plane = mp_.shroud[static_cast<std::size_t>(s)];
        if (isHuman(s)) ai_[s].raw[1] = 0;  // a human side has no computer player
        if (isHuman(s) && s != mySide_) {
            if (plane.size() != cells_.size()) {
                plane.assign(cells_.size(), 0x11);  // as Cell::shroud starts
                if (revealNow) revealTilesSeenByBuildingsAndUnits(s);  // a running mission: what it sees now
            }
        } else {
            plane.clear();
        }
    }
}

void World::setMpRules(std::uint32_t rules, std::uint32_t rules2) {
    mp_.rules = rules;
    pushInfantry_ = (rules2 & mp_rules2::kPushInfantry) != 0;  // (a World without a Session too: checks of a replay)
    repairAirlift_ = (rules2 & mp_rules2::kRepairAirlift) != 0;
    smarterHarvesters_ = (rules2 & mp_rules2::kSmarterHarvesters) != 0;
    const bool rebuild = setOnSiteRule((rules2 & mp_rules2::kOnSite) != 0);
    applyMpRules();
    if (rebuild && rules_.templates)
        for (int s = 0; s < kMaxSides; ++s) updateIcons(s);
}

// The rules that live in plain World fields (re-applied every tick in a multiplayer game).
void World::applyMpRules() {
    if (!mp_.active) return;
    rallyPointsEnabled = (mp_.rules & mp_rules::kRallyPoints) != 0;
    infantryTurns_ = (mp_.rules & mp_rules::kInfantryTurns) != 0;
    setVeterancy((mp_.rules & mp_rules::kVeterancy) != 0);
    setFactoryQueues((mp_.rules & mp_rules::kFactoryQueues) != 0);
    modernMovement_ = (mp_.rules & mp_rules::kModernMovement) != 0;
    starportRetry_ = (mp_.rules & mp_rules::kStarportRetry) != 0;
    buildTopRow_ = (mp_.rules & mp_rules::kBuildTopRow) != 0;
    wallRepair_ = (mp_.rules & mp_rules::kWallRepair) != 0;
    starportOrderLimit_ = mp_rules::starportLimitOf(mp_.rules);
    ignoreLastHarvesters_ = (mp_.rules & mp_rules::kIgnoreLastHarvesters) != 0;
    wormsEatThumpers_ = (mp_.rules & mp_rules::kWormsEatThumpers) != 0;
    freeHarvester_ = (mp_.rules & mp_rules::kFreeHarvester) != 0;
    noBuildingDecay_ = (mp_.rules & mp_rules::kNoBuildingDecay) != 0;
    fireOnTheMove_ = (mp_.rules & mp_rules::kFireOnTheMove) != 0;
    buildSpeedPercent_ = mp_rules::buildSpeedOf(mp_.rules);                 // (0.0.7 rules)
    idleHarvesters_ = (mp_.rules & mp_rules::kIdleHarvesters) != 0;
    setNoMpOnlyUnits((mp_.rules & mp_rules::kNoMpOnlyUnits) != 0);         // (rebuilds the sidebars when it changes)
    modernAi_ = (mp_.rules & mp_rules::kModernAi) != 0 || coords().large();  // large maps: always the Modern AI
    orderUnitLimit_ = (mp_.rules & mp_rules::kUnlimitedOrders) ? 0 : kOrderUnitsOriginal;
}

bool World::orderAllowed(const Order& o) const {
    if (!mp_.active) return true;
    switch (o.kind) {
    case Order::CheatSetCredits:
    case Order::CheatAddCredits:
    case Order::CheatTechLevel:
    case Order::CheatBuildingOverride:
    case Order::CheatUnitOverride:
    case Order::CheatResetOverrides:
    case Order::CheatDeliver:
    case Order::CheatRevealMap:
    case Order::CheatInstantBuild:
    case Order::CheatSpawnUnit:
    case Order::CheatSpawnBuilding:
    case Order::CheatReinforce:
    case Order::CheatCancelReinforcement: return false;  // cheats: never in multiplayer
    // (A building is placed first with "Construction: On site": no second line in the sidebar beside the sites.)
    case Order::BuildingPick: return !(onSite_ && isHuman(o.side));  // (a mission script calls buildingPick itself)
    case Order::PlaceWalls:
    case Order::CancelSite: return onSite_;
    case Order::QueueBuilding:
    case Order::UnqueueBuilding: return !onSite_ && (mp_.rules & mp_rules::kExtendedQueue) != 0;
    case Order::AutoAdd:
    case Order::AutoInfinite:
    case Order::AutoRemove: return (mp_.rules & mp_rules::kExtendedQueue) != 0;
    case Order::AttackMove:  // (the "AI: Modern" computer players attack-move whatever the players may do)
        return (mp_.rules & mp_rules::kAttackMove) != 0 || ((mp_.rules & mp_rules::kModernAi) && !isHuman(o.side));
    case Order::SetRallyPoint: return (mp_.rules & mp_rules::kRallyPoints) != 0;
    case Order::GiveUnits: return mp_rules::transfersOf(mp_.rules) >= mp_rules::kTransfersUnits;  // "Transfers to allies"
    case Order::AskAlly: return canAskAlly(o.side, o.targetSide);
    case Order::SendCredits: return mp_rules::transfersOf(mp_.rules) == mp_rules::kTransfersAll;
    default: return true;
    }
}

void World::surrender(int side) {
    side &= 7;
    if (!mp_.active) return;
    if (!skirmish) {  // co-op mission: one shared result
        if (!win_) lose_ = true;
        return;
    }
    Side& S = sides_[side];
    dropWaitingSites(side);  // (the one in work goes with the buildings)
    std::vector<int> units, buildings;
    for (int i = S.firstUnit; i != -1; i = S.nextObject(i)) units.push_back(i);
    for (int i = S.firstBuilding; i != -1; i = S.nextObject(i)) buildings.push_back(i);
    for (int i : buildings) {
        Building& b = S.buildings[static_cast<std::size_t>(i)];
        if (b.state != 17) destroyBuilding(b, true);
    }
    for (int i : units) {
        Unit& u = S.units[static_cast<std::size_t>(i)];
        if (u.state == UnitState::Dead || (u.flags & (unit_flags::kCarried | unit_flags::kGone))) continue;
        destroyUnit(u);
    }
    if (isHuman(side) && mp_.outcome[side] == 0) mp_.outcome[side] = 2;
}

void World::aiTakeover(int side) {
    side &= 7;
    if (!mp_.active || ai_[side].enabled()) return;
    Side& S = sides_[side];
    for (int i = S.firstUnit; i != -1; i = S.nextObject(i)) S.units[static_cast<std::size_t>(i)].selected = false;
    for (int i = S.firstBuilding; i != -1; i = S.nextObject(i)) S.buildings[static_cast<std::size_t>(i)].selected = false;
    dropWaitingSites(side);  // it plans one building at a time and would wait for all of a person's
    ai_[side].raw[0] = static_cast<std::uint8_t>(side);
    ai_[side].raw[1] = 1;
    if (skirmish) aiActivate(side);  // (skirmish human sides were never activated; a mission's ally was)
}

// "A side the human players fight": single player the original test (diplomacy towards
// MySideID != 0); multiplayer: a computer side hostile to any human side.
bool World::hostileToHuman(int side) const {
    if (!mp_.active) return diplomacy(side, mySide_) != 0;
    if (isHuman(side)) return false;
    for (int h = 0; h < kMaxSides; ++h)
        if (isHuman(h) && diplomacy(side, h) != 0) return true;
    return false;
}

// Lobby teams: players with the same non-zero team are allied (diplomacy 0 both ways), all
// other players enemies (1). Without any team the _SPAWN.MIS diplomacy stays (all enemies).
void World::applyTeams(const SkirmishSetup& setup, int humans) {
    const int players = std::min(humans + setup.aiPlayers, kMaxSides);
    std::array<int, kMaxSides> team{};
    bool any = false;
    for (int p = 0; p < players; ++p) {
        int t = 0;
        if (p < humans && p < static_cast<int>(setup.humans.size())) t = setup.humans[static_cast<std::size_t>(p)].team;
        else if (p < humans) t = setup.playerTeam;  // a single-human skirmish (SkirmishSetup::humans empty)
        else if (p >= humans && p - humans < static_cast<int>(setup.aiTeams.size())) t = setup.aiTeams[static_cast<std::size_t>(p - humans)];
        team[static_cast<std::size_t>(p)] = t;
        any = any || t != 0;
    }
    if (!any) return;
    for (int s = 0; s < players; ++s)
        for (int o = 0; o < players; ++o) {
            const int ts = team[static_cast<std::size_t>(s)], to = team[static_cast<std::size_t>(o)];
            diplomacy_[s][o] = (s == o || (ts != 0 && ts == to)) ? 0 : 1;
        }
}

}  // namespace d2k::game
