// The same house insignia, colour chips and flag picker in both skirmish lobbies.
#include "platform/menu_starts.hpp"
#include "render/house_mark.hpp"
#include "game/start_kit.hpp"
#include "platform/map_labels.hpp"
#include "render/ui_text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>

namespace d2k::platform::setup_ui {
std::vector<std::string> startKitNames() {
    std::vector<std::string> names;
    for (int i = 0; i < game::kStartKitLevels; ++i) names.emplace_back(render::tr(game::startKit(i).name));
    return names;
}

StartingUnits::StartingUnits(int current) {
    current = std::clamp(current, 0, 10);
    auto it = std::lower_bound(amounts.begin(), amounts.end(), current);
    if (it == amounts.end() || *it != current) it = amounts.insert(it, current);
    index = int(it - amounts.begin());
    for (int n : amounts) labels.push_back(std::to_string(n));
}

Colour swatch(int colour) {
    constexpr Colour palette[] = {{56, 96, 214, 255},   {206, 44, 40, 255}, {48, 160, 64, 255},  {150, 70, 182, 255},
                                  {150, 150, 150, 255}, {140, 96, 52, 255}, {226, 184, 46, 255}, {230, 230, 230, 255}};
    return colour < 0 ? Colour{94, 80, 63, 255} : palette[colour & 7];
}

void centred(Ui& ui, const SDL_FRect& box, const std::string& label, float scale, Colour colour) {
    const float w = std::max(1.f, box.w - 3);
    const float fit = std::min({1.f, w / std::max(1.f, ui.textWidth(label, scale)), box.h / std::max(1.f, ui.textHeight(scale))});
    const float ts = scale * std::max(.74f, fit);
    ui.text(ui.ellipsize(label, w, ts), box.x + box.w / 2, box.y + (box.h - ui.textHeight(ts)) / 2, colour, ts, Align::Centre);
}

void badge(Ui& ui, const SDL_FRect& box, int house) {
    if (house < 0 || house >= 4) return;
    constexpr Colour paint[]{{28, 71, 125, 255}, {134, 39, 34, 255}, {26, 96, 59, 255}, {91, 49, 122, 255}};
    const float h = std::min(box.w, box.h);
    const float x = box.x + box.w * .5f, y = box.y + box.h * .5f;
    const auto c = paint[house];
    const SDL_FRect b{x - h / 2, y - h / 2, h, h};
    ui.gradient(b, {Uint8(c.r + 16), Uint8(c.g + 16), Uint8(c.b + 16), 255}, {Uint8(c.r / 2), Uint8(c.g / 2), Uint8(c.b / 2), 255});
    ui.outline(b, {228, 190, 126, 150}, std::max(1.f, h * .025f));
    render::drawHouseMark(ui.renderer(), house, x, y, h * .84f);
}

int nextBudget(int credits) {
    // All three difficulty defaults are also available as explicit, fixed amounts.
    constexpr int fixed[]{1000, 2500, 5000, 7000, 10000, 10500, 14000, 15000, 20000, 25000, 50000, 100000};
    for (int c : fixed)
        if (credits < c) return c;
    return -1;
}

SDL_FRect overviewArea(Ui& ui, const SDL_FRect& area, int width, int height, float scale) {
    const auto kind = game::mapClassOf(width, height);
    if (kind == game::MapClass::Original) return area;
    const auto size = mapDimensions(width, height);
    const auto badge = mapClassLabel(kind);
    const float h = std::min(area.h * .24f, std::ceil(ui.textHeight(scale) * 1.35f));
    const float gap = std::max(1.f, std::round(h * .14f));
    const SDL_FRect bar{area.x, area.y, area.w, h};
    ui.fill(bar, {37, 28, 19, 244});
    if (kind == game::MapClass::Experimental) {
        const float split = std::clamp(ui.textWidth(size, scale) + h, area.w * .35f, area.w * .48f);
        const SDL_FRect tag{bar.x + split, bar.y, bar.w - split, h};
        ui.fill(tag, {92, 56, 20, 244});
        centred(ui, {bar.x, bar.y, split, h}, size, scale, theme::kTitle);
        centred(ui, tag, badge, scale, theme::kAccent);
    } else {
        centred(ui, bar, size, scale, theme::kTitle);
    }
    return {area.x, area.y + h + gap, area.w, area.h - h - gap};
}

void mapNotice(Ui& ui, const SDL_FRect& area, const std::string& reason, float scale) {
    const float pad = std::min(ui.textHeight(scale) * .55f, area.w * .04f);
    const float w = area.w - 2 * pad;
    float h = ui.wrapped(reason, {0, 0, w, 10000}, theme::kText, scale, 0, false);
    while (h > area.h - 2 * pad && scale > .8f) {
        scale *= .88f;
        h = ui.wrapped(reason, {0, 0, w, 10000}, theme::kText, scale, 0, false);
    }
    const float y = area.y + std::max(0.f, (area.h - h - 2 * pad) * .5f);
    ui.fill({area.x, y, area.w, h + 2 * pad}, {31, 13, 8, 244});
    ui.wrapped(reason, {area.x + pad, y + pad, w, h + 1}, theme::kTitle, scale);
}

bool flagMap(Ui& ui, const render::MapPreview& preview, const SDL_FRect& area, float targetSize, StartPicks& seats, const Swatches& colours,
             int row) {
    const auto dst = preview.drawTerrain(area);
    const bool large = game::mapClassOf(preview.width(), preview.height()) != game::MapClass::Original;
    const float mx = large ? std::max(0.f, (area.w - dst.w) * .5f - 1) : 0;
    const float my = large ? std::max(0.f, (area.h - dst.h) * .5f - 1) : 0;
    const auto pins = startMarkers(preview.spawns(), preview.width(), preview.height(), dst.w, dst.h, targetSize, mx, my);
    if (pins.empty()) return false;
    auto* r = ui.renderer();
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    for (const auto& p : pins) {
        if (std::hypot(p.flagX - p.x, p.flagY - p.y) < p.radius * .65f) continue;
        if (large) {
            SDL_SetRenderDrawColor(r, 25, 16, 10, 235);
            for (float a : {-1.f, 1.f}) {
                SDL_RenderLine(r, dst.x + p.flagX, dst.y + p.flagY + a, dst.x + p.x, dst.y + p.y + a);
                SDL_RenderLine(r, dst.x + p.flagX + a, dst.y + p.flagY, dst.x + p.x + a, dst.y + p.y);
            }
            const float dot = std::max(3.f, p.radius * .15f);
            ui.fill({dst.x + p.flagX - dot, dst.y + p.flagY - dot, 2 * dot + 1, 2 * dot + 1}, {36, 20, 10, 242});
        }
        SDL_SetRenderDrawColor(r, 255, 228, 166, 244);
        SDL_RenderLine(r, dst.x + p.flagX, dst.y + p.flagY, dst.x + p.x, dst.y + p.y);
        ui.fill({dst.x + p.flagX - 1, dst.y + p.flagY - 1, 3, 3}, theme::kTitle);
    }
    bool changed = false;
    for (int i = 0; i < int(pins.size()); ++i) {
        const auto& p = pins[std::size_t(i)];
        const float radius = p.radius, x = dst.x + p.x, y = dst.y + p.y;
        const SDL_FRect hit{x - radius, y - radius, 2 * radius, 2 * radius};
        const bool current = row >= 0 && seats.at[std::size_t(row)] == i;
        const bool selectable = seats.available(row, i);
        const float border = std::max(1.f, std::round(radius * .09f));
        // Preserve the full touch target while exposing more of the overview.
        const float d = std::floor(radius * (large && row >= 0 ? .71f : .84f));
        const SDL_FRect box{std::round(x - d), std::round(y - d), 2 * d, 2 * d};
        ui.fill({box.x - border, box.y, box.w + 2 * border, box.h + border}, {12, 8, 7, 238});
        ui.fill(box, {31, 21, 14, 244});
        int count = 0;
        for (int j : seats.at) count += int(j == i);
        if (count) {
            int k = 0;
            for (std::size_t j = 0; j < seats.at.size(); ++j) {
                if (seats.at[j] != i) continue;
                ui.fill({box.x + box.w * k / count, box.y, box.w / count, box.h}, colours[j]);
                ++k;
            }
        }
        // A dark outline under the digit also reads on gold, white and split-colour shared seats.
        const std::string n = std::to_string(i + 1);
        const float ts = 1.15f * d / std::max(1.f, ui.textHeight(1));
        const float ty = y - ui.textHeight(ts) * .5f;
        const float edge = std::max(1.f, border * .8f);
        Ui::BoldScope bold(ui);
        for (float dx : {-edge, edge})
            for (float dy : {-edge, edge}) ui.text(n, x + dx, ty + dy, {19, 12, 8, 230}, ts, Align::Centre);
        ui.text(n, x, ty, count ? Colour{255, 249, 223, 255} : theme::kTitle, ts, Align::Centre);
        ui.outline(box, current ? Colour{255, 242, 171, 255} : count ? Colour{241, 224, 190, 215} : theme::kEdge, border);
        if (current) ui.outline(hit, theme::kTitle, border);
        if (selectable && ui.hotspot(hit)) changed = seats.pick(row, i);
        if (row >= 0 && !selectable) ui.describe(hit, render::tr("This position is taken"));
    }
    return changed;
}

// Enlarged map, also used on a phone where the overview is too small to aim at reliably.
bool chooseOnMap(Ui& ui, const render::MapPreview& preview, const SDL_FRect& area, float unit, float textScale, StartPicks& picks,
                 const Swatches& colours, int& row, std::span<const Seat> players, float& scroll, bool& open) {
    using render::tr;
    const float pad = 7 * unit, h = 48 * unit;
    const float w = std::min(area.h - 2 * pad, .57f * area.w - 2 * pad);
    const SDL_FRect map{area.x + pad, area.y + pad, w, area.h - 2 * pad};
    const SDL_FRect right{map.x + map.w + 2 * pad, map.y, area.w - w - 4 * pad, map.h};
    ui.panel(area);
    ui.fill(map, {9, 6, 6, 238});
    centred(ui, {right.x, right.y, right.w, h * .8f}, tr("Start positions"), 1.42f * textScale, theme::kTitle);
    const SDL_FRect list{right.x, right.y + h * .8f, right.w, right.h - 2.15f * h - pad};
    const float contentH = players.size() * h;
    const float top = ui.beginScroll(list, scroll, contentH, 5 * unit);
    for (int i = 0; i < int(players.size()); ++i) {
        const auto& player = players[std::size_t(i)];
        const SDL_FRect r{list.x, top + i * h, list.w - (list.h < contentH ? 8 * unit : 0), h - 2 * unit};
        if (ui.button(r, "", row == i ? ButtonStyle::Primary : ButtonStyle::Normal, player.editable)) row = i;
        const float side = std::min(.78f * r.h, r.w * .18f);
        const SDL_FRect house{r.x + pad, r.y + (r.h - side) * .5f, side, side};
        if (player.house >= 0) badge(ui, house, player.house);
        else centred(ui, house, "?", textScale * 1.35f, theme::kTitle);
        const float chip = side * .45f;
        const SDL_FRect sw{house.x + side + pad, r.y + (r.h - chip) * .5f, chip, chip};
        ui.fill(sw, colours[std::size_t(i)]);
        ui.outline(sw, theme::kEdge);
        const float numW = r.w * .29f, left = sw.x + sw.w + pad;
        const SDL_FRect num{r.x + r.w - numW, r.y, numW, r.h};
        const int chosen = picks.at[std::size_t(i)];
        centred(ui, num, chosen < 0 ? std::string(tr("Random")) : std::to_string(chosen + 1), textScale, theme::kTitle);
        ui.text(ui.ellipsize(player.name, std::max(1.f, num.x - left), textScale), left, r.y + (r.h - ui.textHeight(textScale)) * .5f,
                theme::kText, textScale);
    }
    ui.endScroll();
    const float y = right.y + right.h - h;
    centred(ui, {right.x, y - h * .28f, right.w, h * .28f}, tr("Select the same number for Random."), textScale * .88f, theme::kDim);
    if (ui.button({right.x, y + 3 * unit, right.w, h - 3 * unit}, tr("Back")) || ui.takeBack()) {
        open = false;
        ui.resetFocus();
        return false;
    }
    const auto terrain = overviewArea(ui, map, preview.width(), preview.height(), textScale);
    return flagMap(ui, preview, terrain, 52 * unit, picks, colours, row);
}

void numberedMap(Ui& ui, const render::MapPreview& preview, const SDL_FRect& area, float targetSize) {
    StartPicks pins;
    flagMap(ui, preview, area, targetSize, pins, {}, -1);
}
}  // namespace d2k::platform::setup_ui
