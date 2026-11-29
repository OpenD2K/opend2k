#pragma once
// Keeps the player's own units readable at the sandstorm's edge (storm-v5; docs/enhanced-graphics.md "Storm motion"):
// the storm is faded in a small soft disc around each own unit / building that stands on a REVEALED cell near the storm
// (the unit's size + ~16 px), by the haze shaders (hzClear / hazeClearOver in render3d/haze_msl.hpp). Never lower than
// the black shroud's own darkness there, so no shrouded cell is ever revealed; nothing is added over revealed ground.
// Render only, pure (no SDL), not saved.
namespace d2k::game { class World; }
namespace d2k::formats { struct Templates; }

namespace d2k::render {

struct HazeLook;

constexpr int kStormClearDiscs = 24;
constexpr float kStormClearReach = 16.0f;  // px beyond the unit's size where the fade ends

// Fills look.disc from `side`'s units and buildings whose centre lies in the view `quad` (world px, order round the view,
// plus a margin), on a revealed cell, within 8 cells of the storm (a shrouded cell, or the map's edge when `beyond`).
// Returns how many discs.
int stormClearDiscs(const game::World& w, const formats::Templates& t, int side, const float quad[4][2], bool beyond, HazeLook& look);

}  // namespace d2k::render
