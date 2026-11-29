#pragma once
// Co-op campaign modes (not original; docs/multiplayer.md "Co-op modes"): how a second player can join a
// campaign mission, decided per mission before the game.
//   Shared base - both players command the mission's side (always possible).
//   Play the ally - player 2 commands the mission's allied computer side (only where there is one).
//   Own base - player 2 gets a free side slot, allied with the player, with an MCV and a small escort at a
//              co-op spawn point found on free buildable rock (analyseCoopMission), shared win and lose.
// The analysis reads a World built as the campaign mission (tick 0) plus its .MIS: pure and deterministic.
// The own-base setup (World::coopAddPartner, coopScaleEnemies) runs on every peer from the MpStart.

#include "formats/mis.hpp"
#include "formats/techpos.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace d2k::game {

class World;

enum class CoopMode : std::uint8_t { Shared = 0, Ally = 1, OwnBase = 2 };
inline constexpr int kCoopModes = 3;

// Why a mode is not offered (the lobby shows the translated text; `arg` = coopReasonArg).
enum class CoopReason : std::uint8_t {
    None = 0,
    NoAlly,       // "No allied side in this mission"
    HarvestGoal,  // the mission is won by a spice / credits quota: a second base would make it trivial
    NoBase,       // the player starts without a base (no construction yard, no MCV)
    NoFreeSide,   // all eight sides are used by the mission
    NoSpace,      // no free buildable rock big enough, reachable and safe (arg: the largest area found, cells)
    Disabled,     // switched off for this mission by hand (the override table)
    TooFar,       // room only far from the player's base (arg: its distance, cells)
    Unsafe,       // room within reach only next to an enemy base, on its attack path or behind it
};

// Which kind of spot the own-base search chose (docs/multiplayer.md "Co-op modes", "Choosing the spot").
enum class CoopSpot : std::uint8_t {
    None = 0,
    Separate,       // a big rock plateau of its own, cut off from the player's rock by sand (preferred)
    SharedBig,      // the player's plateau, big enough for two bases: on its far side from the player's buildings
    Shared,         // the player's plateau (no separate plateau qualifies): as far from the player's buildings as it allows
    SmallSeparate,  // last resort: a rock patch of its own too small for a full base (>= the 9x9 minimum)
};

struct CoopPlan {
    int missionSide = -1, missionHouse = 0;
    int allySide = -1, allyHouse = 0;
    std::uint8_t usedColours = 0;  // bit per COLOURS row shown by a side of the mission (own base: player 2's colour differs from all)
    std::array<bool, kCoopModes> available{true, false, false};
    std::array<CoopReason, kCoopModes> reason{};
    int reasonArg = 0;           // NoSpace: the largest safe free buildable area found (cells)
    int freeSide = -1;           // own base: the side slot player 2 gets
    int spawnX = -1, spawnY = -1;  // own base: the MCV's cell (the centre of a free 3x3)
    int regionCells = 0;         // own base: free buildable cells around the spawn (the 9x9 window)
    int spawnDistance = 0;       // own base: cells from the spawn to the player's base
    CoopSpot spot = CoopSpot::None;  // own base: the kind of spot chosen
    int plateauCells = 0;        // own base: the free buildable area connected to the spawn (cells)
    int enemyDistance = 0;       // own base: cells from the spawn to the nearest hostile building (capped)
    int spiceNear = 0;           // own base: spice cells within coop_rules::kSpiceRadius of the spawn
    int score = 0;               // own base: the spawn's score (the ranking in coop.cpp)
    int techLevel = 1;           // the mission side's tech level (the escort's TECHPOS row)
    std::uint32_t credits = 0;   // the mission side's starting credits
    bool overridden = false;     // a manual override changed the automatic result
};

// Thresholds of the free-space search and the spot ranking (documented in docs/multiplayer.md "Co-op modes").
namespace coop_rules {
inline constexpr int kWindow = 9;               // the compact region: a 9x9 window centred on the spawn
inline constexpr int kMinCells = 36;            // ... with at least this many connected free buildable cells
inline constexpr int kPlateauCells = 100;       // a separate plateau qualifies with this much connected free area
inline constexpr int kSharedBigCells = 160;     // the player's plateau holds two bases: this much free area outside the margin
inline constexpr int kEnemyBuildingDist = 12;   // the spawn's area at least this far (cells, Chebyshev) from enemy buildings
inline constexpr int kEnemyUnitDist = 10;       // ... and from the enemies' starting units
inline constexpr int kSafeEnemyDist = 16;       // a spot off the player's plateau: this far from enemy buildings,
inline constexpr int kEnemyPlateauDist = 24;    // ... this far on a plateau that holds an enemy base
inline constexpr int kSmallEnemyDist = 20;      // ... a small patch (SmallSeparate): this far
inline constexpr int kEnemyPathClear = 6;       // the ground path to the player keeps this far from enemy buildings
inline constexpr int kOwnBaseMinDist = 7;       // not overlapping a base: >= this from the player's (and allied / neutral) buildings
inline constexpr int kOwnBaseMaxDist = 45;      // ... and within reach of it (partners help each other; a plateau
                                                //     of its own: its nearest free cell, the spawn <= this + kWindow)
inline constexpr int kSweetMin = 14;            // the preferred distance from the player's base: kSweetMin..kSweetMax
inline constexpr int kSweetMax = 32;
inline constexpr int kSpiceRadius = 15;         // spice counted within this many cells of the spawn
inline constexpr int kEscortUnits = 4;          // TECHPOS entries given with the MCV
}  // namespace coop_rules

// `w`: a World constructed for the campaign mission as its own side (no ticks run). `stem`: "A1V1" (the
// override table's key). Applies the override table. `areaMask` (optional, the review images): per cell
// 1 = the chosen spawn's rock plateau, 2 = its free buildable area (the plateau's usable part).
CoopPlan analyseCoopMission(const World& w, const formats::MisFile& mis, std::string_view stem,
                            std::vector<std::uint8_t>* areaMask = nullptr);
const char* coopSpotName(CoopSpot s);  // "Separate", "SharedBig", ...
// Own base, "Free choice": the houses player 2 may pick. 0..2 the three playable houses, 3 the Emperor (the Harkonnen
// tech tree with the Imperial yard / heavy factory, Sardaukar under the Imperial palace), 6 the Mercenaries (the Ordos
// tree with their own heavy factory). docs/multiplayer.md section 11.
inline constexpr int kCoopFreeHouses[5] = {0, 1, 2, 3, 6};
inline constexpr int kCoopFreeHouseCount = 5;
inline bool coopFreeHouseValid(int h) { return h == 0 || h == 1 || h == 2 || h == 3 || h == 6; }
inline int coopFreeHouse(int h) { return coopFreeHouseValid(h) ? h : 0; }
inline int coopNextFreeHouse(int h) {
    for (int i = 0; i < kCoopFreeHouseCount; ++i)
        if (kCoopFreeHouses[i] == h) return kCoopFreeHouses[(i + 1) % kCoopFreeHouseCount];
    return 0;
}
// TECHPOS.BIN has one unit-group column per playable house: the Emperor reads the Harkonnen one, the Mercenaries the Ordos one.
inline int coopTechposColumn(int house) { return house == 3 ? 1 : house == 6 ? 2 : house >= 0 && house < 3 ? house : 0; }
// Own base: player 2 plays the mission player's house by default (an Emperor mission's house 3: Atreides) but may
// pick any of the three, an enemy's included; the colour is always one no mission side shows.
inline int coopDefaultHouse(int missionHouse) { return missionHouse >= 0 && missionHouse < 3 ? missionHouse : 0; }
// `colour` if no mission side shows it (`used` = CoopPlan::usedColours), else the first free one of the lobby's six.
inline int coopPartnerColour(std::uint8_t used, int colour) {
    static constexpr int kColours[6] = {0, 1, 2, 3, 5, 6};
    if (colour >= 0 && colour < 8 && !((used >> colour) & 1)) return colour;
    for (int c : kColours)
        if (!((used >> c) & 1)) return c;
    return colour;
}
// The lobby's default: own base when available, else play the ally, else shared.
CoopMode bestCoopMode(const CoopPlan& p);
// One line for the generated table (assets/coop/missions.ini) and the logs.
std::string coopReasonText(CoopReason r, int arg);  // English, untranslated
std::string coopPlanIni(std::string_view stem, const CoopPlan& p);

// Own base, on every peer (deterministic): what the MpStart says about player 2's base.
struct CoopPartnerSetup {
    int side = -1;        // the free side slot
    int missionSide = 0;  // the player's side (diplomacy, tech, credits copied from it)
    int house = 0;        // 0..2
    int colour = -1;      // COLOURS row wanted (-1 or taken by a mission side: the first free one)
    std::uint32_t customRgb = 0;  // a free colour (0x00RRGGBB; 0 = none): kept when no mission side's colour is practically the same
    int spawnX = 0, spawnY = 0;
    const formats::TechPos* techPos = nullptr;  // the escort (null: the MCV alone)
};

}  // namespace d2k::game
