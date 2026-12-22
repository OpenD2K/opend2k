// "Wall placement: Line" on the screen (not original; game/wall_line.cpp, World::wallLines): the cells a wall under the
// cursor would plan with their price, the planned cells still to build, and cancelling them. The lines themselves are
// simulation state; nothing here changes them except through an order.
//
// Mouse, finger and gamepad all place through placementTile() with the pointer, so the preview is the same for them.

#include "platform/session.hpp"
#include "platform/ui.hpp"
#include "render3d/renderer3d.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace d2k::platform {

// Own planned cells: a plain outline in Original graphics, a flat foundation in Enhanced and 3D.
void Session::drawWallLines(Ui& ui, const game::World& world) {
    if (!world.wallLines()) return;
    const float camX = classicUi() ? std::floor(cam_.x) : cam_.x, camY = classicUi() ? std::floor(cam_.y) : cam_.y;
    const float px = std::max(1.0f, std::round(cam_.zoom));
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    auto mark = [&](int cx, int cy, SDL_FColor fill, SDL_FColor line, float inset) {
        const float x0 = cx * 32.0f + inset, y0 = cy * 32.0f + inset, x1 = (cx + 1) * 32.0f - inset, y1 = (cy + 1) * 32.0f - inset;
        if (view3d()) {
            view3d()->fillGroundRect(x0, y0, x1, y1, fill, line);
            return;
        }
        const float sx = std::round((x0 - camX) * cam_.zoom), sy = std::round((y0 - camY) * cam_.zoom);
        SDL_FRect rc{sx, sy, std::round((x1 - camX) * cam_.zoom) - sx, std::round((y1 - camY) * cam_.zoom) - sy};
        if (fill.a > 0) {
            SDL_SetRenderDrawColorFloat(r_, fill.r, fill.g, fill.b, fill.a);
            SDL_RenderFillRect(r_, &rc);
        }
        SDL_SetRenderDrawColorFloat(r_, line.r, line.g, line.b, line.a);
        for (float i = 0; i < px; ++i, rc = {rc.x + 1, rc.y + 1, rc.w - 2, rc.h - 2}) SDL_RenderRect(r_, &rc);
    };
    const bool plain = appliedGraphics_ == Settings::Graphics::Original;
    const SDL_FColor base = plain ? SDL_FColor{0, 0, 0, 0} : SDL_FColor{0.16f, 0.13f, 0.10f, 0.45f};
    const SDL_FColor edge = plain ? SDL_FColor{0.9f, 0.9f, 0.9f, 0.8f} : SDL_FColor{0.93f, 0.84f, 0.62f, 0.75f};
    for (const auto& l : world.wallPlans())
        if (l.side == playerSide_)
            for (int k = 0; k < l.left; ++k) {
                const int cx = l.x + l.dx * k, cy = l.y + l.dy * k;
                const bool unit = (world.cell(cx, cy).flags & game::cell_flags::kAnyUnit) != 0;  // (not over the unit there)
                mark(cx, cy, unit ? SDL_FColor{0, 0, 0, 0} : base, edge, plain ? 5.0f : 3.0f);
            }

    if (placingType_ < 0 || !inMapColumn(mouseX_, mouseY_) || mouseY_ < 0) return;
    const auto [x, y] = placementTile(mouseX_, mouseY_);
    if (!world.canPlaceBuilding(playerSide_, placingType_, x, y)) return;
    int cells = 0;
    for (const auto& l : world.wallLinePlan(playerSide_, placingType_, x, y))
        for (int k = 0; k < l.left; ++k) {
            const int cx = l.x + l.dx * k, cy = l.y + l.dy * k;
            if (world.wallPlanAt(playerSide_, cx, cy) >= 0) continue;  // (planned already: built and paid once)
            mark(cx, cy, {0.24f, 0.86f, 0.35f, plain ? 0.0f : 0.2f}, {0.6f, 1.0f, 0.65f, 0.75f}, 2.0f);
            ++cells;
        }
    if (!cells) return;
    const int cost = cells * int(world.wallLineCost(playerSide_, placingType_));
    float lx = (x + 0.5f) * 32.0f, ly = y * 32.0f, sx = (lx - camX) * cam_.zoom, sy = (ly - camY) * cam_.zoom;
    if (view3d() && !view3d()->worldToScreen(lx, ly, 0, sx, sy)) return;
    Ui::ModernScope modern(ui, true);
    const float s = std::max(1.0f, Ui::bodyScaleFor(outW_, outH_)), pad = 4 * s;
    const std::string text = render::trf("Wall line: +%d, cost %d", cells, cost);
    const float w = ui.textWidth(text, s), h = ui.textHeight(s);
    const float tx = std::clamp(sx, w / 2 + 2 * pad, std::max(w / 2 + 2 * pad, float(mapInputWidth()) - w / 2 - 2 * pad));
    const float ty = std::max(pad, sy - h - 4 * pad);
    const SDL_FRect back{tx - w / 2 - pad, ty - pad / 2, w + 2 * pad, h + pad};
    SDL_SetRenderDrawColor(r_, 12, 10, 8, 170);
    SDL_RenderFillRect(r_, &back);
    // Amber: more than the credits in hand, so the line will wait for money.
    const bool short_ = cost > world.credits(playerSide_);
    ui.text(text, tx, ty, short_ ? Colour{255, 190, 90, 255} : Colour{235, 235, 225, 255}, s, Align::Centre);
}

// A right click with nothing selected, or the sell tool, on a planned cell drops its line.
bool Session::cancelWallLineAt(float mx, float my) {
    if (!world_ || !world_->wallLines()) return false;
    float wx = 0, wy = 0;
    screenToWorld(mx, my, wx, wy);
    return world_->orderCancelWallLine(playerSide_, int(wx) >> 5, int(wy) >> 5);
}

bool Session::nothingSelected() const {
    if (anyUnitSelected()) return false;
    const auto& me = world_->sides()[playerSide_];
    for (int i = me.firstBuilding; i != -1; i = me.nextObject(i))
        if (me.buildings[i].selected) return false;
    return true;
}

// D2K_WALL_LINE_DEMO="x,y,gap[,plan]" (check; "Wall placement" shots): x, y from the construction yard's corner; an own wall
// `gap` cells to the right and one below it, and a finished wall on the cursor (--cursor-at), or already placed at x, y
// with ",plan" (--ticks shows it grow).
void Session::wallLineDemo(game::World& world, bool beforeTicks) {
    const char* e = std::getenv("D2K_WALL_LINE_DEMO");
    int x = 0, y = 0, gap = 0;
    if (!e || std::sscanf(e, "%d,%d,%d", &x, &y, &gap) != 3 || (std::strstr(e, "plan") != nullptr) != beforeTicks) return;
    const auto& T = world.rules().templates->bin;
    const auto& me = world.sides()[static_cast<std::size_t>(playerSide_)];
    int wall = -1;  // (the side's own: a plan is dropped when its wall is not on the sidebar)
    for (int t : me.buildingIcons)
        if (T.buildings[t].specialBehavior == game::building_behaviour::kWall) wall = t;
    int yard = me.firstBuilding;
    while (yard != -1 && world.buildingTemplate(me.buildings[static_cast<std::size_t>(yard)]).techLevelBuild != 9) yard = me.nextObject(yard);
    if (wall < 0 || yard == -1) return;
    x += me.buildings[static_cast<std::size_t>(yard)].tileX;
    y += me.buildings[static_cast<std::size_t>(yard)].tileY;
    world.setWallLines(true);
    world.addBuilding(playerSide_, wall, x + gap + 1, y, true);
    world.addBuilding(playerSide_, wall, x, y + gap + 1, true);
    auto& q = world.sides()[static_cast<std::size_t>(playerSide_)].buildingQueue;
    q = {};
    q.type = wall;
    q.progress = game::kBuildDone;
    if (beforeTicks) world.orderPlaceBuilding(playerSide_, wall, x, y);
    else {
        placingType_ = wall;
        placeForced_ = true;
    }
    SDL_Log("D2K_WALL_LINE_DEMO: wall type %d at %d %d, cost %u, build speed %u", wall, x, y, world.wallLineCost(playerSide_, wall),
            unsigned(T.buildings[wall].buildSpeedBuild));
}

}  // namespace d2k::platform
