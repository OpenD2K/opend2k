#pragma once
// Presentation only. These observations last for a running World, just
// like the list of worm meals. No orders, RNG, simulation reads or saves.
#include <cstdint>

namespace d2k::game {
struct BattleEvents {
    bool fullLoad = false, starport = false, palace = false;
    bool capture = false, sabotage = false, deviation = false, worm = false;
    std::uint32_t meals = 0, buildings = 0, walls = 0, produced = 0;
    void placed(bool wall) { ++(wall ? walls : buildings); }
};
} // namespace d2k::game
