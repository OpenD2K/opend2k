#include "game/your_house.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace d2k::game {

namespace {

std::string_view groupName(const char (&names)[50]) { return std::string_view(names, strnlen(names, sizeof names)); }

int unitGroupByName(const formats::Templates& t, std::string_view name) {
    if (name.empty()) return -1;
    const int n = std::min<int>(t.bin.unitGroupCount, formats::kMaxUnitTypes);
    for (int g = 0; g < n; ++g)
        if (groupName(t.bin.unitGroupNames[g]) == name) return g;
    return -1;
}

int buildingGroupByName(const formats::Templates& t, std::string_view name) {
    if (name.empty()) return -1;
    const int n = std::min<int>(t.bin.buildingGroupCount, formats::kMaxBuildingTypes);
    for (int g = 0; g < n; ++g)
        if (groupName(t.bin.buildingGroupNames[g]) == name) return g;
    return -1;
}

template <class Roles, class ByName, class Owned>
int roleCounterpart(const formats::Templates& t, const Roles& roles, int group, int house, ByName byName, Owned owned) {
    for (const HouseRole& role : roles) {
        bool member = false;
        for (std::string_view n : role.groups) member = member || (!n.empty() && byName(t, n) == group);
        if (!member) continue;
        for (std::string_view n : role.groups) {
            const int g = byName(t, n);
            if (g >= 0 && owned(t, g, house)) return g;
        }
        return group;  // a role without a member for this house: no counterpart
    }
    return group;
}

}  // namespace

bool unitGroupOwned(const formats::Templates& t, int group, int house) {
    if (group < 0 || house < 0 || house >= 8) return false;
    const int n = std::min<int>(t.bin.unitCount, formats::kMaxUnitTypes);
    for (int i = 0; i < n; ++i)
        if (t.bin.units[i].unitGroup == group && (t.bin.units[i].ownerHouse >> house) & 1) return true;
    return false;
}

bool buildingGroupOwned(const formats::Templates& t, int group, int house) {
    if (group < 0 || house < 0 || house >= 8) return false;
    const int n = std::min<int>(t.bin.buildingCount, formats::kMaxBuildingTypes);
    for (int i = 0; i < n; ++i)
        if (t.bin.buildings[i].buildingGroup == group && (t.bin.buildings[i].ownerHouse >> house) & 1) return true;
    return false;
}

int yourHouseUnitGroup(const formats::Templates& t, int group, int house) {
    if (group < 0 || group >= formats::kMaxUnitTypes || unitGroupOwned(t, group, house)) return group;
    return roleCounterpart(t, kUnitRoles, group, house, unitGroupByName, unitGroupOwned);
}

int yourHouseBuildingGroup(const formats::Templates& t, int group, int house) {
    if (group < 0 || group >= formats::kMaxBuildingTypes || buildingGroupOwned(t, group, house)) return group;
    return roleCounterpart(t, kBuildingRoles, group, house, buildingGroupByName, buildingGroupOwned);
}

int yourHouseUnitType(const formats::Templates& t, int type, int house) {
    if (type < 0 || type >= std::min<int>(t.bin.unitCount, formats::kMaxUnitTypes) || house < 0 || house >= 8) return type;
    const formats::UnitTemplate& u = t.bin.units[type];
    if ((u.ownerHouse >> house) & 1) return type;  // the new house has it already
    const int g = yourHouseUnitGroup(t, u.unitGroup, house);
    const int v = g >= 0 && g < formats::kMaxUnitTypes ? t.unitHouseVersion[g][house] : -1;
    return v >= 0 && ((t.bin.units[v].ownerHouse >> house) & 1) ? v : type;
}

int yourHouseBuildingType(const formats::Templates& t, int type, int house) {
    if (type < 0 || type >= std::min<int>(t.bin.buildingCount, formats::kMaxBuildingTypes) || house < 0 || house >= 8)
        return type;
    const formats::BuildingTemplate& b = t.bin.buildings[type];
    if ((b.ownerHouse >> house) & 1) return type;
    const int g = yourHouseBuildingGroup(t, b.buildingGroup, house);
    const int v = g >= 0 && g < formats::kMaxBuildingTypes ? t.buildingHouseVersion[g][house] : -1;
    return v >= 0 && ((t.bin.buildings[v].ownerHouse >> house) & 1) ? v : type;
}

std::uint8_t swapHouses(std::array<int, 8>& houses, int human, int chosen) {
    if (human < 0 || human >= 8 || chosen < 0 || chosen > 2) return 0;
    const int own = houses[static_cast<std::size_t>(human)];
    if (own == chosen) return 0;
    std::uint8_t changed = static_cast<std::uint8_t>(1u << human);
    houses[static_cast<std::size_t>(human)] = chosen;
    for (int s = 0; s < 8; ++s) {
        if (s == human || houses[static_cast<std::size_t>(s)] != chosen) continue;
        houses[static_cast<std::size_t>(s)] = own;
        changed = static_cast<std::uint8_t>(changed | (1u << s));
    }
    return changed;
}

}  // namespace d2k::game
