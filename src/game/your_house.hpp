#pragma once
// "Your house" (not original; docs/play-as.md "Your house"): play a mission or a whole campaign with
// another of the three great houses. The human side takes the chosen house; a side that already had it
// takes the human side's own house in exchange; the house-only units and buildings the mission gives a
// side whose house changed become the matching ones of its new house.
//
// The counterparts come from the game's own data (bin/Templates.bin): which house owns a unit group
// (UnitTemplate::ownerHouse) and the group names. A type the new house owns stays as it is; a type of
// a group with a version for the new house becomes that version (the house combat tanks); a type of a
// house-only group becomes the member of its role (the table below) that the new house owns; anything
// else stays (no counterpart).

#include "formats/templates.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace d2k::game {

// The roles: group names of Templates.bin, in the order they are tried (the first member the new house
// owns is taken). Kept in one place so docs/play-as.md and the tests read the same table.
struct HouseRole {
    std::string_view name;                     // for the docs / test output
    std::array<std::string_view, 3> groups;    // "" = unused
};
inline constexpr std::array<HouseRole, 3> kUnitRoles{{
    {"light vehicle", {"TRIKE", "RAIDER", "STEALTH_RAIDER"}},
    {"house tank", {"SONIC_TANK", "DEVASTATOR", "DEVIATOR"}},
    {"palace infantry", {"FREMEN", "SABOTEUR", ""}},
}};
inline constexpr std::array<HouseRole, 3> kBuildingRoles{{
    {"palace", {"ATREIDES_PALACE", "HARKONNEN_PALACE", "ORDOS_PALACE"}},
    {"high tech factory", {"AT_HIGH_TECH_FACTORY", "HIGH_TECH_FACTORY", ""}},
    {"outpost", {"OUTPOST", "SP_OUTPOST", ""}},
}};

// Does any template of the group belong to `house` (ownerHouse bit)?
bool unitGroupOwned(const formats::Templates& t, int group, int house);
bool buildingGroupOwned(const formats::Templates& t, int group, int house);
// The group a side of `house` gets for a map object of `group` (spawn pass 2 places by group).
int yourHouseUnitGroup(const formats::Templates& t, int group, int house);
int yourHouseBuildingGroup(const formats::Templates& t, int group, int house);
// The template a side of `house` gets for a unit / building template index (events place by type).
int yourHouseUnitType(const formats::Templates& t, int type, int house);
int yourHouseBuildingType(const formats::Templates& t, int type, int house);

// Literal IDs in mission tests trade places in both directions. The pair
// is a mask of the two house numbers, independent of the affected sides.
enum class HouseFilter { Unit, Building, UnitGroup, BuildingGroup, Roster };
int tradedHouseId(const formats::Templates& t, std::uint8_t pair, HouseFilter kind, int id);

// The houses after the swap: `houses` = the .MIS houses of the 8 sides, `human` = the human side,
// `chosen` = the house picked (0..2). Every other side with the chosen house takes the human side's
// own house. Returns the bit mask of the sides whose house changed (0: nothing to do).
std::uint8_t swapHouses(std::array<int, 8>& houses, int human, int chosen);

}  // namespace d2k::game
