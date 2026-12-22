#include "render/selection.hpp"

#include <algorithm>
#include <cmath>

namespace d2k::render {

BuildingOverlay buildingOverlay(int roof, float zoom, float oy, float uiScale) {
    const float top = std::round(roof * zoom - oy);
    const float height = std::round(3 * uiScale);
    return {top, height, top + height + std::round(uiScale)};
}

UnitOverlay unitOverlay(float x, float y, int size, bool infantry, float infantryScale, float zoom, float uiScale) {
    const int height = kSelectionBoxHeight[std::clamp(size, 0, 5)];
    const float foot = infantry ? kSoldierFoot : 0;
    const float scale = zoom * (infantry ? infantryScale : 1);
    const float lift = unitBarLift(height, infantry) + foot;
    const float origin = y + foot * zoom;
    const float bottom = std::round(origin - (lift - 4 - height) * scale);
    const float top = std::min(bottom - 8, std::round(origin - (lift - 4) * scale));
    // Allow room for the thicker bar when a figure is small. Put the
    // top bracket just clear of its border without moving the feet.
    const float bar = std::min(std::round(origin - lift * scale), top - std::round(4 * uiScale));
    const float half = std::round((infantry ? 9.f : 14.f) * scale);
    return {x, std::max(5.f, half), top + 1, bottom, bar};
}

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

bool selectUnitsInWorldBox(game::World& w, int side, float x0, float y0, float x1, float y1, bool firstOnly,
                           bool skipEconomy, PanelCorner panel) {
    if (side < 0 || side >= game::kMaxSides) return false;
    auto& units = w.sides()[side].units;
    std::vector<int> boxed;
    for (std::size_t i = 0; i < units.size(); ++i) {
        const auto& u = units[i];
        if (!unitSelectable(w, u)) continue;
        const float px = float(game::fixToPixel(u.posX)), py = float(game::fixToPixel(u.posY));
        if (px >= x0 && px <= x1 && py >= y0 && py <= y1 && !panel.covers(px, py)) {
            boxed.push_back(int(i));
            if (firstOnly) break;
        }
    }
    skipEconomyUnits(w, side, boxed, skipEconomy && !firstOnly);
    for (int i : boxed) units[std::size_t(i)].selected = true;
    return !boxed.empty();
}

bool unitIsEconomy(const game::World& w, const game::Unit& u) {
    if (u.type < 0) return false;
    const int b = w.unitTemplate(u).specialBehavior;
    return b == game::behaviour::kHarvester || b == game::behaviour::kMcv;
}

void skipEconomyUnits(const game::World& w, int side, std::vector<int>& boxed, bool skip) {
    if (!skip || side < 0 || side >= game::kMaxSides) return;
    const auto& units = w.sides()[side].units;
    const auto economy = [&](int i) { return unitIsEconomy(w, units[std::size_t(i)]); };
    if (std::all_of(boxed.begin(), boxed.end(), economy)) return;  // only harvesters / MCVs (or nothing): keep them
    boxed.erase(std::remove_if(boxed.begin(), boxed.end(), economy), boxed.end());
}

bool inTypeSelectRange(float px, float py, float cx, float cy, int radiusCells) {
    if (radiusCells <= 0) return true;
    const float r = float(radiusCells) * 32.0f, dx = px - cx, dy = py - cy;
    return dx * dx + dy * dy <= r * r;
}

int selectUnitsOfTypeNear(game::World& w, int side, int type, float cx, float cy, int radiusCells) {
    if (side < 0 || side >= game::kMaxSides) return 0;
    int n = 0;
    auto& sd = w.sides()[side];
    for (int i = sd.firstUnit; i != -1; i = sd.nextObject(i)) {
        game::Unit& u = sd.units[std::size_t(i)];
        if (u.type != type || !unitSelectable(w, u)) continue;
        if (!inTypeSelectRange(float(game::fixToPixel(u.posX)), float(game::fixToPixel(u.posY)), cx, cy, radiusCells)) continue;
        u.selected = true;
        ++n;
    }
    return n;
}

bool healthBarShown(int mode, bool isUnit, bool selected, bool damaged, bool hovered) {
    if (selected || mode == 3) return true;
    if (mode == 4) return hovered;
    if (mode == 2) return damaged;
    if (mode == 1) return !isUnit && damaged;
    return false;
}

}  // namespace d2k::render
