#include "render/selection.hpp"

namespace d2k::render {

bool unitNeverSelectable(const game::World& w, const game::Unit& u) {
    if (u.type < 0) return true;
    switch (w.unitTemplate(u).specialBehavior) {
    case game::behaviour::kCarryall:
    case game::behaviour::kSandworm:
    case game::behaviour::kFrigate:
    case game::behaviour::kOrnithopter:
    case game::behaviour::kDeathHand:
    case game::behaviour::kBird:
        return true;
    default:
        return false;
    }
}

bool unitSelectable(const game::World& w, const game::Unit& u) {
    return u.alive && u.state != game::UnitState::Dead && !(u.flags & game::unit_flags::kExcluded) &&
           !unitNeverSelectable(w, u);
}

bool selectUnitsInWorldBox(game::World& w, int side, float x0, float y0, float x1, float y1, bool firstOnly) {
    if (side < 0 || side >= game::kMaxSides) return false;
    bool any = false;
    for (auto& u : w.sides()[side].units) {
        if (!unitSelectable(w, u)) continue;
        const float px = float(game::fixToPixel(u.posX)), py = float(game::fixToPixel(u.posY));
        if (px >= x0 && px <= x1 && py >= y0 && py <= y1) {
            u.selected = true;
            any = true;
            if (firstOnly) break;
        }
    }
    return any;
}

}  // namespace d2k::render
