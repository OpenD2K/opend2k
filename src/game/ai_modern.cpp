// "AI: Modern" (NOT ORIGINAL; a per-game rule, World::modernAi(); re/notes/ai.md "Modern AI (not original)").
//
// The original computer player (ai.cpp) attacks with DoAttackBuildings: every TimeBetweenBuildingAttacks it splits a
// share of its new units into a group aimed at one building, so the army arrives in a trickle of 1-3 units that a few
// turrets hold off forever. With the rule on, DoAI calls modernAiUpdate instead of DoAttackBuildings (everything else -
// base building, economy, harvesters, repairs, base defence, special weapons, starport - stays the original AI):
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
//      that meets enemy armed units worth more than 1.3x of it (1.6x in the assault) falls back to regroup.
//   5. Assault (phase 3): attack-moves onto the target's buildings (the nearest to the army first) until the army has
//      lost 70 % of the units it launched with, the target side is gone, or kAssaultTimeout; then the survivors regroup
//      at the home rally point and the next wave gathers.
//
// Deterministic: integers only, the game RNG (World::rng_) only, decisions in pool-list / index order, no containers
// keyed by pointers. The army state is saved (World::modernArmies_, rules tail v15/v16); everything else is recomputed
// from the world on each refresh, so a loaded game continues identically. With the rule off nothing here runs.

#include "game/world.hpp"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <queue>

namespace d2k::game {

using namespace cell_flags;

namespace {

// CAI group bytes (ai.cpp, re/notes/ai.md §2).
constexpr std::size_t kGroups = 0x2c, kGroupSize = 0x2c;
constexpr std::size_t gTargetIndex = 0x02, gTask = 0x1c, gSub = 0x1d, gFlags = 0x20, gUsed = 0x26, gMode = 0x27;
constexpr std::size_t kNewUnitsGroup = 0x1d3c, kDefendGroup = 0x1d07, kGuardBase = 0x1d, kAreaCount = 0x1d51;

constexpr std::uint32_t kRefresh = 32;               // ticks between two refreshes of one side's army
constexpr int kStageMargin = 3;                      // tiles beyond the longest reach of the target's armed buildings
constexpr int kLegLength = 4;                        // tiles per march leg
constexpr int kBaseMargin = 6;                       // tiles beyond the target's outermost building
constexpr int kMinStageDistance = 10;                // tiles from the target base centre at least
constexpr int kRallyMargin = 4;                      // home rally point: tiles beyond our outermost building
constexpr int kMinRallyDistance = 6;                 // tiles from our base centre at least
constexpr int kMinWave = 4;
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

int World::modernArmySize(int side) const {
    const ModernAiArmy& a = modernArmies_[side & 7];
    if (a.group < 0) return 0;
    const Side& S = sides_[side & 7];
    int n = 0;
    for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
        if (S.units[i].groupId == static_cast<std::uint8_t>(a.group) && S.units[i].state != UnitState::Dead) ++n;
    return n;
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
    if (!modernAi_ || isHuman(attacker.side) || !ai_[attacker.side & 7].enabled()) return false;
    const ModernAiArmy& a = modernArmies_[attacker.side & 7];
    return a.ignoreHarvesters && a.group >= 0 && attacker.groupId == static_cast<std::uint8_t>(a.group) &&
           unitTemplate(target).specialBehavior == behaviour::kHarvester;
}

void World::modernAiRelease(int side) {
    ModernAiArmy& a = modernArmies_[side & 7];
    if (a.group < 0) return;
    Side& S = sides_[side & 7];
    for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
        if (S.units[i].groupId == static_cast<std::uint8_t>(a.group)) cancelAttackMove(side, i);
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
    std::vector<Unit*> members;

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
        if ((range >> 5) >= 6) return 3;
        return t.hitPoints < 180 ? 1 : 2;
    }

    bool ensureGroup() {
        if (a.group >= 1 && a.group < 32 && grp(a.group, gUsed)) return true;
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
            a.group = g;
            return true;
        }
        return false;
    }

    int countGroup(int g) const {
        int n = 0;
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
            if (S.units[i].groupId == static_cast<std::uint8_t>(g) && S.units[i].state != UnitState::Dead) ++n;
        return n;
    }

    // New combat units join the army once the original base defence has its share: the defend group holds
    // 4 / 6 / 8 units (by difficulty), or the new-units pool has twice that waiting, or there is no defend area.
    void absorb() {
        const int nu = aiB(kNewUnitsGroup);
        int waiting = 0;
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i))
            if (S.units[i].groupId == static_cast<std::uint8_t>(nu) && eligible(S.units[i])) ++waiting;
        if (waiting == 0) return;
        const int reserve = 4 + 2 * std::clamp(w.sideDifficulty(s), 0, 2);
        const int dg = aiB(kDefendGroup);
        const bool defended = aiB(kGuardBase) == 0 || aiB(kAreaCount) == 0 || dg == 0xff ||
                              countGroup(dg) >= reserve || waiting > 2 * reserve;
        if (!defended) return;
        int have = countGroup(a.group);
        for (int i = S.firstUnit; i != -1 && have < kMaxArmy; i = S.nextObject(i)) {
            Unit& u = S.units[i];
            if (u.groupId != static_cast<std::uint8_t>(nu) || !eligible(u)) continue;
            u.groupId = static_cast<std::uint8_t>(a.group);
            ++have;
        }
    }

    void collect() {
        members.clear();
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i)) {
            Unit& u = S.units[i];
            if (u.groupId == static_cast<std::uint8_t>(a.group) && u.state != UnitState::Dead) members.push_back(&u);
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
    // Strength of the enemies' armed ground units within r tiles (Chebyshev) of (x, y).
    std::int64_t threatAt(int x, int y, int r) const {
        std::int64_t n = 0;
        for (int o = 0; o < kMaxSides; ++o) {
            if (o == s || w.diplomacy_[s & 7][o] != 1) continue;
            const Side& O = w.sides_[o];
            for (int i = O.firstUnit; i != -1; i = O.nextObject(i)) {
                const Unit& u = O.units[i];
                if (cheb(u.blockFromX, u.blockFromY, x, y) <= r && hostileArmed(u)) n += strength(u);
            }
        }
        return n;
    }
    // The enemy outweighs `own` by more than num/10 (num 6: "too strong to wait next to", 13+: "retreat").
    static bool outweighs(std::int64_t threat, std::int64_t own, int num) {
        return threat > 0 && threat * 10 > std::max<std::int64_t>(own, 1) * num;
    }

    // Target side + staging point. False: no enemy left.
    bool chooseTarget() {
        int ts = w.aiBestSideToAttack(s);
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

    // The staging point, where the wave gathers before the assault: near the target base, outside the reach of its
    // armed buildings (+ kStageMargin) and outside the base itself, preferring the side that faces our base, and
    // never where the enemy has massed more than 6/10 of our army's strength in armed units (the player waiting
    // there with an army: the AI stays away and picks another spot). Candidates: 16 directions on three rings
    // around the target base. No quiet spot: the wave gathers at the home rally point (and tries again later).
    // The home rally point (just outside our base, towards the staging point) is where the wave gathers first.
    void placeStage() {
        int hx = 0, hy = 0;
        if (!sideCentre(s, hx, hy)) {
            if (!members.empty()) armyCentre(hx, hy);
            else { hx = a.targetX; hy = a.targetY; }
        }
        struct Gun { int x, y, reach; };
        std::vector<Gun> guns;
        for (int o = 0; o < kMaxSides; ++o) {
            if (o == s || w.diplomacy_[s & 7][o] != 1) continue;
            const Side& O = w.sides_[o];
            for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
                const Building& b = O.buildings[i];
                const auto& bt = T.buildings[b.type];
                if (b.state == 17 || bt.primaryWeapon < 0) continue;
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
        int baseR2 = 0;
        {
            const Side& O = w.sides_[a.targetSide & 7];
            for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
                const Building& b = O.buildings[i];
                if (b.state == 17 || isWall(b)) continue;
                const int bx = (b.tileX + b.maxX) / 2 - a.targetX, by = (b.tileY + b.maxY) / 2 - a.targetY;
                baseR2 = std::max(baseR2, bx * bx + by * by);
            }
        }
        const int minDist = std::max(kMinStageDistance, static_cast<int>(isqrt(baseR2)) + kBaseMargin);
        // Reachable from home (drivable, 8-connected).
        int ox = std::clamp(hx, 0, w.width_ - 1), oy = std::clamp(hy, 0, w.height_ - 1);
        const bool haveReach = nearestCell(ox, oy, 24, [&](int x, int y) { return passable(x, y); });
        const auto reach = haveReach ? flood(ox, oy, -1) : std::vector<std::uint8_t>{};
        auto ok = [&](int x, int y) {
            return w.inBounds(x, y) && (haveReach ? reach[static_cast<std::size_t>(y) * w.width_ + x] != 0 : passable(x, y));
        };
        const std::int64_t own = std::max<std::int64_t>(strengthOf(members), 1);
        static constexpr int kDir[16][2] = {{1000, 0},   {924, 383},   {707, 707},   {383, 924},  {0, 1000},  {-383, 924},
                                            {-707, 707}, {-924, 383},  {-1000, 0},   {-924, -383}, {-707, -707}, {-383, -924},
                                            {0, -1000},  {383, -924},  {707, -707},  {924, -383}};
        bool found = false;
        int px = 0, py = 0;
        std::int64_t best = 0;
        for (int ring = 0; ring < 3; ++ring) {
            const int r = minDist + ring * 4;
            for (const auto& d : kDir) {
                int x = a.targetX + d[0] * r / 1000, y = a.targetY + d[1] * r / 1000;
                if (!w.inBounds(x, y) || !nearestCell(x, y, 3, ok) || !safe(x, y)) continue;
                const std::int64_t th = threatAt(x, y, kThreatRadius);
                if (outweighs(th, own, 6)) continue;
                const std::int64_t ex = x - hx, ey = y - hy;
                // Nearest to our base, a quieter spot preferred (each enemy unit nearby makes it look farther).
                const std::int64_t score = (ex * ex + ey * ey) * (own + 4 * th) / own;
                if (!found || score < best) {
                    found = true;
                    px = x;
                    py = y;
                    best = score;
                }
            }
        }
        // Home rally point: towards the staging point (else the target), just outside our base.
        int ownR2 = 0;
        for (int i = S.firstBuilding; i != -1; i = S.nextObject(i)) {
            const Building& b = S.buildings[i];
            if (b.state == 17 || isWall(b)) continue;
            const int bx = (b.tileX + b.maxX) / 2 - hx, by = (b.tileY + b.maxY) / 2 - hy;
            ownR2 = std::max(ownR2, bx * bx + by * by);
        }
        const int dx = (found ? px : a.targetX) - hx, dy = (found ? py : a.targetY) - hy;
        const int len = static_cast<int>(isqrt(static_cast<std::int64_t>(dx) * dx + static_cast<std::int64_t>(dy) * dy));
        const int rallyDist = std::min(std::max(kMinRallyDistance, static_cast<int>(isqrt(ownR2)) + kRallyMargin), len / 2);
        int rx = std::clamp(hx + (len ? dx * rallyDist / len : 0), 0, w.width_ - 1);
        int ry = std::clamp(hy + (len ? dy * rallyDist / len : 0), 0, w.height_ - 1);
        const int far = std::max(w.width_, w.height_);
        if (!nearestCell(rx, ry, far, ok)) { rx = ox; ry = oy; }
        if (!found) { px = rx; py = ry; }
        if (px != a.stageX || py != a.stageY) a.stageTick = w.gameTicks_;
        a.stageX = px;
        a.stageY = py;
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
    // cannot be reached, at the reachable cell nearest it.
    std::vector<std::pair<int, int>> route(int fx, int fy, int tx, int ty) const {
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
                    const std::int32_t nc = c + (dx && dy ? 14 : 10) + narrowCost(nx, ny);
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

    void startGather() {
        a.phase = chooseTarget() ? 1 : 0;
        a.phaseTick = w.gameTicks_;
        a.peak = 0;
        a.peakTick = w.gameTicks_;
    }

    bool hasRepairPad() const {
        const Side& sd = w.sides_[s];
        for (int i = sd.firstBuilding; i != -1; i = sd.nextObject(i))
            if (T.buildings[sd.buildings[i].type].specialBehavior == building_behaviour::kRepairPad) return true;
        return false;
    }

    // After an assault, a lost target or a retreat: pick the next target (and a quiet staging point) and walk the
    // survivors back to the home rally point with plain moves. Vehicles below 2/3 health go to a repair pad first
    // (when the side has one; owner 2026-12-05); the gather waits for them like for any member not yet on its slot.
    void regroup() {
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
    // another spot (cool-down kStageCooldown). True: it moved.
    bool avoidStageThreat(std::uint32_t now) {
        if (now - a.stageTick < kStageCooldown) return false;
        if (!stageAtHome() && !outweighs(threatAt(a.stageX, a.stageY, kThreatRadius), strengthOf(members), 6)) return false;
        const int ox = a.stageX, oy = a.stageY;
        placeStage();
        a.stageTick = now;
        return ox != a.stageX || oy != a.stageY;
    }

    // Phase 1: the wave gathers in rows at the home rally point (inside our own defences) until it is complete.
    void gather(std::uint32_t now) {
        avoidStageThreat(now);
        const auto slot = formation(members, a.rallyX, a.rallyY, a.stageX, a.stageY);
        for (std::size_t i = 0; i < members.size(); ++i) sendTo(*members[i], slot[i].first, slot[i].second);
        const int ready = onSlot(members, slot, false);
        if (ready > a.peak) {
            a.peak = ready;
            a.peakTick = now;
        }
        const int want = World::modernWaveSize(w.sideDifficulty(s));
        const std::uint32_t waited = now - a.phaseTick;
        bool go = ready >= want || (waited >= kGatherTimeout && ready * 2 >= want) ||
                  (now - a.peakTick >= kStallTicks && ready >= kMinWave) || (waited >= kGatherHardTimeout && ready >= kMinWave);
        // Every spot near the target is held by a stronger army: wait at home (attack from here after the hard time-out).
        if (stageAtHome() && waited < kGatherHardTimeout) go = false;
        if (!go) return;
        // Members far from the rally point (stragglers) stay for the next wave.
        std::vector<Unit*> rest;
        for (Unit* u : members)
            if (cheb(u->blockFromX, u->blockFromY, a.rallyX, a.rallyY) > kForwardRadius) rest.push_back(u);
        launch(rest);
    }

    void launch(const std::vector<Unit*>& stay) {
        const int nu = aiB(kNewUnitsGroup);
        if (nu >= 1 && nu < 32 && nu != a.group)
            for (Unit* u : stay) u->groupId = static_cast<std::uint8_t>(nu);
        collect();
        a.phase = 2;
        a.phaseTick = a.legTick = w.gameTicks_;
        a.wpX = a.rallyX;
        a.wpY = a.rallyY;
        a.legsToStage = a.leg = 0;
        a.legs = 0;
        a.launched = static_cast<int>(members.size());
        a.arrived = 0;
        ++a.waves;
        a.ignoreHarvesters = static_cast<std::uint8_t>(w.rng_.next() & 1);
    }

    // Phases 2 / 5: the rows advance along the drivable route to (dx, dy) in legs of kLegLength cells. The next leg
    // starts when 3/4 of the army stand on their slots (or fight near them) or after kLegTimeout, so the army moves
    // at the pace of its slowest members. True: the army has reached the end of the route.
    bool march(std::uint32_t now, int dx, int dy) {
        const auto path = route(a.wpX, a.wpY, dx, dy);
        auto slot = formation(members, a.wpX, a.wpY, a.targetX, a.targetY);
        if (a.legTick != now) {
            const int n = static_cast<int>(members.size());
            if (onSlot(members, slot, true) * 4 >= n * 3 || now - a.legTick >= kLegTimeout) {
                if (path.size() <= 1) return true;
                const auto& p = path[std::min<std::size_t>(kLegLength, path.size() - 1)];
                a.wpX = p.first;
                a.wpY = p.second;
                a.legTick = now;
                ++a.leg;
                slot = formation(members, a.wpX, a.wpY, a.targetX, a.targetY);
            }
        }
        for (std::size_t i = 0; i < members.size(); ++i) sendTo(*members[i], slot[i].first, slot[i].second);
        return false;
    }

    // Phase 4: the whole wave waits in rows at the staging point (infantry facing the target) until (nearly) every
    // unit has arrived, then attacks together. A stronger enemy army turning up there: move to another spot.
    void hold(std::uint32_t now) {
        if (avoidStageThreat(now)) {
            a.phase = 2;  // march on to the new staging point
            a.legTick = now;
            return;
        }
        const auto slot = formation(members, a.stageX, a.stageY, a.targetX, a.targetY);
        for (std::size_t i = 0; i < members.size(); ++i) sendTo(*members[i], slot[i].first, slot[i].second);
        const int n = static_cast<int>(members.size());
        if (onSlot(members, slot, true) * 10 < n * 9 && now - a.phaseTick < kStageTimeout) return;
        // Not into a stronger army standing between us and the target.
        if (outweighs(threatAt((a.stageX + a.targetX) / 2, (a.stageY + a.targetY) / 2, kThreatRadius), strengthOf(members), 10) &&
            now - a.phaseTick < 2 * kStageTimeout)
            return;
        a.phase = 5;
        a.phaseTick = a.legTick = now;
        a.wpX = a.stageX;
        a.wpY = a.stageY;
    }

    void update() {
        if (((w.gameTicks_ + static_cast<std::uint32_t>(s) * 4) % kRefresh) != 0) return;
        if (!ensureGroup()) return;
        if (a.phase <= 1) absorb();  // (units built during a wave wait in the new-units group for the next one)
        collect();
        const std::uint32_t now = w.gameTicks_;
        if (a.phase == 0) {
            startGather();
            if (a.phase == 0) return;
        }
        if (a.phase == 1 && !targetValid()) startGather();
        if (a.phase >= 2 && (!targetValid() || members.empty())) {
            regroup();
            return;
        }
        if (a.phase >= 2) {
            // Outmatched on the way, at the staging point or in the assault (enemy armed units around the army worth
            // more than 1.3x / 1.6x of it): fall back instead of feeding the units in.
            int cx = 0, cy = 0;
            armyCentre(cx, cy);
            if (outweighs(threatAt(cx, cy, kThreatRadius + 2), strengthOf(members), a.phase == 3 ? 16 : 13)) {
                regroup();
                return;
            }
        }
        switch (a.phase) {
        case 1: gather(now); return;
        case 2:
            if (march(now, a.stageX, a.stageY)) {
                a.phase = 4;
                a.phaseTick = now;
            }
            return;
        case 4: hold(now); return;
        case 5: {
            // Contact (a member fighting within 12 tiles of the target) on the last stretch starts the assault at once: marching on in rows would
            // stall behind the front row's fight and leave the back rows waiting (owner 2026-12-05, from the video).
            bool contact = false;
            for (const Unit* u : members)
                if ((u->state == UnitState::AttackingUnit || u->state == UnitState::AttackingBuilding) &&
                    cheb(u->blockFromX, u->blockFromY, a.targetX, a.targetY) <= 12)
                    contact = true;
            if (contact || march(now, a.targetX, a.targetY)) {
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
            if (static_cast<int>(members.size()) * 10 < a.launched * 3 || now - a.phaseTick >= kAssaultTimeout) {
                regroup();
                return;
            }
            assault();
            return;
        default: return;
        }
    }

    // Attack-move every member that is not fighting onto the target's building nearest to the army
    // (no building left: its unit nearest to the army).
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
        // A member that is not fighting attacks the target's building nearest to IT (an attack-move to the building's
        // tile left the units that arrived, or were blocked behind the others, standing on guard next to the base:
        // a guard does not fire at buildings; owner 2026-12-05, from the video). No building left: attack-move.
        for (Unit* u : members) {
            if (u->state == UnitState::AttackingUnit || u->state == UnitState::AttackingBuilding) continue;
            int bi = -1;
            std::int64_t best = 0;
            if (T.units[u->type].primaryWeapon != -1 &&
                (u->state == UnitState::Idle || u->state == UnitState::Guarding || u->state == UnitState::Moving))
                for (int i = O.firstBuilding; i != -1; i = O.nextObject(i)) {
                    const Building& b = O.buildings[i];
                    if (b.state == 17 || isWall(b)) continue;
                    const int bx = (b.tileX + b.maxX) / 2, by = (b.tileY + b.maxY) / 2;
                    const std::int64_t d = static_cast<std::int64_t>(bx - u->blockFromX) * (bx - u->blockFromX) +
                                           static_cast<std::int64_t>(by - u->blockFromY) * (by - u->blockFromY);
                    if (bi < 0 || d < best) { bi = i; best = d; }
                }
            // (one still walking in on its attack-move keeps it - it fights the defenders on the way - until it is close)
            if (bi >= 0 && u->state == UnitState::Moving && best > 8 * 8) bi = -1;
            if (bi >= 0) {
                w.cancelAttackMove(s, u->index);
                w.orderAttackBuilding(s, u->index, a.targetSide & 7, bi);
            } else {
                sendTo(*u, tx, ty);
            }
        }
    }
};

void World::modernAiUpdate(int side) {
    ModernAiController m{*this, side & 7, sides_[side & 7], ai_[side & 7], modernArmies_[side & 7], rules_.templates->bin, {}};
    m.update();
}

}  // namespace d2k::game
