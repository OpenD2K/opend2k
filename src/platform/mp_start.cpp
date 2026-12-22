#include "platform/mp_start.hpp"

#include "formats/colour_ramp.hpp"

#include <algorithm>
#include <tuple>

namespace d2k::platform {

std::uint32_t lobbyRulesOf(const Settings& s) {
    namespace r = game::mp_rules;
    std::uint32_t v = 0;
    if (s.modernMovement) v |= r::kModernMovement;
    if (s.newGameInfantryTurns()) v |= r::kInfantryTurns;
    if (s.factoryQueues) v |= r::kFactoryQueues;
    if (s.newGameVeterancy()) v |= r::kVeterancy;
    if (s.starportRetry) v |= r::kStarportRetry;
    if (s.buildTopRow) v |= r::kBuildTopRow;
    if (s.modernAi) v |= r::kModernAi;
    if (s.wallRepair) v |= r::kWallRepair;
    v = r::withStarportLimit(v, s.starportOrderLimit);
    if (s.ignoreLastHarvesters) v |= r::kIgnoreLastHarvesters;
    if (s.wormsEatThumpers) v |= r::kWormsEatThumpers;
    if (s.freeHarvester) v |= r::kFreeHarvester;
    if (s.noBuildingDecay) v |= r::kNoBuildingDecay;
    if (s.fireOnTheMove) v |= r::kFireOnTheMove;
    if (s.noMpOnlyUnits) v |= r::kNoMpOnlyUnits;
    if (s.idleHarvesters) v |= r::kIdleHarvesters;
    if (s.sharedStarts) v |= r::kSharedStarts;
    v = r::withBuildSpeed(v, s.buildSpeed);
    v = r::withEnemyStrength(v, s.coopEnemyStrength);  // (co-op lobbies only; versus ignores it)
    if (s.unlimitedUnits) v |= r::kUnlimitedUnits;
    if (s.rallyPoints) v |= r::kRallyPoints;
    if (s.extendedQueue()) v |= r::kExtendedQueue;
    if (s.attackMove) v |= r::kAttackMove;
    if (s.unlimitedOrders) v |= r::kUnlimitedOrders;
    if (s.tacticalPause) v |= r::kTacticalPause;
    return v;
}

std::uint32_t lobbyRules2Of(const Settings& s) {
    std::uint32_t v = 0;
    if (s.pushInfantry) v |= game::mp_rules2::kPushInfantry;
    if (s.repairAirlift) v |= game::mp_rules2::kRepairAirlift;
    if (s.imperialGuard) v |= game::mp_rules2::kImperialGuard;
    if (s.smarterHarvesters) v |= game::mp_rules2::kSmarterHarvesters;
    if (s.wallLines) v |= game::mp_rules2::kWallLines;
    return v;
}

game::MpStart hotSeatStart(const GameStart& base, const std::vector<int>& players, const Settings& host,
                           std::uint32_t seed, const std::vector<std::uint32_t>& freeColours) {
    game::MpStart m;
    m.map = base.map;
    m.tileset = base.tileset;
    m.seed = seed;
    for (std::size_t k = 0; k < players.size() && k < std::size_t(game::kMaxSides); ++k) {
        game::MpPlayer p;
        p.name = "Player " + std::to_string(k + 1);
        p.side = std::clamp(players[k], 0, game::kMaxSides - 1);
        p.house = (base.sk.playerHouse + p.side) % 3;
        // (4 and 7, the colours the AI skips, last: the 7th and 8th side of an 8-player game)
        static constexpr int kColours[8] = {0, 1, 2, 3, 5, 6, 4, 7};
        p.color = (p.side == 0 ? base.sk.playerColor : kColours[p.side % 8]) & 7;
        p.peer = 0;  // all on this machine
        if (k < freeColours.size() && freeColours[k]) {  // a free colour (the picker's): the nearest preset stays in `color`
            p.customRgb = freeColours[k];
            p.color = formats::nearestPreset(p.customRgb);
        }
        m.players.push_back(p);
    }
    const int sides = m.humanSideCount();
    for (int a = 0; a < base.sk.aiPlayers && sides + a < game::kMaxSides; ++a) {
        game::MpPlayer p;
        p.name = "Computer " + std::to_string(a + 1);
        p.human = false;
        m.players.push_back(p);
    }
    m.techLevel = base.sk.techLevel;
    m.startingCredits = base.sk.startingCredits;
    m.unitCount = base.sk.unitCount;
    m.readyBases = base.readyBasesRule;
    m.worms = base.sk.worms;
    m.difficulty = base.sk.difficulty;
    m.crates = base.sk.crates;
    m.rules = game::mp_rules::withTransfers(lobbyRulesOf(host), game::mp_rules::kTransfersAll);  // (hot-seat: allied sides may give)
    m.rules2 = lobbyRules2Of(host);
    m.gameSpeed = host.gameSpeed;
    return m;
}

game::MpStart splitStartOf(const GameStart& base, const Settings& host, std::uint32_t seed, std::uint64_t dataHash,
                           const std::array<std::string, 2>& names) {
    namespace r = game::mp_rules;
    const SplitSecond second = base.split.value_or(SplitSecond{});
    const bool shared = second.role == SplitRole::Shared;
    const std::size_t computers = std::size_t(std::clamp(base.sk.aiPlayers, 0, game::kMaxSides - (shared ? 1 : 2)));
    std::vector<SkirmishOptions::Computer> ai = base.sk.computers;
    ai.resize(computers);
    game::MpStart m;
    m.map = base.map;
    m.tileset = base.tileset;
    m.seed = seed;
    m.dataHash = dataHash;

    game::MpPlayer one;
    one.name = names[0];
    one.side = 0;
    one.house = base.sk.playerHouse;
    one.color = base.sk.playerColor & 7;
    one.spawn = base.sk.playerSpawn;
    one.peer = 0;  // both on this machine
    std::vector<int> aiTeams;
    for (const auto& c : ai) aiTeams.push_back(c.team);
    std::tie(one.team, std::ignore) = splitTeams(second.role, base.sk.playerTeam, aiTeams);
    game::MpPlayer two = one;  // (a shared base: the world only looks at the first player of a side)
    two.name = names[1];
    if (!shared) {
        two.side = 1;
        two.house = second.house;
        two.spawn = second.spawn;
        two.team = splitTeams(second.role, base.sk.playerTeam, aiTeams).second;
        two.color = second.color & 7;
        const auto taken = [&](int c) {
            return c == one.color || std::any_of(ai.begin(), ai.end(), [c](const auto& a) { return a.color == c; });
        };
        if (taken(two.color)) {  // the first free one, in the lobby's order
            for (const int c : {0, 1, 2, 3, 5, 6, 4, 7})
                if (!taken(c)) {
                    two.color = c;
                    break;
                }
        }
    }
    m.players = {one, two};
    for (std::size_t a = 0; a < computers; ++a) {
        game::MpPlayer p;
        p.name = "Computer " + std::to_string(a + 1);
        p.human = false;
        p.aiHouse = ai[a].house;
        p.aiColor = ai[a].color;
        p.team = ai[a].team;
        p.difficulty = ai[a].difficulty;
        p.spawn = ai[a].spawn;
        p.aiCredits = ai[a].credits;
        m.players.push_back(p);
    }

    m.techLevel = base.sk.techLevel;
    m.startingCredits = base.sk.startingCredits;
    m.unitCount = base.sk.unitCount;
    m.readyBases = base.readyBasesRule;
    m.worms = base.sk.worms;
    m.difficulty = base.sk.difficulty;
    m.crates = base.sk.crates;
    m.rules = r::withTransfers(lobbyRulesOf(host), second.role == SplitRole::Rival ? r::kTransfersOff : r::kTransfersAll);
    const auto rule = [&](std::uint32_t bit, int value) {
        if (value >= 0) m.rules = value == 1 ? m.rules | bit : m.rules & ~bit;
    };
    rule(r::kModernMovement, base.movement);
    rule(r::kModernAi, base.modernAiRule);
    rule(r::kFogOfWar, host.fogOfWar ? 1 : 0);  // (network lobbies have their own row for it)
    // The computer players are those of a solo skirmish: "Co-op enemy strength" belongs to the network lobby, this one has no
    // row for it (a shared base would make them stronger without a word).
    m.rules = r::withEnemyStrength(m.rules, r::kEnemyNormal);
    m.rules2 = lobbyRules2Of(host);
    m.gameSpeed = host.gameSpeed;
    // One clock for both (net/local_pair.hpp): orders run in the next tick; the pause holds the clock itself.
    m.inputDelay = 0;
    m.adaptiveDelay = false;
    m.pausesPerPlayer = -1;
    m.leaverAi = false;
    m.dayNight = host.timeOfDay == Settings::TimeOfDay::Cycle ? game::kDayNightDay : game::kDayNightOff;
    return m;
}

}  // namespace d2k::platform
