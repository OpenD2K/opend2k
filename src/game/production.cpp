// Production: build queues (one building, ten unit slots - one per factory kind - and one
// upgrade), costs and build speeds, the sidebar icon lists (prerequisites / tech level),
// building placement, selling, repairing, primary buildings, MCV deploy; plus the public
// economy/production API used by the UI. References: re/notes/economy.md.

#include "game/world.hpp"

#include "game/geometry.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <span>

namespace d2k::game {

using namespace cell_flags;
using namespace unit_flags;

namespace {
inline int px16(std::int32_t v) { return v / 65536; }
inline int div32(int v) { return v / 32; }
constexpr float kInvBuildDone = 1.0f / 23040.0f;  // 4.340278e-05 @0x4c93b8 (1/0x5a00 as float)

bool isSpecialWeapon(int beh) { return isPalacePower(beh); }  // palace / special units: built automatically, launched by order
std::uint8_t gid(const formats::TemplatesBin& T, int i) { return static_cast<std::uint8_t>(T.groupIds[i]); }

// The Imperial palace: Emperor-only, a stock tech level of -1 (never buildable), needs a research centre and an Imperial yard.
bool isImperialPalaceTemplate(const formats::BuildingTemplate& t) {
    return t.ownerHouse == (1u << 3) && t.techLevelBuild < 0 && t.prereq1BuildingGroup != -1 && t.prereq2BuildingGroup != -1 &&
           t.prereq2OwnerHouse == (1u << 3) && t.specialBehavior == 0;
}

// The Guard has no old template or palette entry. Use the local heavy tank for its track and crew rules,
// and the same research requirement as the other houses' special tanks. Missing slots or dependencies in
// a custom ruleset leave that ruleset alone. In particular, never turn a different unit into a Guard.
int appendImperialGuard(formats::Templates& t) {
    auto& b = t.bin;
    const int idx = b.unitCount, group = b.unitGroupCount, gun = b.weaponCount, hull = b.unitArtCount;
    if (idx >= formats::kMaxUnitTypes || group >= formats::kMaxUnitTypes || gun < 1 || gun >= formats::kMaxWeapons ||
        hull < 1 || hull > formats::kMaxUnitArt - 2 || static_cast<int>(t.unitArtFirstFrame.size()) <= hull + 1)
        return -1;
    constexpr unsigned emperor = 1u << kSkirmishEmperor;
    int tank = -1, factory = -1, lab = -1;
    for (int i = 0; i < idx; ++i) {
        const auto& u = b.units[i];
        if ((u.ownerHouse & emperor) && u.unitGroup < group && !u.isInfantry &&
            std::strncmp(b.unitGroupNames[u.unitGroup], "COMBAT_TANK", sizeof b.unitGroupNames[0]) == 0) tank = i;
    }
    for (int i = 0; i < b.buildingCount; ++i) {
        const auto& v = b.buildings[i];
        if (!(v.ownerHouse & emperor) || v.buildingGroup >= formats::kMaxBuildingTypes) continue;
        if (std::strncmp(b.buildingNames[i], "IMPERIAL HEAVY FACTORY", sizeof b.buildingNames[0]) == 0) factory = v.buildingGroup;
        if (std::strncmp(b.buildingNames[i], "HARKONNEN RESEARCH CENTRE", sizeof b.buildingNames[0]) == 0) lab = v.buildingGroup;
    }
    if (tank < 0 || lab < 0 || factory < 0) return -1;
    const int standard = b.units[tank].primaryWeapon;
    if (standard < 0 || standard >= gun) return -1;
    auto& u = b.units[idx];
    u = b.units[tank];
    u.ownerHouse = emperor;
    u.unitGroup = static_cast<std::uint8_t>(group);
    u.prereq1OwnerHouse = emperor;
    u.prereq1BuildingGroup = factory;
    u.prereq1UpgradesNeeded = 0;
    u.prereq2BuildingGroup = lab;
    u.techLevel = 6;
    u.cost = 1050;
    u.buildSpeed = 18;
    u.availableInStarport = 0;
    u.multiplayerOnly = 0;  // independent skirmish rule
    u.hitPoints = 4200;
    u.speed = 65536;
    u.primaryWeapon = static_cast<std::int8_t>(gun);
    u.secondaryWeapon = -1;
    u.primaryWeaponLongDelay = 62;
    b.weapons[gun] = b.weapons[standard];
    b.weapons[gun].damage = 450;
    u.unitArt = hull;
    u.barrelArt = hull + 1;
    for (int i = 0; i < 32; ++i) u.directionFrames[i] = static_cast<std::uint8_t>(i);
    for (int i = hull; i <= hull + 1; ++i) {
        b.unitArtAnimationFrames[i] = 1;
        b.unitArtDirectionFrames[i] = 32;
        // A renderer assigns its own two new strips. The simulation needs no image data.
        t.unitArtFirstFrame[i] = -1;
    }
    // Effects recognises "MM GUN" as a cannon, including the flash at the turret muzzle.
    std::snprintf(b.weaponNames[gun], sizeof b.weaponNames[gun], "130MM GUN");
    std::snprintf(b.unitNames[idx], sizeof b.unitNames[idx], "IMPERIAL GUARD TANK");
    std::snprintf(b.unitGroupNames[group], sizeof b.unitGroupNames[group], "IMPERIAL_GUARD_TANK");
    for (auto& h : t.unitHouseVersion[group]) h = idx;
    ++b.unitCount;
    ++b.unitGroupCount;
    ++b.weaponCount;
    b.unitArtCount += 2;
    return idx;
}
}  // namespace

// =======================================================================================
// The Sardaukar drop (not original; owner 2026-12-10, docs/play-as.md "Sardaukar drop")

// The skirmish / multiplayer Emperor's palace power, as a palace "unit" like the Fremen: a template appended to this
// world's own copy of the templates (the Sardaukar's art and icon, its own unit group, needs the Imperial palace, costs
// nothing, charges at kSardaukarDropBuildSpeed). Nothing changes when the data has no free unit / group slot, no
// Sardaukar or no Imperial palace.
std::shared_ptr<ImperialRoster> makeImperialRoster(const formats::Templates& base, bool withGuard) {
    const auto& B = base.bin;
    if (B.unitCount >= formats::kMaxUnitTypes || B.unitGroupCount >= formats::kMaxUnitTypes) return {};
    int sard = -1, palaceGroup = -1;
    for (int i = 0; i < B.unitCount; ++i)
        if (B.units[i].specialBehavior == behaviour::kSardaukar && (B.units[i].ownerHouse & (1u << kSkirmishEmperor)) && !B.units[i].multiplayerOnly)
            sard = i;
    for (int i = 0; i < B.buildingCount; ++i)
        if (isImperialPalaceTemplate(B.buildings[i])) palaceGroup = B.buildings[i].buildingGroup;
    if (sard < 0 || palaceGroup < 0) return {};
    auto roster = std::make_shared<ImperialRoster>();
    roster->base = &base;
    roster->data = base;
    auto& T = roster->data.bin;
    const int idx = T.unitCount, group = T.unitGroupCount;
    formats::UnitTemplate& u = T.units[idx];
    u = T.units[sard];
    u.ownerHouse = static_cast<std::uint8_t>(1u << kSkirmishEmperor);
    u.unitGroup = static_cast<std::uint8_t>(group);
    u.cost = 0;
    u.buildSpeed = kSardaukarDropBuildSpeed;
    u.techLevel = 0;  // (the Imperial palace itself needs the palaces' tech level)
    u.availableInStarport = 0;
    u.prereq1UpgradesNeeded = 0;
    u.prereq1BuildingGroup = palaceGroup;
    u.prereq1OwnerHouse = static_cast<std::uint8_t>(1u << kSkirmishEmperor);
    u.prereq2BuildingGroup = -1;
    u.specialBehavior = static_cast<std::uint8_t>(behaviour::kSardaukarDrop);
    u.multiplayerOnly = 0;
    std::memset(T.unitNames[idx], 0, sizeof T.unitNames[idx]);
    std::memset(T.unitGroupNames[group], 0, sizeof T.unitGroupNames[group]);
    std::snprintf(T.unitNames[idx], sizeof T.unitNames[idx], "SARDAUKAR DROP");
    std::snprintf(T.unitGroupNames[group], sizeof T.unitGroupNames[group], "SARDAUKAR_DROP");
    T.unitCount = static_cast<std::uint8_t>(idx + 1);
    T.unitGroupCount = static_cast<std::uint8_t>(group + 1);
    for (auto& h : roster->data.unitHouseVersion[group]) h = idx;
    roster->drop = idx;
    roster->soldier = sard;
    if (withGuard) roster->guard = appendImperialGuard(roster->data);
    return roster;
}

void World::configureImperialRoster(bool withGuard) {
    const auto* base = ownTemplates_ ? ownTemplates_->base : rules_.templates;
    if (!base) return;
    ownTemplates_ = makeImperialRoster(*base, withGuard);
    rules_.templates = ownTemplates_ ? &ownTemplates_->data : base;
    sardaukarDropType_ = ownTemplates_ ? ownTemplates_->drop : -1;
    sardaukarIconType_ = ownTemplates_ ? ownTemplates_->soldier : -1;
}

// =======================================================================================
// Costs and speeds

// GetDifficultyCostPercentage 0x4429b0 (campaign: only the local player uses the difficulty;
// multiplayer: every human side).
std::uint32_t World::difficultyCostPercent(int side) const {
    const int lvl = isHuman(side) ? difficulty : 1;
    if (lvl == 0) return rulesExt().costPercentageEasy;  // (75 / 125 unless a map rule changes them)
    return lvl != 1 ? rulesExt().costPercentageHard : 100;
}

// FUN_00442960: build speed by difficulty (easy builds faster).
std::uint32_t World::difficultySpeedPercent(int side) const {
    const int lvl = isHuman(side) ? difficulty : 1;
    if (lvl == 0) return rulesExt().buildSpeedPercentageEasy;
    return lvl != 1 ? rulesExt().buildSpeedPercentageHard : 100;
}

std::uint32_t World::unitCost(int type, int side) const {  // w__GetUnitCost 0x442bb0
    if (type < 0 || type >= formats::kMaxUnitTypes) return 0;
    return (difficultyCostPercent(side) * rules_.templates->bin.units[type].cost) / 100;
}

std::uint32_t World::buildingCost(int type, int level, int side) const {  // GetBuildingCost 0x442be0
    if (type < 0 || type >= formats::kMaxBuildingTypes || level < 0 || level > 3) return 0;
    const auto& t = rules_.templates->bin.buildings[type];
    const std::uint32_t c = level == 0 ? t.costBuild : t.costUpgrade[level - 1];
    return (difficultyCostPercent(side) * c) / 100;
}

namespace {
// Factory count bonus 100 / 150 / 200 % and the low-power slowdown (>>1 below 100 %, >>2 below
// 50 %, >>3 below 10 %).
std::uint32_t countBonus(std::uint32_t v) { return v == 0 ? 100 : v == 100 ? 150 : v == 150 ? 200 : v; }
std::uint32_t powerScale(std::uint32_t v, std::uint32_t power) {
    if (power < 10) return v >> 3;
    if (power < 50) return v >> 2;
    if (power < 100) return v >> 1;
    return v;
}
}  // namespace

// GetUnitBuildSpeedPercentage 0x442a00.
std::uint32_t World::unitBuildSpeedPercent(int type, int side) const {
    const auto& T = rules_.templates->bin;
    const Side& s = sides_[side];
    const auto& t = T.units[type];
    const int beh = t.specialBehavior;
    std::uint32_t v = 0;
    if (beh == behaviour::kOrnithopter || beh == behaviour::kSaboteur || beh == behaviour::kFremen) {
        v = 100;
    } else if (beh == behaviour::kDeathHand) {
        if (s.powerPercent >= 100) v = 100;
    } else if (separateUnit(type)) {
        // The job has one validated producer. Only power and difficulty modify its rate.
        v = powerScale(100, s.powerPercent);
    } else {
        const std::uint8_t g = static_cast<std::uint8_t>(t.prereq1BuildingGroup);
        const std::uint8_t g2 = g == gid(T, group_ids::kAtHiTechQueue) ? gid(T, group_ids::kHiTechQueue) : g;
        for (int i = s.firstBuilding; i != -1; i = s.nextObject(i)) {
            if (isSite(s.buildings[i])) continue;
            const std::uint8_t bg = buildingTemplate(s.buildings[i]).buildingGroup;
            if (bg == g || bg == g2) v = countBonus(v);
        }
        v = powerScale(v, s.powerPercent);
    }
    return (difficultySpeedPercent(side) * v) / 100;
}

// "Multiplayer-only units" (not original option; DaveKing12345, GitHub #88): Off leaves the multiplayerOnly templates
// out of every sidebar. The world is set up before the frontend applies the rule, so the icons are rebuilt here (at
// the start nothing is queued: updateIcons has nothing to refund).
void World::setNoBuildingDecay(bool off) {
    const bool v = mp_.active ? (mp_.rules & mp_rules::kNoBuildingDecay) != 0 : off;
    if (v == noBuildingDecay_) return;
    noBuildingDecay_ = v;
    for (int s = 0; s < kMaxSides; ++s) updateIcons(s);  // concrete leaves / returns to the build lists
}

void World::setNoMpOnlyUnits(bool off) {
    const bool v = mp_.active ? (mp_.rules & mp_rules::kNoMpOnlyUnits) != 0 : off;
    if (v == noMpOnlyUnits_) return;
    noMpOnlyUnits_ = v;
    for (int s = 0; s < kMaxSides; ++s) updateIcons(s);
}

// GetBuildingBuildSpeedPercentage 0x442b10: by construction yard count.
std::uint32_t World::buildingBuildSpeedPercent(int side) const {
    const Side& s = sides_[side];
    std::uint32_t v = 0;
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i))
        if (!isSite(s.buildings[i]) && buildingTemplate(s.buildings[i]).specialBehavior == building_behaviour::kConstructionYard)
            v = countBonus(v);
    v = powerScale(v, s.powerPercent);
    return (difficultySpeedPercent(side) * v) / 100;
}

// =======================================================================================
// House versions and the sidebar

// CSide__MyVersionOfUnit 0x46c570: the last template of the group owned by the side's house,
// else the first of the group. onlyIfNotListed: -1 if a unit of that group is already an icon.
int World::sideVersionOfUnit(const Side& s, int group, bool onlyIfNotListed) const {
    const auto& T = rules_.templates->bin;
    if (onlyIfNotListed)
        for (int t : s.unitIcons)
            if (T.units[t].unitGroup == group) return -1;
    int found = -1;
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << (s.house & 0x1f));
    for (int i = 0; i < T.unitCount; ++i)
        if (T.units[i].unitGroup == group && ((T.units[i].ownerHouse & bit) || found == -1)) found = i;
    return found;  // -1: DebugFatal "MyVersionOfUnit didn't find a unit"
}

int World::sideVersionOfBuilding(const Side& s, int group, bool onlyIfNotListed) const {  // 0x46c450
    const auto& T = rules_.templates->bin;
    if ((group & 0xff) == 0xff) return 0;  // (sic)
    if (onlyIfNotListed)
        for (int t : s.buildingIcons)
            if (T.buildings[t].buildingGroup == group) return -1;
    int found = -1;
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << (s.house & 0x1f));
    for (int i = 0; i < T.buildingCount; ++i)
        if (T.buildings[i].buildingGroup == group && ((T.buildings[i].ownerHouse & bit) || found == -1)) found = i;
    return found;
}

// CSide__UpdateBuildingAndUnitIconsAndBaseBoundaries 0x46be50.
void World::updateIcons(int side) {
    const auto& T = rules_.templates->bin;
    Side& s = sides_[side];
    const std::vector<int> prevB = s.buildingIcons, prevU = s.unitIcons;
    s.buildingIcons.clear();  // FUN_0046c640
    s.unitIcons.clear();
    std::array<std::uint8_t, formats::kMaxBuildingTypes> houses{};  // owner-house mask per existing group
    bool conyard = false;
    int minX = width_, minY = height_, maxX = 0, maxY = 0;
    if (s.firstBuilding == -1) {
        minX = minY = 0;
    } else {
        for (int i = s.firstBuilding; i != -1; i = s.nextObject(i)) {
            const Building& b = s.buildings[i];
            if (isSite(b)) continue;  // (not original)
            const auto& t = buildingTemplate(b);
            if (t.techLevelBuild == 9) conyard = true;  // the construction yard marker
            houses[t.buildingGroup % formats::kMaxBuildingTypes] |= t.ownerHouse;
            const int bx = div32(px16(b.posX)), by = div32(px16(b.posY));
            minX = std::min(minX, bx - 2);
            maxX = std::max(maxX, (t.artWidth >> 5) + bx + 2);
            minY = std::min(minY, by - 2 - (t.artHeight >> 5));
            maxY = std::max(maxY, by + 2);
        }
    }
    // (Map rule buildingsAlwaysNeedPrerequisites: the flags are rebuilt every time, not sticky.)
    if (!conyard || rulesExt().buildingsAlwaysNeedPrerequisites) s.buildable.fill(0);
    if (minX == 0 && minY == 0) {
        minX = width_;
        minY = height_;
        for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) {
            const Unit& u = s.units[i];
            const int ux = div32(px16(u.posX)), uy = div32(px16(u.posY));
            minX = std::min(minX, ux);
            maxX = std::max(maxX, ux + 1);
            minY = std::min(minY, uy);
            maxY = std::max(maxY, uy + 1);
        }
    }
    s.baseMinY = minY < 1 ? 0 : coords().t8(minY);
    s.baseMaxY = coords().t8(std::min(maxY, height_ - 1));
    s.baseMinX = minX < 1 ? 0 : coords().t8(minX);
    s.baseMaxX = coords().t8(std::min(maxX, width_ - 1));
    const std::uint8_t tech = static_cast<std::uint8_t>(s.techLevel);
    auto upgradesOf = [&](int g) { return g >= 0 && g < formats::kMaxBuildingTypes ? s.upgrades[g] : 0; };
    auto housesOf = [&](int g) { return g >= 0 && g < formats::kMaxBuildingTypes ? houses[g] : 0; };
    // Not original (docs/multiplayer.md section 11): an Emperor co-op partner (own base) may build the Imperial palace at the
    // tech level the three houses' palaces need; its stock tech level -1 is read as 255, so nobody else ever can. The same for
    // an Emperor player in a skirmish / multiplayer game (docs/play-as.md "The Emperor in skirmish": only OpenD2K's lobby
    // gives a skirmish side house 3; campaign missions keep the data's rule).
    const bool imperialPartner = s.house == 3 && (coopPartner() == side || skirmish);
    const auto palaceTech = [&]() {  // the palaces of the three houses: the same prerequisites, a positive tech level (7)
        std::uint8_t best = 255;
        for (int i = 0; i < T.buildingCount; ++i) {
            const auto& p = T.buildings[i];
            if (isImperialPalaceTemplate(p) || p.techLevelBuild <= 0 || p.specialBehavior == 0) continue;
            for (int j = 0; j < T.buildingCount; ++j)
                if (isImperialPalaceTemplate(T.buildings[j]) && T.buildings[j].prereq1BuildingGroup == p.prereq1BuildingGroup &&
                    T.buildings[j].prereq2BuildingGroup == p.prereq2BuildingGroup)
                    best = std::min(best, static_cast<std::uint8_t>(p.techLevelBuild));
        }
        return best == 255 ? static_cast<std::uint8_t>(7) : best;
    };
    if (conyard) {
        // Buildable flags are sticky: set here, cleared only when no construction yard is left.
        for (int i = 0; i < T.buildingCount; ++i) {
            const auto& t = T.buildings[i];
            bool ok = t.prereq1BuildingGroup != -1 && (t.prereq1OwnerHouse & housesOf(t.prereq1BuildingGroup)) != 0;
            const bool imperialPalace = imperialPartner && isImperialPalaceTemplate(t);
            if (tech < (imperialPalace ? palaceTech() : static_cast<std::uint8_t>(t.techLevelBuild))) ok = false;
            // Not original (owner 2026-12-10, docs/play-as.md "The Emperor in skirmish"): a skirmish / multiplayer Emperor
            // never builds the Harkonnen palace (no Death Hand; its palace is the Imperial one). Campaign missions keep the data.
            if (s.house == kSkirmishEmperor && skirmish && t.buildingGroup == gid(T, group_ids::kHarkonnenPalace)) ok = false;
            if (upgradesOf(t.prereq1BuildingGroup) < t.prereq1UpgradesNeeded) ok = false;
            if (t.prereq2BuildingGroup != -1) {
                if ((t.prereq2OwnerHouse & housesOf(t.prereq2BuildingGroup)) == 0) ok = false;
                if (upgradesOf(t.prereq2BuildingGroup) < t.prereq2UpgradesNeeded) ok = false;
            }
            if (ok) s.buildable[i] = 1;
        }
    }
    for (int i = 0; i < formats::kMaxBuildingTypes; ++i) {
        if (!s.buildable[i]) continue;
        const int v = sideVersionOfBuilding(s, T.buildings[i].buildingGroup, true);
        // Not original: "Concrete: Not needed" and "Construction: On site" offer no concrete slabs (every side; the AI then never orders any).
        if (v >= 0 && concreteNotNeeded() && T.buildings[v].specialBehavior == building_behaviour::kConcrete) continue;
        if (v >= 0 && s.buildingIcons.size() < 60) s.buildingIcons.push_back(v);  // AddBuildingIcon 0x46c680
    }
    for (int i = 0; i < T.unitCount; ++i) {
        const auto& t = T.units[i];
        bool ok = false;
        if (t.prereq1BuildingGroup != -1) {
            if (t.prereq1OwnerHouse & housesOf(t.prereq1BuildingGroup)) ok = true;
            if (upgradesOf(t.prereq1BuildingGroup) < t.prereq1UpgradesNeeded) ok = false;
        }
        if (t.prereq2BuildingGroup != -1 && housesOf(t.prereq2BuildingGroup) == 0) ok = false;
        if (tech < static_cast<std::uint8_t>(t.techLevel)) ok = false;
        // Capturing an Imperial palace or factory alone does not grant the Emperor's special orders.
        if ((t.specialBehavior == behaviour::kSardaukarDrop || i == imperialGuardType()) &&
            (s.house != kSkirmishEmperor || !skirmish)) ok = false;
        if (t.multiplayerOnly) {
            // UpdateIcons 0x46c0b0: the flag only disables the unit in the campaign (!NetworkGame && GameType != 1);
            // the Thumper (special behaviour 14) additionally needs sandworms on (gNetWorms).
            if (!(skirmish || mp_.active)) ok = false;
            if (t.specialBehavior == 14 && !netWorms_) ok = false;
            if (noMpOnlyUnits_) ok = false;  // not original: "Multiplayer-only units: Off" (DaveKing12345, GitHub #88)
        }
        if (!ok) continue;
        const int v = sideVersionOfUnit(s, t.unitGroup, true);
        if (v >= 0 && s.unitIcons.size() < 60) s.unitIcons.push_back(v);  // AddUnitIcon 0x46c6d0
    }
    applyBuildOverrides(side);  // not original: cheat overrides (no-op without any)
    // Icons that disappeared cancel their production with a refund of the progress share.
    for (int old : prevB) {
        if (std::find(s.buildingIcons.begin(), s.buildingIcons.end(), old) != s.buildingIcons.end()) continue;
        ProductionSlot& q = s.buildingQueue;
        if (q.type >= 0 && old == q.type) {
            returnCredits(side, static_cast<std::int32_t>((q.progress * buildingCost(q.type, 0, side)) / kBuildDone));
            q.type = -1;
        }
    }
    for (int old : prevU) {
        if (std::find(s.unitIcons.begin(), s.unitIcons.end(), old) != s.unitIcons.end()) continue;
        for (auto& q : s.unitQueue)
            if (q.type >= 0 && old == q.type) {
                returnCredits(side, static_cast<std::int32_t>((q.progress * unitCost(q.type, side)) / kBuildDone));
                q.type = -1;
            }
    }
    for (auto& line : factoryLines_[side]) {
        auto& q = line.head;
        if (q.type >= 0 && std::find(s.unitIcons.begin(), s.unitIcons.end(), q.type) == s.unitIcons.end()) {
            returnCredits(side, q.paid);
            s.buildings[line.factory].flags &= ~building_flags::kAnimPermanent;
            q = {};
        }
    }
    if (isHuman(side)) {
        const int dh = gid(T, 19);  // Death Hand missile
        if (std::find(prevU.begin(), prevU.end(), dh) == prevU.end() &&
            std::find(s.unitIcons.begin(), s.unitIcons.end(), dh) != s.unitIcons.end())
            mentat(side, "DEATHPREPPING", true);
    }
}

// w_CanUnitBeBuilt 0x4430d0: one unit at a time per factory group (special weapons excepted).
bool World::canUnitBeBuilt(int side, int type, bool specialOk) const {
    const auto& T = rules_.templates->bin;
    if (specialOk && isSpecialWeapon(T.units[type].specialBehavior)) return true;
    if (separateUnit(type)) return idleProducer(side, type) != kNoIndex;
    const int g = T.units[type].prereq1BuildingGroup;
    for (const auto& q : sides_[side].unitQueue) {
        if (q.type < 0) continue;
        if (T.units[q.type].prereq1BuildingGroup == g && !isSpecialWeapon(T.units[q.type].specialBehavior)) return false;
    }
    return true;
}

// CanSideUpgradeBuildingGroup 0x4431d0.
bool World::canSideUpgradeGroup(int side, int group) const {
    if (group < 0 || group >= formats::kMaxBuildingTypes) return false;
    const Side& s = sides_[side];
    if (s.buildingsExistPerGroup[group] == 0) return false;
    const int lvl = s.upgrades[group];
    if (lvl > 2) return false;
    const int t = sideVersionOfBuilding(s, group, false);
    if (t < 0) return false;
    return static_cast<std::uint8_t>(rules_.templates->bin.buildings[t].techLevelUpgrade[lvl]) <=
           static_cast<std::uint8_t>(s.techLevel);
}

const Building* World::unitProducer(int side, int type) const {
    if (side < 0 || side >= int(sides_.size()) || type < 0 || type >= rules_.templates->bin.unitCount) return nullptr;
    int x, y, tx, ty;
    if (const auto* free = findUnitExitBuilding(type, side, x, y, tx, ty, true)) return free;
    return findUnitExitBuilding(type, side, x, y, tx, ty, false);
}

Building* World::findUnitExitBuilding(int type, int side, int& sx, int& sy, int& tx, int& ty, bool needFree, int factory) {
    // All results point into this world's building pool. Only production can mutate the chosen building.
    return const_cast<Building*>(static_cast<const World&>(*this).findUnitExitBuilding(type, side, sx, sy, tx, ty, needFree, factory));
}

// FindUnitExitBuilding 0x442c20: the factory a unit type leaves from (primary first, then any
// building of the factory group the unit's house mask allows) and its exit tiles: spawn at
// exit point 1, walk to exit point 2. needFree: the spawn tile must have no unit.
const Building* World::findUnitExitBuilding(int type, int side, int& sx, int& sy, int& tx, int& ty, bool needFree, int factory) const {
    const auto& T = rules_.templates->bin;
    const Side& s = sides_[side];
    const auto& ut = T.units[type];
    const std::uint32_t g = static_cast<std::uint32_t>(ut.prereq1BuildingGroup);
    auto P = [&](int k) { return s.primaryBuilding[k]; };
    int idx = kNoIndex;
    if (g == gid(T, group_ids::kLightFactoryQueue)) idx = P(1);
    else if (g == gid(T, group_ids::kHeavyFactoryQueue)) idx = P(2);
    else if (g == gid(T, group_ids::kHiTechQueue) || g == gid(T, group_ids::kAtHiTechQueue)) idx = P(3) != kNoIndex ? P(3) : P(4);
    else if (g == gid(T, group_ids::kWorQueue)) idx = P(6);
    else if (g == gid(T, group_ids::kBarracksQueue)) idx = P(5);
    else if (g == gid(T, group_ids::kAtreidesPalace)) idx = P(8) != kNoIndex ? P(8) : P(9) != kNoIndex ? P(9) : P(10);
    else if (g == gid(T, group_ids::kHarkonnenPalace)) idx = P(9) != kNoIndex ? P(9) : P(8) != kNoIndex ? P(8) : P(10);
    else if (g == gid(T, group_ids::kOrdosPalace)) idx = P(10) != kNoIndex ? P(10) : P(9) != kNoIndex ? P(9) : P(8);
    else if (type != sardaukarDropType_ || type < 0) return nullptr;  // DebugFatal "Unit expects to arrive from unknown building"
    // (not original: the Sardaukar drop charges at any Imperial palace of the side, found below)
    auto exits = [&](const Building& b) {
        const auto& bt = buildingTemplate(b);
        const int x = div32(px16(b.posX)), y = div32(px16(b.posY) - bt.artHeight);
        sx = coords().t8(bt.exitPoint1X + x);
        sy = coords().t8(bt.exitPoint1Y + y);
        tx = coords().t8(bt.exitPoint2X + x);
        ty = coords().t8(bt.exitPoint2Y + y);
        return !needFree || !inBounds(sx, sy) || (cell(sx, sy).flags & kAnyUnit) == 0;
    };
    if (factory != kNoIndex) {
        if (!canProduceAt(side, type, factory)) return nullptr;
        return exits(s.buildings[factory]) ? &s.buildings[factory] : nullptr;
    }
    if (idx != kNoIndex) {
        const Building& b = s.buildings[static_cast<std::size_t>(idx) % s.buildings.size()];
        if ((ut.prereq1OwnerHouse & buildingTemplate(b).ownerHouse) && exits(b)) return &b;
    }
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i)) {
        const Building& b = s.buildings[i];
        const auto& bt = buildingTemplate(b);
        if (bt.buildingGroup == g && !isSite(b) && (ut.prereq1OwnerHouse & bt.ownerHouse) && exits(b)) return &b;
    }
    return nullptr;
}

// =======================================================================================
// Queue orders

namespace {
// Use the original algorithms for both layouts. A local line exposes a
// single slot and its own ordered runs, including round-robin repetition.
struct ProductionView {
    std::span<ProductionSlot> unitQueue;
    std::vector<AutoBuildEntry>& autoQueue;

    ProductionView(Side& s, FactoryQueue* line)
        : unitQueue(line ? std::span(&line->head, 1) : std::span<ProductionSlot>(s.unitQueue)),
          autoQueue(line ? line->runs : s.autoQueue) {}
};
}  // namespace

// ModelBuildUnitPick 0x455510 (order 0x27).
void World::unitPick(int side, int type, FactoryQueue* line) {
    if (type < 0 || type >= formats::kMaxUnitTypes) return;  // (an order from a mission script or a peer)
    const auto& T = rules_.templates->bin;
    Side& s = sides_[side];
    const auto slots = ProductionView(s, line).unitQueue;
    const int beh = T.units[type].specialBehavior;
    const char* speech = T.units[type].isInfantry ? "TRAINING" : "BUILDING";
    for (auto& q : slots) {
        if (q.type != (type & 0xffff)) continue;
        if (!q.onHold) return;
        if (s.cash + s.spice == 0 && T.units[type].cost != 0) return;
        q.onHold = false;
        mentat(side, speech, false);
        return;
    }
    if (!line && !canUnitBeBuilt(side, type, true)) return;
    auto it = std::find_if(slots.begin(), slots.end(), [](const ProductionSlot& q) { return q.type == -1; });
    if (it == slots.end()) return;  // DebugFatal "MAX_BUILDABLE_UNITS exceeded"
    *it = ProductionSlot{};
    it->type = type & 0xff;
    if (s.cash + s.spice == 0) {
        it->onHold = true;
        if (!isSpecialWeapon(beh)) mentat(side, "LOWMONEY", true);
    } else if (!isSpecialWeapon(beh)) {
        mentat(side, speech, false);
    }
}

// FUN_00455750 (order 0x28): first click puts it on hold, the second (or a finished item)
// cancels with a refund. Quirk: only slots 0..7 are searched.
void World::unitCancel(int side, int type, FactoryQueue* line) {
    const auto slots = ProductionView(sides_[side], line).unitQueue;
    for (int i = 0; i < (line ? 1 : 8); ++i) {
        ProductionSlot& q = slots[i];
        if (q.type != (type & 0xffff)) continue;
        if (line) sides_[side].buildings[line->factory].flags &= ~building_flags::kAnimPermanent;
        if (!q.onHold && q.progress != kBuildDone) {
            q.onHold = true;
            mentat(side, "ONHOLD", false);
        } else {
            returnCredits(side, line ? q.paid : static_cast<std::int32_t>((q.progress * unitCost(type & 0xffff, side)) / kBuildDone));
            q.type = -1;
            mentat(side, "CANCELLED", false);
        }
        return;
    }
}

// =======================================================================================
// Extended unit queue (NOT ORIGINAL; re/notes/economy.md §10). Side::autoQueue is the queue in click
// order (GitHub issue #24): runs of {type, remaining}, one run per stretch of clicks on the same type
// (clicking a, b, c, a, b, c gives six runs of 1 and builds a, b, c, a, b, c; a, a, b gives a:2, b:1).
// A type may appear in several runs. Per factory group (prereq1BuildingGroup, the original's
// one-unit-per-group rule of w_CanUnitBeBuilt) the first run feeds the group's ProductionSlot whenever
// it is free. The toggle replaces every run of a type with one infinite run. An Alt-click
// adds one recurring turn instead, so two clicks on one type and one on another give 2:1.
// Counted runs go before repeating ones (0.0.8; Slon, Discord). Recurring turns rotate after production, including when a player adds to a busy line. Removing one
// unit takes it from the type's LAST run. Starting a slot is free; the cost is paid progressively by
// updateProduction as in the original, which stalls while the side cannot pay. The AI never queues
// these orders.

namespace {
ProductionSlot* slotOfType(ProductionView s, int type) {
    for (auto& q : s.unitQueue)
        if (q.type >= 0 && q.type == type) return &q;
    return nullptr;
}
const ProductionSlot* slotOfType(const Side& s, int type) {
    for (const auto& q : s.unitQueue)
        if (q.type >= 0 && q.type == type) return &q;
    return nullptr;
}
std::vector<AutoBuildEntry>::iterator autoEntry(ProductionView s, int type) {
    return std::find_if(s.autoQueue.begin(), s.autoQueue.end(), [&](const AutoBuildEntry& e) { return e.type == type; });
}
// The type's last run (removals take from the end of the click order).
std::vector<AutoBuildEntry>::iterator autoLastEntry(ProductionView s, int type) {
    for (auto it = s.autoQueue.end(); it != s.autoQueue.begin();)
        if ((--it)->type == type) return it;
    return s.autoQueue.end();
}
bool autoIsInfinite(ProductionView s, int type) {
    return std::any_of(s.autoQueue.begin(), s.autoQueue.end(),
                       [&](const AutoBuildEntry& e) { return e.type == type && e.repeating(); });
}
int autoRoom(ProductionView s, int type) {
    const bool running = slotOfType(s, type);
    int n = running ? 1 : 0;
    for (const auto& e : s.autoQueue)
        if (e.type == type && !(running && e.remaining == kAutoServing)) n += e.repeating() ? 1 : e.remaining;
    return kAutoMaxCount - n;
}
// Neighbouring finite runs of one type become one (after a run between them was used up).
void autoMergeRuns(std::vector<AutoBuildEntry>& q) {
    std::vector<AutoBuildEntry> out;
    out.reserve(q.size());
    for (const AutoBuildEntry& e : q) {
        if (!out.empty() && out.back().type == e.type && !out.back().repeating() && !e.repeating())
            out.back().remaining += e.remaining;
        else
            out.push_back(e);
    }
    q = std::move(out);
}
}  // namespace

void World::autoAdd(int side, int type, int n, FactoryQueue* line) {
    const auto& T = rules_.templates->bin;
    ProductionView s(sides_[side], line);
    if (n < 1 || std::find(sides_[side].unitIcons.begin(), sides_[side].unitIcons.end(), type) == sides_[side].unitIcons.end()) return;
    if (isSpecialWeapon(T.units[type].specialBehavior)) return;
    ProductionSlot* q = slotOfType(s, type);
    if (q && q->onHold) q->onHold = false;  // (a unit put on hold in Original queue mode)
    const auto first = autoEntry(s, type);
    if (first != s.autoQueue.end() && first->remaining == kAutoInfinite) return;
    // Click order: a click on the type of the queue's last run adds to that run, any other starts a new run at the
    // end. The cap (kAutoMaxCount) is per type, over all its runs and the unit in production.
    const int add = std::min(n, autoRoom(s, type));
    if (add > 0) {
        if (!s.autoQueue.empty() && s.autoQueue.back().type == type && !s.autoQueue.back().repeating())
            s.autoQueue.back().remaining += add;
        else s.autoQueue.push_back({type, add});
    } else return;
    mentat(side, T.units[type].isInfantry ? "TRAINING" : "BUILDING", false);
}

void World::autoInfinite(int side, int type, FactoryQueue* line, bool cycle) {
    const auto& T = rules_.templates->bin;
    ProductionView s(sides_[side], line);
    if (type < 0 || type >= formats::kMaxUnitTypes || isSpecialWeapon(T.units[type].specialBehavior)) return;
    const auto ofType = [&](const AutoBuildEntry& e) { return e.type == type; };
    if (!cycle && autoIsInfinite(s, type)) {
        autoRemove(side, type, line, true);
        return;
    }
    if (std::find(sides_[side].unitIcons.begin(), sides_[side].unitIcons.end(), type) == sides_[side].unitIcons.end()) return;
    if (ProductionSlot* q = slotOfType(s, type); q && q->onHold) q->onHold = false;
    // The infinite run takes the place of the type's first run (its other runs are folded into it), else the end.
    auto it = autoEntry(s, type);
    if (cycle) {
        if (autoRoom(s, type) <= 0) return;
        // A toggle from a controller or an older save can become part of the mix.
        if (it != s.autoQueue.end() && it->remaining == kAutoInfinite)
            it->remaining = slotOfType(s, type) ? kAutoServing : kAutoCycle;
        s.autoQueue.push_back({type, kAutoCycle});
    } else if (it != s.autoQueue.end()) {
        it->remaining = kAutoInfinite;
        const auto first = it - s.autoQueue.begin();
        s.autoQueue.erase(std::remove_if(s.autoQueue.begin() + first + 1, s.autoQueue.end(), ofType), s.autoQueue.end());
        autoMergeRuns(s.autoQueue);
    } else {
        s.autoQueue.push_back({type, kAutoInfinite});
    }
    mentat(side, T.units[type].isInfantry ? "TRAINING" : "BUILDING", false);
}

void World::autoRemove(int side, int type, FactoryQueue* line, bool all) {
    const auto& T = rules_.templates->bin;
    ProductionView s(sides_[side], line);
    if (type < 0 || type >= formats::kMaxUnitTypes || isSpecialWeapon(T.units[type].specialBehavior)) return;
    auto it = autoLastEntry(s, type);  // the last queued unit of the type (click order)
    if (all) {
        if (it == s.autoQueue.end() && !slotOfType(s, type)) return;
        std::erase_if(s.autoQueue, [type](const AutoBuildEntry& e) { return e.type == type; });
        autoMergeRuns(s.autoQueue);
        autoCancelSlot(side, type, line);
        mentat(side, "CANCELLED", false);
        return;
    }
    if (it != s.autoQueue.end()) {
        // Infinite: the unit in production is finished, nothing more is started.
        if (it->repeating() || --it->remaining <= 0) {
            s.autoQueue.erase(it);
            autoMergeRuns(s.autoQueue);
        }
        return;
    }
    if (slotOfType(s, type)) {  // only the unit in production is left: cancel it
        autoCancelSlot(side, type, line);
        mentat(side, "CANCELLED", false);
    }
}

// Cancel the unit in production like the original's second cancel click (FUN_00455750):
// refund progress * cost / 0x5a00.
void World::autoCancelSlot(int side, int type, FactoryQueue* line) {
    ProductionView s(sides_[side], line);
    if (ProductionSlot* q = slotOfType(s, type)) {
        if (line) sides_[side].buildings[line->factory].flags &= ~building_flags::kAnimPermanent;
        returnCredits(side, line ? q->paid : static_cast<std::int32_t>((q->progress * unitCost(type, side)) / kBuildDone));
        q->type = -1;
    }
}

// Per tick before the unit slots advance: drop entries whose type can no longer be built
// (icon gone: prerequisite / factory lost; or no factory to leave from), then start the first
// entry of every factory group whose slot is free.
void World::updateAutoQueue(int side, FactoryQueue* line) {
    const auto& T = rules_.templates->bin;
    ProductionView s(sides_[side], line);
    // Keep the current turn at the front until its unit leaves. Moving it to
    // the back at start would put it ahead of clicks from the next few ticks.
    // At most one turn per production group can finish in a tick.
    for (auto it = s.autoQueue.begin(); it != s.autoQueue.end();) {
        if (it->remaining == kAutoServing && !slotOfType(s, it->type)) {
            it->remaining = kAutoCycle;
            std::rotate(it, it + 1, s.autoQueue.end());
        } else ++it;
    }
    // Single orders first (Slon, Discord): a free line takes the next counted run, wherever it stands, before any
    // repeating one. Those keep their places, so the cycle goes on where it was. Whatever is in production is
    // finished first; without a mix of both kinds this is the plain click order.
    std::vector<AutoBuildEntry> keep, back;
    keep.reserve(s.autoQueue.size());
    std::vector<std::uint8_t> gone(s.autoQueue.size());
    for (const bool repeating : {false, true})
    for (std::size_t i = 0; i < s.autoQueue.size(); ++i) {
        AutoBuildEntry& e = s.autoQueue[i];
        if (e.repeating() != repeating || gone[i]) continue;
        int sx = 0, sy = 0, tx = 0, ty = 0;
        if (e.type < 0 || e.type >= formats::kMaxUnitTypes || isSpecialWeapon(T.units[e.type].specialBehavior) ||
            std::find(sides_[side].unitIcons.begin(), sides_[side].unitIcons.end(), e.type) == sides_[side].unitIcons.end() ||
            (!findUnitExitBuilding(e.type, side, sx, sy, tx, ty, false, line ? line->factory : kNoIndex) &&
             unitOverride(side, e.type) != BuildOverride::Allowed)) {
            gone[i] = 1;
            continue;
        }
        if (line || canUnitBeBuilt(side, e.type, false)) {
            auto it = std::find_if(s.unitQueue.begin(), s.unitQueue.end(), [](const ProductionSlot& q) { return q.type == -1; });
            if (it != s.unitQueue.end()) {
                *it = ProductionSlot{};
                it->type = e.type;
                if (e.remaining == kAutoInfinite) {
                    back.push_back(e);
                    gone[i] = 1;
                } else if (e.remaining == kAutoCycle) {
                    e.remaining = kAutoServing;
                } else if (--e.remaining <= 0) {
                    gone[i] = 1;
                }
            }
        }
    }
    for (std::size_t i = 0; i < s.autoQueue.size(); ++i)
        if (!gone[i]) keep.push_back(s.autoQueue[i]);
    keep.insert(keep.end(), back.begin(), back.end());
    autoMergeRuns(keep);
    s.autoQueue = std::move(keep);
}

namespace {
bool constructionListed(const Side& side, int type) {
    return type >= 0 && type < formats::kMaxBuildingTypes &&
           std::find(side.buildingIcons.begin(), side.buildingIcons.end(), type) != side.buildingIcons.end();
}
}  // namespace

// All yards still share the normal building slot, even in a match with
// independent factory queues. Only the head of the line spends credits.
void World::constructionOrder(const Order& o) {
    auto& pending = construction_[o.side];
    if (o.kind == Order::UnqueueBuilding) {
        if (o.y != 0 && o.y != 1) return;
        const auto it = std::find(pending.rbegin(), pending.rend(), o.x);
        if (it != pending.rend()) {
            pending.erase(std::prev(it.base()));
            mentat(o.side, "CANCELLED", false);
        } else if (o.y == 1 && sides_[o.side].buildingQueue.type == o.x && o.x >= 0) {
            // A right click on the active icon still removes a matching
            // order added earlier in this turn before holding the head.
            buildingCancel(o.side, o.x);
        }
        return;
    }
    const Side& s = sides_[o.side];
    if (o.y < 1 || o.y > kAutoMaxCount || !constructionListed(s, o.x)) return;
    const int room = kAutoMaxCount - int(pending.size()) - int(s.buildingQueue.type >= 0);
    if (room > 0) pending.insert(pending.end(), std::min(room, o.y), std::uint8_t(o.x));
}

void World::advanceConstruction(int side) {
    const Side& s = sides_[side];
    auto& pending = construction_[side];
    // updateIcons applies the map's prerequisite rules and refunds a
    // cancelled head. The untouched tail never needs a refund.
    std::erase_if(pending, [&](int t) { return !constructionListed(s, t); });
    if (!pending.empty() && s.buildingQueue.type < 0) {
        const int type = pending.front();
        pending.erase(pending.begin());
        buildingPick(side, type);
    }
}

// ModelBuildBuildingPick 0x455fc0 (order 0x24). Quirk: with an item on hold, any pick resumes it.
void World::buildingPick(int side, int type) {
    if (type < 0 || type >= formats::kMaxBuildingTypes) return;  // (an order from a mission script or a peer)
    Side& s = sides_[side];
    ProductionSlot& q = s.buildingQueue;
    if (q.type < 0) {
        q = ProductionSlot{};
        q.type = type;
        if (s.spice + s.cash == 0) {
            q.onHold = true;
            mentat(side, "LOWMONEY", true);
            return;
        }
    } else {
        if (!q.onHold || s.spice + s.cash == 0) return;
        q.onHold = false;
    }
    mentat(side, "BUILDING", false);
}

// FUN_004560f0 (order 0x25).
void World::buildingCancel(int side, int type) {
    Side& s = sides_[side];
    ProductionSlot& q = s.buildingQueue;
    if ((type & 0xffff) != q.type) return;
    if (!q.onHold && q.progress < kBuildDone) {
        q.onHold = true;
        q.placing = false;
        mentat(side, "ONHOLD", false);
    } else {
        returnCredits(side, static_cast<std::int32_t>((q.progress * buildingCost(q.type, 0, side)) / kBuildDone));
        q.type = -1;
        mentat(side, "CANCELLED", false);
    }
}

// FUN_00457350 (order 0x2d): by building group.
void World::upgradePick(int side, int group) {
    if (group > 99 || !canSideUpgradeGroup(side, group)) return;
    Side& s = sides_[side];
    ProductionSlot& q = s.upgradeQueue;
    if (q.type < 0) {
        q = ProductionSlot{};
        q.type = sideVersionOfBuilding(s, group, false);
        if (s.spice + s.cash == 0) {
            q.onHold = true;
            mentat(side, "LOWMONEY", true);
            return;
        }
    } else {
        if (!q.onHold || s.spice + s.cash == 0) return;
        q.onHold = false;
    }
    mentat(side, "BUILDUPGRADE", false);
}

// FUN_00457490 (order 0x2e): by building *template* (the sidebar passes its upgrade list
// entry). Quirk: the refund indexes the upgrade levels by that template index.
void World::upgradeCancel(int side, int type) {
    Side& s = sides_[side];
    ProductionSlot& q = s.upgradeQueue;
    if (type != q.type) return;
    if (!q.onHold) {
        q.onHold = true;
        mentat(side, "ONHOLD", false);
    } else {
        const int lvl = type >= 0 && type < formats::kMaxBuildingTypes ? s.upgrades[type] : 0;
        returnCredits(side, static_cast<std::int32_t>((q.progress * buildingCost(q.type, lvl + 1, side)) / kBuildDone));
        q.type = -1;
        mentat(side, "CANCELLED", false);
    }
}

// FUN_00457740: every footprint tile (TilesOccupiedAll) on the map and free of units/buildings.
bool World::footprintFree(int type, int x, int y) const {
    const auto& t = rules_.templates->bin.buildings[type];
    std::uint32_t bit = 1;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c, bit <<= 1) {
            if (!(t.tilesOccupiedAll & bit)) continue;
            const int cx = coords().t8(x) + c, cy = coords().t8(y) + r;
            if (cx >= width_ || cy >= height_ || (cell(cx, cy).flags & kOccupied)) return false;
        }
    return true;
}

// ProcessOrder case 0x26 (place the finished building).
void World::placeBuilding(int side, int type, int x, int y, bool script) {
    if (type < 0 || type >= formats::kMaxBuildingTypes) return;  // (-1: nothing picked)
    const auto& t = rules_.templates->bin.buildings[type];
    Side& s = sides_[side];
    // Not original: "Construction: On site". A mission script still builds in the queue and places from it.
    if (onSite_ && !script) {
        placeSite(side, type, x, y);
        return;
    }
    // Multiple clicks (or two co-op partners) can request the same ready
    // structure in one turn, even when it was the last queued item.
    if (s.buildingQueue.type != type) return;
    s.buildingQueue.placing = false;
    pendingPlacement_[static_cast<std::size_t>(side & 7)] = {};  // ("Push infantry": a new placement replaces a waiting one)
    // On a delayed network turn even a matching type may be a later
    // order. Keep the existing AI and scripted placement rules.
    if (((mp_.active && isHuman(side)) || !construction_[side].empty()) &&
        (s.buildingQueue.progress != kBuildDone ||
         !inBounds(x, y) || !canPlaceBuilding(side, type, x, y))) return;
    if (t.specialBehavior == building_behaviour::kConcrete) {
        s.buildingQueue.type = -1;
        addConcrete(side, type, x, y, t.tilesOccupiedSolid);
        playNamedFor(side, "S_BUILDCONC", 0, x, y);
    } else if (footprintFree(type, x, y)) {
        s.buildingQueue.type = -1;
        const int placed = addBuilding(side, type, x, y, false, false, false);
        if (placed >= 0) battleEvents_[side].placed(t.specialBehavior == building_behaviour::kWall);
        playNamedFor(side, "S_BUILDUP", 0, x, y);
    } else if (startPush(side, type, x, y)) {
        // "Building placement: Push infantry" (not original): own soldiers on the spot walk off; the building goes up
        // once they have left (updatePendingPlacements).
    } else if (t.specialBehavior == building_behaviour::kWall) {
        // "Wall repair" (not original): a finished wall placed on an own damaged wall replaces it - the segment
        // standing there gets full health (the wall linking stays as it is) and the built wall is used up.
        const int wi = damagedWallAt(side, x, y);
        if (wi == kNoIndex) return;
        Building& wb = s.buildings[static_cast<std::size_t>(wi)];
        s.buildingQueue.type = -1;
        wb.health = static_cast<std::int32_t>(buildingTemplate(wb).hitPoints);
        wb.flags &= ~building_flags::kRepairing;
        playNamedFor(side, "S_BUILDUP", 0, x, y);
    }
}

bool World::repairable(const Building& b) const {
    if (isSite(b)) return false;
    const auto& t = buildingTemplate(b);
    return (t.flags & building_flags::kSelectable) || (wallRepair_ && t.specialBehavior == building_behaviour::kWall);
}

int World::damagedWallAt(int side, int tileX, int tileY) const {
    if (!wallRepair_) return kNoIndex;
    int bs = -1, bi = -1;
    const Building* b = buildingAt(tileX, tileY, bs, bi);
    if (!b || bs != (side & 7) || b->state == 17 || (b->flags & (building_flags::kSelling | building_flags::kSold))) return kNoIndex;
    const auto& t = buildingTemplate(*b);
    if (t.specialBehavior != building_behaviour::kWall || b->health >= static_cast<std::int32_t>(t.hitPoints)) return kNoIndex;
    return bi;
}

// SetBuildingAsPrimary 0x44b1f0 (order 0x20).
void World::setBuildingAsPrimary(int side, int index) {
    Building* b = building(side, index);
    if (!b || isSite(*b)) return;
    if (factoryQueues_ && (b->state == 17 || (b->flags & (building_flags::kSelling | building_flags::kSold)))) return;
    Side& s = sides_[side];
    int slot = -1;
    std::uint32_t clear = 0x90;
    switch (buildingTemplate(*b).specialBehavior) {
    case 2: slot = 0; break;
    case 7: slot = 1; break;
    case 8: slot = 2; break;
    case 9: slot = 3; break;
    case 10: slot = 4; break;
    case 11: slot = 5; break;
    case 12: slot = 6; clear = 0x80; break;
    case 13: slot = 7; clear = 0x80; break;
    case 0x11: slot = 9; clear = 0x80; break;
    case 0x12: slot = 10; clear = 0x80; break;
    case 0x13: slot = 8; clear = 0x80; break;
    default: return;
    }
    if (factoryQueues_ && productionBuilding(side, index)) clear = building_flags::kPrimary;
    const int old = s.primaryBuilding[slot];
    if (old != kNoIndex) s.buildings[static_cast<std::size_t>(old) % s.buildings.size()].flags &= ~clear;  // (DebugFatal if none)
    s.primaryBuilding[slot] = index;
    b->flags |= building_flags::kPrimary;
}

// FUN_00456ee0 (order 0x23): start the sell animation (counter = build-up frames * 3, counting
// down); the refund is paid when the building is freed (ModelUpdate). Quirk: the frame table
// is indexed by building type here (by build-up art in UpdateBuilding).
void World::sellBuilding(int side, int index) {
    Building* b = building(side, index);
    if (!b || (b->flags & 0x1000000) || b->state == 17) return;
    if (isSite(*b)) {  // not original: a building on its site is cancelled, not sold
        const auto& list = sites(side);
        for (std::size_t i = 0; i < list.size(); ++i)
            if (list[i].building == index) {
                cancelSiteIndex(side, static_cast<int>(i));
                break;
            }
        return;
    }
    dropFactory(side, index);
    const std::uint8_t c = static_cast<std::uint8_t>(rules_.templates->bin.buildupArtFrames[b->type] * 3);
    b->buildupCounter = c;
    if (c == 0) {
        b->flags |= building_flags::kSold;
    } else {
        b->flags |= building_flags::kSelling;
        b->buildupCounter = static_cast<std::uint8_t>(c - 1);
        b->buildupTick = gameTicks_;
        b->selected = false;
    }
    if (buildingTemplate(*b).specialBehavior != building_behaviour::kWall) mentat(side, "SELL", false);
}

// FUN_004466e0: special-weapon units on the sidebar are picked automatically every tick.
void World::autoPickSpecialWeapons() {
    const auto& T = rules_.templates->bin;
    for (int side = 0; side < kMaxSides; ++side) {
        for (int t : sides_[side].unitIcons)  // (unitPick does not change the icon list)
            if (t != -1 && isSpecialWeapon(T.units[t].specialBehavior)) unitPick(side, t);
    }
}

// The card and the paid step must use the same integer rounding, including
// the shared-line factory bonus and partial power.
std::uint32_t World::buildIncrement(int side, int type, bool building) const {
    if (cheats_.instantBuild[side]) return kBuildDone;
    const auto& T = rules_.templates->bin;
    if (!building) return ruleBuildStep((T.units[type].buildSpeed * unitBuildSpeedPercent(type, side)) / 100);
    const auto speed = T.buildings[type].buildSpeedBuild;
    auto step = (speed * buildingBuildSpeedPercent(side)) / 100;
    if (!step && buildingOverride(side, type) == BuildOverride::Allowed)
        step = (speed * difficultySpeedPercent(side)) / 100;  // no yard
    return ruleBuildStep(step);
}

int World::buildDurationTicks(int side, int type, bool building) const {
    if (side < 0 || side >= kMaxSides || type < 0 || !rules_.templates) return 0;
    const auto& T = rules_.templates->bin;
    if (type >= (building ? T.buildingCount : T.unitCount)) return 0;
    auto step = buildIncrement(side, type, building);
    if (!building && !cheats_.instantBuild[side] && unitOverride(side, type) == BuildOverride::Allowed &&
        !unitProducer(side, type)) {
        // The free-delivery override also works without a factory.
        step = std::max<std::uint32_t>(1, (T.units[type].buildSpeed * difficultySpeedPercent(side)) / 100);
    }
    return step ? 1 + int((kBuildDone - 1) / step) : 0;
}

// One production tick of a slot (FUN_004467e0): the cost is deducted progressively. Each tick
// adds f = step * (1/0x5a00) * cost to a float accumulator; the amount spent is
// trunc(f + accumulator) - paid (x87 double precision), the last step pays the remainder.
// Nothing happens (production stalls) when the side cannot pay.
bool World::productionStep(int side, ProductionSlot& q, std::uint32_t step, std::int32_t cost, bool paidMask16) {
    double st0 = static_cast<double>(static_cast<std::int64_t>(step)) * static_cast<double>(kInvBuildDone);
    st0 = st0 * static_cast<double>(cost);
    const float f = static_cast<float>(st0);
    const double sum = st0 + static_cast<double>(q.costAccum);
    std::int32_t amount = static_cast<std::int32_t>(sum) - q.paid;
    if (step + q.progress > static_cast<std::uint32_t>(kBuildDone - 1)) amount = cost - q.paid;
    if (!spend(side, amount)) return false;
    q.paid += paidMask16 ? (amount & 0xffff) : amount;
    q.costAccum = static_cast<float>(static_cast<double>(f) + static_cast<double>(q.costAccum));
    q.prevProgress = q.progress;
    q.progress = static_cast<std::uint16_t>(q.progress + step);
    return true;
}

// FUN_004467e0 (after ModelTick): advance every side's building, unit and upgrade production.
void World::updateProduction() {
    const auto& T = rules_.templates->bin;
    for (int side = 0; side < kMaxSides; ++side) {
        Side& s = sides_[side];
        if (!sites_[side].empty()) updateSites(side);  // not original: "Construction: On site"
        if (!construction_[side].empty()) advanceConstruction(side);
        if (!s.autoQueue.empty()) updateAutoQueue(side);  // not original (extended queue)
        auto& lines = factoryLines_[side];
        for (auto& line : lines)
            if (!line.runs.empty()) updateAutoQueue(side, &line);
        ProductionSlot& bq = s.buildingQueue;
        if (bq.type >= 0 && bq.progress < kBuildDone && !bq.onHold) {
            const auto step = buildIncrement(side, bq.type, true);
            const std::int32_t cost = static_cast<std::int32_t>(buildingCost(bq.type, 0, side));
            if (productionStep(side, bq, step, cost, false) && bq.progress > kBuildDone - 1) {
                bq.progress = kBuildDone;
                mentat(side, "BUILDREADY", true);
            }
        }
        auto advance = [&](ProductionSlot& q, int factory) {
            if (q.type < 0) return;
            int sx = 0, sy = 0, tx = 0, ty = 0;
            Building* fac = findUnitExitBuilding(q.type, side, sx, sy, tx, ty, false, factory);
            if (!fac) {  // factory gone: the slot is dropped without a refund
                if (cheatProductionNoFactory(side, q)) return;  // not original: cheat-allowed unit
                q.type = -1;
                return;
            }
            const int beh = T.units[q.type].specialBehavior;
            auto leaveFactory = [&](const Building& exit) {
                const int idx = addUnit(side, q.type, sx, sy, tx, ty, 0, 0);
                if (idx >= 0) ++battleEvents_[side].produced;
                if (beh == behaviour::kSardaukar) grantImperialRank(side, idx);
                rallyUnitLeft(side, idx, exit);
                unitReadyMentat(side, q.type, factory);
                q.type = -1;
            };
            if (q.onHold) {
                fac->flags &= ~building_flags::kAnimPermanent;
                return;
            }
            if (q.progress < kBuildDone) {
                if (beh != behaviour::kDeathHand) fac->flags |= building_flags::kAnimPermanent;
                const auto step = buildIncrement(side, q.type, false);
                const std::int32_t cost = static_cast<std::int32_t>(unitCost(q.type, side));
                if (!productionStep(side, q, step, cost, false) || q.progress <= kBuildDone - 1) return;
                q.progress = kBuildDone;
                if (beh == behaviour::kDeathHand) {
                    mentat(side, "DEATHREADY", true);
                } else if (beh == behaviour::kSardaukarDrop) {
                    mentat(side, "UNITREADY", true);  // (not original: no line of its own; "Unit ready")
                } else if (!isSpecialWeapon(beh)) {
                    // (special weapons only queue a text message: AirStrikeReady / SaboteurReady / FremenReady)
                    if (Building* exit = findUnitExitBuilding(q.type, side, sx, sy, tx, ty, true, factory)) {
                        leaveFactory(*exit);
                    }
                    fac->flags &= ~building_flags::kAnimPermanent;
                }
            } else if (q.progress != kBuildDone) {
                fac->flags &= ~building_flags::kAnimPermanent;
            } else if (Building* exit = isSpecialWeapon(beh) ? nullptr : findUnitExitBuilding(q.type, side, sx, sy, tx, ty, true, factory)) {
                leaveFactory(*exit);  // the exit was blocked before
            }
        };
        for (auto& q : s.unitQueue) advance(q, kNoIndex);
        for (auto& line : lines) advance(line.head, line.factory);
        std::erase_if(lines, [](const FactoryQueue& line) { return line.head.type < 0 && line.runs.empty(); });
        ProductionSlot& uq = s.upgradeQueue;
        if (uq.type >= 0) {
            const int g = T.buildings[uq.type].buildingGroup;
            if (s.buildingsExistPerGroup[g] == 0) {
                returnCredits(side, static_cast<std::int32_t>((uq.progress * buildingCost(uq.type, s.upgrades[g] + 1, side)) / kBuildDone));
                uq.type = -1;
            } else if (uq.progress < kBuildDone && !uq.onHold) {
                const int lvl = s.upgrades[g];
                const int mv = sideVersionOfBuilding(s, g, false);
                if (mv >= 0 && lvl < 3) {
                    std::uint32_t step = ruleBuildStep(T.buildings[mv].buildSpeedUpgrade[lvl]);  // ("Build speed", not original)
                    if (cheats_.instantBuild[side]) step = kBuildDone;  // not original (cheat)
                    const std::int32_t cost = static_cast<std::int32_t>(buildingCost(mv, lvl + 1, side));
                    if (productionStep(side, uq, step, cost, true) && uq.progress > kBuildDone - 1) {
                        ++s.upgrades[g];
                        uq.type = -1;
                        updateIcons(side);
                    }
                }
            }
        }
    }
    // Local player advisories: LOWPOWER / SILOSNEEDED are requested every tick while the
    // condition holds; the sound queue's 2000-tick repeat guard spaces them out.
    // (The original: MySideID; here every human side, single player = mySide only.)
    for (int h = 0; h < kMaxSides; ++h)
        if (isHuman(h)) productionAdvisories(h);
}

void World::productionAdvisories(int side) {
    const auto& T = rules_.templates->bin;
    Side& me = sides_[side & 7];
    if (me.unitIcons.size() > me.prevUnitIcons || me.buildingIcons.size() > me.prevBuildingIcons)
        mentat(side, "NEWOPTIONS", true);
    me.prevUnitIcons = me.unitIcons.size();
    me.prevBuildingIcons = me.buildingIcons.size();
    if (me.powerPercent < 100 && me.powerOutput != 0) mentat(side, "LOWPOWER", true, 2000);
    if (static_cast<std::uint32_t>(me.maxStorage) < static_cast<std::uint32_t>(me.spice + 100) &&
        me.buildingsExistPerGroup[gid(T, group_ids::kRefinery)] != 0)
        mentat(side, "SILOSNEEDED", true, 2000);
    const std::uint32_t total = static_cast<std::uint32_t>(me.cash + me.spice);
    bool& warned = lowMoneyWarnedOf(side);
    if (total == 0) {
        if (!warned) {
            warned = true;
            mentat(side, "LOWMONEY", true, 2000);
        }
    } else if (total > 99) {
        warned = false;
    }
}

// =======================================================================================
// MCV deploy

// CheckIfMCVCanBeDeployedOn 0x443250: the 3x3 block around the MCV must be on the map (not the
// first row), buildable and free (the MCV's own cell excepted).
bool World::canDeploy(int side, int unitIndex) const {
    const Unit* u = const_cast<World*>(this)->unit(side, unitIndex);
    if (!u) return false;
    switch (unitTemplate(*u).specialBehavior) {
    case behaviour::kMcv: return canDeployMcv(side, unitIndex);
    case behaviour::kDevastator: return true;
    case behaviour::kThumper: return (cell(u->blockToX, u->blockToY).flags & cell_flags::kSand) != 0;
    case behaviour::kSaboteur: return u->byte29 >= 0xa0;
    default: return false;
    }
}

bool World::canDeployMcv(int side, int unitIndex) const {
    const Unit* u = const_cast<World*>(this)->unit(side, unitIndex);
    if (!u) return false;
    const int x = u->blockFromX, y = u->blockFromY;
    const int minY = buildTopRow_ ? 0 : 1;
    for (int yy = y - 1; yy <= y + 1; ++yy)
        for (int xx = x - 1; xx <= x + 1; ++xx) {
            if (xx < 0 || xx >= width_ || yy < minY || yy >= height_) return false;
            const std::uint32_t f = cell(xx, yy).flags;
            if ((!(f & kBuildOn) || (f & kOccupied)) && (xx != x || yy != y)) return false;
        }
    return true;
}

// UpdateUnit case 0x1c (DEPLOYING, state 30): turn to facing 29, then replace the MCV by the
// side's construction yard (top-left one tile up-left), keeping the health ratio.
void World::updateDeploying(Unit& u) {
    if (u.posSteps != 0) {
        if (modernMovement_ && isModernVehicle(u)) {
            // Not original: a Modern vehicle's posSteps is only an "under way" flag (modern_move.cpp), it is set
            // for as long as the MCV rolls or settles, and rememberX/Y is not a destination (it still holds the
            // factory exit cell the MCV was built at, or the last guard point). The original's "finish the step
            // towards rememberX" sent a deployed MCV back to the factory and it never deployed (0.0.4: "MCV drives
            // back to the heavy factory", DamianWozniak-g2s, LongJohnNova, X3M). Finish rolling to the centre of
            // the cell it stands on instead.
            u.targetX = u.blockFromX;
            u.targetY = u.blockFromY;
        } else {
            u.targetX = u.rememberX;  // (original, 0x497b90 case 0x1c: the step in progress is finished first)
            u.targetY = u.rememberY;
        }
        moveUnit(u);
        return;
    }
    if (rotateBody(u, 0x1d)) return;
    const auto& T = rules_.templates->bin;
    const std::uint8_t bit = static_cast<std::uint8_t>(1u << (sides_[u.side].house & 0x1f));
    int conyard = -1;
    for (int i = 0; i <= T.buildingCount && i < formats::kMaxBuildingTypes && conyard < 0; ++i)
        if ((T.buildings[i].ownerHouse & bit) && T.buildings[i].specialBehavior == building_behaviour::kConstructionYard)
            conyard = i;
    if (conyard < 0 || !canDeployMcv(u.side, u.index)) {  // ("Cannot find correct construction yard")
        u.state = UnitState::Idle;
        return;
    }
    cell(u.blockFromX, u.blockFromY).flags &= ~kVehicle;
    const float ratio = static_cast<float>(u.health) / static_cast<float>(static_cast<std::int32_t>(unitTemplate(u).hitPoints));
    const int idx = addBuilding(u.side, conyard, u.blockFromX - 1, u.blockFromY - 1, false, false, false);
    playNamedFor(u.side, "S_BUILDUP", 0, u.blockFromX, u.blockFromY);
    if (idx >= 0)
        sides_[u.side].buildings[idx].health = static_cast<std::int32_t>(
            static_cast<std::int64_t>(static_cast<double>(ratio) * static_cast<double>(T.buildings[conyard].hitPoints)));
    u.flags |= 0x600000;  // not drawn, gone (the dead state keeps its cells)
    unitAdjustState(u, UnitState::Dead);
}

// =======================================================================================
// Public API: queries

std::int32_t World::credits(int side) const {
    const Side& s = sides_[side & 7];
    return s.cash + s.spice;
}

SideEconomy World::economy(int side) const {
    const Side& s = sides_[side & 7];
    SideEconomy e;
    e.credits = s.cash + s.spice;
    e.cash = s.cash;
    e.spice = s.spice;
    e.storage = s.maxStorage;
    e.cashDrip = s.cashDrip;
    e.spiceDrip = s.spiceDrip;
    e.powerOutput = s.powerOutput;
    e.powerDemand = s.powerDemand;
    e.powerPercent = s.powerPercent;
    return e;
}

bool World::radarActive(int side) const {
    const Side& s = sides_[side & 7];
    if (s.powerPercent < 100) return false;
    for (int i = s.firstBuilding; i != -1; i = s.nextObject(i))
        if (!isSite(s.buildings[i]) && buildingTemplate(s.buildings[i]).specialBehavior == building_behaviour::kOutpost) return true;
    return false;
}

std::vector<BuildOption> World::buildableBuildings(int side) const {
    std::vector<BuildOption> r;
    const auto& T = *rules_.templates;
    for (int t : sides_[side & 7].buildingIcons)
        r.push_back({t, T.bin.buildings[t].buildingGroup, static_cast<int>(buildingCost(t, 0, side)),
                     T.firstBuildingIconFrame + t, 0});
    return r;
}

std::vector<BuildOption> World::buildableUnits(int side) const {
    std::vector<BuildOption> r;
    const auto& T = *rules_.templates;
    for (int t : sides_[side & 7].unitIcons)  // (the Sardaukar drop shows the Sardaukar's icon)
        r.push_back({t, T.bin.units[t].unitGroup, static_cast<int>(unitCost(t, side)),
                     T.firstUnitIconFrame + (t == sardaukarDropType_ && sardaukarIconType_ >= 0 ? sardaukarIconType_ : t), 0});
    return r;
}

// The upgrade sidebar: one entry per building group with upgrades, if it can be upgraded now.
std::vector<BuildOption> World::upgradableBuildings(int side) const {
    std::vector<BuildOption> r;
    const auto& T = *rules_.templates;
    const Side& s = sides_[side & 7];
    std::array<bool, formats::kMaxBuildingTypes> seen{};
    for (int i = 0; i < T.bin.buildingCount; ++i) {
        const int g = T.bin.buildings[i].buildingGroup;
        if (static_cast<std::uint8_t>(T.bin.buildings[i].techLevelUpgrade[0]) == 0xff || seen[g]) continue;
        seen[g] = true;
        if (!canSideUpgradeGroup(side, g)) continue;
        const int t = sideVersionOfBuilding(s, g, false);
        r.push_back({t, g, static_cast<int>(buildingCost(t, s.upgrades[g] + 1, side)), T.firstBuildingIconFrame + t,
                     s.upgrades[g]});
    }
    return r;
}

namespace {
QueueState stateOf(const ProductionSlot& q, int type, int cost, int slot) {
    QueueState st;
    st.slot = slot;
    if (type < 0) return st;
    st.active = true;
    st.type = type;
    st.progress = q.progress;
    st.fraction = static_cast<float>(q.progress) / static_cast<float>(kBuildDone);
    st.paid = q.paid;
    st.cost = cost;
    st.onHold = q.onHold;
    st.ready = q.progress == kBuildDone;
    return st;
}
QueueState stateOf(const ProductionSlot& q, int cost, int slot) { return stateOf(q, q.type, cost, slot); }
}  // namespace

// With "Construction: On site" the sidebars see the site in work here and the waiting ones in buildingCountQueued.
QueueState World::buildingQueue(int side) const {
    if (onSite_ && sides_[side & 7].buildingQueue.type < 0) {
        for (const Site& l : sites(side))
            if (l.building != kNoIndex) return stateOf(l.slot, l.type, static_cast<int>(buildingCost(l.type, 0, side)), -1);
        return {};
    }
    const ProductionSlot& q = sides_[side & 7].buildingQueue;
    return stateOf(q, q.type >= 0 ? static_cast<int>(buildingCost(q.type, 0, side)) : 0, -1);
}

std::vector<QueueState> World::unitQueues(int side) const {
    std::vector<QueueState> r;
    const Side& s = sides_[side & 7];
    for (int i = 0; i < 10; ++i)
        if (s.unitQueue[i].type >= 0) r.push_back(stateOf(s.unitQueue[i], static_cast<int>(unitCost(s.unitQueue[i].type, side)), i));
    for (const auto& line : factoryLines(side)) {
        const int t = line.head.type;
        if (t < 0) continue;
        r.push_back(stateOf(line.head, static_cast<int>(unitCost(t, side)), -1));
        r.back().factory = line.factory;
    }
    return r;
}

QueueState World::unitQueueFor(int side, int unitType, int factory) const {
    const Side& s = sides_[side & 7];
    if (separateUnit(unitType)) {
        const int id = producerForOrder(side, unitType, factory);
        if (id != kNoIndex) {
            auto* line = lineFor(side, id);
            if (!line || line->head.type != unitType) return {};
            auto result = stateOf(line->head, static_cast<int>(unitCost(unitType, side)), -1);
            result.factory = id;
            return result;
        }
    }
    for (int i = 0; i < 10; ++i)
        if (s.unitQueue[i].type == unitType && unitType >= 0)
            return stateOf(s.unitQueue[i], static_cast<int>(unitCost(unitType, side)), i);
    return {};
}

QueueState World::upgradeQueue(int side) const {
    const Side& s = sides_[side & 7];
    const ProductionSlot& q = s.upgradeQueue;
    int cost = 0;
    if (q.type >= 0) cost = static_cast<int>(buildingCost(q.type, s.upgrades[rules_.templates->bin.buildings[q.type].buildingGroup] + 1, side));
    return stateOf(q, cost, -1);
}

// Display__DrawPlacementMarkers 0x4285c0 / Display__DrawConcretePlacementMarkers 0x4288d0.
// Every footprint tile (concrete: at least one) must be on the map, not on row 0, buildable
// and free (no unit, building or crate; concrete also no concrete yet), and some own building
// or own concrete must lie within 2 tiles of a footprint tile.
bool World::canPlaceBuilding(int side, int type, int x, int y, std::array<bool, 16>* tileOk) const {
    return placementCheck(side, type, x, y, tileOk, Placement::Mark, false);
}

// `mode` and `chained` matter with "Construction: On site" only (on_site.cpp): Mark = a new site, which may not lie over one
// that waits and, for a wall, may stand next to a wall still to be built (`chained`: next to the last cell of the same line);
// Build = its turn has come; Reach = only whether the base is near enough.
bool World::placementCheck(int side, int type, int x, int y, std::array<bool, 16>* tileOk, Placement mode, bool chained) const {
    if (tileOk) tileOk->fill(false);
    if (type < 0 || type >= formats::kMaxBuildingTypes || x < 0) return false;
    if (y < 1 && !buildTopRow_) y = 1;  // the cursor row is clamped to 1 (top row never buildable; community patch: rule on)
    if (y < 0) y = 0;
    const auto& t = rules_.templates->bin.buildings[type];
    const bool concrete = t.specialBehavior == building_behaviour::kConcrete;
    const std::uint32_t mask = concrete ? t.tilesOccupiedSolid : t.tilesOccupiedAll;
    std::uint8_t status = 0;
    bool offMap = false;
    std::uint32_t bit = 1;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c, bit <<= 1) {
            if (!(mask & bit)) continue;
            const int cx = x + c, cy = y + r;
            if (cx >= width_ || cy >= height_) {
                offMap = true;
                continue;
            }
            const int y0 = std::max(cy - 2, 0), y1 = std::min(cy + 3, height_);
            const int x0 = std::max(cx - 2, 0), x1 = std::min(cx + 3, width_);
            for (int yy = y0; yy < y1; ++yy)
                for (int xx = x0; xx < x1; ++xx) {  // GetOwnershipStatusOfCell 0x428c30
                    if (yy <= 0 && !buildTopRow_) continue;
                    const std::uint32_t f = cell(xx, yy).flags;
                    if ((f & kBuilding) && static_cast<int>(f & kOwnerMask) == side && !(onSite_ && siteCell(xx, yy))) status |= 1;
                    if ((f & kConcrete) && static_cast<int>((f >> kConcreteOwnerShift) & 7) == side) status |= 2;
                }
        }
    if (onSite_ && !status && mode == Placement::Mark && isWallType(type) && (chained || wallSiteNear(side, x, y))) status = 4;
    const bool near = status != 0 && !offMap;
    if (mode == Placement::Reach) return near;
    // "Building placement: Push infantry" (not original): a cell that holds only this side's infantry is accepted when
    // every soldier on the footprint has somewhere to go (pushPlan, below).
    const bool push = !concrete && pushesInfantry(side) && mode == Placement::Mark;
    std::uint32_t pushed = 0;
    bool all = true, any = false;
    bit = 1;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c, bit <<= 1) {
            if (!(mask & bit)) continue;
            const int cx = x + c, cy = y + r;
            bool ok = false;
            if (cx < width_ && cy < height_) {
                const std::uint32_t f = cell(cx, cy).flags;
                ok = (f & (kOccupied | kCrate)) == 0 && (f & kBuildOn) && near && (cy >= 1 || buildTopRow_) && (!concrete || !(f & kConcrete));
                // "Wall repair" (not original): a wall may go onto an own damaged wall (placeBuilding restores it).
                if (!ok && wallRepair_ && !onSite_ && t.specialBehavior == building_behaviour::kWall && near && damagedWallAt(side, cx, cy) != kNoIndex) ok = true;
                if (!ok && push && near && (f & kBuildOn) && (cy >= 1 || buildTopRow_) && (f & kInfantryMask) &&
                    (f & (kOccupied | kCrate)) == (f & kInfantryMask) &&
                    static_cast<int>((f & kInfantryOwnerMask) >> kInfantryOwnerShift) == (side & 7)) {
                    ok = true;
                    pushed |= bit;
                }
            }
            if (ok && onSite_ && mode == Placement::Mark && siteAt(side, cx, cy) >= 0) ok = false;
            if (tileOk) (*tileOk)[static_cast<std::size_t>(r * 4 + c)] = ok;
            all = all && ok;
            any = any || ok;
        }
    if (concrete) return any;
    if (all && pushed && !pushPlan(side, type, x, y, nullptr)) {  // a soldier with nowhere to go: refused as before
        if (tileOk)
            for (std::size_t i = 0; i < 16; ++i)
                if (pushed & (1u << i)) (*tileOk)[i] = false;
        return false;
    }
    return all;
}

// "Building placement: Push infantry" (not original; GitHub #90; world.hpp World::pushInfantry).
bool World::pushPlan(int side, int type, int x, int y, std::vector<PushMove>* moves) const {
    if (moves) moves->clear();
    if (!pushesInfantry(side) || type < 0 || type >= formats::kMaxBuildingTypes) return false;
    const auto& T = *rules_.templates;
    const auto& t = T.bin.buildings[type];
    if (t.specialBehavior == building_behaviour::kConcrete) return false;
    const std::uint32_t mask = t.tilesOccupiedAll & 0xFFFF;
    if (!mask) return false;
    auto inFoot = [&](int cx, int cy) {
        const int c = cx - x, r = cy - y;
        return c >= 0 && c < 4 && r >= 0 && r < 4 && ((mask >> (r * 4 + c)) & 1) != 0;
    };
    int minC = 4, maxC = -1, minR = 4, maxR = -1;
    for (int i = 0; i < 16; ++i)
        if ((mask >> i) & 1) {
            minC = std::min(minC, i % 4), maxC = std::max(maxC, i % 4);
            minR = std::min(minR, i / 4), maxR = std::max(maxR, i / 4);
        }
    // The soldiers standing on the footprint (slot list order). Dying ones are left alone: they are gone shortly.
    const Side& s = sides_[static_cast<std::size_t>(side & 7)];
    std::vector<int> who;
    for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) {
        const Unit& u = s.units[static_cast<std::size_t>(i)];
        if ((u.flags & unit_flags::kExcluded) || u.state == UnitState::Dead || !T.bin.units[u.type].isInfantry) continue;
        if (inFoot(u.tileX(), u.tileY())) who.push_back(i);
    }
    if (who.empty()) return true;
    // Free walkable cells around it, ring by ring (row-major within a ring): no vehicle, building, wall, infantry, crate
    // or worm.
    std::vector<std::pair<int, int>> freeCells;
    for (int ring = 1; ring <= kPushRadius; ++ring)
        for (int cy = y + minR - ring; cy <= y + maxR + ring; ++cy)
            for (int cx = x + minC - ring; cx <= x + maxC + ring; ++cx) {
                const int d = std::max(std::max(x + minC - cx, cx - (x + maxC)), std::max(y + minR - cy, cy - (y + maxR)));
                if (d != ring || cx < 0 || cy < 0 || cx >= width_ || cy >= height_) continue;
                const std::uint32_t f = cell(cx, cy).flags;
                if (!(f & kWalkOn) || (f & (kOccupied | kWall | kCrate | kWorm))) continue;
                freeCells.emplace_back(cx, cy);
            }
    for (int i : who) {
        if (freeCells.empty()) return false;  // nowhere to go
        const Unit& u = s.units[static_cast<std::size_t>(i)];
        std::size_t best = 0;
        int bestD = -1;
        for (std::size_t k = 0; k < freeCells.size(); ++k) {
            const int dx = freeCells[k].first - u.tileX(), dy = freeCells[k].second - u.tileY();
            const int dd = dx * dx + dy * dy;
            if (bestD < 0 || dd < bestD) {
                bestD = dd;
                best = k;
            }
        }
        if (moves) moves->push_back({i, freeCells[best].first, freeCells[best].second});
        freeCells.erase(freeCells.begin() + static_cast<std::ptrdiff_t>(best));
    }
    return true;
}

bool World::startPush(int side, int type, int x, int y) {
    if (!pushesInfantry(side) || !canPlaceBuilding(side, type, x, y)) return false;
    std::vector<PushMove> moves;
    if (!pushPlan(side, type, x, y, &moves) || moves.empty()) return false;
    for (const PushMove& m : moves) processOrder({Order::Move, side, m.unit, m.x, m.y});
    pendingPlacement_[static_cast<std::size_t>(side & 7)] = {type, x, y, gameTicks_};
    return true;
}

// Every tick (after the orders, before ModelUpdate) while the rule is on.
void World::updatePendingPlacements() {
    for (int si = 0; si < kMaxSides; ++si) {
        PendingPlacement& p = pendingPlacement_[static_cast<std::size_t>(si)];
        if (p.type < 0) continue;
        Side& s = sides_[static_cast<std::size_t>(si)];
        if (s.buildingQueue.type != p.type || s.buildingQueue.progress != kBuildDone) {  // cancelled / placed / lost
            p = {};
            continue;
        }
        std::vector<PushMove> moves;
        // Free: no cell flag left, and no soldier still half a step inside (the cell is handed over halfway).
        if (footprintFree(p.type, p.x, p.y) && pushPlan(si, p.type, p.x, p.y, &moves) && moves.empty()) {
            const PendingPlacement q = p;
            p = {};
            if (canPlaceBuilding(si, q.type, q.x, q.y)) {  // (else e.g. the base next to it is gone: stays ready)
                s.buildingQueue.type = -1;
                const int placed = addBuilding(si, q.type, q.x, q.y, false, false, false);
                if (placed >= 0)
                    battleEvents_[si].placed(rules_.templates->bin.buildings[q.type].specialBehavior == building_behaviour::kWall);
                playNamedFor(si, "S_BUILDUP", 0, q.x, q.y);
            }
            continue;
        }
        const std::uint32_t waited = gameTicks_ - p.since;
        if (waited >= kPushTimeoutTicks) {  // still blocked: give up, the building stays ready to place
            p = {};
            continue;
        }
        if (waited % kPushRecheckTicks != 0) continue;
        // Something else on the spot (a vehicle, an enemy) or nowhere to go any more: give up.
        if (!canPlaceBuilding(si, p.type, p.x, p.y) || !pushPlan(si, p.type, p.x, p.y, &moves)) {
            p = {};
            continue;
        }
        // Soldiers that stopped on it (blocked, or walked back in) are sent again; walking ones keep their way.
        for (const PushMove& m : moves) {
            const UnitState st = s.units[static_cast<std::size_t>(m.unit)].state;
            if (st == UnitState::Idle || st == UnitState::Guarding) processOrder({Order::Move, si, m.unit, m.x, m.y});
        }
    }
}

// =======================================================================================
// Public API: orders (with the filters the original sidebar / click handler applies)

int World::buildingCountQueued(int side, int type) const {
    if (onSite_) {
        const auto& list = sites(side);
        return int(std::count_if(list.begin(), list.end(), [type](const Site& l) { return l.type == type && l.building == kNoIndex; }));
    }
    const auto& pending = pendingBuildings(side);
    return int(std::count(pending.begin(), pending.end(), type));
}

bool World::orderQueueBuilding(int side, int type, int count) {
    if (onSite_ || side < 0 || side >= kMaxSides || count < 1 || !constructionListed(sides_[side], type)) return false;
    orders_.push_back({Order::QueueBuilding, side, kNoIndex, type, std::min(count, kAutoMaxCount)});
    return true;
}

bool World::orderUnqueueBuilding(int side, int type, bool allowHead) {
    if (side < 0 || side >= kMaxSides || type < 0 || type >= formats::kMaxBuildingTypes) return false;
    const bool active = allowHead && sides_[side].buildingQueue.type == type;
    if (!active && !buildingCountQueued(side, type)) return false;
    orders_.push_back({Order::UnqueueBuilding, side, kNoIndex, type, int(active)});
    return true;
}

bool World::orderBuildBuilding(int side, int type) {
    if (onSite_) return false;  // (placed first: orderPlaceBuilding)
    const Side& s = sides_[side & 7];
    const bool listed = std::find(s.buildingIcons.begin(), s.buildingIcons.end(), type) != s.buildingIcons.end();
    if (!listed && !(s.buildingQueue.type >= 0 && s.buildingQueue.onHold)) return false;
    orders_.push_back({Order::BuildingPick, side, kNoIndex, type, 0});
    return true;
}

bool World::orderCancelBuilding(int side, int type) {
    if (sides_[side & 7].buildingQueue.type != type || type < 0) return false;
    // (the original sidebar also sets the UI flag +0x2652d here; the model never reads it)
    orders_.push_back({Order::BuildingCancel, side, kNoIndex, type, 0});
    return true;
}

bool World::orderBuildUnit(int side, int type, int factory) {
    const Side& s = sides_[side & 7];
    if (std::find(s.unitIcons.begin(), s.unitIcons.end(), type) == s.unitIcons.end()) return false;
    const int id = producerForOrder(side, type, factory);
    if (id < 0) return false;
    orders_.push_back({Order::UnitPick, side, id, type, 0});
    return true;
}

bool World::orderCancelUnit(int side, int type, int factory) {
    if (type < 0 || type >= formats::kMaxUnitTypes || isSpecialWeapon(rules_.templates->bin.units[type].specialBehavior))
        return false;
    const int id = producerForOrder(side, type, factory);
    if (id < 0) return false;
    orders_.push_back({Order::UnitCancel, side, id, type, 0});
    return true;
}

bool World::orderAutoAdd(int side, int type, int n, int factory) {
    const Side& s = sides_[side & 7];
    if (n < 1 || std::find(s.unitIcons.begin(), s.unitIcons.end(), type) == s.unitIcons.end() ||
        isSpecialWeapon(rules_.templates->bin.units[type].specialBehavior))
        return false;
    const int id = producerForOrder(side, type, factory);
    if (id < 0) return false;
    orders_.push_back({Order::AutoAdd, side, id, type, std::min(n, kAutoMaxCount)});
    return true;
}

bool World::queueUnitAction(Order::Kind kind, int side, int type, int factory, int mode) {
    if (type < 0 || type >= formats::kMaxUnitTypes || isSpecialWeapon(rules_.templates->bin.units[type].specialBehavior))
        return false;
    const int id = producerForOrder(side, type, factory);
    if (id < 0) return false;
    orders_.push_back({kind, side, id, type, mode});
    return true;
}

bool World::orderAutoInfinite(int side, int type, int factory) {
    return queueUnitAction(Order::AutoInfinite, side, type, factory, 0);
}

bool World::orderAutoCycle(int side, int type, int factory) {
    const auto& icons = sides_[side & 7].unitIcons;
    if (std::find(icons.begin(), icons.end(), type) == icons.end()) return false;
    return queueUnitAction(Order::AutoInfinite, side, type, factory, 1);
}

bool World::orderAutoRemove(int side, int type, int factory) {
    return queueUnitAction(Order::AutoRemove, side, type, factory, 0);
}

bool World::orderAutoCancel(int side, int type, int factory) {
    return queueUnitAction(Order::AutoRemove, side, type, factory, 1);
}

AutoQueueState World::autoQueueFor(int side, int unitType, int factory) const {
    AutoQueueState st;
    if (unitType < 0 || unitType >= formats::kMaxUnitTypes) return st;
    const Side& s = sides_[side & 7];
    const auto& T = rules_.templates->bin;
    const int id = separateUnit(unitType) ? producerForOrder(side, unitType, factory) : kNoIndex;
    const auto* line = id != kNoIndex ? lineFor(side, id) : nullptr;
    if (id != kNoIndex && !line) return st;
    const bool running = line ? line->head.type == unitType : slotOfType(s, unitType) != nullptr;
    const int g = T.units[unitType].prereq1BuildingGroup;
    // The icon's totals over all runs of the type; position = its first run among its factory's runs.
    // In the order they are built: the turn in production, single orders, repeating ones.
    int pos = 0;
    for (int pass = 0; pass < 3; ++pass)
    for (const auto& e : line ? line->runs : s.autoQueue) {
        if ((e.remaining == kAutoServing ? 0 : e.repeating() ? 2 : 1) != pass) continue;
        if (e.type == unitType) {
            if (st.position < 0) st.position = pos;
            if (e.repeating()) {
                st.infinite = true;
                ++st.repeats;
            }
            else st.count += e.remaining;
        }
        if (T.units[e.type].prereq1BuildingGroup == g) ++pos;
    }
    if (running) {
        ++st.count;
        if (st.position < 0) st.position = 0;
    }
    return st;
}

bool World::unitOrderComplete(int side, int unitType, int factory) const {
    if (separateUnit(unitType)) {
        const int id = producerForOrder(side, unitType, factory);
        if (id != kNoIndex) {
            const auto* line = lineFor(side, id);
            return !line || (line->head.type < 0 && line->runs.empty());
        }
    }
    if (unitType < 0 || unitType >= formats::kMaxUnitTypes) return true;
    const Side& s = sides_[side & 7];
    const auto& T = rules_.templates->bin;
    const int g = T.units[unitType].prereq1BuildingGroup;
    for (const auto& q : s.unitQueue)
        if (q.type >= 0 && q.type < formats::kMaxUnitTypes && T.units[q.type].prereq1BuildingGroup == g) return false;
    for (const auto& e : s.autoQueue)
        if (e.type >= 0 && e.type < formats::kMaxUnitTypes && T.units[e.type].prereq1BuildingGroup == g) return false;
    return true;
}

bool World::orderUpgrade(int side, int group) {
    if (!canSideUpgradeGroup(side, group)) return false;
    orders_.push_back({Order::UpgradePick, side, kNoIndex, group, 0});
    return true;
}

bool World::orderCancelUpgrade(int side, int buildingType) {
    if (buildingType < 0 || buildingType > 99) return false;
    orders_.push_back({Order::UpgradeCancel, side, kNoIndex, buildingType, 0});
    return true;
}

bool World::orderPlaceBuilding(int side, int type, int tileX, int tileY) {
    const ProductionSlot& q = sides_[side & 7].buildingQueue;
    if (onSite_ ? !siteListed(side, type) || sites(side).size() >= kMaxSites : q.type != type || q.progress != kBuildDone) return false;
    if (!canPlaceBuilding(side, type, tileX, tileY)) return false;  // "CANTBUILD"
    if (tileY < 1 && !buildTopRow_) tileY = 1;
    orders_.push_back({Order::PlaceBuilding, side, kNoIndex, tileX, tileY, 0, type});
    return true;
}

bool World::orderSetPrimary(int side, int buildingIndex) {
    const Building* b = building(side, buildingIndex);
    if (!b || isSite(*b) || (b->flags & building_flags::kPrimary)) return false;
    // MoreProductionBuildingsOfSameGroupExist 0x4432f0
    const auto& t = buildingTemplate(*b);
    if (sides_[side].buildingsExistPerGroup[t.buildingGroup] < 2) return false;
    switch (t.specialBehavior) {
    case 2: case 7: case 8: case 9: case 0xb: case 0xc: case 0xd: case 0x11: case 0x12: case 0x13: break;
    default: return false;
    }
    orders_.push_back({Order::SetPrimary, side, buildingIndex, 0, 0});
    return true;
}

// The "make primary" click both mouse schemes share (HandleBattlefieldClick 0x4433a0: a click on an own building that is
// already selected and has a sibling of its group, MoreProductionBuildingsOfSameGroupExist 0x4432f0). Queues the order.
bool World::orderPrimaryClick(int side, int tileX, int tileY) {
    int bs = -1, bi = -1;
    if (!buildingAt(tileX, tileY, bs, bi) || bs != (side & 7)) return false;
    if (!sides_[bs].buildings[bi].selected) return false;
    return orderSetPrimary(side, bi);
}

bool World::orderRepairBuilding(int side, int buildingIndex) {
    const Building* b = building(side, buildingIndex);
    if (!b) return false;
    const auto& t = buildingTemplate(*b);
    if (!repairable(*b)) return false;  // (the template's repairable flag; "Wall repair": own walls too)
    // The click handler only starts repairs below full health; stopping is always allowed.
    if (!(b->flags & building_flags::kRepairing) && b->health >= static_cast<std::int32_t>(t.hitPoints)) return false;
    orders_.push_back({Order::RepairBuilding, side, buildingIndex, 0, 0});
    return true;
}

// Do not interrupt a pickup, docking, repair, deployment or destruction.
static bool canRedirectToBase(UnitState state) {
    switch (state) {
    case UnitState::Idle: case UnitState::Guarding: case UnitState::AttackingUnit:
    case UnitState::AttackingBuilding: case UnitState::AttackingTile: case UnitState::Moving:
    case UnitState::MovingAway: case UnitState::AttackingTileOnRoute: case UnitState::MovingToHarvest:
    case UnitState::Harvesting: case UnitState::MovingToRefinery: return true;
    default: return false;
    }
}

int World::orderRepairs(int side, RepairGroup group, const std::vector<int>& skip) {
    if (side < 0 || side >= kMaxSides) return 0;
    const auto& s = sides_[side];
    const bool vehicles = group == RepairGroup::Vehicles;
    const auto kind = vehicles ? Order::RepairUnit : Order::RepairBuilding;
    std::vector<bool> pending(s.poolSize());
    auto mark = [&](int i) {
        if (i >= 0 && i < s.poolSize()) pending[i] = true;
    };
    for (int i : skip) mark(i);
    for (const auto& order : orders_)
        if (order.side == side && order.kind == kind) mark(order.unitIndex);

    int started = 0;
    bool pad = false;
    for (int i = s.firstBuilding; i >= 0; i = s.nextObject(i)) {
        const auto& b = s.buildings[i];
        if (!b.alive || b.health <= 0 || b.state == 17 ||
            (b.flags & (building_flags::kSelling | building_flags::kSold | building_flags::kBuildup | building_flags::kSite))) continue;
        if (vehicles) {
            if (buildingTemplate(b).specialBehavior == building_behaviour::kRepairPad) {
                pad = true;
                break;
            }
        } else if (!pending[i] && !(b.flags & building_flags::kRepairing) && orderRepairBuilding(side, i)) {
            ++started;  // RepairBuilding toggles. A second order would stop the repair.
        }
    }
    if (!pad) return started;

    for (int i = s.firstUnit; i >= 0; i = s.nextObject(i)) {
        const Unit& u = s.units[i];
        if (pending[i] || !u.alive || u.health <= 0 || (u.flags & kNotDrawn) || !unitCanTakeOrders(&u, false)) continue;
        const auto& t = unitTemplate(u);
        if (t.isInfantry || u.health >= std::int32_t(t.hitPoints)) continue;
        switch (t.specialBehavior) {
        case behaviour::kCarryall: case behaviour::kFrigate: case behaviour::kOrnithopter:
        case behaviour::kDeathHand: case behaviour::kSandworm: case behaviour::kBird: continue;
        default: break;
        }
        if (!canRedirectToBase(u.state)) continue;
        if (orderRepairUnit(side, i)) ++started;  // nearest pad, including carryall pickup
    }
    return started;
}

bool World::orderSellBuilding(int side, int buildingIndex) {
    const Building* b = building(side, buildingIndex);
    if (!b || (b->flags & (building_flags::kBuildup | building_flags::kSelling))) return false;
    orders_.push_back({Order::SellBuilding, side, buildingIndex, 0, 0});
    return true;
}

bool World::orderDeploy(int side, int unitIndex) {
    const Unit* u = unit(side, unitIndex);
    if (!u) return false;
    if (unitTemplate(*u).specialBehavior == behaviour::kMcv && !canDeployMcv(side, unitIndex)) {
        uiMentat(side, "CANTDEPLOY", true);
        return false;
    }
    orders_.push_back({Order::Deploy, side, unitIndex, 0, 0});
    return true;
}

bool World::orderSpecialWeapon(int side, int beh, int tileX, int tileY) {
    if (side < 0 || side >= kMaxSides) return false;
    const auto& T = rules_.templates->bin;
    bool ready = false;
    for (const auto& q : sides_[side].unitQueue)
        if (q.type >= 0 && T.units[q.type].specialBehavior == beh && q.progress == kBuildDone) ready = true;
    if (!ready) return false;
    orders_.push_back({Order::SpecialWeapon, side, kNoIndex, tileX & 0xffff, tileY & 0xffff, side, beh});
    return true;
}

bool World::orderRepairUnit(int side, int unitIndex, int repairPadIndex) {
    const Unit* u = unit(side, unitIndex);
    if (!u || u->state == UnitState::Dead || unitTemplate(*u).isInfantry) return false;
    orders_.push_back({Order::RepairUnit, side, unitIndex, 0, 0, side, repairPadIndex & 0xffff});
    return true;
}

bool World::orderEnterBuilding(int side, int buildingIndex) {
    const Building* b = building(side, buildingIndex);
    if (!b || isSite(*b)) return false;
    const int bb = buildingTemplate(*b).specialBehavior;
    bool anyUnit = false, allHarvesters = true, anyVehicle = false;
    for (int i = sides_[side].firstUnit; i != -1; i = sides_[side].nextObject(i)) {
        const Unit& u = sides_[side].units[i];
        if (!u.selected) continue;
        anyUnit = true;
        if (unitTemplate(u).specialBehavior != behaviour::kHarvester) allHarvesters = false;
        if (!unitTemplate(u).isInfantry) anyVehicle = true;
    }
    if (!anyUnit) return false;
    bool sent = false;
    if (bb == building_behaviour::kRefinery && allHarvesters) {
        for (int i : orderGroup(side)) sent = orderDockAtRefinery(side, i, buildingIndex) || sent;
    } else if (bb == building_behaviour::kRepairPad && anyVehicle) {
        for (int i : orderGroup(side, [&](const Unit& u) { return !unitTemplate(u).isInfantry; }))
            sent = orderRepairUnit(side, i, buildingIndex) || sent;
    }
    if (!sent) return false;
    sides_[side].buildings[buildingIndex].flicker = 7;  // SetBuildingToFlicker 0x49f320
    std::uint32_t best = 0;                              // PlayUnitResponse 0x49f240 (see smartOrder)
    unitResponseType_ = -1;
    for (int i = sides_[side].firstUnit; i != -1; i = sides_[side].nextObject(i))
        if (sides_[side].units[i].selected && best <= unitTemplate(sides_[side].units[i]).voicePriority) {
            best = unitTemplate(sides_[side].units[i]).voicePriority;
            unitResponseType_ = sides_[side].units[i].type;
        }
    unitResponseKind_ = 1;
    return true;
}

int World::orderRepairModeUnit(int side, int pixelX, int pixelY) {
    if (side < 0 || side >= kMaxSides) return -1;
    int us = -1, ui = -1;
    const Unit* u = getUnitOnTile(pixelX, pixelY, us, ui, false);
    if (!u || us != side || unitTemplate(*u).isInfantry) return -1;
    bool pad = false;  // IsBuildingWithBehaviorBuilt(MySideID, 6)
    for (int i = sides_[side].firstBuilding; i != -1 && !pad; i = sides_[side].nextObject(i))
        pad = !isSite(sides_[side].buildings[i]) &&
              buildingTemplate(sides_[side].buildings[i]).specialBehavior == building_behaviour::kRepairPad;
    if (!pad || u->health >= std::int32_t(unitTemplate(*u).hitPoints)) return -1;
    if (!orderRepairUnit(side, ui, kNoIndex)) return -1;
    sides_[side].units[ui].flicker = 7;  // SetUnitToFlicker
    return u->type;
}

bool World::orderDockAtRefinery(int side, int unitIndex, int refineryIndex) {
    const Building* r = building(side, refineryIndex);
    if (!r || isSite(*r) || buildingTemplate(*r).specialBehavior != building_behaviour::kRefinery || !unit(side, unitIndex)) return false;
    orders_.push_back({Order::DockRefinery, side, unitIndex, 0, 0, side, refineryIndex});
    return true;
}

// GenerateUnitGuardOrder 0x459980: selected, alive, armed (primary weapon) units, max 64 (orderGroup).
bool World::orderGuardSelected(int side) {
    const std::vector<int> group = orderGroup(side, [&](const Unit& u) { return unitTemplate(u).primaryWeapon != -1; });
    for (int i : group) orders_.push_back({Order::Guard, side, i, 0, 0});
    return !group.empty();
}

// X key (main loop 0x445e90): GenerateUnitScatterOrder 0x459a20 takes the selected, alive units (max 64).
bool World::orderScatterSelected(int side) {
    const std::vector<int> group = orderGroup(side);
    for (int i : group) orders_.push_back({Order::Scatter, side, i, 0, 0});
    return !group.empty();
}

// P key (main loop 0x445e90): GenerateBuildingSetPrimaryOrder 0x459ea0 for every selected, living building (max 64;
// the click's PRIMARY speech is not played by the key). orderSetPrimary applies the group / behaviour checks.
bool World::orderSetPrimarySelected(int side) {
    if (side < 0 || side >= kMaxSides) return false;
    const Side& s = sides_[side];
    bool any = false;
    int n = 0;
    for (int i = s.firstBuilding; i != -1 && n < 64; i = s.nextObject(i)) {
        const Building& b = s.buildings[static_cast<std::size_t>(i)];
        if (!b.selected) continue;
        ++n;
        any = orderSetPrimary(side, i) || any;
    }
    return any;
}

// Retreat button (0x4433a0): needs a selected unit and a base position, then
// GenerateUnitRetreatOrder 0x459ab0 takes the selected, alive units (max 64).
bool World::orderRetreatSelected(int side) {
    if (side < 0 || side >= kMaxSides) return false;
    const Side& s = sides_[side];
    bool any = false;
    for (int i = s.firstUnit; i != -1 && !any; i = s.nextObject(i)) any = s.units[i].selected;
    int x = 0, y = 0;
    if (!any || !findBestBasePosition(side, x, y)) return false;
    const std::vector<int> group = orderGroup(side);
    for (int i : group) orders_.push_back({Order::Retreat, side, i, x, y});
    return !group.empty();
}

bool World::orderRecallHarvesters(int side) {
    if (!dispatchBaseOrders(side, Order::RecallHarvesters, false)) return false;
    orders_.push_back({Order::RecallHarvesters, side, kNoIndex, 0, 0});
    return true;
}

bool World::orderRetreatArmed(int side) {
    if (!dispatchBaseOrders(side, Order::RetreatArmed, false)) return false;
    orders_.push_back({Order::RetreatArmed, side, kNoIndex, 0, 0});
    return true;
}

// Preflight only until the first eligible unit. On the shared tick each peer
// resolves the complete side in pool order, using the then-current buildings.
// The ordinary Dock and Retreat paths handle routes and attack-move cancellation.
bool World::dispatchBaseOrders(int side, Order::Kind kind, bool execute) {
    if (side < 0 || side >= kMaxSides) return false;
    const Side& s = sides_[side];
    const bool recall = kind == Order::RecallHarvesters;
    int x = 0, y = 0;
    if (!recall && !findBestBasePosition(side, x, y)) return false;
    bool any = false;
    for (int i = s.firstUnit; i >= 0; i = s.nextObject(i)) {
        const Unit& u = s.units[i];
        if (!u.alive || u.health <= 0 || (u.flags & kNotDrawn) || !unitCanTakeOrders(&u, true)) continue;
        if (!canRedirectToBase(u.state)) continue;
        const auto& t = unitTemplate(u);
        if (recall) {
            if (t.specialBehavior != behaviour::kHarvester) continue;
            auto* r = nearestBuildingWithBehaviour(u.blockFromX, u.blockFromY, side,
                                                    building_behaviour::kRefinery, x, y, true);
            if (!r) continue;
            if (!execute) return true;
            processOrder({Order::DockRefinery, side, i, 0, 0, side, r->index});
        } else {
            if (t.primaryWeapon < 0) continue;
            switch (t.specialBehavior) {
            case behaviour::kHarvester: case behaviour::kMcv: case behaviour::kCarryall:
            case behaviour::kFrigate: case behaviour::kOrnithopter: case behaviour::kDeathHand:
            case behaviour::kSandworm: case behaviour::kBird: continue;
            default: break;
            }
            if (!execute) return true;
            processOrder({Order::Retreat, side, i, x, y});
        }
        any = true;
    }
    return any;
}

bool World::findBestBasePosition(int side, int& ox, int& oy) const {
    const Side& S = sides_[side & 7];
    const int W = width_, H = height_;
    if (S.firstBuilding == -1) {
        for (int i = S.firstUnit; i != -1; i = S.nextObject(i)) {
            const Unit& u = S.units[i];
            if (u.flags & unit_flags::kFlying) continue;
            ox = std::min(coords().t8((u.posX >> 16) / 32), W - 1);
            oy = std::min(coords().t8((u.posY >> 16) / 32), H - 1);
            return false;
        }
        ox = coords().t8((S.baseMaxX - S.baseMinX) / 2 + S.baseMinX);
        oy = coords().t8((S.baseMaxY - S.baseMinY) / 2 + S.baseMinY);
        return false;
    }
    int ci = S.primaryBuilding[0];
    if ((ci & 0xffff) == 0xffff) ci = S.firstBuilding;
    const Building& c = S.buildings[ci % S.buildings.size()];
    const int cx = coords().t8((c.posX >> 16) / 32), cy = coords().t8((c.posY >> 16) / 32);
    int sx = 0, sy = 0, n = 0;
    for (int i = S.firstBuilding; i != -1; i = S.nextObject(i)) {
        const Building& b = S.buildings[i];
        const int bx = coords().t8((b.posX >> 16) / 32), by = coords().t8((b.posY >> 16) / 32);
        if ((cx - bx) * (cx - bx) + (cy - by) * (cy - by) < 100) { sx += bx; sy += by; ++n; }
    }
    ox = n == 0 ? cx : coords().t8(sx / n);
    oy = n == 0 ? cy : coords().t8(sy / n);
    ox = std::min(ox, W - 1);
    oy = std::min(oy, H - 1);
    return true;
}

}  // namespace d2k::game
