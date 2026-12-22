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

#include <limits>
#include <vector>

namespace d2k::render {

// The PC selection brackets and health background (0x4e3e48, re/notes/rendering.md).
inline constexpr int kSelectionBoxHeight[6] = {19, 24, 32, 64, 96, 32};
inline constexpr float kSoldierFoot = 4;
constexpr int unitBarLift(int boxHeight, bool infantry) {
    return ((boxHeight * 5) >> 3) + (infantry ? 8 : 0);
}

// Enhanced uses the same anchors. Input x/y and output are screen pixels. The
// brackets grow with the unit, while the bar stays legible at small zooms.
struct UnitOverlay {
    float cx, half, top, bottom, barY;
};
UnitOverlay unitOverlay(float x, float y, int size, bool infantry, float infantryScale, float zoom, float uiScale);

// A kind of unit the player never selects or commands (carryall, frigate, ornithopter, Death Hand, sandworm, bird).
bool unitNeverSelectable(const game::World& w, const game::Unit& u);
// The unit may be selected now: alive, not dead / carried / flying / gone (unit_flags::kExcluded), and not a kind
// above.
bool unitSelectable(const game::World& w, const game::Unit& u);
// Bottom-left corner of a panel covering the upper right of the view, in
// the same coordinates as the box. By default nothing is covered.
struct PanelCorner {
    float left = std::numeric_limits<float>::max();
    float bottom = 0;
    bool covers(float x, float y) const { return x >= left && y < bottom; }
};

// Modern click / box select in world pixels: selects `side`'s selectable units whose position lies in
// [x0, x1] x [y0, y1] (pool order; firstOnly: only the first one, a click). Returns whether any was selected.
// skipEconomy (Settings::boxSelectHarvesters = No; only for a box, never a click): skipEconomyUnits on the units in it.
bool selectUnitsInWorldBox(game::World& w, int side, float x0, float y0, float x1, float y1, bool firstOnly,
                           bool skipEconomy = false, PanelCorner panel = {});

// "Box select harvesters: No" (not original; l0cal, Discord; Deimos_Fresh, YouTube): a harvester or an MCV - the units a
// selection box leaves out when it also holds others.
bool unitIsEconomy(const game::World& w, const game::Unit& u);
// The pool indexes a selection box caught (side `side`): when skip is set and at least one of them is not an economy
// unit, the economy units are removed from `boxed`; a box of only harvesters / MCVs keeps them all.
void skipEconomyUnits(const game::World& w, int side, std::vector<int>& boxed, bool skip);

// "Double-click selects" (Settings::doubleClickRadius; TAK02, Discord): whether a unit at world pixel (px, py) is in
// range of the double-clicked one at (cx, cy) - within radiusCells cells (32 px each, a circle; 0 = no radius check).
bool inTypeSelectRange(float px, float py, float cx, float cy, int radiusCells);
// Selects `side`'s selectable units of `type` within radiusCells of world pixel (cx, cy) (drawn positions as passed:
// the unit's posX/posY now). Returns how many were selected.
int selectUnitsOfTypeNear(game::World& w, int side, int type, float cx, float cy, int radiusCells);

// The Enhanced / 3D health bar rule (Settings::healthBars as an int: 0 Selected, 1 damaged buildings, 2 damaged buildings
// and units, 3 always, 4 "Selected + hover" - TAK02, Discord): whether a unit's / building's bar is drawn. hovered = the
// object under the pointer (only mode 4 uses it).
bool healthBarShown(int mode, bool isUnit, bool selected, bool damaged, bool hovered);

// Show the pickup request only to the owner, while the unit is still on the
// ground. It shares the visibility of the health bar in both modern views.
inline bool showAirliftBadge(const game::Unit& u, int viewer, bool bar, bool hidden) {
    using namespace game::unit_flags;
    return bar && !hidden && u.side == viewer && u.state == game::UnitState::AwaitingAirlift &&
           u.alive && u.health > 0 && !(u.flags & (kExcluded | kNotDrawn | kDrawnBehind));
}

}  // namespace d2k::render
