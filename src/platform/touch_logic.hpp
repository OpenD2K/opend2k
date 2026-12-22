#pragma once
// Which context buttons the touch command bar (platform/touch_controls.hpp) and the gamepad's command ring show for
// the current selection. Pure (World only) so game_test can check it. Not original: attack-move and factory rally
// points are OpenD2K additions behind their settings (ModDB, foxtrot2novmbr 2026-12-08: no way to use them by touch).

#include "game/world.hpp"

#include <cstdint>

namespace d2k::platform {

// Long press: Attack-move (not original; Tempgame, Discord 2026-12-22): with own armed units selected, a long press on
// the battlefield released without dragging gives them an attack-move there (a normal attack on an enemy). Every other
// long press stays as it was (the tooltip; a drag from it draws the selection box).
constexpr std::uint64_t kLongPressMs = 450;  // long press: hover / box / popup / group assign
enum class LongPressUnder { Ground, Enemy, Own };       // what lies under the finger (Own: unit or building)
enum class LongPressOrder { None, Attack, AttackMove };  // what letting go does
struct LongPress {
    bool option = false;       // Settings::longPressAttackMove
    bool rule = false;         // Session::touchAttackMoveRule() (multiplayer: the lobby rule)
    bool battlefield = false;  // the finger is on the map: not the panel, the radar, the bar or the land beyond
    bool mode = false;         // placing, repair / sell / target, an armed button, the game over
    bool armed = false;        // own armed units are selected
    LongPressUnder under = LongPressUnder::Ground;
    std::uint64_t heldMs = 0;
    float moved = 0, slop = 0;  // the farthest the finger got from where it came down; the drag slop
    bool secondFinger = false;  // another finger came down during the gesture
    bool box = false;           // a selection box was started
    bool cancelled = false;     // the system took the finger away
};
inline LongPressOrder longPressOrder(const LongPress& p) {
    if (!p.option || !p.rule || !p.battlefield || p.mode || !p.armed || p.under == LongPressUnder::Own)
        return LongPressOrder::None;
    if (p.heldMs < kLongPressMs || p.moved >= p.slop || p.secondFinger || p.box || p.cancelled) return LongPressOrder::None;
    return p.under == LongPressUnder::Enemy ? LongPressOrder::Attack : LongPressOrder::AttackMove;
}

struct CommandButtons {
    bool attackMove = false;  // Attack-move: an own armed unit is selected (and the multiplayer lobby rule allows it)
    bool rally = false;       // Rally point: exactly one own factory selected (no units) and rally points are on
    bool clearRally = false;  // Clear rally: as `rally`, and that factory has a point
};

// side = the local player's side; attackMoveRule = Session::touchAttackMoveRule() (single player: always true, the
// desktop option does not apply to the touch button; multiplayer: the lobby rule); rallyOption = Settings::rallyPoints.
CommandButtons commandButtons(const game::World& w, int side, bool attackMoveRule, bool rallyOption);

}  // namespace d2k::platform
