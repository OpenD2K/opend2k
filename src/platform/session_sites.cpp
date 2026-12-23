// "Construction: On site" on the screen (not original; docs/on-site-construction.md; game/on_site.cpp, World::onSite):
// placing buildings and dragged walls, the outlines of the sites that wait, the progress bar of the one in work, and
// cancelling. The sites themselves are simulation state; nothing here changes them except through an order.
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

// ---------------------------------------------------------------------------------------
// Placing

// The left button on the map with a building on the pointer, the rule on. A wall is laid with the release.
void Session::pressSite(float x, float y) {
    auto& world = *world_;
    const auto [px, py] = placementTile(x, y);
    if (world.isWallType(placingType_)) {
        if (world.wallCells(playerSide_, placingType_, px, py, px, py).empty()) {
            mentatSpeech("CANTBUILD", true);
            return;
        }
        wallDrag_ = true;
        wallX_ = px;
        wallY_ = py;
        return;
    }
    if (world.orderPlaceBuilding(playerSide_, placingType_, px, py)) sitePlaced();
    else mentatSpeech("CANTBUILD", true);
}

void Session::releaseSite(float x, float y) {
    if (!wallDrag_) return;
    wallDrag_ = false;
    if (placingType_ < 0) return;
    const auto [px, py] = placementTile(std::min(x, float(mapInputWidth()) - 1), y);
    if (world_->orderPlaceWalls(playerSide_, placingType_, wallX_, wallY_, px, py)) sitePlaced();
    else mentatSpeech("CANTBUILD", true);
}

// The building leaves the pointer; with Shift held it stays for another one.
void Session::sitePlaced() {
    uiSound("BUTTON");
    if (!(SDL_GetModState() & SDL_KMOD_SHIFT)) placingType_ = -1;
}

bool Session::placingWalls() const { return world_ && world_->onSite() && placingType_ >= 0 && world_->isWallType(placingType_); }

// A right click with nothing selected, or the sell tool, on an own site: what was paid comes back.
bool Session::cancelSiteAt(float mx, float my) {
    if (!world_ || !world_->onSite()) return false;
    float wx = 0, wy = 0;
    screenToWorld(mx, my, wx, wy);
    return world_->orderCancelSite(playerSide_, int(wx) >> 5, int(wy) >> 5);
}

bool Session::nothingSelected() const {
    if (anyUnitSelected()) return false;
    const auto& me = world_->sides()[playerSide_];
    for (int i = me.firstBuilding; i != -1; i = me.nextObject(i))
        if (me.buildings[i].selected) return false;
    return true;
}

// ---------------------------------------------------------------------------------------
// Drawing

// A flat rectangle on the ground, in map pixels: an outline only in Original graphics, filled as well in Enhanced and 3D.
void Session::groundMark(float x0, float y0, float x1, float y1, SDL_FColor fill, SDL_FColor line) {
    if (view3d()) {
        view3d()->fillGroundRect(x0, y0, x1, y1, fill, line);
        return;
    }
    const float camX = classicUi() ? std::floor(cam_.x) : cam_.x, camY = classicUi() ? std::floor(cam_.y) : cam_.y;
    const float sx = std::round((x0 - camX) * cam_.zoom), sy = std::round((y0 - camY) * cam_.zoom);
    SDL_FRect rc{sx, sy, std::round((x1 - camX) * cam_.zoom) - sx, std::round((y1 - camY) * cam_.zoom) - sy};
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    if (fill.a > 0) {
        SDL_SetRenderDrawColorFloat(r_, fill.r, fill.g, fill.b, fill.a);
        SDL_RenderFillRect(r_, &rc);
    }
    SDL_SetRenderDrawColorFloat(r_, line.r, line.g, line.b, line.a);
    const float px = std::max(1.0f, std::round(cam_.zoom));
    for (float i = 0; i < px; ++i, rc = {rc.x + 1, rc.y + 1, rc.w - 2, rc.h - 2}) SDL_RenderRect(r_, &rc);
}

// A small label centred on a map point (x, y in map pixels), `above` screen pixels over it.
void Session::groundLabel(Ui& ui, float x, float y, float above, const std::string& text, SDL_Color colour) {
    const float camX = classicUi() ? std::floor(cam_.x) : cam_.x, camY = classicUi() ? std::floor(cam_.y) : cam_.y;
    float sx = (x - camX) * cam_.zoom, sy = (y - camY) * cam_.zoom;
    if (view3d() && !view3d()->worldToScreen(x, y, 0, sx, sy)) return;
    Ui::ModernScope modern(ui, true);
    const float s = std::max(1.0f, Ui::bodyScaleFor(outW_, outH_)), pad = 4 * s;
    const float w = ui.textWidth(text, s), h = ui.textHeight(s);
    const float half = w / 2 + 2 * pad;
    const float tx = std::clamp(sx, half, std::max(half, float(mapInputWidth()) - half));
    const float ty = std::max(pad, sy - h - above * s);
    const SDL_FRect back{tx - w / 2 - pad, ty - pad / 2, w + 2 * pad, h + pad};
    SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(r_, 12, 10, 8, 170);
    SDL_RenderFillRect(r_, &back);
    ui.text(text, tx, ty, Colour{colour.r, colour.g, colour.b, colour.a}, s, Align::Centre);
}

void Session::drawSites(Ui& ui, const game::World& world) {
    if (!world.onSite()) return;
    const bool plain = appliedGraphics_ == Settings::Graphics::Original;
    const SDL_FColor base = plain ? SDL_FColor{0, 0, 0, 0} : SDL_FColor{0.16f, 0.13f, 0.10f, 0.40f};
    const SDL_FColor edge = plain ? SDL_FColor{0.9f, 0.9f, 0.9f, 0.85f} : SDL_FColor{0.93f, 0.84f, 0.62f, 0.8f};
    const auto& T = world.rules().templates->bin;
    const auto& list = world.sites(playerSide_);
    const SDL_Color soft{235, 228, 205, 255}, amber{255, 190, 90, 255};
    int place = 0, lastLine = -1;
    for (std::size_t n = 0; n < list.size(); ++n) {
        const auto& l = list[n];
        const auto& t = T.buildings[l.type];
        int c0 = 4, r0 = 4, c1 = -1, r1 = -1;
        for (int i = 0; i < 16; ++i)
            if ((t.tilesOccupiedAll >> i) & 1) c0 = std::min(c0, i % 4), c1 = std::max(c1, i % 4), r0 = std::min(r0, i / 4), r1 = std::max(r1, i / 4);
        if (c1 < 0) continue;
        const float x0 = (l.x + c0) * 32.0f, y0 = (l.y + r0) * 32.0f, x1 = (l.x + c1 + 1) * 32.0f, y1 = (l.y + r1 + 1) * 32.0f;
        const auto state = world.siteState(playerSide_, int(n));
        if (l.line == 0 || l.line != lastLine) ++place;  // (a dragged wall is one job)
        const bool firstOfJob = l.line == 0 || l.line != lastLine;
        lastLine = l.line ? l.line : -1;
        if (l.building == game::kNoIndex) {
            // Waiting: the outline and its place in the row. It blocks nobody, so nothing is filled over a unit there.
            bool unit = false;
            for (int cy = l.y + r0; cy <= l.y + r1; ++cy)
                for (int cx = l.x + c0; cx <= l.x + c1; ++cx)
                    unit = unit || (world.inBounds(cx, cy) && (world.cell(cx, cy).flags & game::cell_flags::kAnyUnit));
            const float inset = t.tilesOccupiedAll == 1 ? 5.0f : 3.0f;
            groundMark(x0 + inset, y0 + inset, x1 - inset, y1 - inset, unit ? SDL_FColor{0, 0, 0, 0} : base, edge);
            if (firstOfJob && !world.isWallType(l.type)) groundLabel(ui, (x0 + x1) / 2, (y0 + y1) / 2, -8, std::to_string(place), soft);
            if (state == game::World::SiteState::Blocked) groundLabel(ui, (x0 + x1) / 2, y0, 4, render::tr("Something is in the way"), amber);
            else if (state == game::World::SiteState::NoYard && n == 0)
                groundLabel(ui, (x0 + x1) / 2, y0, 4, render::tr("Needs a construction yard"), amber);
            continue;
        }
        // In work: a thin bar over the site, amber while the work stands still.
        const auto& b = world.sides()[static_cast<std::size_t>(playerSide_)].buildings[static_cast<std::size_t>(l.building)];
        const bool stands = state == game::World::SiteState::NoMoney || state == game::World::SiteState::NoYard;
        const float share = std::clamp(float(game::siteProgress(b)) / float(game::kBuildDone), 0.0f, 1.0f);
        const float camX = classicUi() ? std::floor(cam_.x) : cam_.x, camY = classicUi() ? std::floor(cam_.y) : cam_.y;
        float sx = ((x0 + x1) / 2 - camX) * cam_.zoom, sy = (y0 - camY) * cam_.zoom, k = cam_.zoom;
        if (view3d()) {
            if (!view3d()->worldToScreen((x0 + x1) / 2, y0, 0, sx, sy)) continue;
            k = view3d()->pixelsPerWorld((x0 + x1) / 2, y0);
        }
        const float w = std::round((x1 - x0 - 6) * k), h = std::max(2.0f, std::round(3 * k)), one = std::max(1.0f, std::round(k * 0.5f));
        const SDL_FRect back{std::round(sx - w / 2) - one, std::round(sy - h) - 2 * one, w + 2 * one, h + 2 * one};
        SDL_SetRenderDrawBlendMode(r_, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r_, 10, 9, 7, 210);
        SDL_RenderFillRect(r_, &back);
        const SDL_FRect bar{back.x + one, back.y + one, std::round(w * share), h};
        if (stands) SDL_SetRenderDrawColor(r_, 235, 150, 50, 255);
        else SDL_SetRenderDrawColor(r_, 240, 214, 130, 255);
        SDL_RenderFillRect(r_, &bar);
        if (stands)
            groundLabel(ui, (x0 + x1) / 2, y0, 10, render::tr(state == game::World::SiteState::NoMoney ? "Waiting for credits" : "Needs a construction yard"), amber);
    }
    drawWallDrag(ui, world);
}

// A wall on the pointer: the cell under it, while the button is held the whole line with its price. Cells in the way are red
// and left out.
void Session::drawWallDrag(Ui& ui, const game::World& world) {
    if (!placingWalls() || mouseY_ < 0 || (!wallDrag_ && !inMapColumn(mouseX_, mouseY_))) return;
    const auto [mx, my] = placementTile(std::min(mouseX_, float(mapInputWidth()) - 1), mouseY_);
    const int x0 = wallDrag_ ? wallX_ : mx, y0 = wallDrag_ ? wallY_ : my;
    int x1 = mx, y1 = my;
    if (std::abs(x1 - x0) >= std::abs(y1 - y0)) y1 = y0;
    else x1 = x0;
    const auto cells = world.wallCells(playerSide_, placingType_, x0, y0, x1, y1);
    const bool plain = appliedGraphics_ == Settings::Graphics::Original;
    const int dx = (x1 > x0) - (x1 < x0), dy = (y1 > y0) - (y1 < y0);
    std::size_t next = 0;
    for (int x = x0, y = y0;; x += dx, y += dy) {
        const bool ok = next < cells.size() && cells[next] == std::pair{x, y};
        if (ok) ++next;
        if (world.inBounds(x, y)) {
            const SDL_FColor fill = ok ? SDL_FColor{0.24f, 0.86f, 0.35f, plain ? 0.18f : 0.35f} : SDL_FColor{0.9f, 0.2f, 0.16f, plain ? 0.25f : 0.43f};
            groundMark(x * 32.0f + 1, y * 32.0f + 1, x * 32.0f + 31, y * 32.0f + 31, fill, ok ? SDL_FColor{0.6f, 1, 0.65f, 0.9f} : SDL_FColor{1, 0.5f, 0.4f, 0.9f});
        }
        if (x == x1 && y == y1) break;
    }
    const float lx = (x1 + 0.5f) * 32.0f, ly = y1 * 32.0f;
    if (!wallDrag_) {
        if (!cells.empty()) groundLabel(ui, lx, ly, 14, render::tr("Hold and drag: a line of walls"), {235, 235, 225, 255});
        return;
    }
    if (cells.empty()) return;
    const int cost = int(cells.size()) * int(world.buildingCost(placingType_, 0, playerSide_));
    // Amber: more than the credits in hand, so the work will wait for money.
    groundLabel(ui, lx, ly, 14, render::trf("Walls: %d, cost %d", int(cells.size()), cost),
                cost > world.credits(playerSide_) ? SDL_Color{255, 190, 90, 255} : SDL_Color{235, 235, 225, 255});
}

// ---------------------------------------------------------------------------------------
// D2K_ONSITE_DEMO (screenshots and checks; needs the rule: --construction on-site): steps separated by ";", cells counted from the
// construction yard's corner. "have,NAME,x,y": a finished
// building; "b,NAME,x,y": a site for the first listed building whose name holds NAME; "w,x0,y0,x1,y1": a
// dragged wall; "cash,n": the credits; after the --ticks "hold,NAME": that building on the pointer (--cursor-at); "drag,x,y":
// a wall under way from there to the pointer.
void Session::onSiteDemo(game::World& world, bool beforeTicks) {
    const char* env = std::getenv("D2K_ONSITE_DEMO");
    if (!env || !world.onSite()) return;
    const auto& T = world.rules().templates->bin;
    auto& me = world.sides()[static_cast<std::size_t>(playerSide_)];
    int yard = me.firstBuilding;
    while (yard != -1 && world.buildingTemplate(me.buildings[static_cast<std::size_t>(yard)]).techLevelBuild != 9) yard = me.nextObject(yard);
    if (yard == -1) {
        SDL_Log("D2K_ONSITE_DEMO: no construction yard");
        return;
    }
    const int ox = me.buildings[static_cast<std::size_t>(yard)].tileX, oy = me.buildings[static_cast<std::size_t>(yard)].tileY;
    SDL_Log("D2K_ONSITE_DEMO: yard at %d %d", ox, oy);
    auto listed = [&](const std::string& name) {
        for (int t : me.buildingIcons)
            if (std::strstr(T.buildingNames[t], name.c_str())) return t;
        return -1;
    };
    int wall = -1;
    for (int t : me.buildingIcons)
        if (world.isWallType(t)) wall = t;
    for (int t = 0; t < T.buildingCount && wall < 0; ++t)
        if (world.isWallType(t)) wall = t;
    const std::string all = env;
    for (std::size_t p = 0; p < all.size();) {
        const std::size_t q = std::min(all.find(';', p), all.size());
        const std::string step = all.substr(p, q - p);
        p = q + 1;
        char name[32] = {};
        int a = 0, b = 0, c = 0, d = 0;
        bool ok = true;
        if (beforeTicks && std::sscanf(step.c_str(), "have,%31[^,],%d,%d", name, &a, &b) == 3) {
            ok = false;
            for (int t = 0; t < T.buildingCount && !ok; ++t)
                if ((T.buildings[t].ownerHouse & (1u << (me.house & 31))) && std::strstr(T.buildingNames[t], name))
                    ok = world.addBuilding(playerSide_, t, ox + a, oy + b, true, true) >= 0;
        } else if (beforeTicks && std::sscanf(step.c_str(), "b,%31[^,],%d,%d", name, &a, &b) == 3) {
            const int t = listed(name);
            ok = t >= 0 && world.orderPlaceBuilding(playerSide_, t, ox + a, oy + b);
            if (t >= 0) SDL_Log("D2K_ONSITE_DEMO: %s takes %d ticks", T.buildingNames[t], world.buildDurationTicks(playerSide_, t, true));
        } else if (beforeTicks && std::sscanf(step.c_str(), "w,%d,%d,%d,%d", &a, &b, &c, &d) == 4) {
            ok = world.orderPlaceWalls(playerSide_, wall, ox + a, oy + b, ox + c, oy + d);
        } else if (beforeTicks && std::sscanf(step.c_str(), "cash,%d", &a) == 1) {
            me.cash = a;
        } else if (!beforeTicks && std::sscanf(step.c_str(), "hold,%31s", name) == 1) {
            placingType_ = listed(name);
        } else if (!beforeTicks && std::sscanf(step.c_str(), "drag,%d,%d", &a, &b) == 2) {
            placingType_ = wall;
            wallDrag_ = true;
            wallX_ = ox + a;
            wallY_ = oy + b;
        }
        if (!ok) SDL_Log("D2K_ONSITE_DEMO: '%s' refused", step.c_str());
    }
    if (std::strstr(env, "grid"))  // where a wall can go, 20 x 20 cells about the yard ("Y")
        for (int y = oy - 9; y <= oy + 10; ++y) {
            std::string row;
            for (int x = ox - 9; x <= ox + 10; ++x)
                row += x == ox && y == oy ? 'Y' : world.canPlaceBuilding(playerSide_, wall, x, y) ? '+' : world.inBounds(x, y) && (world.cell(x, y).flags & game::cell_flags::kBuildOn) ? '.' : '#';
            SDL_Log("D2K_ONSITE_DEMO: %s", row.c_str());
        }
}

// D2K_INPUT_CHECK=onsite (checks; --construction on-site --map H5V1.MAP, --frames 400): the whole way through the real input: a card,
// a click, a dragged wall, a right click and the card to cancel, the sell tool; then one finger (SDL finger events through
// the App). One line per step, "ONSITE_CHECK: ... ok / FAILED".
void Session::onSiteInputCheck() {
    static int frame = 0, step = 0, fails = 0;
    if (!world_->onSite() || ++frame < 40 || frame % 12) return;
    auto& world = *world_;
    const int side = playerSide_;
    const auto& me = world.sides()[static_cast<std::size_t>(side)];
    const auto& yard = me.buildings[static_cast<std::size_t>(std::max(0, me.primaryBuilding[0]))];
    int wall = -1, refinery = -1;
    for (int t : me.buildingIcons) {
        if (world.isWallType(t)) wall = t;
        if (world.rules().templates->bin.buildings[t].specialBehavior == game::building_behaviour::kRefinery) refinery = t;
    }
    // The frame position of a cell of the map, counted from the yard's corner.
    auto screen = [&](int cx, int cy, float& x, float& y) {
        const float wx = (yard.tileX + cx + 0.5f) * 32, wy = (yard.tileY + cy + 0.5f) * 32;
        if (view3d()) return void(view3d()->worldToScreen(wx, wy, 0, x, y));
        x = (wx - cam_.x) * cam_.zoom, y = (wy - cam_.y) * cam_.zoom;
        if (classicUi()) {
            x = present_.x + x * present_.w / float(gameW_);
            y = present_.y + (y + float(mapTop_)) * present_.h / float(gameH_);
        }
    };
    auto mouse = [&](Uint32 type, int cx, int cy, Uint8 button = SDL_BUTTON_LEFT) {
        float x = 0, y = 0;
        screen(cx, cy, x, y);
        SDL_Event e{};
        e.type = type;
        if (type == SDL_EVENT_MOUSE_MOTION) e.motion.x = x, e.motion.y = y;
        else e.button.button = button, e.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN, e.button.x = x, e.button.y = y;
        handleEvent(e);
    };
    auto click = [&](int cx, int cy, Uint8 button = SDL_BUTTON_LEFT) {
        mouse(SDL_EVENT_MOUSE_MOTION, cx, cy);
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, cx, cy, button);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, cx, cy, button);
    };
    auto finger = [&](Uint32 type, int cx, int cy) {
        float x = 0, y = 0;
        screen(cx, cy, x, y);
        int w = 0, h = 0;
        SDL_GetWindowSizeInPixels(SDL_GetRenderWindow(r_), &w, &h);
        SDL_Event e{};
        e.type = type;
        e.tfinger.touchID = 77;
        e.tfinger.fingerID = 1;
        e.tfinger.x = x / float(w);
        e.tfinger.y = y / float(h);
        SDL_PushEvent(&e);
    };
    auto check = [&](const char* what, bool ok) {
        fails += !ok;
        SDL_Log("ONSITE_CHECK: %s: %s (%d sites, on the pointer %d)", what, ok ? "ok" : "FAILED", int(world.sites(side).size()), placingType_);
    };
    const int n = int(world.sites(side).size());
    switch (step++) {
    case 0:
        deselectAll();
        buildingIconClick(refinery, false);
        check("the card puts the refinery on the pointer", placingType_ == refinery && refinery >= 0);
        click(0, 4);
        break;
    case 1:
        check("a click places it", n == 1 && placingType_ < 0);
        buildingIconClick(wall, false);
        mouse(SDL_EVENT_MOUSE_MOTION, -1, -5);
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, -1, -5);
        mouse(SDL_EVENT_MOUSE_MOTION, 3, -5);
        check("the button held: a line under way", wallDrag_ && n == 1);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, 3, -5);
        break;
    case 2:
        check("let go: five walls", n == 6 && placingType_ < 0);
        click(2, -5, SDL_BUTTON_RIGHT);
        break;
    case 3:
        check("a right click on one of them cancels the line", n == 1);
        buildingIconClick(wall, false);
        click(-1, -5);
        break;
    case 4:
        check("a click with the wall: one piece", n == 2);
        cursorMode_ = 3;
        click(-1, -5);
        cursorMode_ = 0;
        break;
    case 5:
        check("the sell tool cancels it", n == 1);
        buildingIconClick(refinery, true);
        break;
    case 6:
        check("a right click on the card cancels the refinery", n == 0);
        // An idle right click, then one that only drops a building from the pointer: the site under it stays.
        click(3, -5, SDL_BUTTON_RIGHT);
        world.orderPlaceBuilding(side, refinery, yard.tileX - 1, yard.tileY + 3);
        break;
    case 7:
        buildingIconClick(refinery, false);
        click(0, 4, SDL_BUTTON_RIGHT);
        break;
    case 8:
        check("a right click that drops the pointer's building spares the site", n == 1 && placingType_ < 0);
        buildingIconClick(refinery, true);
        buildingIconClick(wall, false);
        finger(SDL_EVENT_FINGER_DOWN, -1, -5);
        break;
    case 9: finger(SDL_EVENT_FINGER_MOTION, 1, -5); break;
    case 10: finger(SDL_EVENT_FINGER_MOTION, 2, -5); break;
    case 11:
        check("one finger draws", wallDrag_);
        finger(SDL_EVENT_FINGER_UP, 2, -5);
        break;
    case 12: break;
    case 13:
        check("lifted: four walls", n == 4 && placingType_ < 0);
        SDL_Log("ONSITE_CHECK: %s", fails ? "FAILED" : "all ok");
        break;
    default: break;
    }
}

}  // namespace d2k::platform
