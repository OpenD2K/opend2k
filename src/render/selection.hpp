#pragma once
// Which units the local player may select (pure, no SDL; tested by game_test). Selection (Unit::selected) is
// presentation state, never part of the simulation or worldSyncHash.
//
// The original never lets the player select a carryall, frigate, ornithopter (air strike), Death Hand missile,
// sandworm or bird: its click hit test GetUnitOnTile 0x4a5270 skips those kinds, and its box select
// SelectAllUnitsInArea 0x4a5ae0 skips flying / carried units (flags 0x140). Our non-original selection paths
// (Modern controls' click + box, the 3D box, double-click / select-same-type, control groups, touch and gamepad,
// which end in those) go through these predicates so none of them can pick one (owner 2026-12-06: a carryall got
// selected with a Modern box).

#include "game/world.hpp"

namespace d2k::render {

// A kind of unit the player never selects or commands (carryall, frigate, ornithopter, Death Hand, sandworm, bird).
bool unitNeverSelectable(const game::World& w, const game::Unit& u);
// The unit may be selected now: alive, not dead / carried / flying / gone (unit_flags::kExcluded), and not a kind
// above.
bool unitSelectable(const game::World& w, const game::Unit& u);
// Modern click / box select in world pixels: selects `side`'s selectable units whose position lies in
// [x0, x1] x [y0, y1] (pool order; firstOnly: only the first one, a click). Returns whether any was selected.
bool selectUnitsInWorldBox(game::World& w, int side, float x0, float y0, float x1, float y1, bool firstOnly);

}  // namespace d2k::render
