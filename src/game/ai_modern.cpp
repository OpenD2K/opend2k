// "AI: Modern" (NOT ORIGINAL; a per-game rule, World::modernAi(); re/notes/ai.md "Modern AI (not original)").
//
// The original computer player (ai.cpp) attacks with DoAttackBuildings: every TimeBetweenBuildingAttacks it splits a
// share of its new units into a group aimed at one building, so the army arrives in a trickle of 1-3 units that a few
// turrets hold off forever. With the rule on, DoAI calls modernAiUpdate instead of DoAttackBuildings. Skirmishes with
// independent production also allow a second busy producer (AiController::expandProduction). Economy, harvesting,
// repairs, base defence, special weapons and starport still use the standard AI.
//
//   1. Gather (v2, owner 2026-12-05): new combat units (the original's new-units group) join ONE army group (a CAI
//      group with task 0 that MonitorGroups leaves alone) and form rows at a home rally point just outside our own base,
//      on the way to the target: infantry in front, then light vehicles, heavy tanks, and long-range / siege units at
//      the back, so an attack on the rows meets a wall with the artillery behind it.
//   2. Launch when the assembled army reaches the wave size of the difficulty (Easy 15, Normal 30, Hard 50), or after
//      kGatherTimeout with at least half of it, or when it has stopped growing for kStallTicks with kMinWave units
//      (what the side can field), or after kGatherHardTimeout with kMinWave units. Stragglers stay for the next wave.
//   3. March (phase 2) as one army along a drivable route to the STAGING POINT near the target base - outside the
//      reach of its armed buildings and outside the base, on the side facing ours - in legs of kLegLength cells; the
//      next leg starts when 3/4 of the army stand on their slots (or fight near them) or after a time-out, so the army
//      moves at the pace of its slowest members. Every move is an attack-move (attack_move.cpp): units stop and fight
//      what comes into weapon range, then walk on. Harvesters: each wave decides with the game RNG at launch whether it
//      engages them or walks past them (modernAiSkipsHarvester).
//   4. Hold (phase 4): the rows re-form at the staging point facing the target until 9/10 of the wave is there (or
//      kStageTimeout), then march on (phase 5) and attack all at once.
//   Threat avoidance: the staging point is never where the enemy's armed ground units (strength = cost x health)
//      outweigh 6/10 of the army; when the player brings an army there (before or after the wave arrives), the AI
//      picks another spot (16 directions x 3 rings around the target base) or, with none quiet, waits at home. A wave
//      that meets enemy armed units worth more than 1.3x of it on the way falls back to regroup (the assault: 5.).
//   5. Assault (phase 3): attack-moves onto the target's buildings (the nearest to the army first; none left: its units)
//      until it is losing the fight where it stands, the target side is gone, or kAssaultTimeout; then the survivors
//      regroup at the home rally point and the next wave gathers. Losing (owner 2026-12-18, "why does it retreat in the
//      middle of a successful attack"): the defenders around the army (armed units AND armed buildings) outweigh what is
//      left of it by 1.6x, or the wave has lost 70 % of its units and the defenders outweigh the rest. Losses
//      alone no longer end an assault: a 70 % rule with nobody left to fight sent winning waves home (logged in AI-vs-AI
//      skirmishes: 2 of 10 left against 2 buildings and 365 worth of defenders; 9 of 31 against no buildings at all).
//
// Deterministic: integers only, the game RNG (World::rng_) only, decisions in pool-list / index order, no containers
// keyed by pointers. The army state is saved (World::modernArmies_, rules tail v15/v16); everything else is recomputed
// from the world on each refresh, so a loaded game continues identically. With the rule off nothing here runs.

#include "game/world.hpp"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <queue>

namespace d2k::game {

using namespace cell_flags;

namespace {

// CAI group bytes (ai.cpp, re/notes/ai.md §2).
constexpr std::size_t kGroups = 0x2c, kGroupSize = 0x2c;
constexpr std::size_t gTargetIndex = 0x02, gTask = 0x1c, gSub = 0x1d, gFlags = 0x20, gUsed = 0x26, gMode = 0x27;
constexpr std::size_t kNewUnitsGroup = AiState::kNewUnitsGroup, kDefendGroup = AiState::kDefendGroup;
constexpr std::size_t kGuardBase = 0x1d, kAreaCount = 0x1d51;
constexpr std::size_t kBaseArea = 0x1d52, kAreas = 0x1d54, kAreaSize = 0x14, gStrength = 0x0c;  // defend areas (re/notes/ai.md §2)

constexpr std::uint32_t kRefresh = 32;               // ticks between two refreshes of one side's army
constexpr int kStageMargin = 3;                      // tiles beyond the longest reach of the target's armed buildings
constexpr int kLegLength = 4;                        // tiles per march leg
constexpr int kBaseMargin = 6;
constexpr int kLargeFloodRadius = 96, kLargeRouteReach = 96;  // maps above 255 (docs/large-maps.md): bounded searches                       // tiles beyond the target's outermost building
constexpr int kMinStageDistance = 10;                // tiles from the target base centre at least
constexpr int kRallyMargin = 4;                      // home rally point: tiles beyond our outermost building
constexpr int kMinRallyDistance = 6;                 // tiles from our base centre at least
constexpr int kMinWave = 4;
constexpr int kMinFlankWave = 12;                    // smaller waves never split into flanks
constexpr int kThreatRadius = 9;                     // tiles around a point where enemy armed units count as a threat
constexpr int kForwardRadius = 10;                   // Chebyshev tiles: "at the staging point"
constexpr std::uint32_t kStageCooldown = 200;        // ticks between two moves of the staging point
constexpr int kMaxArmy = 120;                        // more new units stay in the original's new-units group
constexpr std::uint32_t kGatherTimeout = 7200;       // 6 min at the default 20 ticks/s: go with half the wave
constexpr std::uint32_t kGatherHardTimeout = 14400;  // 12 min: go with kMinWave
constexpr std::uint32_t kStallTicks = 2400;          // the army has not grown for 2 min: it is what we can field
constexpr std::uint32_t kLegTimeout = 400;
constexpr std::uint32_t kStageTimeout = 1200;        // waiting at the staging point for the last units
constexpr std::uint32_t kAssaultTimeout = 9000;
constexpr std::uint32_t kFlankMarchTimeout = 3600;   // flanks on their way round: the attack starts without a late one
constexpr std::uint32_t kAllyWait = 4800;            // an allied leader waits this long for its followers' waves
constexpr int kSlotTolerance = 2;                    // Chebyshev tiles: "on its slot"
constexpr int kFightTolerance = 6;                   // a member fighting this close to its slot counts as there

std::int64_t isqrt(std::int64_t v) {
    if (v <= 0) return 0;
    std::int64_t r = 0, bit = std::int64_t{1} << 62;
    while (bit > v) bit >>= 2;
    while (bit) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
        bit >>= 2;
    }
    return r;
}

int sign(int v) { return (v > 0) - (v < 0); }
int cheb(int ax, int ay, int bx, int by) { return std::max(std::abs(ax - bx), std::abs(ay - by)); }

}  // namespace

int World::modernWaveSize(int difficulty) { return difficulty <= 0 ? 15 : difficulty == 1 ? 30 : 50; }

// The army's own CAI groups: the main group and the flank groups (not the raid group).
static bool armyGroup(const ModernAiArmy& a, std::uint8_t g) {
    if (a.group < 0) return false;
    if (g == static_cast<std::uint8_t>(a.group)) return true;
    for (const ModernAiArmy::Flank& f : a.flank)
        if (f.group >= 0 && g == static_cast<std::uint8_t>(f.group)) return true;
    return false;
}

int World::modernArmySize(int side) const {
    const ModernAiArmy& a = modernArmies_[side & 7];
    if (a.group < 0) return 0;
    const Side& S = sides_[side & 7];
    int n = 0;
    for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
        if (armyGroup(a, S.units[i].groupId) && S.units[i].state != UnitState::Dead) ++n;
    return n;
}

bool World::modernArmyOwnsGroup(int side, int group) const {
    const ModernAiArmy& a = modernArmies_[side & 7];
    if (group < 0 || group > 0xff) return false;
    return armyGroup(a, static_cast<std::uint8_t>(group)) || (a.raidGroup >= 0 && a.raidGroup == group) ||
           allyPlans_[side & 7].group == group;
}

bool World::retargetAttackMove(int side, int unitIndex, int tileX, int tileY) {
    for (AttackMove& r : attackMoves_)
        if (r.side == side && r.unit == unitIndex) {
            r.destX = tileX;
            r.destY = tileY;
            return true;
        }
    return false;
}

bool World::modernAiSkipsHarvester(const Unit& attacker, const Unit& target) const {
    if (!modernAiFor(attacker.side) || isHuman(attacker.side) || !ai_[attacker.side & 7].enabled()) return false;
    const ModernAiArmy& a = modernArmies_[attacker.side & 7];
    return a.ignoreHarvesters && armyGroup(a, attacker.groupId) && unitTemplate(target).specialBehavior == behaviour::kHarvester;
}

void World::modernAiRelease(int side) {
    ModernAiArmy& a = modernArmies_[side & 7];
    if (a.group < 0) return;
    Side& S = sides_[side & 7];
    // Flank and raid units go back into the main group first (their groups are freed).
    for (int i = S.firstUnit; i != -1; i = S.nextObject(i)) {
        Unit& u = S.units[i];
        const bool raider = a.raidGroup >= 0 && u.groupId == static_cast<std::uint8_t>(a.raidGroup);
        if (!armyGroup(a, u.groupId) && !raider && int(u.groupId) != allyPlans_[side & 7].group) continue;
        cancelAttackMove(side, i);
        u.groupId = static_cast<std::uint8_t>(a.group);
    }
    auto freeGroup = [&](std::int32_t& g) {
        if (g >= 1 && g < 32) ai_[side & 7].raw[0x2c + static_cast<std::size_t>(g) * 0x2c + 0x26] = 0;
        g = -1;
    };
    for (ModernAiArmy::Flank& f : a.flank) freeGroup(f.group);
    freeGroup(a.raidGroup);
    auto& p = allyPlans_[side & 7];
    freeGroup(p.group);
    p = {};
    a.flanks = 0;
    a.flankDone = 0;
    // The group stays a used CAI group (task 0): the original MonitorGroups / berserk code takes it over.
    a.group = -1;
    a.phase = 0;
}

// The per-refresh work for one side (scratch only; the persistent part is ModernAiArmy). A friend of World.
struct ModernAiController {
    World& w;
    int s;
    Side& S;
    AiState& A;
    ModernAiArmy& a;
    const formats::TemplatesBin& T;
    std::vector<Unit*> members;   // every member (all flanks), pool order
    std::vector<int> flankOf;     // members[i]'s flank (0 = the main group)

    std::uint8_t aiB(std::size_t off) const { return A.raw[off]; }
    std::uint8_t& grp(int g, std::size_t f) { return A.raw[kGroups + static_cast<std::size_t>(g) * kGroupSize + f]; }

    bool passable(int x, int y) const {
        if (!w.inBounds(x, y)) return false;
        const std::uint32_t f = w.cells_[static_cast<std::size_t>(y) * w.width_ + x].flags;
        return (f & kDriveOn) && !(f & (kBuilding | kWall));
    }

    // Combat unit that may join the army (armed ground unit, not one of the AI's special roles).
    bool eligible(const Unit& u) const {
        if (u.state == UnitState::Dead || u.state == UnitState::LeavingBuilding || u.state == UnitState::Invalid ||
            u.state == UnitState::MovingAway || u.posSteps != 0 || (u.flags & 0x840) ||
            (u.flags & (unit_flags::kFlying | unit_flags::kCarried)))
            return false;
        const auto& t = T.units[u.type];
        if (t.primaryWeapon < 0) return false;
        switch (t.specialBehavior) {
        case behaviour::kHarvester: case behaviour::kCarryall: case behaviour::kEngineer: case behaviour::kSaboteur:
        case behaviour::kSandworm: case behaviour::kMcv: case behaviour::kFrigate: case behaviour::kOrnithopter:
        case behaviour::kDeathHand: case behaviour::kFremen: case behaviour::kThumper: case behaviour::kBird:
            return false;
        default: return true;
        }
    }

    // Row of a unit: 0 infantry (front), 1 light vehicles, 2 heavy tanks, 3 long-range / siege (back).
    int rank(const Unit& u) const {
        const auto& t = T.units[u.type];
        if (t.isInfantry) return 0;
        std::uint32_t range = t.primaryWeapon >= 0 ? T.weapons[t.primaryWeapon].range : 0;
        if (t.secondaryWeapon >= 0) range = std::max(range, T.weapons[t.secondaryWeapon].range);
        if ((veterancy::reach(range, w.veteranBonuses(u).range) >> 5) >= 6) return 3;
        return t.hitPoints < 180 ? 1 : 2;
    }

    // A free CAI group (task 0, MonitorGroups leaves it alone: World::modernArmyOwnsGroup), -1 = none free.
    int allocGroup() {
        const int nu = aiB(kNewUnitsGroup), dg = aiB(kDefendGroup);
        for (int g = 1; g < 32; ++g) {
            if (grp(g, gUsed) || g == nu || g == dg) continue;
            for (std::size_t k = 0; k < kGroupSize; ++k) grp(g, k) = 0;
            grp(g, gUsed) = 1;
            grp(g, gTask) = 0;
            grp(g, gSub) = 0;
            grp(g, gMode) = 0;
            grp(g, gTargetIndex) = 0xff;
            grp(g, gTargetIndex + 1) = 0xff;
            (void)gFlags;
            return g;
        }
        return -1;
    }
    void freeGroup(std::int32_t& g) {
        if (g >= 1 && g < 32) grp(g, gUsed) = 0;
        g = -1;
    }
    bool ensureGroup() {
        if (a.group >= 1 && a.group < 32 && grp(a.group, gUsed)) return true;
        a.group = allocGroup();
        return a.group >= 0;
    }
    int groupOfFlank(int k) const { return k == 0 ? a.group : a.flank[static_cast<std::size_t>(k - 1)].group; }
    std::vector<Unit*> flankMembers(int k) const {
        std::vector<Unit*> v;
        for (std::size_t i = 0; i < members.size(); ++i)
            if (flankOf[i] == k) v.push_back(members[i]);
        return v;
    }
    // The flanks join the main group again (at the assault, a retreat, home defence).
    void dissolveFlanks() {
        for (std::size_t k = 0; k < a.flank.size(); ++k) {
            ModernAiArmy::Flank& f = a.flank[k];
            if (f.group < 0) continue;
            for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
                if (S.units[i].groupId == static_cast<std::uint8_t>(f.group))
                    S.units[i].groupId = static_cast<std::uint8_t>(a.group);
            freeGroup(f.group);
        }
        a.flanks = 0;
        a.flankDone = 0;
        for (int& f : flankOf) f = 0;
    }

    int countGroup(int g) const {
        int n = 0;
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
            if (S.units[i].groupId == static_cast<std::uint8_t>(g) && S.units[i].state != UnitState::Dead) ++n;
        return n;
    }

    // The original's own test (ai.cpp doDefendChecks): the base defend group's strength
    // (group +0x0c) has reached what its defend area wants (area +8 = sqrt(base area) x GuardGroupSize), so the
    // original would send it no more units. (2026-12-09 sweep: in missions whose GuardGroupSize is met by 2 or 3
    // units, e.g. Emperor E4 / E5, the count rule below never held and the army never formed.)
    bool defendGroupSatisfied(int dg) const {
        if (dg < 1 || dg >= 32 || countGroup(dg) == 0) return false;
        const int area = static_cast<std::int8_t>(aiB(kBaseArea));
        if (area < 0 || area >= aiB(kAreaCount)) return false;
        auto u32 = [&](std::size_t off) {
            std::uint32_t v;
            std::memcpy(&v, A.raw.data() + off, 4);
            return v;
        };
        const auto want = static_cast<std::int32_t>(u32(kAreas + static_cast<std::size_t>(area) * kAreaSize + 8));
        const auto have = static_cast<std::int32_t>(u32(kGroups + static_cast<std::size_t>(dg) * kGroupSize + gStrength));
        return want > 0 && have >= want;
    }

    // New combat units join the army once the original base defence has its share: the defend group holds
    // 4 / 6 / 8 units (by difficulty), or the new-units pool has twice that waiting, or there is no defend area, or
    // the defend group is as strong as the original wants it (defendGroupSatisfied).
    void absorb() {
        const int nu = aiB(kNewUnitsGroup);
        int waiting = 0;
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
            if (S.units[i].groupId == static_cast<std::uint8_t>(nu) && eligible(S.units[i])) ++waiting;
        if (waiting == 0) return;
        const int reserve = 4 + 2 * std::clamp(w.sideDifficulty(s), 0, 2);
        const int dg = aiB(kDefendGroup);
        const bool defended = aiB(kGuardBase) == 0 || aiB(kAreaCount) == 0 || dg == 0xff ||
                              countGroup(dg) >= reserve || waiting > 2 * reserve || defendGroupSatisfied(dg);
        if (!defended) return;
        int have = w.modernArmySize(s);
        for (int i = S.firstUnit; i != -1 && have < kMaxArmy; i = S.nextObject(i)) {
            Unit& u = S.units[i];
            if (u.groupId != static_cast<std::uint8_t>(nu) || !eligible(u)) continue;
            u.groupId = static_cast<std::uint8_t>(a.group);
            ++have;
        }
    }

    void collect() {
        members.clear();
        flankOf.clear();
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i)) {
            Unit& u = S.units[i];
            if (u.state == UnitState::Dead) continue;
            for (int k = 0; k < 3; ++k) {
                const int g = groupOfFlank(k);
                if (g >= 0 && u.groupId == static_cast<std::uint8_t>(g)) {
                    members.push_back(&u);
                    flankOf.push_back(k);
                    break;
                }
            }
        }
    }

    bool sideAlive(int o) const {
        const Side& O = w.sides_[o & 7];
        for (int i = O.firstBuilding; i != -1; i = O.nextObject(i))
            if (O.buildings[i].state != 17) return true;
        for (int i = O.firstUnit; i != -1; i = O.nextObject(i))
            if (O.units[i].state != UnitState::Dead && !(O.units[i].flags & unit_flags::kExcluded) &&
                w.unitTemplate(O.units[i]).specialBehavior != behaviour::kSandworm)
                return true;
        return false;
    }
    bool targetValid() const {
        return a.targetSide >= 0 && a.targetSide < kMaxSides && a.targetSide != s &&
               w.diplomacy_[s & 7][a.targetSide & 7] == 1 && sideAlive(a.targetSide);
    }

    bool isWall(const Building& b) const { return T.buildings[b.type].specialBehavior == building_behaviour::kWall; }

    // Centre of a side's base (average of its building centres), else of its units. False: nothing there.
    bool sideCentre(int o, int& x, int& y) const {
        const Side& O = w.sides_[o & 7];
        std::int64_t sx = 0, sy = 0, n = 0;
        for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
            const Building& b = O.buildings[i];
            if (b.state == 17 || isWall(b)) continue;
            sx += (b.tileX + b.maxX) / 2;
            sy += (b.tileY + b.maxY) / 2;
            ++n;
        }
        if (n == 0)
            for (int i = O.firstUnit; i != -1; i = O.nextObject(i)) {
                const Unit& u = O.units[i];
                if (u.state == UnitState::Dead || (u.flags & unit_flags::kExcluded)) continue;
                sx += u.blockFromX;
                sy += u.blockFromY;
                ++n;
            }
        if (n == 0) return false;
        x = static_cast<int>(sx / n);
        y = static_cast<int>(sy / n);
        return true;
    }

    void armyCentre(int& x, int& y) const {
        std::int64_t sx = 0, sy = 0;
        for (const Unit* u : members) { sx += u->blockFromX; sy += u->blockFromY; }
        const auto n = static_cast<std::int64_t>(members.size());
        x = n ? static_cast<int>(sx / n) : 0;
        y = n ? static_cast<int>(sy / n) : 0;
    }

    // Nearest cell (square rings, row-major inside a ring) that satisfies `ok`, within `radius`.
    template <class Ok> bool nearestCell(int& x, int& y, int radius, Ok ok) const {
        for (int r = 0; r <= radius; ++r)
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -r; dx <= r; ++dx) {
                    if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
                    if (ok(x + dx, y + dy)) {
                        x += dx;
                        y += dy;
                        return true;
                    }
                }
        return false;
    }

    // 8-connected flood over drivable cells from (x, y), within `radius` (Chebyshev; <0 = whole map).
    std::vector<std::uint8_t> flood(int x, int y, int radius) const {
        // Maps above 255 (docs/large-maps.md): at most 96 cells around the origin (the whole-map call too).
        if (w.coords().large() && (radius < 0 || radius > kLargeFloodRadius)) radius = kLargeFloodRadius;
        std::vector<std::uint8_t> m(static_cast<std::size_t>(w.width_) * w.height_, 0);
        if (!passable(x, y)) return m;
        std::vector<int> q{y * w.width_ + x};
        m[static_cast<std::size_t>(q[0])] = 1;
        for (std::size_t h = 0; h < q.size(); ++h) {
            const int cx = q[h] % w.width_, cy = q[h] / w.width_;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = cx + dx, ny = cy + dy;
                    if ((dx == 0 && dy == 0) || !passable(nx, ny)) continue;
                    if (radius >= 0 && cheb(nx, ny, x, y) > radius) continue;
                    const std::size_t k = static_cast<std::size_t>(ny) * w.width_ + nx;
                    if (m[k]) continue;
                    m[k] = 1;
                    q.push_back(static_cast<int>(k));
                }
        }
        return m;
    }

    // Combat strength of a unit: its cost scaled by its health (a crowd of light infantry is not a tank column).
    std::int64_t strength(const Unit& u) const {
        const auto& t = T.units[u.type];
        const std::int64_t hp = std::max<std::int64_t>(t.hitPoints, 1);
        return std::max<std::int64_t>(t.cost, 50) * std::clamp<std::int64_t>(u.health, 0, hp) / hp;
    }
    std::int64_t strengthOf(const std::vector<Unit*>& v) const {
        std::int64_t n = 0;
        for (const Unit* u : v) n += strength(*u);
        return n;
    }
    // An enemy ground unit that can fight.
    bool hostileArmed(const Unit& u) const {
        if (u.state == UnitState::Dead || (u.flags & (unit_flags::kExcluded | unit_flags::kFlying | unit_flags::kCarried)))
            return false;
        const auto& t = T.units[u.type];
        if (t.primaryWeapon < 0) return false;
        switch (t.specialBehavior) {
        case behaviour::kHarvester: case behaviour::kCarryall: case behaviour::kMcv: case behaviour::kSandworm:
        case behaviour::kFrigate: case behaviour::kOrnithopter: case behaviour::kBird: case behaviour::kDeathHand:
            return false;
        default: return true;
        }
    }
    // Strength of the enemies' armed ground units within r tiles (Chebyshev) of (x, y) (only side `only`'s when >= 0).
    std::int64_t threatAt(int x, int y, int r, int only = -1) const {
        std::int64_t n = 0;
        for (int o = 0; o < kMaxSides; ++o) {
            if (o == s || w.diplomacy_[s & 7][o] != 1 || (only >= 0 && o != only)) continue;
            const Side& O = w.sides_[o];
            for (int i = O.firstUnit; i != -1; i = O.nextObject(i)) {
                const Unit& u = O.units[i];
                if (cheb(u.blockFromX, u.blockFromY, x, y) <= r && hostileArmed(u)) n += strength(u);
            }
        }
        return n;
    }
    // Strength of the enemies' armed buildings (turrets, the Palace...) within r tiles (Chebyshev) of (x, y): cost x health,
    // like units. Only the assault counts them (the march and the staging point stay out of their reach anyway).
    std::int64_t gunsAt(int x, int y, int r) const {
        std::int64_t n = 0;
        for (int o = 0; o < kMaxSides; ++o) {
            if (o == s || w.diplomacy_[s & 7][o] != 1) continue;
            const Side& O = w.sides_[o];
            for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
                const Building& b = O.buildings[i];
                const auto& bt = T.buildings[b.type];
                if (b.state == 17 || bt.primaryWeapon < 0 || isSite(b)) continue;
                if (cheb((b.tileX + b.maxX) / 2, (b.tileY + b.maxY) / 2, x, y) > r) continue;
                const std::int64_t hp = std::max<std::int64_t>(bt.hitPoints, 1);
                n += std::max<std::int64_t>(bt.costBuild, 50) * std::clamp<std::int64_t>(b.health, 0, hp) / hp;
            }
        }
        return n;
    }
    // The enemy outweighs `own` by more than num/10 (num 6: "too strong to wait next to", 13+: "retreat").
    static bool outweighs(std::int64_t threat, std::int64_t own, int num) {
        return threat > 0 && threat * 10 > std::max<std::int64_t>(own, 1) * num;
    }

    // ---- Allied computer players (ROADMAP 0.0.7 item 7, owner 2026-12-14: e.g. E6V1, the Mercenaries and the Ordos)
    // A teammate: another computer side with a Modern army, allied both ways, not berserk. The team's leader is its
    // lowest side index; the others follow its target, add their gathered units to its count, launch with it, wait for
    // each other at the staging points (each on a different side of the target base) and attack at the same time.
    bool teammate(int o) const {
        if (o == s || o < 0 || o >= kMaxSides || !w.sides_[o].participates || w.isHuman(o) || !w.ai_[o].enabled()) return false;
        if (w.ai_[o].raw[0x1e] != 0 || w.modernArmies_[o].group < 0) return false;  // berserk: the original attacks
        return w.diplomacy_[s & 7][o] == 0 && w.diplomacy_[o][s & 7] == 0 && sideAlive(o);
    }
    int leader() const {
        for (int o = 0; o < s; ++o)
            if (teammate(o)) return o;
        return s;
    }
    // A teammate's army busy with the same target (phases 1..5).
    const ModernAiArmy* allyOnTarget(int o) const {
        if (!teammate(o)) return nullptr;
        const ModernAiArmy& b = w.modernArmies_[o];
        return b.phase >= 1 && b.phase <= 5 && b.targetSide == a.targetSide ? &b : nullptr;
    }

    // Strength of the teammates' armed ground units within r tiles of (x, y): allied waves fighting side by side count
    // as one army when the AI weighs a fight (item 7, "compare their armies together").
    std::int64_t alliesAt(int x, int y, int r) const {
        std::int64_t n = 0;
        for (int o = 0; o < kMaxSides; ++o) {
            if (!teammate(o)) continue;
            const Side& O = w.sides_[o];
            for (int i = O.firstUnit; i != -1; i = O.nextObject(i)) {
                const Unit& u = O.units[i];
                if (cheb(u.blockFromX, u.blockFromY, x, y) <= r && hostileArmed(u)) n += strength(u);
            }
        }
        return n;
    }

    // Target side + staging point. False: no enemy left. A follower takes its team leader's target.
    bool chooseTarget() {
        int ts = -1;
        const int lead = leader();
        if (lead != s) {
            const ModernAiArmy& b = w.modernArmies_[lead];
            if (b.phase >= 1 && b.targetSide >= 0 && b.targetSide < kMaxSides && b.targetSide != s &&
                w.diplomacy_[s & 7][b.targetSide & 7] == 1 && sideAlive(b.targetSide))
                ts = b.targetSide;
        }
        if (ts < 0) ts = w.aiBestSideToAttack(s);
        if (ts < 0 || ts >= kMaxSides || ts == s || w.diplomacy_[s & 7][ts & 7] != 1 || !sideAlive(ts)) {
            ts = -1;
            for (int o = 0; o < kMaxSides && ts < 0; ++o)
                if (o != s && w.sides_[o].participates && w.diplomacy_[s & 7][o] == 1 && sideAlive(o)) ts = o;
        }
        a.targetSide = ts;
        if (ts < 0 || !sideCentre(ts, a.targetX, a.targetY)) {
            a.targetSide = -1;
            return false;
        }
        placeStage();
        return true;
    }

    // Our base centre (else the army's, else the target's) and the radius of our base (outermost building).
    void home(int& hx, int& hy) const {
        if (sideCentre(s, hx, hy)) return;
        if (!members.empty()) armyCentre(hx, hy);
        else { hx = a.targetX; hy = a.targetY; }
    }
    int baseRadius(int o, int cx, int cy) const {
        const Side& O = w.sides_[o & 7];
        int r2 = 0;
        for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
            const Building& b = O.buildings[i];
            if (b.state == 17 || isWall(b)) continue;
            const int bx = (b.tileX + b.maxX) / 2 - cx, by = (b.tileY + b.maxY) / 2 - cy;
            r2 = std::max(r2, bx * bx + by * by);
        }
        return static_cast<int>(isqrt(r2));
    }

    // Staging point candidates: 16 directions on three rings around the target base, each moved to the nearest cell
    // reachable from home, outside the reach (+ kStageMargin) of every enemy armed building. `minDist` = the inner ring.
    struct Candidate { int x, y; std::int64_t threat; };
    std::vector<Candidate> stageCandidates(int hx, int hy, int& minDist, int& ox, int& oy, std::vector<std::uint8_t>& reach,
                                           bool& haveReach) const {
        struct Gun { int x, y, reach; };
        std::vector<Gun> guns;
        for (int o = 0; o < kMaxSides; ++o) {
            if (o == s || w.diplomacy_[s & 7][o] != 1) continue;
            const Side& O = w.sides_[o];
            for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
                const Building& b = O.buildings[i];
                const auto& bt = T.buildings[b.type];
                if (b.state == 17 || bt.primaryWeapon < 0 || isSite(b)) continue;
                std::uint32_t r = T.weapons[bt.primaryWeapon].range;
                if (bt.secondaryWeapon >= 0) r = std::max(r, T.weapons[bt.secondaryWeapon].range);
                guns.push_back({(b.tileX + b.maxX) / 2, (b.tileY + b.maxY) / 2, static_cast<int>(r >> 5) + kStageMargin});
            }
        }
        auto safe = [&](int x, int y) {
            for (const Gun& g : guns) {
                const int gx = x - g.x, gy = y - g.y;
                if (gx * gx + gy * gy <= g.reach * g.reach) return false;
            }
            return true;
        };
        minDist = std::max(kMinStageDistance, baseRadius(a.targetSide, a.targetX, a.targetY) + kBaseMargin);
        ox = std::clamp(hx, 0, w.width_ - 1);
        oy = std::clamp(hy, 0, w.height_ - 1);
        haveReach = nearestCell(ox, oy, 24, [&](int x, int y) { return passable(x, y); });
        reach = haveReach ? flood(ox, oy, -1) : std::vector<std::uint8_t>{};
        // (maps above 255: the flood stops 96 cells from home; a drivable cell beyond it counts as reachable)
        auto ok = [&](int x, int y) {
            if (!w.inBounds(x, y)) return false;
            if (!haveReach) return passable(x, y);
            if (reach[static_cast<std::size_t>(y) * w.width_ + x]) return true;
            return w.coords().large() && cheb(x, y, ox, oy) > kLargeFloodRadius && passable(x, y);
        };
        static constexpr int kDir[16][2] = {{1000, 0},   {924, 383},   {707, 707},   {383, 924},  {0, 1000},  {-383, 924},
                                            {-707, 707}, {-924, 383},  {-1000, 0},   {-924, -383}, {-707, -707}, {-383, -924},
                                            {0, -1000},  {383, -924},  {707, -707},  {924, -383}};
        std::vector<Candidate> out;
        for (int ring = 0; ring < 3; ++ring) {
            const int r = minDist + ring * 4;
            for (const auto& d : kDir) {
                int x = a.targetX + d[0] * r / 1000, y = a.targetY + d[1] * r / 1000;
                if (!w.inBounds(x, y) || !nearestCell(x, y, 3, ok) || !safe(x, y)) continue;
                out.push_back({x, y, threatAt(x, y, kThreatRadius)});
            }
        }
        return out;
    }

    // The staging point, where the wave gathers before the assault: near the target base, outside the reach of its
    // armed buildings (+ kStageMargin) and outside the base itself, preferring the side that faces our base, and
    // never where the enemy has massed more than 6/10 of our army's strength in armed units (the player waiting
    // there with an army: the AI stays away and picks another spot). Candidates: 16 directions on three rings
    // around the target base. No quiet spot: the wave gathers at the home rally point (and tries again later).
    // 0.0.7 (ROADMAP item 4, "target away from the main army"): the threat half-way from a spot to the target counts
    // too, so the wave approaches from the side the enemy's army does not cover; a team follower keeps away from the
    // staging points its teammates use for the same target (allied waves come from different sides).
    // The home rally point (just outside our base, towards the staging point) is where the wave gathers first.
    void placeStage(bool keepRally = false) {
        int hx = 0, hy = 0;
        home(hx, hy);
        int minDist = 0, ox = 0, oy = 0;
        bool haveReach = false;
        std::vector<std::uint8_t> reach;
        const auto cands = stageCandidates(hx, hy, minDist, ox, oy, reach, haveReach);
        // (maps above 255: the flood stops 96 cells from home; a drivable cell beyond it counts as reachable)
        auto ok = [&](int x, int y) {
            if (!w.inBounds(x, y)) return false;
            if (!haveReach) return passable(x, y);
            if (reach[static_cast<std::size_t>(y) * w.width_ + x]) return true;
            return w.coords().large() && cheb(x, y, ox, oy) > kLargeFloodRadius && passable(x, y);
        };
        const std::int64_t own = std::max<std::int64_t>(strengthOf(members), 1);
        // Teammates' staging points for the same target (main and flanks).
        std::vector<std::pair<int, int>> taken;
        for (int o = 0; o < s; ++o) {
            const ModernAiArmy* b = allyOnTarget(o);
            if (!b || cheb(b->stageX, b->stageY, b->rallyX, b->rallyY) <= kForwardRadius) continue;
            taken.emplace_back(b->stageX, b->stageY);
            for (int k = 0; k + 2 <= b->flanks; ++k)
                taken.emplace_back(b->flank[static_cast<std::size_t>(k)].stageX, b->flank[static_cast<std::size_t>(k)].stageY);
        }
        bool found = false;
        int px = 0, py = 0;
        std::int64_t best = 0;
        for (int pass = 0; pass < 2 && !found; ++pass)
            for (const Candidate& c : cands) {
                if (outweighs(c.threat, own, 6)) continue;
                if (pass == 0) {
                    bool near = false;
                    for (const auto& t : taken) near = near || cheb(c.x, c.y, t.first, t.second) < minDist;
                    if (near) continue;
                }
                const std::int64_t way = threatAt((c.x + a.targetX) / 2, (c.y + a.targetY) / 2, kThreatRadius);
                const std::int64_t ex = c.x - hx, ey = c.y - hy;
                // Nearest to our base, a quieter spot and a quieter way in preferred (each enemy unit nearby makes it look
                // farther).
                const std::int64_t score = (ex * ex + ey * ey) * (own + 4 * c.threat + 2 * way) / own;
                if (!found || score < best) {
                    found = true;
                    px = c.x;
                    py = c.y;
                    best = score;
                }
            }
        // Home rally point: towards the staging point (else the target), just outside our base.
        const int ownR = baseRadius(s, hx, hy);
        const int dx = (found ? px : a.targetX) - hx, dy = (found ? py : a.targetY) - hy;
        const int len = static_cast<int>(isqrt(static_cast<std::int64_t>(dx) * dx + static_cast<std::int64_t>(dy) * dy));
        const int rallyDist = std::min(std::max(kMinRallyDistance, ownR + kRallyMargin), len / 2);
        int rx = std::clamp(hx + (len ? dx * rallyDist / len : 0), 0, w.width_ - 1);
        int ry = std::clamp(hy + (len ? dy * rallyDist / len : 0), 0, w.height_ - 1);
        const int far = std::max(w.width_, w.height_);
        if (!nearestCell(rx, ry, far, ok)) { rx = ox; ry = oy; }
        if (!found) { px = rx; py = ry; }
        if (px != a.stageX || py != a.stageY) a.stageTick = w.gameTicks_;
        a.stageX = px;
        a.stageY = py;
        if (keepRally) return;
        a.rallyX = rx;
        a.rallyY = ry;
    }
    bool stageAtHome() const { return cheb(a.stageX, a.stageY, a.rallyX, a.rallyY) <= kForwardRadius; }

    // Formation slots around (cx, cy) facing (fx, fy): one slot per unit, v[i] -> slots[i].
    std::vector<std::pair<int, int>> formation(const std::vector<Unit*>& v0, int cx, int cy, int fx, int fy) {
        const int n = static_cast<int>(v0.size());
        std::vector<std::pair<int, int>> slot(static_cast<std::size_t>(n), {cx, cy});
        if (n == 0) return slot;
        const int ddx = fx - cx, ddy = fy - cy, ax = std::abs(ddx), ay = std::abs(ddy);
        int dirx = ax * 2 >= ay ? sign(ddx) : 0, diry = ay * 2 >= ax ? sign(ddy) : 0;
        if (dirx == 0 && diry == 0) dirx = 1;
        const int perx = -diry, pery = dirx;
        std::array<std::vector<Unit*>, 4> byRank;
        for (Unit* u : v0) byRank[static_cast<std::size_t>(rank(*u))].push_back(u);
        const int width = std::clamp(static_cast<int>(isqrt(n)) + 2, 4, 12);
        int rows = 0;
        for (const auto& v : byRank) rows += (static_cast<int>(v.size()) + width - 1) / width;
        int ox = std::clamp(cx, 0, w.width_ - 1), oy = std::clamp(cy, 0, w.height_ - 1);
        nearestCell(ox, oy, 12, [&](int x, int y) { return passable(x, y); });
        const auto reach = flood(ox, oy, 16);
        std::vector<std::uint8_t> taken(reach.size(), 0);
        auto free = [&](int x, int y) {
            if (!w.inBounds(x, y)) return false;
            const std::size_t k = static_cast<std::size_t>(y) * w.width_ + x;
            return reach[k] && !taken[k];
        };
        std::vector<std::pair<Unit*, std::pair<int, int>>> assigned;
        int row = 0;
        for (auto& v : byRank) {
            // This rank's slots, front row first, centred left to right.
            std::vector<std::pair<int, int>> pts;
            for (int k = 0; k < static_cast<int>(v.size()); k += width, ++row) {
                const int m = std::min(width, static_cast<int>(v.size()) - k);
                const int off = (rows - 1) / 2 - row;
                for (int j = 0; j < m; ++j) {
                    const int lat = j - (m - 1) / 2;
                    int x = std::clamp(cx + dirx * off + perx * lat, 0, w.width_ - 1);
                    int y = std::clamp(cy + diry * off + pery * lat, 0, w.height_ - 1);
                    if (!nearestCell(x, y, 8, free)) { x = ox; y = oy; }
                    else taken[static_cast<std::size_t>(y) * w.width_ + x] = 1;
                    pts.emplace_back(x, y);
                }
            }
            // Greedy: each slot in order takes the nearest unassigned unit of the rank (ties: pool order).
            std::vector<std::uint8_t> used(v.size(), 0);
            for (const auto& p : pts) {
                int best = -1;
                std::int64_t bd = 0;
                for (std::size_t i = 0; i < v.size(); ++i) {
                    if (used[i]) continue;
                    const std::int64_t ex = v[i]->blockFromX - p.first, ey = v[i]->blockFromY - p.second;
                    const std::int64_t d = ex * ex + ey * ey;
                    if (best < 0 || d < bd) { best = static_cast<int>(i); bd = d; }
                }
                used[static_cast<std::size_t>(best)] = 1;
                assigned.emplace_back(v[static_cast<std::size_t>(best)], p);
            }
        }
        for (std::size_t i = 0; i < v0.size(); ++i)
            for (const auto& [u, p] : assigned)
                if (u == v0[i]) slot[i] = p;
        return slot;
    }

    const AttackMove* record(const Unit& u) const {
        for (const AttackMove& r : w.attackMoves_)
            if (r.side == s && r.unit == u.index) return &r;
        return nullptr;
    }

    // Send a member towards (x, y) with an attack-move, without interrupting a fight or re-ordering a unit that is
    // already on its way there / standing there.
    void sendTo(Unit& u, int x, int y) {
        const AttackMove* r = record(u);
        if (r && r->destX == x && r->destY == y) return;
        switch (u.state) {
        case UnitState::AttackingUnit:
        case UnitState::AttackingBuilding:
            if (r) w.retargetAttackMove(s, u.index, x, y);  // fights on, then walks to the new slot
            return;
        case UnitState::Idle:
        case UnitState::Guarding:
            if (cheb(u.blockFromX, u.blockFromY, x, y) <= 1) return;
            break;
        case UnitState::Moving:
            if (!r) return;  // a plain move (the regroup retreat): let it arrive first
            break;
        default: return;
        }
        w.orderAttackMove(s, u.index, x, y);
    }

    int onSlot(const std::vector<Unit*>& v, const std::vector<std::pair<int, int>>& slot, bool fightingCounts) const {
        int n = 0;
        for (std::size_t i = 0; i < v.size(); ++i) {
            const Unit& u = *v[i];
            const int d = cheb(u.blockFromX, u.blockFromY, slot[i].first, slot[i].second);
            if (d <= kSlotTolerance || (fightingCounts && d <= kFightTolerance &&
                                        (u.state == UnitState::AttackingUnit || u.state == UnitState::AttackingBuilding)))
                ++n;
        }
        return n;
    }

    // Extra route cost of a cell next to cliffs, buildings or walls, so the army keeps to open ground and does not
    // squeeze through one-tile gaps when a wider way exists (owner 2026-12-05, from the 0.0.5 video).
    int narrowCost(int x, int y) const {
        for (int r = 1; r <= 2; ++r)
            for (int dy = -r; dy <= r; ++dy)
                for (int dx = -r; dx <= r; ++dx)
                    if (std::max(std::abs(dx), std::abs(dy)) == r && !passable(x + dx, y + dy)) return r == 1 ? 40 : 12;
        return 0;
    }

    // The drivable route from (fx, fy) towards (tx, ty): the cheapest 8-connected path (10 per straight step, 14 per
    // diagonal, plus narrowCost), ties broken by cell index so it is deterministic; it ends at the target or, if that
    // cannot be reached, at the reachable cell nearest it. avoidR > 0 (a flank on its way round): cells closer than
    // avoidR to the target base centre cost 30 more, so the flank circles the base instead of crossing it.
    std::vector<std::pair<int, int>> route(int fx, int fy, int tx, int ty, int avoidR = 0) const {
        if (w.coords().large()) return routeLarge(fx, fy, tx, ty, avoidR);
        std::vector<std::pair<int, int>> path;
        int sx = std::clamp(fx, 0, w.width_ - 1), sy = std::clamp(fy, 0, w.height_ - 1);
        if (!nearestCell(sx, sy, 8, [&](int x, int y) { return passable(x, y); })) {
            path.emplace_back(tx, ty);
            return path;
        }
        const std::size_t cells = static_cast<std::size_t>(w.width_) * w.height_;
        std::vector<int> parent(cells, -2);
        std::vector<std::int32_t> dist(cells, INT32_MAX);
        using Item = std::pair<std::int32_t, int>;  // (cost, cell): the smallest cost first, then the smallest cell
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
        const int start = sy * w.width_ + sx;
        dist[static_cast<std::size_t>(start)] = 0;
        parent[static_cast<std::size_t>(start)] = -1;
        open.push({0, start});
        int goal = start;
        std::int64_t gd = -1;
        const int avoid2 = avoidR * avoidR;
        while (!open.empty()) {
            const auto [c, cell] = open.top();
            open.pop();
            if (c != dist[static_cast<std::size_t>(cell)]) continue;
            const int cx = cell % w.width_, cy = cell / w.width_;
            const std::int64_t ex = cx - tx, ey = cy - ty, d = ex * ex + ey * ey;
            if (gd < 0 || d < gd || (d == gd && cell < goal)) { gd = d; goal = cell; }
            if (d == 0) break;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = cx + dx, ny = cy + dy;
                    if ((dx == 0 && dy == 0) || !passable(nx, ny)) continue;
                    const std::size_t k = static_cast<std::size_t>(ny) * w.width_ + nx;
                    std::int32_t nc = c + (dx && dy ? 14 : 10) + narrowCost(nx, ny);
                    if (avoid2 > 0) {
                        const int bx = nx - a.targetX, by = ny - a.targetY;
                        if (bx * bx + by * by < avoid2) nc += 30;
                    }
                    if (nc >= dist[k]) continue;
                    dist[k] = nc;
                    parent[k] = cell;
                    open.push({nc, static_cast<int>(k)});
                }
        }
        for (int c = goal; c != -1; c = parent[static_cast<std::size_t>(c)]) path.emplace_back(c % w.width_, c / w.width_);
        std::reverse(path.begin(), path.end());
        return path;
    }

    // Maps above 255 (docs/large-maps.md): route() in a window of 2 * kLargeRouteReach + 1 cells around the start,
    // towards the point kLargeRouteReach cells along the straight line when the target is farther: one leg (the army
    // asks again from where it got to). The same search and tie rule as route(); arrays sized by the window.
    std::vector<std::pair<int, int>> routeLarge(int fx, int fy, int tx, int ty, int avoidR = 0) const {
        std::vector<std::pair<int, int>> path;
        int sx = std::clamp(fx, 0, w.width_ - 1), sy = std::clamp(fy, 0, w.height_ - 1);
        if (!nearestCell(sx, sy, 8, [&](int x, int y) { return passable(x, y); })) {
            path.emplace_back(tx, ty);
            return path;
        }
        const int far = std::max(std::abs(tx - sx), std::abs(ty - sy));
        if (far > kLargeRouteReach) {
            tx = sx + static_cast<int>(static_cast<std::int64_t>(tx - sx) * kLargeRouteReach / far);
            ty = sy + static_cast<int>(static_cast<std::int64_t>(ty - sy) * kLargeRouteReach / far);
        }
        const int x0 = std::max(0, sx - kLargeRouteReach), y0 = std::max(0, sy - kLargeRouteReach);
        const int x1 = std::min(w.width_ - 1, sx + kLargeRouteReach), y1 = std::min(w.height_ - 1, sy + kLargeRouteReach);
        const int ww = x1 - x0 + 1;
        auto local = [&](int cell) {
            return static_cast<std::size_t>((cell / w.width_ - y0) * ww + (cell % w.width_ - x0));
        };
        const std::size_t cells = static_cast<std::size_t>(ww) * static_cast<std::size_t>(y1 - y0 + 1);
        std::vector<int> parent(cells, -2);
        std::vector<std::int32_t> dist(cells, INT32_MAX);
        using Item = std::pair<std::int32_t, int>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> open;
        const int start = sy * w.width_ + sx;
        dist[local(start)] = 0;
        parent[local(start)] = -1;
        open.push({0, start});
        int goal = start;
        std::int64_t gd = -1;
        while (!open.empty()) {
            const auto [c, cell] = open.top();
            open.pop();
            if (c != dist[local(cell)]) continue;
            const int cx = cell % w.width_, cy = cell / w.width_;
            const std::int64_t ex = cx - tx, ey = cy - ty, d = ex * ex + ey * ey;
            if (gd < 0 || d < gd || (d == gd && cell < goal)) { gd = d; goal = cell; }
            if (d == 0) break;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int nx = cx + dx, ny = cy + dy;
                    if ((dx == 0 && dy == 0) || nx < x0 || nx > x1 || ny < y0 || ny > y1 || !passable(nx, ny)) continue;
                    const int nk = ny * w.width_ + nx;
                    const std::size_t k = local(nk);
                    std::int32_t nc = c + (dx && dy ? 14 : 10) + narrowCost(nx, ny);
                    if (avoidR > 0) {  // (a flank on its way round, as in route())
                        const std::int64_t bx = nx - a.targetX, by = ny - a.targetY;
                        if (bx * bx + by * by < std::int64_t(avoidR) * avoidR) nc += 30;
                    }
                    if (nc >= dist[k]) continue;
                    dist[k] = nc;
                    parent[k] = cell;
                    open.push({nc, nk});
                }
        }
        for (int c = goal; c != -1; c = parent[local(c)]) path.emplace_back(c % w.width_, c / w.width_);
        std::reverse(path.begin(), path.end());
        return path;
    }

    void startGather() {
        a.phase = chooseTarget() ? 1 : 0;
        a.phaseTick = w.gameTicks_;
        a.peak = 0;
        a.peakTick = w.gameTicks_;
        a.ready = 0;
        a.stageReady = 0;
    }

    bool hasRepairPad() const {
        const Side& sd = w.sides_[s];
        for (int i = sd.firstBuilding; i != -1; i = sd.nextObject(i))
            if (!isSite(sd.buildings[i]) && T.buildings[sd.buildings[i].type].specialBehavior == building_behaviour::kRepairPad) return true;
        return false;
    }

    int difficulty() const { return std::clamp(w.sideDifficulty(s), 0, 2); }

    // Why a wave ends (ROADMAP 0.0.7 items 2 / 3): a fallback (outmatched on the way, or the assault lost) counts
    // towards growing / committing the next wave; a won fight (the target side gone) resets the count.
    enum class End { Fallback, Won, Other };

    // After an assault, a lost target or a retreat: pick the next target (and a quiet staging point) and walk the
    // survivors back to the home rally point with plain moves. Vehicles below 2/3 health go to a repair pad first
    // (when the side has one; owner 2026-12-05); the gather waits for them like for any member not yet on its slot.
    void regroup(End why = End::Other) {
        dissolveFlanks();
        if (why == End::Fallback) a.fallbacks = std::min(a.fallbacks + 1, 9);
        else if (why == End::Won) a.fallbacks = 0;
        a.committed = 0;
        startGather();
        if (a.phase != 1) return;
        const bool pad = hasRepairPad();
        const auto slot = formation(members, a.rallyX, a.rallyY, a.stageX, a.stageY);
        for (std::size_t i = 0; i < members.size(); ++i) {
            Unit& u = *members[i];
            w.cancelAttackMove(s, u.index);
            if (u.state == UnitState::Dead) continue;
            const auto& t = w.unitTemplate(u);
            if (pad && !t.isInfantry && std::int64_t(u.health) * 3 < std::int64_t(t.hitPoints) * 2) {
                w.orders_.push_back({World::Order::RepairUnit, s, u.index, 0, 0, s, kNoIndex & 0xffff});
                continue;
            }
            w.orders_.push_back({World::Order::Move, s, u.index, slot[i].first, slot[i].second});
        }
    }

    // The staging point is held by an enemy army too strong to wait next to (the player parking it there): pick
    // another spot (cool-down kStageCooldown). True: it moved. With flanks (each counts half the wave with its own
    // strength): any flank's point held -> one group again.
    bool avoidStageThreat(std::uint32_t now) {
        if (now - a.stageTick < kStageCooldown) return false;
        const std::int64_t all = strengthOf(members);
        auto own = [&](int k) { return a.flanks ? (strengthOf(flankMembers(k)) + all) / 2 : all; };
        bool held = stageAtHome() || outweighs(threatAt(a.stageX, a.stageY, kThreatRadius), own(0), 6);
        for (int k = 1; k < a.flanks && !held; ++k) {
            const ModernAiArmy::Flank& f = a.flank[static_cast<std::size_t>(k - 1)];
            held = outweighs(threatAt(f.stageX, f.stageY, kThreatRadius), own(k), 6);
        }
        if (!held) return false;
        dissolveFlanks();
        const int ox = a.stageX, oy = a.stageY;
        placeStage();
        a.stageTick = now;
        return ox != a.stageX || oy != a.stageY;
    }

    // ---- Wave size (ROADMAP 0.0.7 item 2, GitHub #90) ----
    // The enemy's worth: buildings (build cost x health), armed units (cost x health) and money.
    std::int64_t worth(int o, int* armed = nullptr, int* buildings = nullptr) const {
        const Side& O = w.sides_[o & 7];
        std::int64_t v = std::max<std::int64_t>(O.cash, 0) + std::max<std::int64_t>(O.spice, 0);
        int na = 0, nb = 0;
        for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
            const Building& b = O.buildings[i];
            if (b.state == 17 || isWall(b)) continue;
            const auto& bt = T.buildings[b.type];
            const std::int64_t hp = std::max<std::int64_t>(bt.hitPoints, 1);
            v += std::int64_t(bt.costBuild) * std::clamp<std::int64_t>(b.health, 0, hp) / hp;
            ++nb;
        }
        for (int i = O.firstUnit; i != -1; i = O.nextObject(i))
            if (hostileArmed(O.units[i])) {
                v += strength(O.units[i]);
                ++na;
            }
        if (armed) *armed = na;
        if (buildings) *buildings = nb;
        return v;
    }
    // "AI: Scale to player" (GitHub #90, disorderforever-cmd: "scale the AI to my own level, taking my buildings and
    // money into account"): the wave matches the target's army (its armed units, plus one per 4 buildings and per
    // 1500 credits), at least kMinWave, at most twice the difficulty's wave.
    int scaledWave() const {
        const int base = World::modernWaveSize(difficulty());
        if (a.targetSide < 0) return base;
        int armed = 0, buildings = 0;
        worth(a.targetSide, &armed, &buildings);
        const Side& O = w.sides_[a.targetSide & 7];
        const std::int64_t money = std::max<std::int64_t>(O.cash, 0) + std::max<std::int64_t>(O.spice, 0);
        return std::clamp(armed + buildings / 4 + static_cast<int>(money / 1500), kMinWave, 2 * base);
    }
    // ... and the waves come no faster than the enemy can answer: while our side is worth more than the target, the
    // gather waits 2400 ticks per extra share of it (2x as much: 2 min more), at most kGatherTimeout.
    std::uint32_t scaledGap() const {
        if (!a.scaleToPlayer || a.targetSide < 0) return 0;
        const std::int64_t ours = worth(s), theirs = std::max<std::int64_t>(worth(a.targetSide), 1);
        const std::int64_t gap = 2400 * ours / theirs - 2400;
        return static_cast<std::uint32_t>(std::clamp<std::int64_t>(gap, 0, kGatherTimeout));
    }
    // The wave size: the difficulty's (or the scaled one), grown by half after each fallback in a row (at most 2x).
    int waveWant() const {
        int base = a.scaleToPlayer ? scaledWave() : World::modernWaveSize(difficulty());
        // A low-tech campaign force rarely fills a 30 or 50-unit
        // skirmish wave. Use the commander's attack commitment here too.
        if (w.playAsCommander(s) && !a.scaleToPlayer) {
            const int cohort = 8 + 4 * std::clamp<int>(S.techLevel, 1, 9);
            base = std::clamp(cohort * int(aiB(0xf3d)) / 100, kMinWave, base);
        }
        return std::min(base * (10 + 5 * std::min(a.fallbacks, 2)) / 10, kMaxArmy);
    }
    // Fallbacks in a row after which a wave commits (Easy 3, Normal 2, Hard 1).
    int commitAfter() const { return 3 - difficulty(); }
    // Retreat ratio x10 on the march (Easy 1.0x, Normal 1.3x, Hard 1.6x) and in the assault (1.3x / 1.6x / 2.0x).
    int marchRatio() const { return difficulty() == 0 ? 10 : difficulty() == 1 ? 13 : 16; }
    int assaultRatio() const { return difficulty() == 0 ? 13 : difficulty() == 1 ? 16 : 20; }

    // Phase 1: the wave gathers in rows at the home rally point (inside our own defences) until it is complete.
    void gather(std::uint32_t now) {
        avoidStageThreat(now);
        const auto slot = formation(members, a.rallyX, a.rallyY, a.stageX, a.stageY);
        for (std::size_t i = 0; i < members.size(); ++i) sendTo(*members[i], slot[i].first, slot[i].second);
        const int ready = onSlot(members, slot, false);
        a.ready = ready;
        if (ready > a.peak) {
            a.peak = ready;
            a.peakTick = now;
        }
        const int want = waveWant();
        const std::uint32_t waited = now - a.phaseTick;
        // Allies (item 7): the leader counts its teammates' gathered units with its own; a follower launches with
        // its leader (and never alone while the leader gathers for the same target).
        int teamReady = ready;
        const int lead = leader();
        const ModernAiArmy* leadArmy = lead != s ? allyOnTarget(lead) : nullptr;
        if (lead == s)
            for (int o = 0; o < kMaxSides; ++o)
                if (const ModernAiArmy* b = allyOnTarget(o); b && b->phase == 1) teamReady += b->ready;
        bool go = teamReady >= want || (waited >= kGatherTimeout && teamReady * 2 >= want) ||
                  (now - a.peakTick >= kStallTicks && ready >= kMinWave) || (waited >= kGatherHardTimeout && ready >= kMinWave);
        // Every spot near the target is held by a stronger army: wait at home (attack from here after the hard time-out).
        if (stageAtHome() && waited < kGatherHardTimeout) go = false;
        // "AI: Scale to player": no faster than the enemy can answer.
        if (go && waited < kGatherHardTimeout && waited < scaledGap()) go = false;
        if (leadArmy) {
            if (leadArmy->phase == 1) go = false;
            else if (leadArmy->phase == 2 && now - leadArmy->launchTick <= 2 * kRefresh && ready >= 1) go = true;
        }
        if (!go) return;
        // Members far from the rally point (stragglers) stay for the next wave; with "Scale to player" only the wave
        // size leaves (the farthest from the rally point stay).
        std::vector<Unit*> rest, going;
        for (Unit* u : members)
            (cheb(u->blockFromX, u->blockFromY, a.rallyX, a.rallyY) > kForwardRadius ? rest : going).push_back(u);
        if (a.scaleToPlayer && static_cast<int>(going.size()) > want) {
            std::stable_sort(going.begin(), going.end(), [&](const Unit* p, const Unit* q) {
                return cheb(p->blockFromX, p->blockFromY, a.rallyX, a.rallyY) <
                       cheb(q->blockFromX, q->blockFromY, a.rallyX, a.rallyY);
            });
            rest.insert(rest.end(), going.begin() + want, going.end());
        }
        launch(rest);
    }

    void launch(const std::vector<Unit*>& stay) {
        const int nu = aiB(kNewUnitsGroup);
        if (nu >= 1 && nu < 32 && nu != a.group)
            for (Unit* u : stay) u->groupId = static_cast<std::uint8_t>(nu);
        collect();
        a.phase = 2;
        a.phaseTick = a.legTick = a.launchTick = w.gameTicks_;
        a.wpX = a.rallyX;
        a.wpY = a.rallyY;
        a.legsToStage = a.leg = 0;
        a.legs = 0;
        a.launched = static_cast<int>(members.size());
        a.arrived = 0;
        ++a.waves;
        a.ignoreHarvesters = static_cast<std::uint8_t>(w.rng_.next() & 1);
        a.committed = a.fallbacks >= commitAfter() ? 1 : 0;  // item 3: no more turning back
        a.stageReady = 0;
        a.flankDone = 0;
        // A team follower picks its staging point again now that its leader's (and the leader's flanks') are known: a
        // different side of the target base. (Its rally point stays: the wave stands there.)
        if (leader() != s) placeStage(true);
        planFlanks();
    }

    // ---- Flank attacks (ROADMAP 0.0.7 item 1; MrChaser and strategyfun, owner 2026-12-14) ----
    // When the enemy's main army guards the direct way (enemy armed units there worth at least half of the target's
    // armed strength around its base, more than 4/10 of the wave and at most twice it), the wave splits into 2
    // groups (3 from 24 units; no split below kMinFlankWave) that march to staging points on different sides of the
    // target base, wait there for each other and attack at the same time. The split keeps every row mixed (round robin
    // within each rank).
    bool planFlanks() {
        const int n = static_cast<int>(members.size());
        if (a.flanks || n < kMinFlankWave || stageAtHome() || a.targetSide < 0) return false;
        // Allied waves on the same target are the flanks already (each from its own side): no further split.
        for (int o = 0; o < kMaxSides; ++o)
            if (allyOnTarget(o)) return false;
        const std::int64_t own = std::max<std::int64_t>(strengthOf(members), 1);
        const int vx = a.stageX - a.targetX, vy = a.stageY - a.targetY;
        const int len = static_cast<int>(isqrt(std::int64_t(vx) * vx + std::int64_t(vy) * vy));
        const std::int64_t way = std::max(threatAt((a.stageX + a.targetX) / 2, (a.stageY + a.targetY) / 2, kThreatRadius),
                                          threatAt(a.targetX + vx / 4, a.targetY + vy / 4, kThreatRadius));
        const std::int64_t total = threatAt(a.targetX, a.targetY, len + kThreatRadius, a.targetSide);  // the target's army
        // (a guard more than twice the wave: no split - the hold waits for it to move, see hold())
        if (way == 0 || way * 10 < total * 5 || !outweighs(way, own, 4) || outweighs(way, own, 20)) return false;
        int want = n >= 24 ? 3 : 2;
        int hx = 0, hy = 0;
        home(hx, hy);
        int minDist = 0, ox = 0, oy = 0;
        bool haveReach = false;
        std::vector<std::uint8_t> reach;
        const auto cands = stageCandidates(hx, hy, minDist, ox, oy, reach, haveReach);
        // A flank counts half the wave with its own strength (flankOwn), as in outmatched() / avoidStageThreat().
        // Three flanks: one stays on the direct way (when its spot is quiet enough) to pin the guard, two go round;
        // two flanks: one on each side of the guard.
        auto partOwn = [&](int nf) { return std::max<std::int64_t>((own / nf + own) / 2, 1); };
        if (want == 3 && outweighs(threatAt(a.stageX, a.stageY, kThreatRadius), partOwn(3), 6)) want = 2;
        std::vector<std::pair<int, int>> chosen;
        if (want == 3) chosen.emplace_back(a.stageX, a.stageY);
        const std::int64_t part = partOwn(want);
        for (const int side : {1, -1}) {
            // The spot nearest a right angle to the direct way on this side of it, away from the spots taken.
            int bi = -1;
            std::int64_t best = 0;
            for (std::size_t c = 0; c < cands.size(); ++c) {
                const Candidate& cd = cands[c];
                if (outweighs(cd.threat, part, 6)) continue;
                const std::int64_t cx = cd.x - a.targetX, cy = cd.y - a.targetY;
                const std::int64_t cross = std::int64_t(vx) * cy - std::int64_t(vy) * cx;
                const std::int64_t dot = std::int64_t(vx) * cx + std::int64_t(vy) * cy;
                if (cross * side <= 0) continue;
                bool near = false;
                for (const auto& p : chosen) near = near || cheb(cd.x, cd.y, p.first, p.second) < minDist;
                if (near) continue;
                const std::int64_t score = std::abs(dot) * (part + 4 * cd.threat) / part;
                if (bi < 0 || score < best) {
                    bi = static_cast<int>(c);
                    best = score;
                }
            }
            if (bi >= 0) chosen.emplace_back(cands[static_cast<std::size_t>(bi)].x, cands[static_cast<std::size_t>(bi)].y);
        }
        // Only one side open: that side and the direct way (if quiet enough for a flank).
        if (chosen.size() == 1 && want == 2 && !outweighs(threatAt(a.stageX, a.stageY, kThreatRadius), part, 6))
            chosen.insert(chosen.begin(), {a.stageX, a.stageY});
        want = static_cast<int>(chosen.size());
        if (want < 2) return false;
        // CAI groups for flanks 1 / 2.
        for (int k = 1; k < want; ++k) {
            ModernAiArmy::Flank& f = a.flank[static_cast<std::size_t>(k - 1)];
            f.group = allocGroup();
            if (f.group < 0) {
                want = k;
                break;
            }
            f.stageX = chosen[static_cast<std::size_t>(k)].first;
            f.stageY = chosen[static_cast<std::size_t>(k)].second;
            f.wpX = a.wpX;
            f.wpY = a.wpY;
            f.legTick = w.gameTicks_;
        }
        if (want < 2) {
            dissolveFlanks();
            return false;
        }
        if (chosen[0].first != a.stageX || chosen[0].second != a.stageY) {
            a.stageX = chosen[0].first;
            a.stageY = chosen[0].second;
            a.stageTick = w.gameTicks_;
        }
        // Round robin within each rank (front to back), pool order inside a rank.
        int k = 0;
        for (int r = 0; r < 4; ++r)
            for (Unit* u : members)
                if (rank(*u) == r) {
                    u->groupId = static_cast<std::uint8_t>(groupOfFlank(k));
                    k = (k + 1) % want;
                }
        a.flanks = static_cast<std::uint8_t>(want);
        a.flankDone = 0;
        ++a.flankWaves;
        collect();
        return true;
    }

    // Phases 2 / 5: the rows advance along the drivable route to (dx, dy) in legs of kLegLength cells. The next leg
    // starts when 3/4 of the army stand on their slots (or fight near them) or after kLegTimeout, so the army moves
    // at the pace of its slowest members. True: the army has reached the end of the route.
    bool march(std::uint32_t now, const std::vector<Unit*>& v, std::int32_t& wpX, std::int32_t& wpY, std::uint32_t& legTick,
               int dx, int dy, int avoidR = 0) {
        if (v.empty()) return true;
        const auto path = route(wpX, wpY, dx, dy, avoidR);
        auto slot = formation(v, wpX, wpY, a.targetX, a.targetY);
        if (legTick != now) {
            const int n = static_cast<int>(v.size());
            if (onSlot(v, slot, true) * 4 >= n * 3 || now - legTick >= kLegTimeout) {
                if (path.size() <= 1) return true;
                const auto& p = path[std::min<std::size_t>(kLegLength, path.size() - 1)];
                wpX = p.first;
                wpY = p.second;
                legTick = now;
                ++a.leg;
                slot = formation(v, wpX, wpY, a.targetX, a.targetY);
            }
        }
        for (std::size_t i = 0; i < v.size(); ++i) sendTo(*v[i], slot[i].first, slot[i].second);
        return false;
    }
    bool march(std::uint32_t now, int dx, int dy) { return march(now, members, a.wpX, a.wpY, a.legTick, dx, dy); }

    // Phase 2 with flanks: each flank marches to its own staging point (flanks 1 / 2 around the base); the phase
    // ends when all have arrived.
    bool marchFlanks(std::uint32_t now) {
        bool all = true;
        for (int k = 0; k < a.flanks; ++k) {
            const auto v = flankMembers(k);
            const std::uint8_t bit = static_cast<std::uint8_t>(1u << k);
            // (each flank's route keeps 2 tiles outside the circle of its staging point round the target base)
            auto avoid = [&](int sx, int sy) {
                const std::int64_t ex = sx - a.targetX, ey = sy - a.targetY;
                return static_cast<int>(isqrt(ex * ex + ey * ey)) - 2;
            };
            if (k == 0) {
                if (!(a.flankDone & bit) && march(now, v, a.wpX, a.wpY, a.legTick, a.stageX, a.stageY, avoid(a.stageX, a.stageY)))
                    a.flankDone |= bit;
            } else {
                ModernAiArmy::Flank& f = a.flank[static_cast<std::size_t>(k - 1)];
                if (!(a.flankDone & bit) && march(now, v, f.wpX, f.wpY, f.legTick, f.stageX, f.stageY, avoid(f.stageX, f.stageY)))
                    a.flankDone |= bit;
            }
            if (a.flankDone & bit) {  // arrived: hold the rows there
                const int sx = k == 0 ? a.stageX : a.flank[static_cast<std::size_t>(k - 1)].stageX;
                const int sy = k == 0 ? a.stageY : a.flank[static_cast<std::size_t>(k - 1)].stageY;
                const auto slot = formation(v, sx, sy, a.targetX, a.targetY);
                for (std::size_t i = 0; i < v.size(); ++i) sendTo(*v[i], slot[i].first, slot[i].second);
            }
            all = all && (a.flankDone & bit);
        }
        // (a flank held up on its way round: after kFlankMarchTimeout the others stop waiting for it)
        return all || now - a.phaseTick >= kFlankMarchTimeout;
    }

    // Phase 4: the whole wave waits in rows at the staging point (infantry facing the target) until (nearly) every
    // unit has arrived, then attacks together. A stronger enemy army turning up there: move to another spot. With
    // flanks, each flank waits at its own point; allied waves for the same target wait for each other (item 7).
    void hold(std::uint32_t now) {
        if (avoidStageThreat(now)) {
            a.phase = 2;  // march on to the new staging point
            a.legTick = now;
            a.flankDone = 0;
            return;
        }
        int n = 0, on = 0;
        for (int k = 0; k < std::max<int>(a.flanks, 1); ++k) {
            const auto v = a.flanks ? flankMembers(k) : members;
            const int sx = k == 0 ? a.stageX : a.flank[static_cast<std::size_t>(k - 1)].stageX;
            const int sy = k == 0 ? a.stageY : a.flank[static_cast<std::size_t>(k - 1)].stageY;
            const auto slot = formation(v, sx, sy, a.targetX, a.targetY);
            for (std::size_t i = 0; i < v.size(); ++i) sendTo(*v[i], slot[i].first, slot[i].second);
            n += static_cast<int>(v.size());
            on += onSlot(v, slot, true);
        }
        const int lead = leader();
        const ModernAiArmy* leadArmy = lead != s ? allyOnTarget(lead) : nullptr;
        // A follower attacks when its leader does.
        if (leadArmy && (leadArmy->phase == 5 || leadArmy->phase == 3)) {
            startAttack(now);
            return;
        }
        if (on * 10 < n * 9 && now - a.phaseTick < kStageTimeout) return;
        // Not into a stronger army standing between us and the target: split into flanks around it (item 1), or wait.
        if (!a.flanks &&
            outweighs(threatAt((a.stageX + a.targetX) / 2, (a.stageY + a.targetY) / 2, kThreatRadius), strengthOf(members), 10) &&
            now - a.phaseTick < 2 * kStageTimeout) {
            if (planFlanks()) {
                a.phase = 2;  // the new flanks march to their points (flank 0 is there already)
                a.legTick = now;
                for (ModernAiArmy::Flank& f : a.flank) f.legTick = now;
            }
            return;
        }
        a.stageReady = 1;
        // The team leader waits for its followers at their staging points (at most kAllyWait).
        if (lead == s && now - a.phaseTick < kAllyWait)
            for (int o = 0; o < kMaxSides; ++o)
                if (const ModernAiArmy* b = allyOnTarget(o); b && (b->phase == 2 || (b->phase == 4 && !b->stageReady))) return;
        // (the leader, still on its way or waiting, starts it)
        if (leadArmy && (leadArmy->phase == 2 || leadArmy->phase == 4) && now - a.phaseTick < kAllyWait) return;
        startAttack(now);
    }
    void startAttack(std::uint32_t now) {
        a.phase = 5;
        a.phaseTick = a.legTick = now;
        a.wpX = a.stageX;
        a.wpY = a.stageY;
        for (ModernAiArmy::Flank& f : a.flank) {
            f.wpX = f.stageX;
            f.wpY = f.stageY;
            f.legTick = now;
        }
    }

    // ---- Home defence (ROADMAP 0.0.7 item 6; MrChaser and strategyfun: the army did not come back when the player
    // attacked its base) ----
    // Enemy armed units within our base (outermost building + 5) worth more than its defenders (the original's
    // defend group and our armed buildings there) and at least kDefendMin: the army turns back if it is at home or
    // still marching to its staging point and closer to home than to its target; at the staging point or in the
    // assault only when the base is about to be lost (its armed defence outweighed 3x and its construction yard gone or
    // at most 2 buildings left).
    static constexpr std::int64_t kDefendMin = 500;
    static constexpr std::uint32_t kDefendQuiet = 160;  // ticks without attackers: resume the plan
    bool baseAttacked(int& ax, int& ay, std::int64_t& threat, std::int64_t& defence, int& buildings, bool& yard) const {
        int hx = 0, hy = 0;
        if (!sideCentre(s, hx, hy)) return false;
        const int R = baseRadius(s, hx, hy) + 5;
        threat = 0;
        std::int64_t bd = -1;
        for (int o = 0; o < kMaxSides; ++o) {
            if (o == s || w.diplomacy_[s & 7][o] != 1) continue;
            const Side& O = w.sides_[o];
            for (int i = O.firstUnit; i != -1; i = O.nextObject(i)) {
                const Unit& u = O.units[i];
                if (cheb(u.blockFromX, u.blockFromY, hx, hy) > R || !hostileArmed(u)) continue;
                threat += strength(u);
                const std::int64_t ex = u.blockFromX - hx, ey = u.blockFromY - hy, d = ex * ex + ey * ey;
                if (bd < 0 || d < bd) { bd = d; ax = u.blockFromX; ay = u.blockFromY; }
            }
        }
        if (threat == 0) return false;
        defence = 0;
        const int dg = aiB(kDefendGroup);
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
            if (dg >= 1 && dg < 32 && S.units[i].groupId == static_cast<std::uint8_t>(dg) && S.units[i].state != UnitState::Dead)
                defence += strength(S.units[i]);
        buildings = 0;
        yard = false;
        for (int i = S.firstBuilding; i != -1; i = S.nextObject(i)) {
            const Building& b = S.buildings[i];
            const auto& bt = T.buildings[b.type];
            if (b.state == 17 || isWall(b)) continue;
            ++buildings;
            yard = yard || (bt.specialBehavior == building_behaviour::kConstructionYard && !isSite(b));
            if (bt.primaryWeapon < 0 || isSite(b) || cheb((b.tileX + b.maxX) / 2, (b.tileY + b.maxY) / 2, hx, hy) > R) continue;
            const std::int64_t hp = std::max<std::int64_t>(bt.hitPoints, 1);
            defence += std::max<std::int64_t>(bt.costBuild, 50) * std::clamp<std::int64_t>(b.health, 0, hp) / hp;
        }
        return true;
    }
    // True: the army turned back (phase 6).
    bool checkHomeDefence(std::uint32_t now) {
        if (members.empty() || a.phase == 6) return false;
        int ax = 0, ay = 0, buildings = 0;
        std::int64_t threat = 0, defence = 0;
        bool yard = false;
        if (!baseAttacked(ax, ay, threat, defence, buildings, yard) || threat < kDefendMin || threat <= defence) return false;
        if (a.phase >= 3) {  // at the staging point or in the assault: only when the base is about to be lost
            if (!(threat > 3 * defence && (buildings <= 2 || !yard))) return false;
        } else if (a.phase == 2) {
            int cx = 0, cy = 0, hx = 0, hy = 0;
            armyCentre(cx, cy);
            sideCentre(s, hx, hy);
            const std::int64_t hx2 = cx - hx, hy2 = cy - hy, tx2 = cx - a.targetX, ty2 = cy - a.targetY;
            const std::int64_t dh = hx2 * hx2 + hy2 * hy2, dt = tx2 * tx2 + ty2 * ty2;
            if (dh >= dt) return false;
        }
        dissolveFlanks();
        a.resumePhase = a.phase == 1 ? 1 : 0;
        a.phase = 6;
        a.defendTick = now;
        ++a.defences;
        defend(now, ax, ay);
        return true;
    }
    void defend(std::uint32_t now, int ax, int ay) {
        for (Unit* u : members) {
            if (u->state == UnitState::AttackingUnit || u->state == UnitState::AttackingBuilding) continue;
            const AttackMove* r = record(*u);
            if (r && cheb(r->destX, r->destY, ax, ay) <= 2) continue;
            if (u->state == UnitState::Moving || u->state == UnitState::Idle || u->state == UnitState::Guarding)
                w.orderAttackMove(s, u->index, ax, ay);
        }
        (void)now;
    }
    // Phase 6: fight the attackers at the base; resume the plan once they are gone.
    void homeDefence(std::uint32_t now) {
        int ax = 0, ay = 0, buildings = 0;
        std::int64_t threat = 0, defence = 0;
        bool yard = false;
        if (baseAttacked(ax, ay, threat, defence, buildings, yard)) {
            a.defendTick = now;
            defend(now, ax, ay);
            return;
        }
        if (now - a.defendTick < kDefendQuiet) return;
        if (a.resumePhase == 1 && targetValid()) {
            a.phase = 1;  // (the gather goes on; its timers kept running)
            for (Unit* u : members) w.cancelAttackMove(s, u->index);
        } else {
            regroup(End::Other);
        }
    }

    // ---- Harvester raids (ROADMAP 0.0.7 item 5: Hard raids harvesters while the main wave gathers) ----
    static constexpr std::uint32_t kRaidEvery = 3000, kRaidTime = 2400;
    // The enemy harvester nearest (x, y) that no enemy armed building covers and no enemy army guards.
    bool raidTarget(int x, int y, std::int64_t own, int& hs, int& hi) const {
        std::int64_t bd = -1;
        for (int o = 0; o < kMaxSides; ++o) {
            if (o == s || w.diplomacy_[s & 7][o] != 1) continue;
            const Side& O = w.sides_[o];
            for (int i = O.firstUnit; i != -1; i = O.nextObject(i)) {
                const Unit& u = O.units[i];
                if (u.state == UnitState::Dead || (u.flags & (unit_flags::kExcluded | unit_flags::kFlying | unit_flags::kCarried)) ||
                    T.units[u.type].specialBehavior != behaviour::kHarvester)
                    continue;
                if (gunsAt(u.blockFromX, u.blockFromY, 7) > 0 || outweighs(threatAt(u.blockFromX, u.blockFromY, 7), own, 8))
                    continue;
                const std::int64_t ex = u.blockFromX - x, ey = u.blockFromY - y, d = ex * ex + ey * ey;
                if (bd < 0 || d < bd) { bd = d; hs = o; hi = i; }
            }
        }
        return bd >= 0;
    }
    void raid(std::uint32_t now) {
        if (difficulty() < 2 && a.raidGroup < 0) return;
        if (a.raidGroup >= 0) {
            std::vector<Unit*> raiders;
            for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
                if (S.units[i].groupId == static_cast<std::uint8_t>(a.raidGroup) && S.units[i].state != UnitState::Dead)
                    raiders.push_back(&S.units[i]);
            int cx = 0, cy = 0;
            for (const Unit* u : raiders) { cx += u->blockFromX; cy += u->blockFromY; }
            if (!raiders.empty()) { cx /= static_cast<int>(raiders.size()); cy /= static_cast<int>(raiders.size()); }
            const std::int64_t own = std::max<std::int64_t>(strengthOf(raiders), 1);
            int hs = -1, hi = -1;
            const bool over = raiders.empty() || now - a.raidTick >= kRaidTime ||
                              outweighs(threatAt(cx, cy, 7) + gunsAt(cx, cy, 7), own, 10) || !raidTarget(cx, cy, own, hs, hi);
            if (over) {
                const int nu = aiB(kNewUnitsGroup);
                const int back = a.phase <= 1 ? a.group : (nu >= 1 && nu < 32 ? nu : a.group);
                for (Unit* u : raiders) {
                    u->groupId = static_cast<std::uint8_t>(back);
                    w.orders_.push_back({World::Order::Move, s, u->index, a.rallyX, a.rallyY});
                }
                freeGroup(a.raidGroup);
                return;
            }
            for (Unit* u : raiders)
                if (u->state != UnitState::AttackingUnit) w.orderAttackUnit(s, u->index, hs, hi);
            return;
        }
        if (a.phase != 1 || now - a.raidTick < kRaidEvery || a.ready < 2 * kMinWave) return;
        a.raidTick = now;
        std::vector<Unit*> pick;
        for (Unit* u : members)
            if (pick.size() < 3 && rank(*u) == 1 && cheb(u->blockFromX, u->blockFromY, a.rallyX, a.rallyY) <= kForwardRadius)
                pick.push_back(u);
        if (pick.size() < 2) return;
        int hs = -1, hi = -1;
        if (!raidTarget(a.rallyX, a.rallyY, strengthOf(pick), hs, hi)) return;
        a.raidGroup = allocGroup();
        if (a.raidGroup < 0) return;
        for (Unit* u : pick) {
            w.cancelAttackMove(s, u->index);
            u->groupId = static_cast<std::uint8_t>(a.raidGroup);
            w.orderAttackUnit(s, u->index, hs, hi);
        }
        collect();
    }

    // Outmatched on the way or at the staging point (enemy armed units around the army - each flank on its own -
    // worth more than the march ratio of it, 1.3x on Normal; teammates' units there count with it): fall back instead
    // of feeding the units in. A committed wave (item 3) falls back only after losing 70 % of its units and
    // outweighed.
    bool outmatched() const {
        const int nf = std::max<int>(a.flanks, 1);
        for (int k = 0; k < nf; ++k) {
            const auto v = a.flanks ? flankMembers(k) : members;
            if (v.empty()) continue;
            std::int64_t sx = 0, sy = 0;
            for (const Unit* u : v) { sx += u->blockFromX; sy += u->blockFromY; }
            const int cx = static_cast<int>(sx / std::int64_t(v.size())), cy = static_cast<int>(sy / std::int64_t(v.size()));
            // (a flank counts half the wave's strength with its own: the flanks arrive together)
            const std::int64_t all = strengthOf(members), threat = threatAt(cx, cy, kThreatRadius + 2);
            const std::int64_t own = (a.flanks ? (strengthOf(v) + all) / 2 : strengthOf(v)) + alliesAt(cx, cy, kThreatRadius + 2);
            if (a.committed) {
                if (static_cast<int>(members.size()) * 10 < a.launched * 3 && outweighs(threat, all, 10)) return true;
            } else if (outweighs(threat, own, marchRatio())) {
                return true;
            }
        }
        return false;
    }

    // The other squads retain their own targets and defence duties.
    // Send at most half the available field force, never the base guard.
    void returnSupportUnit(Unit& u) {
        u.groupId = std::uint8_t(aiB(kNewUnitsGroup));
        w.cancelAttackMove(s, u.index);
        if (u.state == UnitState::Dead || u.health <= 0 ||
            (u.flags & (unit_flags::kExcluded | unit_flags::kCarried | unit_flags::kDeviated)) ||
            u.state == UnitState::MovingToRepairPad || u.state == UnitState::Repairing ||
            u.state == UnitState::LeavingRepairPad) return;
        int x = a.rallyX, y = a.rallyY;
        if (a.phase == 0 || !passable(x, y)) {
            if (!sideCentre(s, x, y)) return;
            nearestCell(x, y, 8, [&](int tx, int ty) { return passable(tx, ty); });
        }
        if (passable(x, y)) w.orderMove(s, u.index, x, y);
    }

    void releaseSupport(AllyPlan& p) {
        if (p.group >= 1 && p.group < 32) {
            for (int i = S.firstUnit; i >= 0; i = S.nextObject(i)) {
                Unit& u = S.units[i];
                if (int(u.groupId) != p.group) continue;
                returnSupportUnit(u);
            }
            freeGroup(p.group);
        }
        p.task = AllyCommand::None;
        p.by = -1;
        p.since = 0;
        p.x = p.y = 0;
        p.leader = kNoIndex;
        p.recalled = false;
    }

    bool support(std::uint32_t now) {
        using C = AllyCommand;
        AllyPlan& p = w.allyPlans_[s];
        if (p.aidSent && now - p.lastAid >= AllyPlan::kAid) {
            p.lastAid = 0;
            p.aidSent = false;
        }
        if (p.training != C::None && (!w.canAskAlly(p.trainFor, s) || now - p.trainSince >= AllyPlan::kTraining))
            p.stopTraining();
        if (p.task == C::None && p.by == -1 && p.group == -1) return false;
        if (p.task == C::None || !w.canAskAlly(p.by, s) || now - p.since >= AllyPlan::kDuty) {
            releaseSupport(p);
            return false;
        }
        if (p.task == C::Retreat) {
            // Call back the wave once, including any detached squad. Let
            // it defend itself at home before allowing another launch.
            if (p.group >= 0) {
                const int by = p.by;
                const auto since = p.since;
                releaseSupport(p);
                p.task = C::Retreat;
                p.by = by;
                p.since = since;
            }
            if (!p.recalled) {
                collect();
                regroup();
                p.recalled = true;
            }
            if (now - p.since < 375) return true;
            releaseSupport(p);
            return false;
        }
        if (p.task == C::GuardBase && !sideCentre(p.by, p.x, p.y)) {
            releaseSupport(p);
            return false;
        }
        const bool escort = p.task == C::Follow || p.task == C::Escort;
        if (escort) {
            p.leader = w.allyLeader(p.by, p.task, p.x, p.y, p.leader);
            if (p.leader == kNoIndex) {
                releaseSupport(p);
                return false;
            }
            const auto& u = w.sides_[p.by].units[p.leader];
            if (!(u.flags & unit_flags::kCarried)) {
                p.x = u.blockFromX;
                p.y = u.blockFromY;
            }
        }
        if (p.group < 0) p.group = allocGroup();
        if (p.group < 0) return false;

        std::vector<Unit*> squad, spare;
        for (int i = S.firstUnit; i >= 0; i = S.nextObject(i)) {
            Unit& u = S.units[i];
            if (u.state == UnitState::Dead || u.health <= 0) continue;
            if (int(u.groupId) == p.group) squad.push_back(&u);
            else if ((int(u.groupId) == a.group || u.groupId == aiB(kNewUnitsGroup)) &&
                     u.state != UnitState::AttackingUnit && u.state != UnitState::AttackingBuilding &&
                     !(u.flags & unit_flags::kDeviated) && eligible(u)) spare.push_back(&u);
        }
        const int cap = p.task == C::Attack ? 6 : escort ? 3 : 4;
        const int want = std::min(cap, int(squad.size() + spare.size()) / 2);
        // A follow-up request may change an attack into a smaller escort.
        while (int(squad.size()) > cap) {
            returnSupportUnit(*squad.back());
            squad.pop_back();
        }
        // Keep members until the assignment ends. Replacing the slowest
        // soldier every refresh would leave a trail of scattered units.
        for (Unit* u : spare) {
            if (int(squad.size()) >= want) break;
            u->groupId = std::uint8_t(p.group);
            squad.push_back(u);
        }
        if (squad.empty()) return false;
        int cx = p.x, cy = p.y;
        if (escort) {
            // Stay to one side to keep a refinery entrance or convoy clear.
            cx += cx > w.width_ / 2 ? -3 : 3;
        }
        auto slots = formation(squad, cx, cy, a.targetX, a.targetY);
        for (std::size_t i = 0; i < squad.size(); ++i) {
            Unit& u = *squad[i];
            if ((u.flags & (unit_flags::kExcluded | unit_flags::kDeviated)) || u.state == UnitState::MovingToRepairPad ||
                u.state == UnitState::Repairing || u.state == UnitState::LeavingRepairPad) continue;
            auto [x,y] = slots[i];
            if (escort && cheb(x, y, p.x, p.y) <= 1)
                nearestCell(x, y, 4, [&](int tx, int ty){ return cheb(tx, ty, p.x, p.y) >= 2 && passable(tx, ty); });
            if (escort && cheb(u.blockFromX, u.blockFromY, p.x, p.y) <= 4 && !record(u)) continue;
            if (u.state == UnitState::Moving && !record(u)) w.orderAttackMove(s, u.index, x, y);
            else sendTo(u, x, y);
        }
        return false;
    }

    void update() {
        if (((w.gameTicks_ + static_cast<std::uint32_t>(s) * 4) % kRefresh) != 0) return;
        if (!ensureGroup()) return;
        if (support(w.gameTicks_)) return;
        if (a.phase <= 1 || a.phase == 6) absorb();  // (units built during a wave wait in the new-units group for the next one)
        collect();
        const std::uint32_t now = w.gameTicks_;
        if (a.phase == 0) {
            startGather();
            if (a.phase == 0) return;
        }
        raid(now);
        if (a.phase == 1 && !targetValid()) startGather();
        if (checkHomeDefence(now)) return;
        if (a.phase == 6) {
            homeDefence(now);
            return;
        }
        if (a.phase >= 2 && (!targetValid() || members.empty())) {
            regroup(a.targetSide >= 0 && !sideAlive(a.targetSide) ? End::Won : End::Other);
            return;
        }
        if (a.phase >= 2 && a.phase != 3 && outmatched()) {
            regroup(End::Fallback);
            return;
        }
        switch (a.phase) {
        case 1: gather(now); return;
        case 2:
            if (a.flanks ? marchFlanks(now) : march(now, a.stageX, a.stageY)) {
                a.phase = 4;
                a.phaseTick = now;
                a.stageReady = 0;
            }
            return;
        case 4: hold(now); return;
        case 5: {
            // Contact (a member fighting within 12 tiles of the target) on the last stretch starts the assault at once:
            // marching on in rows would stall behind the front row's fight and leave the back rows waiting (owner
            // 2026-12-05, from the video). With flanks: each flank marches from its own staging point.
            bool contact = false;
            for (const Unit* u : members)
                if ((u->state == UnitState::AttackingUnit || u->state == UnitState::AttackingBuilding) &&
                    cheb(u->blockFromX, u->blockFromY, a.targetX, a.targetY) <= 12)
                    contact = true;
            bool there = contact;
            if (!contact) {
                if (a.flanks) {
                    there = true;
                    for (int k = 0; k < a.flanks; ++k) {
                        const auto v = flankMembers(k);
                        bool done = false;
                        if (k == 0) {
                            done = march(now, v, a.wpX, a.wpY, a.legTick, a.targetX, a.targetY);
                        } else {
                            ModernAiArmy::Flank& f = a.flank[static_cast<std::size_t>(k - 1)];
                            done = march(now, v, f.wpX, f.wpY, f.legTick, a.targetX, a.targetY);
                        }
                        there = there && done;
                    }
                } else {
                    there = march(now, a.targetX, a.targetY);
                }
            }
            if (there) {
                dissolveFlanks();  // the flanks are at the base from their sides: one assault from here
                a.phase = 3;
                a.phaseTick = now;
                int arrived = 0, ax = 0, ay = 0;  // (statistics: members within 10 tiles of the army's centre)
                armyCentre(ax, ay);
                for (const Unit* u : members)
                    if (cheb(u->blockFromX, u->blockFromY, ax, ay) <= 10) ++arrived;
                a.arrived = arrived;
                assault();
            }
            return;
        }
        case 3:
            if (assaultLost()) {
                regroup(End::Fallback);
                return;
            }
            if (now - a.phaseTick >= kAssaultTimeout) {
                regroup(End::Other);
                return;
            }
            assault();
            return;
        default: return;
        }
    }

    // The assault is lost where the army stands: the defenders around it (armed units + armed buildings) outweigh what
    // is left of it by 1.6x (Easy 1.3x, Hard 2x), or 70 % of the wave is gone and the defenders outweigh the rest.
    // Winning (or nobody left to fight) keeps it going, however many units it lost on the way. A committed wave
    // (item 3) only stops on the second rule.
    bool assaultLost() const {
        int cx = 0, cy = 0;
        armyCentre(cx, cy);
        const std::int64_t own = strengthOf(members) + alliesAt(cx, cy, kThreatRadius + 2);
        const std::int64_t threat = threatAt(cx, cy, kThreatRadius + 2) + gunsAt(cx, cy, kThreatRadius + 2);
        if (!a.committed && outweighs(threat, own, assaultRatio())) return true;
        return static_cast<int>(members.size()) * 10 < a.launched * 3 && outweighs(threat, own, 10);
    }

    // Attack-move every member that is not fighting onto the target's building nearest to the army
    // (no building left: its unit nearest to the army). 0.0.7 (item 4): a building the enemy's army stands next to
    // (its armed units within 6 tiles worth more than the member) counts as 8 tiles farther, a refinery as 3/4 of its
    // distance, so the wave goes for outlying buildings and the economy before the guarded core.
    void assault() {
        int cx = 0, cy = 0;
        armyCentre(cx, cy);
        const Side& O = w.sides_[a.targetSide & 7];
        int tx = -1, ty = -1;
        std::int64_t bd = 0;
        for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
            const Building& b = O.buildings[i];
            if (b.state == 17 || isWall(b)) continue;
            const int bx = (b.tileX + b.maxX) / 2, by = (b.tileY + b.maxY) / 2;
            const std::int64_t d = static_cast<std::int64_t>(bx - cx) * (bx - cx) + static_cast<std::int64_t>(by - cy) * (by - cy);
            if (tx < 0 || d < bd) { tx = bx; ty = by; bd = d; }
        }
        if (tx < 0)
            for (int i = O.firstUnit; i != -1; i = O.nextObject(i)) {
                const Unit& u = O.units[i];
                if (u.state == UnitState::Dead || (u.flags & (unit_flags::kExcluded | unit_flags::kFlying))) continue;
                const std::int64_t d = static_cast<std::int64_t>(u.blockFromX - cx) * (u.blockFromX - cx) +
                                       static_cast<std::int64_t>(u.blockFromY - cy) * (u.blockFromY - cy);
                if (tx < 0 || d < bd) { tx = u.blockFromX; ty = u.blockFromY; bd = d; }
            }
        if (tx < 0) return;
        a.targetX = tx;
        a.targetY = ty;
        // Guarded buildings (computed once per refresh: the enemy's armed units within 6 tiles).
        std::vector<std::int64_t> guard;
        for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
            const Building& b = O.buildings[i];
            if (static_cast<std::size_t>(i) >= guard.size()) guard.resize(static_cast<std::size_t>(i) + 1, 0);
            if (b.state == 17 || isWall(b)) continue;
            guard[static_cast<std::size_t>(i)] = threatAt((b.tileX + b.maxX) / 2, (b.tileY + b.maxY) / 2, 6);
        }
        // A member that is not fighting attacks the target's building nearest to IT (an attack-move to the building's
        // tile left the units that arrived, or were blocked behind the others, standing on guard next to the base:
        // a guard does not fire at buildings; owner 2026-12-05, from the video). No building left: attack-move.
        for (Unit* u : members) {
            if (u->state == UnitState::AttackingUnit || u->state == UnitState::AttackingBuilding) continue;
            int bi = -1;
            std::int64_t best = 0, bestRaw = 0;
            const std::int64_t mine = strength(*u);
            if (T.units[u->type].primaryWeapon != -1 &&
                (u->state == UnitState::Idle || u->state == UnitState::Guarding || u->state == UnitState::Moving))
                for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
                    const Building& b = O.buildings[i];
                    if (b.state == 17 || isWall(b)) continue;
                    const int bx = (b.tileX + b.maxX) / 2, by = (b.tileY + b.maxY) / 2;
                    const std::int64_t raw = static_cast<std::int64_t>(bx - u->blockFromX) * (bx - u->blockFromX) +
                                             static_cast<std::int64_t>(by - u->blockFromY) * (by - u->blockFromY);
                    std::int64_t d = raw;
                    if (T.buildings[b.type].specialBehavior == building_behaviour::kRefinery) d = d * 3 / 4;
                    if (guard[static_cast<std::size_t>(i)] > mine) d += 8 * 8 + 16 * static_cast<std::int64_t>(isqrt(raw));
                    if (bi < 0 || d < best) { bi = i; best = d; bestRaw = raw; }
                }
            // (one still walking in on its attack-move keeps it - it fights the defenders on the way - until it is close)
            if (bi >= 0 && u->state == UnitState::Moving && bestRaw > 8 * 8) bi = -1;
            if (bi >= 0) {
                w.cancelAttackMove(s, u->index);
                w.orderAttackBuilding(s, u->index, a.targetSide & 7, bi);
            } else {
                sendTo(*u, tx, ty);
            }
        }
    }
};

int World::modernWaveWant(int side) const {
    World& self = const_cast<World&>(*this);  // (the controller only reads here)
    ModernAiController m{self, side & 7, self.sides_[side & 7], self.ai_[side & 7], self.modernArmies_[side & 7], rules_.templates->bin,
                         {}, {}};
    return m.waveWant();
}

void World::modernAiUpdate(int side) {
    ModernAiController m{*this, side & 7, sides_[side & 7], ai_[side & 7], modernArmies_[side & 7], rules_.templates->bin, {},
                         {}};
    m.update();
}

}  // namespace d2k::game
